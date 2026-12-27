#include <pvz2native/game/sandbox.h>
#include <pvz2native/jukebox_screen.h>

#include <pvz2native/config.h>
#include <pvz2native/game/sandbox_art.h>
#include <pvz2native/game/symbols.h>
#include <pvz2native/host_assets.h>
#include <pvz2native/input/input_queue.h>
#include <pvz2native/log.h>
#include <pvz2native/rton_tree.h>
#include <pvz2native/runtime/dynarmic_config.h>
#include <pvz2native/surface.h>

#include <glad/gl.h>
#include "stb_truetype.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <commdlg.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "sandbox_editor_html.h"

#include <pvz2native/gfx/menu_banner.h>
#include <pvz2native/input/gamepad.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <regex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace pvz2native {
namespace {

/* =========================================================================
 * Runtime state (shared between UI thread and guest tick)
 * ========================================================================= */
std::mutex g_mu;
std::string g_requested;              /* template level to start (kTemplateLevel) */

/* The level the game is told to start; its file is swapped for the sandbox's as it is read. MODERN7_DEMO is in
 * both OBBs and on no world map, so playing it never needs a world unlocked and never counts as a campaign
 * level (it used to be egypt2, Ancient Egypt day 2). Not an LOD_ level either: those are the daily-event
 * (pinata) levels. */
constexpr const char kTemplateLevel[] = "modern7_demo";
std::string g_level_name;             /* display name of the current sandbox level (for Discord RPC) */
std::vector<std::uint8_t> g_level_rton; /* generated or imported RTON for the next sandbox level */
std::vector<std::string> g_dialogue[2];  /* the level's intro and outro lines (see sandbox_dialogue_line) */
std::atomic<bool> g_active{false};
std::atomic<bool> g_ui_open{false};

/* The map flag turns on while the map is still loading in, so a level is only started once the map has
 * been up for a while (since g_map_since). Starting it earlier left a broken level behind. */
std::chrono::steady_clock::time_point g_map_since{};
std::chrono::steady_clock::time_point g_launched_at{};
bool g_on_map = false;
bool g_left_map_for_sandbox = false;
constexpr std::chrono::milliseconds kMapSettle{1500};

/* A level asked for on the main menu waits for the map: the buttons on the way there (PLAY, and Adventure on
 * 6.6.1's Adventure/Battlez screen) are pressed for the player, and the level starts once the map is up. The
 * request is guarded by g_mu; the presses belong to the main thread. */
bool g_request_from_menu = false;
std::chrono::steady_clock::time_point g_requested_at{};
enum class MenuStop { none, main_menu, mode_selector };
MenuStop g_menu_stop = MenuStop::none;
std::chrono::steady_clock::time_point g_menu_stop_at{};
int g_menu_presses = 0;
bool g_menu_press_down = false;
int g_menu_press_x = 0, g_menu_press_y = 0;
std::chrono::steady_clock::time_point g_menu_press_at{};
constexpr std::chrono::seconds kMenuRequestMax{180};

bool can_request_level() {
    return !pvz2_game_is_in_level() && (pvz2_game_on_world_map() || pvz2_game_on_main_menu() || pvz2_game_on_mode_selector());
}

/* With g_mu held. */
void note_request() {
    g_request_from_menu = !pvz2_game_on_world_map();
    g_requested_at = std::chrono::steady_clock::now();
}

/* Called each frame while a request is on its way from the main menu to the map. */
void press_towards_map(std::chrono::steady_clock::time_point now) {
    const MenuStop stop = pvz2_game_on_main_menu()       ? MenuStop::main_menu
                          : pvz2_game_on_mode_selector() ? MenuStop::mode_selector
                                                         : MenuStop::none;
    if (stop != g_menu_stop) {
        g_menu_stop = stop;
        g_menu_stop_at = now;
        g_menu_presses = 0;
    }
    if (stop == MenuStop::none || g_menu_press_down || g_menu_presses >= 3) return;
    /* Let the screen finish coming in; press again only if nothing happened for a while. */
    const auto since = now - (g_menu_presses == 0 ? std::max(g_menu_stop_at, g_requested_at) : g_menu_press_at);
    const int wait_ms = g_menu_presses > 0 ? 4000 : (stop == MenuStop::main_menu ? 400 : 1200);
    if (since < std::chrono::milliseconds(wait_ms)) return;
    const float w = (float)pvz2_touch_space_width(), h = (float)pvz2_touch_space_height();
    const bool play = stop == MenuStop::main_menu;
    g_menu_press_x = (int)(w * 0.5f - (play ? 0.0f : h * 0.30f));
    g_menu_press_y = (int)(h * (play ? 0.911f : 0.47f));
    pvz2_input_push_touch(PVZ2_TOUCH_DOWN, g_menu_press_x, g_menu_press_y);
    g_menu_press_down = true;
    g_menu_press_at = now;
    ++g_menu_presses;
    pvz2_log("[sandbox] pressing %s on the way to the map (%d)", play ? "PLAY" : "Adventure", g_menu_presses);
}

/* =========================================================================
 * JSON -> RTON v1 encoder (supports full PvZ2 level JSONs & RTID strings)
 * ========================================================================= */
std::size_t utf8_codepoint_count(const std::string &s) {
    std::size_t n = 0;
    for (unsigned char c : s) {
        if ((c & 0xC0u) != 0x80u) ++n;
    }
    return n;
}

void put_varint(std::vector<std::uint8_t> &out, std::uint64_t v) {
    const std::vector<std::uint8_t> enc = rton_encode_varint(v);
    out.insert(out.end(), enc.begin(), enc.end());
}

void put_rton_string(std::vector<std::uint8_t> &out, const std::string &s, bool allow_rtid) {
    if (allow_rtid && s.size() >= 6 && s.compare(0, 5, "RTID(") == 0 && s.back() == ')') {
        const std::string inner = s.substr(5, s.size() - 6);
        if (inner == "0") {
            out.push_back(0x84);
            return;
        }
        const std::size_t at = inner.find('@');
        if (at != std::string::npos && at > 0 && at + 1 < inner.size()) {
            const std::string alias = inner.substr(0, at);
            const std::string sheet = inner.substr(at + 1);
            out.push_back(0x83);
            out.push_back(0x03);
            for (const std::string *part : {&sheet, &alias}) {
                put_varint(out, utf8_codepoint_count(*part));
                put_varint(out, part->size());
                out.insert(out.end(), part->begin(), part->end());
            }
            return;
        }
    }
    bool ascii = true;
    for (unsigned char c : s) {
        if (c >= 0x80u) {
            ascii = false;
            break;
        }
    }
    if (ascii) {
        out.push_back(0x81);
        put_varint(out, s.size());
    } else {
        out.push_back(0x82);
        put_varint(out, utf8_codepoint_count(s));
        put_varint(out, s.size());
    }
    out.insert(out.end(), s.begin(), s.end());
}

struct JsonToRton {
    const char *src = nullptr;
    std::size_t len = 0;
    std::size_t pos = 0;
    std::string err;

    void skip_ws() {
        while (pos < len) {
            const char c = src[pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos;
            } else if (c == '/' && pos + 1 < len && src[pos + 1] == '/') {
                pos += 2;
                while (pos < len && src[pos] != '\n') ++pos;
            } else if (c == '/' && pos + 1 < len && src[pos + 1] == '*') {
                pos += 2;
                while (pos + 1 < len && !(src[pos] == '*' && src[pos + 1] == '/')) ++pos;
                if (pos + 1 < len) pos += 2;
            } else {
                break;
            }
        }
    }

    static void append_utf8(std::string &dst, std::uint32_t cp) {
        if (cp <= 0x7Fu) {
            dst.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            dst.push_back(static_cast<char>(0xC0u | (cp >> 6)));
            dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            dst.push_back(static_cast<char>(0xE0u | (cp >> 12)));
            dst.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            dst.push_back(static_cast<char>(0xF0u | (cp >> 18)));
            dst.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
            dst.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    bool parse_hex4(std::uint32_t &out) {
        if (pos + 4 > len) return false;
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = src[pos++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<std::uint32_t>(c - 'A' + 10);
            else return false;
        }
        out = v;
        return true;
    }

    bool parse_string(std::string &out) {
        if (pos >= len || src[pos] != '"') {
            err = "expected '\"'";
            return false;
        }
        ++pos;
        out.clear();
        while (pos < len) {
            const char c = src[pos++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos >= len) {
                    err = "unterminated escape";
                    return false;
                }
                const char e = src[pos++];
                switch (e) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        std::uint32_t cp = 0;
                        if (!parse_hex4(cp)) {
                            err = "bad \\u escape";
                            return false;
                        }
                        if (cp >= 0xD800u && cp <= 0xDBFFu && pos + 2 <= len && src[pos] == '\\' && src[pos + 1] == 'u') {
                            pos += 2;
                            std::uint32_t lo = 0;
                            if (!parse_hex4(lo)) {
                                err = "bad surrogate pair";
                                return false;
                            }
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                        }
                        append_utf8(out, cp);
                        break;
                    }
                    default:
                        out.push_back(e);
                        break;
                }
            } else {
                out.push_back(c);
            }
        }
        err = "unterminated string";
        return false;
    }

    bool parse_object_body(std::vector<std::uint8_t> &out) {
        skip_ws();
        if (pos >= len || src[pos] != '{') {
            err = "expected '{'";
            return false;
        }
        ++pos;
        skip_ws();
        if (pos < len && src[pos] == '}') {
            ++pos;
            out.push_back(0xFF);
            return true;
        }
        while (pos < len) {
            skip_ws();
            std::string key;
            if (!parse_string(key)) return false;
            skip_ws();
            if (pos >= len || src[pos] != ':') {
                err = "expected ':' after key";
                return false;
            }
            ++pos;
            put_rton_string(out, key, false);
            if (!parse_value(out)) return false;
            skip_ws();
            if (pos < len && src[pos] == ',') {
                ++pos;
                skip_ws();
                if (pos < len && src[pos] == '}') { /* tolerate trailing comma */
                    ++pos;
                    out.push_back(0xFF);
                    return true;
                }
                continue;
            }
            if (pos < len && src[pos] == '}') {
                ++pos;
                out.push_back(0xFF);
                return true;
            }
            err = "expected ',' or '}'";
            return false;
        }
        err = "unterminated object";
        return false;
    }

    bool parse_array(std::vector<std::uint8_t> &out) {
        ++pos; /* skip '[' */
        skip_ws();
        std::vector<std::uint8_t> elem_bytes;
        std::uint64_t count = 0;
        if (pos < len && src[pos] == ']') {
            ++pos;
        } else {
            while (pos < len) {
                if (!parse_value(elem_bytes)) return false;
                ++count;
                skip_ws();
                if (pos < len && src[pos] == ',') {
                    ++pos;
                    skip_ws();
                    if (pos < len && src[pos] == ']') {
                        ++pos;
                        break;
                    }
                    continue;
                }
                if (pos < len && src[pos] == ']') {
                    ++pos;
                    break;
                }
                err = "expected ',' or ']'";
                return false;
            }
        }
        out.push_back(0x86);
        out.push_back(0xFD);
        put_varint(out, count);
        out.insert(out.end(), elem_bytes.begin(), elem_bytes.end());
        out.push_back(0xFE);
        return true;
    }

    bool parse_number(std::vector<std::uint8_t> &out) {
        const std::size_t start = pos;
        bool is_float = false;
        if (pos < len && src[pos] == '-') ++pos;
        while (pos < len && src[pos] >= '0' && src[pos] <= '9') ++pos;
        if (pos < len && src[pos] == '.') {
            is_float = true;
            ++pos;
            while (pos < len && src[pos] >= '0' && src[pos] <= '9') ++pos;
        }
        if (pos < len && (src[pos] == 'e' || src[pos] == 'E')) {
            is_float = true;
            ++pos;
            if (pos < len && (src[pos] == '+' || src[pos] == '-')) ++pos;
            while (pos < len && src[pos] >= '0' && src[pos] <= '9') ++pos;
        }
        if (pos == start) {
            err = "expected number";
            return false;
        }
        const std::string num(src + start, pos - start);
        if (is_float) {
            const float f = std::strtof(num.c_str(), nullptr);
            if (f == 0.0f) {
                out.push_back(0x23);
            } else {
                out.push_back(0x22);
                std::uint8_t b[4];
                std::memcpy(b, &f, 4);
                out.insert(out.end(), b, b + 4);
            }
            return true;
        }
        char *endp = nullptr;
        const long long iv = std::strtoll(num.c_str(), &endp, 10);
        if (iv == 0) {
            out.push_back(0x21);
        } else if (iv >= -2147483648LL && iv <= 2147483647LL) {
            out.push_back(0x20);
            const std::int32_t v32 = static_cast<std::int32_t>(iv);
            std::uint8_t b[4];
            std::memcpy(b, &v32, 4);
            out.insert(out.end(), b, b + 4);
        } else {
            out.push_back(0x40);
            const std::int64_t v64 = static_cast<std::int64_t>(iv);
            std::uint8_t b[8];
            std::memcpy(b, &v64, 8);
            out.insert(out.end(), b, b + 8);
        }
        return true;
    }

    bool parse_value(std::vector<std::uint8_t> &out) {
        skip_ws();
        if (pos >= len) {
            err = "unexpected end of JSON";
            return false;
        }
        const char c = src[pos];
        if (c == '{') {
            out.push_back(0x85);
            return parse_object_body(out);
        }
        if (c == '[') return parse_array(out);
        if (c == '"') {
            std::string s;
            if (!parse_string(s)) return false;
            put_rton_string(out, s, true);
            return true;
        }
        if (c == 't' && pos + 4 <= len && std::memcmp(src + pos, "true", 4) == 0) {
            pos += 4;
            out.push_back(0x01);
            return true;
        }
        if (c == 'f' && pos + 5 <= len && std::memcmp(src + pos, "false", 5) == 0) {
            pos += 5;
            out.push_back(0x00);
            return true;
        }
        if (c == 'n' && pos + 4 <= len && std::memcmp(src + pos, "null", 4) == 0) {
            pos += 4;
            out.push_back(0x84); /* null RTID */
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) return parse_number(out);
        err = std::string("unexpected char '") + c + "'";
        return false;
    }
};

/* =========================================================================
 * Built-in Sandbox configuration & level generator
 * ========================================================================= */
struct StageOption {
    const char *stage_mod;
    const char *mower_mod;
    const char *name_en;
    const char *name_es;
    const char *name_fr;
    const char *name_de;
    const char *name_pt;
    const char *name_it;
    bool only_661;
};

static constexpr StageOption kStages[] = {
    /* World names as the game's own string tables have them (WORLD_NAME_*, JOUST_NAME in the 6.6.1 OBB). */
    {"EgyptStage",     "EgyptMowers",     "Ancient Egypt",      "Antiguo Egipto",         "Égypte antique",       "Altes Ägypten",      "Egito Antigo",         "Antico Egitto",       false},
    {"PirateStage",    "PirateMowers",    "Pirate Seas",        "Mares piratas",          "Mers pirates",         "Die Piratensee",     "Mar dos Piratas",      "Mari dei pirati",     false},
    {"WestStage",      "WestMowers",      "Wild West",          "Salvaje Oeste",          "Far West",             "Wilder Westen",      "Velho Oeste",          "Selvaggio west",      false},
    {"IceageStage",    "IceageMowers",    "Frostbite Caves",    "Cuevas congeladas",      "Grottes glaciaires",   "Frostbeulen-Höhlen", "Cavernas da Geladura", "Grotte congelate",    false},
    {"LostCityStage",  "LostCityMowers",  "Lost City",          "Ciudad Perdida",         "Cité perdue",          "Verlorene Stadt",    "Cidade Perdida",       "Città perduta",       false},
    {"FutureStage",    "FutureMowers",    "Far Future",         "Futuro lejano",          "Futur éloigné",        "Die ferne Zukunft",  "Futuro Distante",      "Futuro lontano",      false},
    {"DarkStage",      "DarkMowers",      "Dark Ages",          "Edad Oscura",            "L'Âge des ténèbres",   "Mittelalter",        "Idade das Trevas",     "Secoli bui",          false},
    {"EightiesStage",  "EightiesMowers",  "Neon Mixtape Tour",  "Vueltacasete de neón",   "Tournée Fluotonik",    "Neon-Mixtape-Tour",  "Turnê Idade da Juba",  "Neon Discomix Tour",  false},
    {"DinoStage",      "DinoMowers",      "Jurassic Marsh",     "Pantano del jurásico",   "Jurassic Mare",        "Jurassisches Moor",  "Pântano Jurássico",    "Pantano giurassico",  false},
    {"BeachStage",     "BeachMowers",     "Big Wave Beach",     "Playa de la gran ola",   "Plage des déferlantes", "Riesenwellen-Strand", "Praia da Boa Onda",   "Grande orda sulla spiaggia", false},
    {"ModernStage",    "ModernMowers",    "Modern Day",         "Tiempos modernos",       "Temps modernes",       "Moderne",            "Vida Moderna",         "Tempi moderni",       false},
    {"FrontLawnStage", "FrontLawnMowers", "Front Lawn",         "Jardín delantero",       "Jardin d'entrée",      "Vorgarten",          "Jardim da Frente",     "Giardino frontale",   false},
    {"JoustStage",     "JoustMowers",     "Battlez",            "Batallaz",               "Baztons",              "Battlez",            "Batalhaz",             "Battlez",             true},
};
static constexpr int kStageCount = (int)(sizeof(kStages) / sizeof(kStages[0]));
static constexpr int kSunChoices[] = {0, 50, 500, 2000, 5000, 9900};
static constexpr int kSunChoiceCount = (int)(sizeof(kSunChoices) / sizeof(kSunChoices[0]));
static constexpr int kWaveChoices[] = {1, 3, 5, 10, 15};
static constexpr int kWaveChoiceCount = (int)(sizeof(kWaveChoices) / sizeof(kWaveChoices[0]));

struct SandboxConfig {
    int stage_idx = 10;      /* Modern Day by default */
    int mode = 0;            /* 0 = Normal, 1 = Last Stand */
    int sun_idx = 0;         /* 0 sun */
    int plantfood = 0;       /* 0..5 */
    bool mowers = true;
    int zombie_preset = 0;   /* 0 = Basic, 1 = Gargantuars, 2 = Horde, 3 = Dummy */
    int waves_idx = 2;       /* 5 waves */
    std::string custom_path; /* non-empty when an external .json level is loaded */
    std::string custom_name;
    std::string custom_json;
};

SandboxConfig g_scfg;
std::string g_ui_status;
bool g_ui_status_err = false;
int g_selected_row = 0;
bool g_pad_on_play = false; /* the controller's box is on Play, below the rows */
int g_pad_held = -1;        /* D-pad direction being held, and when it repeats */
Uint32 g_pad_next_ms = 0;

int available_stage_count() {
    return (std::strcmp(sym().version, "6.6.1") == 0) ? kStageCount : (kStageCount - 1);
}

std::string build_sandbox_json(const SandboxConfig &c) {
    const int max_stages = available_stage_count();
    const int sidx = std::max(0, std::min(c.stage_idx, max_stages - 1));
    const StageOption &st = kStages[sidx];
    const int sun = kSunChoices[std::max(0, std::min(c.sun_idx, kSunChoiceCount - 1))];
    const int waves = (c.zombie_preset == 3)
                          ? 1
                          : kWaveChoices[std::max(0, std::min(c.waves_idx, kWaveChoiceCount - 1))];

    std::ostringstream o;
    o << "{\n"
      << "  \"version\": 1,\n"
      << "  \"objects\": [\n"
      << "    {\n"
      << "      \"objclass\": \"LevelDefinition\",\n"
      << "      \"objdata\": {\n"
      << "        \"Description\": \"PvZ2Native Sandbox\",\n"
      << "        \"Loot\": \"RTID(DefaultLoot@LevelModules)\",\n"
      << "        \"Modules\": [\n"
      << "          \"RTID(ZombiesDeadWinCon@LevelModules)\",\n"
      << "          \"RTID(DefaultZombieWinCondition@LevelModules)\",\n"
      << "          \"RTID(NewWaves@CurrentLevel)\",\n"
      << "          \"RTID(SeedBank@CurrentLevel)\",\n";
    if (c.mode == 1) {
        o << "          \"RTID(LastStand@CurrentLevel)\",\n";
    } else {
        o << "          \"RTID(DefaultSunDropper@LevelModules)\",\n";
    }
    if (c.mowers) {
        o << "          \"RTID(" << st.mower_mod << "@LevelModules)\",\n";
    }
    /* Remove trailing comma cleanly by appending StandardIntro */
    o << "          \"RTID(StandardIntro@LevelModules)\"\n"
      << "        ],\n"
      << "        \"Name\": \"Sandbox\",\n"
      << "        \"NormalPresentTable\": \"egypt_normal_01\",\n"
      << "        \"ShinyPresentTable\": \"egypt_shiny_01\",\n"
      << "        \"StageModule\": \"RTID(" << st.stage_mod << "@LevelModules)\",\n"
      << "        \"StartingSun\": " << sun << "\n"
      << "      }\n"
      << "    },\n"
      << "    {\n"
      << "      \"aliases\": [\"SeedBank\"],\n"
      << "      \"objclass\": \"SeedBankProperties\",\n"
      << "      \"objdata\": {\n"
      << "        \"SelectionMethod\": \"chooser\"\n"
      << "      }\n"
      << "    },\n";

    if (c.mode == 1) {
        o << "    {\n"
          << "      \"aliases\": [\"LastStand\"],\n"
          << "      \"objclass\": \"LastStandMinigameProperties\",\n"
          << "      \"objdata\": {\n"
          << "        \"StartingPlantfood\": " << std::max(0, std::min(c.plantfood, 5)) << ",\n"
          << "        \"StartingSun\": " << sun << "\n"
          << "      }\n"
          << "    },\n";
    }

    o << "    {\n"
      << "      \"aliases\": [\"NewWaves\"],\n"
      << "      \"objclass\": \"WaveManagerModuleProperties\",\n"
      << "      \"objdata\": {\n"
      << "        \"WaveManagerProps\": \"RTID(WaveManagerProps@CurrentLevel)\"\n"
      << "      }\n"
      << "    },\n"
      << "    {\n"
      << "      \"aliases\": [\"WaveManagerProps\"],\n"
      << "      \"objclass\": \"WaveManagerProperties\",\n"
      << "      \"objdata\": {\n"
      << "        \"FlagWaveInterval\": " << std::max(1, waves) << ",\n"
      << "        \"WaveCount\": " << waves << ",\n"
      << "        \"Waves\": [\n";
    for (int w = 1; w <= waves; ++w) {
        o << "          [\"RTID(Wave" << w << "@CurrentLevel)\"]" << (w < waves ? "," : "") << "\n";
    }
    o << "        ]\n"
      << "      }\n"
      << "    }";

    for (int w = 1; w <= waves; ++w) {
        o << ",\n"
          << "    {\n"
          << "      \"aliases\": [\"Wave" << w << "\"],\n"
          << "      \"objclass\": \"SpawnZombiesJitteredWaveActionProps\",\n"
          << "      \"objdata\": {\n";
        if (c.mode == 0 && w == 1 && c.plantfood > 0) {
            o << "        \"AdditionalPlantfood\": " << std::min(c.plantfood, 3) << ",\n";
        }
        o << "        \"Zombies\": [\n";

        std::vector<const char *> zlist;
        if (c.zombie_preset == 3) {
            /* Target Dummy: 1 basic zombie so the lawn stays open for testing. */
            zlist.push_back("tutorial");
        } else if (c.zombie_preset == 1) {
            /* Gargantuars */
            const int gargs = 1 + (w / 2);
            for (int i = 0; i < gargs; ++i) zlist.push_back("tutorial_gargantuar");
            for (int i = 0; i < w + 1; ++i) zlist.push_back("tutorial_imp");
        } else if (c.zombie_preset == 2) {
            /* Horde */
            const int n = 4 + w * 2;
            for (int i = 0; i < n; ++i) {
                if (i % 5 == 0) zlist.push_back("tutorial_armor2");
                else if (i % 3 == 0) zlist.push_back("tutorial_armor1");
                else zlist.push_back("tutorial");
            }
            if (w == waves) zlist.push_back("tutorial_gargantuar");
        } else {
            /* Basic ramp */
            const int n = 1 + w;
            for (int i = 0; i < n; ++i) {
                if (w >= 4 && i == 0) zlist.push_back("tutorial_armor2");
                else if (w >= 2 && i % 2 == 0) zlist.push_back("tutorial_armor1");
                else zlist.push_back("tutorial");
            }
        }
        for (std::size_t i = 0; i < zlist.size(); ++i) {
            o << "          {\"Type\": \"RTID(" << zlist[i] << "@ZombieTypes)\"}"
              << (i + 1 < zlist.size() ? "," : "") << "\n";
        }
        o << "        ]\n"
          << "      }\n"
          << "    }";
    }

    o << "\n  ]\n}\n";
    return o.str();
}

/* =========================================================================
 * Localization (6 languages: EN, ES, FR, DE, PT, IT)
 * ========================================================================= */
struct SandboxStrings {
    const char *title;
    const char *subtitle;
    const char *world;
    const char *mode;
    const char *mode_normal;
    const char *mode_last_stand;
    const char *sun;
    const char *plantfood;
    const char *mowers;
    const char *on;
    const char *off;
    const char *zombies;
    const char *z_basic;
    const char *z_garg;
    const char *z_horde;
    const char *z_dummy;
    const char *waves;
    const char *custom_json;
    const char *load_json;
    const char *clear_json;
    const char *none_loaded;
    const char *play;
    const char *close;
    const char *open_map_first;
    const char *json_err;
    const char *json_loaded;
    const char *open_editor;
};

static const SandboxStrings kStrEN = {
    "Sandbox Mode", "Configure a test level or load any PvZ2 .json level",
    "World", "Mode", "Normal", "Last Stand", "Starting Sun", "Plant Food", "Lawnmowers", "On", "Off",
    "Zombies", "Classic", "Gargantuars", "Horde", "Target Dummy", "Waves",
    "Custom .json Level", "Load .json Level...", "Unload .json Level", "(Built-in Sandbox)",
    "PLAY", "CLOSE", "Open the World Map first to launch Sandbox",
    "Invalid PvZ2 level JSON", "Loaded: ", "Visual Editor (Web)"
};
static const SandboxStrings kStrES = {
    "Modo Sandbox", "Configura un nivel de prueba o carga cualquier nivel .json de PvZ2",
    "Mundo", "Modo", "Normal", "El último batallón", "Sol inicial", "Nutrientes", "Cortadoras de césped", "Sí", "No",
    "Zombis", "Clásico", "Zombisteins", "Horda", "Zombi básico de prueba", "Oleadas",
    "Nivel .json propio", "Cargar nivel .json...", "Quitar nivel .json", "(Sandbox integrado)",
    "JUGAR", "CERRAR", "Abre el mapa de mundos primero para entrar al Sandbox",
    "Archivo JSON de nivel no válido", "Cargado: ", "Editor Visual (Web)"
};
static const SandboxStrings kStrFR = {
    "Mode Sandbox", "Configure un niveau de test ou charge un niveau .json PvZ2",
    "Monde", "Mode", "Normal", "Dernier rempart", "Soleil initial", "Engrais", "Tondeuses à gazon", "Oui", "Non",
    "Zombies", "Classique", "Gargantuas", "Horde", "Cible de test", "Vagues",
    "Niveau .json", "Charger un niveau .json...", "Retirer le niveau .json", "(Sandbox intégré)",
    "JOUER", "FERMER", "Ouvre la carte du monde d'abord pour lancer le Sandbox",
    "Fichier JSON de niveau invalide", "Chargé : ", "Éditeur Visuel (Web)"
};
static const SandboxStrings kStrDE = {
    "Sandbox-Modus", "Testlevel konfigurieren oder PvZ2-.json-Level laden",
    "Welt", "Modus", "Normal", "Das letzte Gefecht", "Start-Sonne", "Spezialdünger", "Rasenmäher", "An", "Aus",
    "Zombies", "Klassisch", "Gargantuas", "Horde", "Test-Zombie", "Wellen",
    "Eigenes .json-Level", ".json-Level laden...", ".json-Level entfernen", "(Eingebaute Sandbox)",
    "SPIELEN", "SCHLIESSEN", "Öffne zuerst die Weltkarte, um die Sandbox zu starten",
    "Ungültige PvZ2-Level-JSON", "Geladen: ", "Visueller Editor (Web)"
};
static const SandboxStrings kStrPT = {
    "Modo Sandbox", "Configure um nível de teste ou carregue qualquer nível .json do PvZ2",
    "Mundo", "Modo", "Normal", "Última Defesa", "Sol inicial", "Adubo", "Cortadores de grama", "Sim", "Não",
    "Zumbis", "Clássico", "Zumbis Devoradores", "Horda", "Zumbi de teste", "Ondas",
    "Nível .json próprio", "Carregar nível .json...", "Remover nível .json", "(Sandbox integrado)",
    "JOGAR", "FECHAR", "Abra o mapa de mundos primeiro para iniciar o Sandbox",
    "Arquivo JSON de nível inválido", "Carregado: ", "Editor Visual (Web)"
};
static const SandboxStrings kStrIT = {
    "Modalità Sandbox", "Configura un livello di prova o carica un livello .json di PvZ2",
    "Mondo", "Modalità", "Normale", "Resistenza estrema", "Sole iniziale", "Ricostituente", "Tosaerba", "Sì", "No",
    "Zombi", "Classico", "Zombi orchi", "Orda", "Zombi di prova", "Ondate",
    "Livello .json", "Carica livello .json...", "Rimuovi livello .json", "(Sandbox integrata)",
    "GIOCA", "CHIUDI", "Apri prima la mappa del mondo per avviare la Sandbox",
    "File JSON di livello non valido", "Caricato: ", "Editor Visivo (Web)"
};

int current_lang_idx() {
    const pvz2_config_t *cfg = pvz2_config();
    const char *loc = (cfg && cfg->user_locale[0]) ? cfg->user_locale : "en";
    if (std::strncmp(loc, "es", 2) == 0) return 1;
    if (std::strncmp(loc, "fr", 2) == 0) return 2;
    if (std::strncmp(loc, "de", 2) == 0) return 3;
    if (std::strncmp(loc, "pt", 2) == 0) return 4;
    if (std::strncmp(loc, "it", 2) == 0) return 5;
    return 0;
}

const SandboxStrings *sb_strings() {
    switch (current_lang_idx()) {
        case 1: return &kStrES;
        case 2: return &kStrFR;
        case 3: return &kStrDE;
        case 4: return &kStrPT;
        case 5: return &kStrIT;
        default: return &kStrEN;
    }
}

const char *stage_display_name(const StageOption &st) {
    switch (current_lang_idx()) {
        case 1: return st.name_es;
        case 2: return st.name_fr;
        case 3: return st.name_de;
        case 4: return st.name_pt;
        case 5: return st.name_it;
        default: return st.name_en;
    }
}

/* =========================================================================
 * Native file picker for custom .json levels
 * ========================================================================= */
std::string pick_json_file() {
#ifdef _WIN32
    char file_buf[MAX_PATH] = {};
    OPENFILENAMEA ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = "PvZ2 Level JSON (*.json)\0*.json\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = file_buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameA(&ofn)) {
        return std::string(file_buf);
    }
    return {};
#else
    FILE *p = popen("zenity --file-selection --file-filter='PvZ2 JSON | *.json' 2>/dev/null", "r");
    if (!p) return {};
    char buf[1024] = {};
    std::string res;
    if (std::fgets(buf, sizeof(buf), p)) {
        res = buf;
        while (!res.empty() && (res.back() == '\n' || res.back() == '\r')) res.pop_back();
    }
    pclose(p);
    return res;
#endif
}

void load_custom_json_from_picker() {
    const SandboxStrings *S = sb_strings();
    const std::string path = pick_json_file();
    if (path.empty()) return;
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        g_ui_status = S->json_err;
        g_ui_status_err = true;
        return;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    const std::string txt = ss.str();
    std::string err;
    const std::vector<std::uint8_t> test_rton = sandbox_json_to_rton(txt, &err);
    if (test_rton.empty() || txt.find("LevelDefinition") == std::string::npos) {
        g_ui_status = std::string(S->json_err) + (err.empty() ? "" : (" (" + err + ")"));
        g_ui_status_err = true;
        return;
    }
    g_scfg.custom_path = path;
    g_scfg.custom_json = txt;
    const std::size_t slash = path.find_last_of("/\\");
    g_scfg.custom_name = (slash == std::string::npos) ? path : path.substr(slash + 1);
    g_ui_status = std::string(S->json_loaded) + g_scfg.custom_name;
    g_ui_status_err = false;
}

std::string extract_json_level_name(const std::string &json) {
    const std::size_t k = json.find("\"Name\"");
    if (k == std::string::npos) return {};
    const std::size_t col = json.find(':', k + 6);
    if (col == std::string::npos) return {};
    const std::size_t q1 = json.find('"', col + 1);
    if (q1 == std::string::npos) return {};
    std::string name;
    for (std::size_t i = q1 + 1; i < json.size() && name.size() < 96; ++i) {
        if (json[i] == '\\' && i + 1 < json.size()) {
            name.push_back(json[++i]);
        } else if (json[i] == '"') {
            break;
        } else {
            name.push_back(json[i]);
        }
    }
    return name;
}

/* Bit column * 5 + row for each tile of "MoldTiles": [[9 x 0/1] x 5]; kMoldListed when the level has the list. */
constexpr std::uint64_t kMoldListed = 1ull << 63;
std::atomic<std::uint64_t> g_mold{0};

std::uint64_t mold_tiles_of(const std::string &json) {
    const std::size_t k = json.find("\"MoldTiles\"");
    if (k == std::string::npos) return 0;
    std::uint64_t mask = kMoldListed;
    int n = 0;
    for (std::size_t i = k + 11; i < json.size() && n < 45 && json[i] != '}'; ++i) {
        if (json[i] != '0' && json[i] != '1') continue;
        if (json[i] == '1') mask |= 1ull << ((n % 9) * 5 + n / 9);
        ++n;
    }
    return mask;
}

/* Bit row for each number of "SandboxSodRows": [0..4]; -1 when the level does not have the list. */
std::atomic<int> g_sod_rows{-1};
std::atomic<int> g_sod_roll_rows{0}; /* "SandboxSodRollRows": those of them that are rolled out at the start */
std::atomic<int> g_sod_zombie_rows{0}; /* "SandboxSodZombieRows": rows of earth with zombies and a mower */

int row_list_of(const std::string &json, const char *key) {
    std::size_t i = json.find(key);
    if (i == std::string::npos) return 0;
    int mask = 0;
    for (i += std::strlen(key); i < json.size() && json[i] != ']' && json[i] != '}'; ++i)
        if (json[i] >= '0' && json[i] <= '4') mask |= 1 << (json[i] - '0');
    return mask;
}

void remember_sod(const std::string &json) {
    const int rows = row_list_of(json, "\"SandboxSodRows\"");
    g_sod_rows.store(rows != 0 ? rows : -1);
    g_sod_zombie_rows.store(~rows & row_list_of(json, "\"SandboxSodZombieRows\""));
    g_sod_roll_rows.store(rows & row_list_of(json, "\"SandboxSodRollRows\""));
}

/* The intro and outro lines a level file carries (see sandbox_dialogue_line). Call with g_mu held. */
void remember_dialogue(const std::vector<std::uint8_t> &rton) {
    static const char *const kKeys[2] = {"SandboxIntroLines", "SandboxOutroLines"};
    RtonNode root;
    const bool ok = rton_parse(rton, root);
    for (int k = 0; k < 2; ++k) {
        g_dialogue[k].clear();
        const RtonNode *lines = ok ? root.find(kKeys[k]) : nullptr;
        if (lines == nullptr || lines->kind != RtonNode::Arr) continue;
        for (const RtonNode &l : lines->a)
            if (l.kind == RtonNode::Str && !l.s.empty() && g_dialogue[k].size() < 60) g_dialogue[k].push_back(l.s);
    }
}

void launch_sandbox_level() {
    const SandboxStrings *S = sb_strings();
    if (!can_request_level()) {
        g_ui_status = S->open_map_first;
        g_ui_status_err = true;
        return;
    }
    const std::string json = g_scfg.custom_json.empty() ? build_sandbox_json(g_scfg) : g_scfg.custom_json;
    std::string err;
    std::vector<std::uint8_t> rton = sandbox_json_to_rton(json, &err);
    if (rton.empty()) {
        g_ui_status = std::string(S->json_err) + (err.empty() ? "" : (" (" + err + ")"));
        g_ui_status_err = true;
        return;
    }
    const std::string lvl_name = extract_json_level_name(json);
    g_mold.store(mold_tiles_of(json));
    remember_sod(json);
    {
        std::lock_guard<std::mutex> lk(g_mu);
        remember_dialogue(rton);
        g_level_rton = std::move(rton);
        g_level_name = lvl_name;
        g_requested = kTemplateLevel;
        note_request();
    }
    pvz2_log("[sandbox] queued %s (%zu RTON bytes)",
             g_scfg.custom_name.empty() ? kStages[g_scfg.stage_idx].stage_mod : g_scfg.custom_name.c_str(),
             g_level_rton.size());
    g_ui_open.store(false, std::memory_order_release);
}

/* =========================================================================
 * Local loopback HTTP server for the Sandbox Editor (127.0.0.1)
 * ========================================================================= */
#ifdef _WIN32
using SbSocket = SOCKET;
static constexpr SbSocket kBadSock = INVALID_SOCKET;
inline void sb_close_sock(SbSocket s) { if (s != INVALID_SOCKET) closesocket(s); }
#else
using SbSocket = int;
static constexpr SbSocket kBadSock = -1;
inline void sb_close_sock(SbSocket s) { if (s >= 0) close(s); }
#endif

std::mutex g_http_mu;
std::thread g_http_thread;
std::atomic<bool> g_http_stop{false};
std::atomic<int> g_http_port{0};
SbSocket g_http_listen = kBadSock;

/* Any web page the player has open can send requests to 127.0.0.1, so the editor only answers its own
 * tab: the game opens it with a random key (?t=...), which becomes a SameSite=Strict cookie that other
 * sites cannot make the browser send, and the Host header must be this server (no DNS rebinding). */
std::string g_http_token;

#ifdef MSG_NOSIGNAL
constexpr int kSendFlags = MSG_NOSIGNAL; /* a closed tab must not kill the game with SIGPIPE */
#else
constexpr int kSendFlags = 0;
#endif

std::string make_http_token() {
    std::random_device rd;
    static const char kHex[] = "0123456789abcdef";
    std::string t;
    for (int i = 0; i < 32; ++i) t.push_back(kHex[rd() & 15u]);
    return t;
}

/* Value of header `name` (lowercase, without the colon) in the raw header block, trimmed. */
std::string header_value(const std::string &headers, const char *name) {
    std::string low = headers;
    for (char &ch : low) ch = (char)std::tolower((unsigned char)ch);
    const std::string key = std::string("\r\n") + name + ":";
    const std::size_t at = low.find(key);
    if (at == std::string::npos) return {};
    std::size_t b = at + key.size();
    const std::size_t e = headers.find("\r\n", b);
    std::string v = headers.substr(b, (e == std::string::npos ? headers.size() : e) - b);
    while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.erase(v.begin());
    while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
    return v;
}

bool cookie_has_token(const std::string &cookie_header, const std::string &token) {
    const std::string want = "sbt=" + token;
    std::size_t p = 0;
    while (p < cookie_header.size()) {
        std::size_t semi = cookie_header.find(';', p);
        if (semi == std::string::npos) semi = cookie_header.size();
        std::string part = cookie_header.substr(p, semi - p);
        while (!part.empty() && part.front() == ' ') part.erase(part.begin());
        if (part == want) return true;
        p = semi + 1;
    }
    return false;
}

std::string json_escape(const std::string &s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c < 0x20) out += ' ';
        else out.push_back((char)c);
    }
    return out;
}

std::string url_decode(const std::string &s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            char hex[3] = {s[i + 1], s[i + 2], 0};
            out.push_back((char)std::strtol(hex, nullptr, 16));
            i += 2;
        } else if (s[i] == '+') {
            out.push_back(' ');
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::string sanitize_level_filename(const std::string &raw) {
    std::string clean;
    for (unsigned char c : raw) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '_' || c == '-' || c == ' ' || c == '.') {
            clean.push_back((char)c);
        }
    }
    while (!clean.empty() && (clean.front() == '.' || clean.front() == ' ')) clean.erase(clean.begin());
    while (!clean.empty() && clean.back() == ' ') clean.pop_back();
    if (clean.find("..") != std::string::npos) clean.clear();
    if (clean.empty()) clean = "sandbox_level";
    if (clean.size() < 5 || clean.compare(clean.size() - 5, 5, ".json") != 0) clean += ".json";
    return clean;
}

std::filesystem::path sandbox_dir() {
    std::filesystem::path p("userdata/sandbox");
    std::error_code ec;
    std::filesystem::create_directories(p, ec);
    return p;
}

void send_http_resp(SbSocket c, int code, const char *status, const char *ctype, const std::string &body,
                    const std::string &extra_headers = {}, const char *cache = "no-store") {
    std::ostringstream hdr;
    hdr << "HTTP/1.1 " << code << " " << status << "\r\n"
        << "Content-Type: " << ctype << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Cache-Control: " << cache << "\r\n"
        << extra_headers
        << "Connection: close\r\n\r\n";
    const std::string h = hdr.str();
    send(c, h.data(), (int)h.size(), kSendFlags);
    std::size_t off = 0;
    while (off < body.size()) {
        const int n = send(c, body.data() + off, (int)std::min<std::size_t>(body.size() - off, 65536), kSendFlags);
        if (n <= 0) break;
        off += (std::size_t)n;
    }
}

void *load_raw_rc(int rc_id, int *out_size);

/* The lawn's pictures come out of the .obb, which takes a moment: a thread of their own answers those requests,
 * so the page, "Test in game" and the rest never wait for them. */
struct ArtRequest {
    SbSocket client;
    std::string name;
};
std::mutex g_art_mu;
std::condition_variable g_art_cv;
std::deque<ArtRequest> g_art_queue;
bool g_art_stop = false;
std::thread g_art_thread;

void art_worker() {
    std::unique_lock<std::mutex> lk(g_art_mu);
    while (true) {
        const auto some = [] { return g_art_stop || !g_art_queue.empty(); };
        if (!g_art_cv.wait_for(lk, std::chrono::seconds(5), some)) {
            lk.unlock();
            sandbox_art::rest();
            lk.lock();
            g_art_cv.wait(lk, some);
        }
        if (g_art_stop) break;
        const ArtRequest r = std::move(g_art_queue.front());
        g_art_queue.pop_front();
        lk.unlock();
        const pvz2_config_t *cfg = pvz2_config();
        std::string body;
        const char *type = "";
        if (sandbox_art::picture(cfg ? cfg->obb_path : "", r.name, body, type))
            send_http_resp(r.client, 200, "OK", type, body, {}, "private, max-age=3600");
        else
            send_http_resp(r.client, 404, "Not Found", "text/plain", "No picture");
        sb_close_sock(r.client);
        lk.lock();
    }
    for (const ArtRequest &r : g_art_queue) sb_close_sock(r.client);
    g_art_queue.clear();
    lk.unlock();
    sandbox_art::rest();
}

/* True when the connection now belongs to somebody else, who closes it. */
bool handle_http_client(SbSocket c) {
    std::string req;
    char buf[4096];
    std::size_t header_end = std::string::npos;
    std::size_t content_len = 0;
    while (req.size() < (4u << 20)) {
        const int n = recv(c, buf, sizeof(buf), 0);
        if (n <= 0) break;
        req.append(buf, (std::size_t)n);
        if (header_end == std::string::npos) {
            header_end = req.find("\r\n\r\n");
            if (header_end != std::string::npos) {
                const std::string hdrs = req.substr(0, header_end);
                std::string low = hdrs;
                for (char &ch : low) ch = (char)std::tolower((unsigned char)ch);
                const std::size_t cl = low.find("content-length:");
                if (cl != std::string::npos) {
                    content_len = (std::size_t)std::strtoull(hdrs.c_str() + cl + 15, nullptr, 10);
                }
            }
        }
        if (header_end != std::string::npos && req.size() >= header_end + 4 + content_len) break;
    }
    if (header_end == std::string::npos) return false;

    const std::size_t line_end = req.find("\r\n");
    const std::string line = req.substr(0, line_end);
    const std::size_t sp1 = line.find(' ');
    const std::size_t sp2 = (sp1 != std::string::npos) ? line.find(' ', sp1 + 1) : std::string::npos;
    if (sp1 == std::string::npos || sp2 == std::string::npos) return false;
    const std::string method = line.substr(0, sp1);
    const std::string target = line.substr(sp1 + 1, sp2 - sp1 - 1);
    const std::size_t qpos = target.find('?');
    const std::string path = (qpos == std::string::npos) ? target : target.substr(0, qpos);
    const std::string query = (qpos == std::string::npos) ? "" : target.substr(qpos + 1);
    const std::string body = req.substr(header_end + 4, content_len);

    auto get_param = [&](const std::string &key) -> std::string {
        const std::string pref = key + "=";
        std::size_t p = 0;
        while (p < query.size()) {
            const std::size_t amp = query.find('&', p);
            const std::string tok = (amp == std::string::npos) ? query.substr(p) : query.substr(p, amp - p);
            if (tok.compare(0, pref.size(), pref) == 0) return url_decode(tok.substr(pref.size()));
            if (amp == std::string::npos) break;
            p = amp + 1;
        }
        return {};
    };

    /* Only this server's own address, and only the tab the game opened (see g_http_token). */
    const std::string headers = req.substr(0, header_end);
    {
        const std::string host = header_value(headers, "host");
        const std::string port = std::to_string(g_http_port.load());
        if (host != "127.0.0.1:" + port && host != "localhost:" + port) {
            send_http_resp(c, 403, "Forbidden", "text/plain", "Forbidden");
            return false;
        }
    }
    const bool has_cookie = cookie_has_token(header_value(headers, "cookie"), g_http_token);
    if (method == "GET" && (path == "/" || path == "/index.html")) {
        if (get_param("t") == g_http_token) {
            /* Drop the key from the address bar once it is a cookie. */
            send_http_resp(c, 303, "See Other", "text/plain", "",
                           "Set-Cookie: sbt=" + g_http_token + "; Path=/; HttpOnly; SameSite=Strict\r\n"
                           "Location: /\r\n");
            return false;
        }
        if (!has_cookie) {
            send_http_resp(c, 403, "Forbidden", "text/html; charset=utf-8",
                           "<!DOCTYPE html><meta charset=utf-8><title>Sandbox Editor</title>"
                           "<p style=\"font:16px system-ui;margin:40px\">Open the editor from the game: "
                           "the Sandbox button on the main menu, then <b>Visual Editor</b>.<br>"
                           "Abre el editor desde el juego: el botón del Sandbox en el menú principal y luego <b>Editor visual</b>.</p>");
            return false;
        }
        /* The page speaks the game's language: it reads <html lang>, set here from the game's locale. */
        std::string page = kSandboxEditorHtml;
        const pvz2_config_t *cfg = pvz2_config();
        std::string lang = (cfg && cfg->user_locale[0]) ? std::string(cfg->user_locale, 2) : "en";
        for (char &ch : lang) ch = (char)std::tolower((unsigned char)ch);
        if (lang.size() != 2 || !std::isalpha((unsigned char)lang[0]) || !std::isalpha((unsigned char)lang[1])) lang = "en";
        const std::string from = "<html lang=\"es\">";
        if (const std::size_t at = page.find(from); at != std::string::npos)
            page.replace(at, from.size(), "<html lang=\"" + lang + "\" data-game=\"" +
                                              json_escape(sym().version ? sym().version : "") + "\">");
        send_http_resp(c, 200, "OK", "text/html; charset=utf-8", page);
        return false;
    }
    if (path.compare(0, 5, "/api/") == 0 && !has_cookie) {
        send_http_resp(c, 403, "Forbidden", "application/json; charset=utf-8", "{\"ok\":false,\"error\":\"forbidden\"}");
        return false;
    }
    if (method == "GET" && (path == "/favicon.png" || path == "/favicon.ico")) {
        int sz = 0;
        if (void *raw = load_raw_rc(322, &sz); raw && sz > 0) {
            std::string img(static_cast<const char *>(raw), (std::size_t)sz);
            SDL_free(raw);
            send_http_resp(c, 200, "OK", "image/png", img);
            return false;
        }
        send_http_resp(c, 404, "Not Found", "text/plain", "No icon");
        return false;
    }
    if (method == "GET" && path == "/api/music.ogg") {
        std::string audio;
        const std::filesystem::path custom = sandbox_dir() / "music.ogg";
        if (std::ifstream f(custom, std::ios::binary); f) {
            std::ostringstream ss;
            ss << f.rdbuf();
            audio = ss.str();
        } else {
            int sz = 0;
            if (void *raw = load_raw_rc(321, &sz); raw && sz > 0) {
                audio.assign(static_cast<const char *>(raw), (std::size_t)sz);
                SDL_free(raw);
            }
        }
        if (audio.empty()) {
            send_http_resp(c, 404, "Not Found", "text/plain", "No music");
            return false;
        }
        std::size_t r_start = 0, r_end = audio.size() - 1;
        bool is_range = false;
        {
            std::string low = req.substr(0, header_end);
            for (char &ch : low) ch = (char)std::tolower((unsigned char)ch);
            const std::size_t rp = low.find("range: bytes=");
            if (rp != std::string::npos) {
                const char *p = low.c_str() + rp + 13;
                char *dash = nullptr;
                const unsigned long long s0 = std::strtoull(p, &dash, 10);
                if (dash && *dash == '-' && s0 < audio.size()) {
                    r_start = (std::size_t)s0;
                    if (dash[1] >= '0' && dash[1] <= '9') {
                        const unsigned long long s1 = std::strtoull(dash + 1, nullptr, 10);
                        if (s1 >= r_start && s1 < audio.size()) r_end = (std::size_t)s1;
                    }
                    is_range = true;
                }
            }
        }
        const std::size_t chunk_len = r_end - r_start + 1;
        std::ostringstream hdr;
        if (is_range) {
            hdr << "HTTP/1.1 206 Partial Content\r\n"
                << "Content-Range: bytes " << r_start << "-" << r_end << "/" << audio.size() << "\r\n";
        } else {
            hdr << "HTTP/1.1 200 OK\r\n";
        }
        hdr << "Content-Type: audio/ogg\r\n"
            << "Accept-Ranges: bytes\r\n"
            << "Content-Length: " << chunk_len << "\r\n"
            << "Cache-Control: max-age=3600\r\n"
            << "Connection: close\r\n\r\n";
        const std::string h = hdr.str();
        send(c, h.data(), (int)h.size(), kSendFlags);
        std::size_t off = r_start;
        while (off <= r_end) {
            const int n = send(c, audio.data() + off,
                               (int)std::min<std::size_t>(r_end - off + 1, 65536), kSendFlags);
            if (n <= 0) break;
            off += (std::size_t)n;
        }
        return false;
    }
    if (method == "GET" && path.compare(0, 9, "/api/art/") == 0) {
        {
            std::lock_guard<std::mutex> lk(g_art_mu);
            g_art_queue.push_back({c, path.substr(9)});
        }
        g_art_cv.notify_one();
        return true;
    }
    if (method == "GET" && path == "/api/status") {
        const pvz2_config_t *cfg = pvz2_config();
        const char *loc = (cfg && cfg->user_locale[0]) ? cfg->user_locale : "en";
        const bool on_map = pvz2_game_on_world_map() && !pvz2_game_is_in_level();
        const bool in_lvl = pvz2_game_is_in_level();
        std::ostringstream js;
        js << "{\"version\":\"" << json_escape(sym().version ? sym().version : "4.5.2")
           << "\",\"locale\":\"" << json_escape(loc)
           << "\",\"onWorldMap\":" << (on_map ? "true" : "false")
           << ",\"onMainMenu\":" << (can_request_level() && !on_map ? "true" : "false")
           << ",\"inLevel\":" << (in_lvl ? "true" : "false")
           << ",\"savedLevels\":[";
        std::error_code ec;
        bool first = true;
        for (const auto &ent : std::filesystem::directory_iterator(sandbox_dir(), ec)) {
            if (!ent.is_regular_file()) continue;
            const std::string fn = ent.path().filename().string();
            if (fn.size() >= 5 && fn.compare(fn.size() - 5, 5, ".json") == 0) {
                if (!first) js << ",";
                first = false;
                js << "\"" << json_escape(fn) << "\"";
            }
        }
        js << "]}";
        send_http_resp(c, 200, "OK", "application/json; charset=utf-8", js.str());
        return false;
    }
    if (method == "POST" && path == "/api/play") {
        if (!can_request_level()) {
            send_http_resp(c, 200, "OK", "application/json; charset=utf-8",
                           "{\"ok\":false,\"error\":\"Abre el mapa de mundos en PvZ2 primero\"}");
            return false;
        }
        std::string err;
        std::vector<std::uint8_t> rton = sandbox_json_to_rton(body, &err);
        if (rton.empty() || body.find("LevelDefinition") == std::string::npos) {
            send_http_resp(c, 200, "OK", "application/json; charset=utf-8",
                           "{\"ok\":false,\"error\":\"JSON no válido: " + json_escape(err) + "\"}");
            return false;
        }
        const std::size_t nbytes = rton.size();
        const std::string lvl_name = extract_json_level_name(body);
        g_mold.store(mold_tiles_of(body));
        remember_sod(body);
        {
            std::lock_guard<std::mutex> lk(g_mu);
            remember_dialogue(rton);
            g_level_rton = std::move(rton);
            g_level_name = lvl_name;
            g_requested = kTemplateLevel;
            note_request();
        }
        g_ui_open.store(false, std::memory_order_release);
        pvz2_log("[sandbox] web studio queued level (%zu RTON bytes)", nbytes);
        send_http_resp(c, 200, "OK", "application/json; charset=utf-8",
                       "{\"ok\":true,\"rtonBytes\":" + std::to_string(nbytes) + "}");
        return false;
    }
    if (method == "POST" && path == "/api/save") {
        const std::string fn = sanitize_level_filename(get_param("name"));
        const std::filesystem::path dst = sandbox_dir() / fn;
        std::ofstream f(dst, std::ios::binary | std::ios::trunc);
        if (!f) {
            send_http_resp(c, 500, "Error", "application/json; charset=utf-8",
                           "{\"ok\":false,\"error\":\"No se pudo escribir el archivo\"}");
            return false;
        }
        f.write(body.data(), (std::streamsize)body.size());
        f.close();
        pvz2_log("[sandbox] saved %s (%zu bytes)", dst.string().c_str(), body.size());
        send_http_resp(c, 200, "OK", "application/json; charset=utf-8",
                       "{\"ok\":true,\"filename\":\"" + json_escape(fn) + "\"}");
        return false;
    }
    if (method == "GET" && path == "/api/load") {
        const std::string fn = sanitize_level_filename(get_param("name"));
        const std::filesystem::path src = sandbox_dir() / fn;
        std::ifstream f(src, std::ios::binary);
        if (!f) {
            send_http_resp(c, 404, "Not Found", "application/json; charset=utf-8", "{\"error\":\"not found\"}");
            return false;
        }
        std::ostringstream ss;
        ss << f.rdbuf();
        send_http_resp(c, 200, "OK", "application/json; charset=utf-8", ss.str());
        return false;
    }
    send_http_resp(c, 404, "Not Found", "text/plain", "Not Found");
    return false;
}

int ensure_editor_server() {
    std::lock_guard<std::mutex> lk(g_http_mu);
    if (g_http_port.load() > 0) return g_http_port.load();
#ifdef _WIN32
    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    SbSocket sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == kBadSock) return 0;
    int opt = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(18452);
    if (bind(sock, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        addr.sin_port = 0; /* ephemeral fallback if 18452 is busy */
        if (bind(sock, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
            sb_close_sock(sock);
            return 0;
        }
    }
    if (listen(sock, 8) != 0) {
        sb_close_sock(sock);
        return 0;
    }
    socklen_t alen = sizeof(addr);
    if (getsockname(sock, reinterpret_cast<sockaddr *>(&addr), &alen) != 0) {
        sb_close_sock(sock);
        return 0;
    }
    const int port = (int)ntohs(addr.sin_port);
    if (g_http_token.empty()) g_http_token = make_http_token();
    g_http_listen = sock;
    g_http_stop.store(false);
    g_http_port.store(port);
    {
        std::lock_guard<std::mutex> art(g_art_mu);
        g_art_stop = false;
    }
    g_art_thread = std::thread(art_worker);
    g_http_thread = std::thread([sock]() {
        while (!g_http_stop.load()) {
            sockaddr_in cli{};
            socklen_t clen = sizeof(cli);
            SbSocket c = accept(sock, reinterpret_cast<sockaddr *>(&cli), &clen);
            if (c == kBadSock) {
                if (g_http_stop.load()) break;
                continue;
            }
#ifdef _WIN32
            DWORD tv = 3000;
            setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&tv), sizeof(tv));
#else
            timeval tv{3, 0};
            setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif
            if (!handle_http_client(c)) sb_close_sock(c);
        }
    });
    pvz2_log("[sandbox] visual studio server listening on http://127.0.0.1:%d/", port);
    return port;
}

void stop_editor_server() {
    std::lock_guard<std::mutex> lk(g_http_mu);
    if (g_http_port.load() == 0) return;
    g_http_stop.store(true);
    /* On Linux closing a socket does not wake a thread blocked in accept() on it: shut it down first. */
#ifdef _WIN32
    shutdown(g_http_listen, SD_BOTH);
#else
    shutdown(g_http_listen, SHUT_RDWR);
#endif
    sb_close_sock(g_http_listen);
    g_http_listen = kBadSock;
    if (g_http_thread.joinable()) g_http_thread.join();
    {
        std::lock_guard<std::mutex> art(g_art_mu);
        g_art_stop = true;
    }
    g_art_cv.notify_one();
    if (g_art_thread.joinable()) g_art_thread.join();
    g_http_port.store(0);
}

void open_visual_editor() {
    const int port = ensure_editor_server();
    if (port <= 0) {
        g_ui_status = "Could not start local editor server";
        g_ui_status_err = true;
        return;
    }
    const std::string url = "http://127.0.0.1:" + std::to_string(port) + "/";
    SDL_OpenURL((url + "?t=" + g_http_token).c_str());
    g_ui_status = url;
    g_ui_status_err = false;
}

/* =========================================================================
 * Native PvZ2-styled UI renderer (1:1 geometry & baked font atlas matching Settings)
 * ========================================================================= */
extern "C" void apply_magenta_colorkey(SDL_Surface *s);

struct SbTex {
    GLuint id = 0;
    int w = 0, h = 0;
};

struct SbAssets {
    bool loaded = false;
    SbTex panel;        /* 200: panel_bg.bmp (879x936) */
    SbTex list_bg;      /* 201: list_bg.bmp (747x684) */
    SbTex list_mask;    /* 6px-eroded interior mask of list_bg for crisp rounded-rim stencil clipping */
    SbTex list_item;    /* 202: list_item.bmp (737x119) */
    SbTex close_up;     /* 203: btn_close_up.bmp (84x84) */
    SbTex close_dn;     /* 204: btn_close_down.bmp (84x84) */
    SbTex arrow_up;     /* 207: btn_arrow_up.bmp (42x39) */
    SbTex arrow_dn;     /* 208: btn_arrow_down.bmp (42x39) */
    SbTex chk_on;       /* 209: chk_checked.bmp (65x65) */
    SbTex chk_off;      /* 210: chk_unchecked.bmp (65x65) */
    SbTex scroll_track; /* 211: scroll_track.bmp */
    SbTex scroll_bar;   /* 212: scroll_bar.bmp */
    SbTex play_up;      /* 220: btn_save_up.bmp (195x77 native PvZ2 purple PLAY button) */
    SbTex play_dn;      /* 221: btn_save_down.bmp (195x77) */
    SbTex exit_up;      /* 227: btn_exit_up.bmp (42x39 native red X icon) */
    SbTex exit_dn;      /* 228: btn_exit_down.bmp (42x39) */
};
SbAssets g_ui;

void *load_raw_rc(int rc_id, int *out_size) {
#ifdef _WIN32
    HMODULE self = GetModuleHandleA(nullptr);
    HRSRC res = FindResourceA(self, MAKEINTRESOURCEA(rc_id), RT_RCDATA);
    if (!res) return nullptr;
    HGLOBAL hg = LoadResource(self, res);
    if (!hg) return nullptr;
    DWORD bytes = SizeofResource(self, res);
    const void *ptr = LockResource(hg);
    if (!ptr || !bytes) return nullptr;
    void *buf = SDL_malloc(bytes);
    if (!buf) return nullptr;
    SDL_memcpy(buf, ptr, bytes);
    if (out_size) *out_size = (int)bytes;
    return buf;
#else
    return pvz2_load_asset_bytes(rc_id, out_size);
#endif
}

SDL_Surface *load_rgba_surface_rc(int rc_id) {
    int bytes = 0;
    void *buf = load_raw_rc(rc_id, &bytes);
    if (!buf || bytes <= 0) {
        if (buf) SDL_free(buf);
        return nullptr;
    }
    SDL_RWops *rw = SDL_RWFromConstMem(buf, bytes);
    SDL_Surface *bmp = rw ? SDL_LoadBMP_RW(rw, 1) : nullptr;
    SDL_free(buf);
    if (!bmp) return nullptr;
    SDL_Surface *surf = SDL_ConvertSurfaceFormat(bmp, SDL_PIXELFORMAT_RGBA32, 0);
    SDL_FreeSurface(bmp);
    if (!surf) return nullptr;
    apply_magenta_colorkey(surf);
    return surf;
}

SbTex upload_rgba_surface(SDL_Surface *surf) {
    SbTex t{};
    if (!surf) return t;
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, surf->pitch / 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, surf->w, surf->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, surf->pixels);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    t.w = surf->w;
    t.h = surf->h;
    return t;
}

SbTex load_bmp_rc(int rc_id) {
    SDL_Surface *surf = load_rgba_surface_rc(rc_id);
    if (!surf) return {};
    SbTex t = upload_rgba_surface(surf);
    SDL_FreeSurface(surf);
    return t;
}

/* Build an eroded interior mask of list_bg (inset by 6px all around the rounded border)
 * so the stencil buffer clips list items cleanly inside the curved 6px dark 3D rim. */
SbTex build_eroded_mask(const SDL_Surface *src, int radius) {
    if (!src || src->w <= radius * 2 || src->h <= radius * 2) return {};
    SDL_Surface *dst = SDL_CreateRGBSurfaceWithFormat(0, src->w, src->h, 32, SDL_PIXELFORMAT_RGBA32);
    if (!dst) return {};
    const auto *srows = static_cast<const std::uint8_t *>(src->pixels);
    auto *drows = static_cast<std::uint8_t *>(dst->pixels);
    const int r2 = radius * radius;
    for (int y = 0; y < src->h; ++y) {
        std::uint8_t *dpx = drows + y * dst->pitch;
        for (int x = 0; x < src->w; ++x, dpx += 4) {
            bool inside = (x >= radius && x < src->w - radius && y >= radius && y < src->h - radius);
            if (inside && (x < 28 || x >= src->w - 28) && (y < 28 || y >= src->h - 28)) {
                for (int dy = -radius; dy <= radius && inside; ++dy) {
                    const std::uint8_t *sr = srows + (y + dy) * src->pitch;
                    for (int dx = -radius; dx <= radius; ++dx) {
                        if (dx * dx + dy * dy <= r2 && sr[(x + dx) * 4 + 3] < 128) {
                            inside = false;
                            break;
                        }
                    }
                }
            }
            dpx[0] = dpx[1] = dpx[2] = 255;
            dpx[3] = inside ? 255 : 0;
        }
    }
    SbTex t = upload_rgba_surface(dst);
    SDL_FreeSurface(dst);
    return t;
}

void ensure_ui_assets() {
    if (g_ui.loaded) return;
    g_ui.loaded    = true;
    g_ui.panel     = load_bmp_rc(200);
    if (SDL_Surface *lbg = load_rgba_surface_rc(201)) {
        g_ui.list_bg   = upload_rgba_surface(lbg);
        g_ui.list_mask = build_eroded_mask(lbg, 6);
        SDL_FreeSurface(lbg);
    }
    g_ui.list_item    = load_bmp_rc(202);
    g_ui.close_up     = load_bmp_rc(203);
    g_ui.close_dn     = load_bmp_rc(204);
    g_ui.arrow_up     = load_bmp_rc(207);
    g_ui.arrow_dn     = load_bmp_rc(208);
    g_ui.chk_on       = load_bmp_rc(209);
    g_ui.chk_off      = load_bmp_rc(210);
    g_ui.scroll_track = load_bmp_rc(211);
    g_ui.scroll_bar   = load_bmp_rc(212);
    g_ui.play_up      = load_bmp_rc(220);
    g_ui.play_dn      = load_bmp_rc(221);
    g_ui.exit_up      = load_bmp_rc(227);
    g_ui.exit_dn      = load_bmp_rc(228);
}

void draw_tex(const SbTex &t, float x, float y, float w, float h, bool flip_x = false, float alpha = 1.0f) {
    if (!t.id || w <= 0.0f || h <= 0.0f) return;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glColor4f(1.0f, 1.0f, 1.0f, alpha);
    const float u0 = flip_x ? 1.0f : 0.0f;
    const float u1 = flip_x ? 0.0f : 1.0f;
    glBegin(GL_QUADS);
    glTexCoord2f(u0, 0.0f); glVertex2f(x,     y);
    glTexCoord2f(u1, 0.0f); glVertex2f(x + w, y);
    glTexCoord2f(u1, 1.0f); glVertex2f(x + w, y + h);
    glTexCoord2f(u0, 1.0f); glVertex2f(x,     y + h);
    glEnd();
}

/* Horizontal 3-slice so pill buttons keep 1:1 round end-caps at any width. */
void draw_h3slice(const SbTex &t, float x, float y, float w, float h, float src_cap = 40.0f, float alpha = 1.0f) {
    if (!t.id || t.w <= 0 || t.h <= 0 || w <= 0.0f || h <= 0.0f) return;
    const float bu = std::min(src_cap / (float)t.w, 0.5f);
    const float cap = std::roundf(std::min(src_cap * (h / (float)t.h), w * 0.5f));
    const float xs[4] = {x, x + cap, x + w - cap, x + w};
    const float us[4] = {0.0f, bu, 1.0f - bu, 1.0f};
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glColor4f(1.0f, 1.0f, 1.0f, alpha);
    glBegin(GL_QUADS);
    for (int col = 0; col < 3; ++col) {
        if (xs[col + 1] <= xs[col]) continue;
        glTexCoord2f(us[col],     0.0f); glVertex2f(xs[col],     y);
        glTexCoord2f(us[col + 1], 0.0f); glVertex2f(xs[col + 1], y);
        glTexCoord2f(us[col + 1], 1.0f); glVertex2f(xs[col + 1], y + h);
        glTexCoord2f(us[col],     1.0f); glVertex2f(xs[col],     y + h);
    }
    glEnd();
}

/* Vertical 3-slice so list_bg keeps 1:1 undistorted rounded corners and 6px top/bottom rims. */
void draw_v3slice(const SbTex &t, float x, float y, float w, float h, float src_cap = 40.0f, float alpha = 1.0f) {
    if (!t.id || t.w <= 0 || t.h <= 0 || w <= 0.0f || h <= 0.0f) return;
    const float bv = std::min(src_cap / (float)t.h, 0.5f);
    const float cap = std::roundf(std::min(src_cap * (w / (float)t.w), h * 0.5f));
    const float ys[4] = {y, y + cap, y + h - cap, y + h};
    const float vs[4] = {0.0f, bv, 1.0f - bv, 1.0f};
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glColor4f(1.0f, 1.0f, 1.0f, alpha);
    glBegin(GL_QUADS);
    for (int row = 0; row < 3; ++row) {
        if (ys[row + 1] <= ys[row]) continue;
        glTexCoord2f(0.0f, vs[row]);     glVertex2f(x,     ys[row]);
        glTexCoord2f(1.0f, vs[row]);     glVertex2f(x + w, ys[row]);
        glTexCoord2f(1.0f, vs[row + 1]); glVertex2f(x + w, ys[row + 1]);
        glTexCoord2f(0.0f, vs[row + 1]); glVertex2f(x,     ys[row + 1]);
    }
    glEnd();
}

/* 2048x2048 GL_ALPHA baked font atlas matching config_screen.cpp (kHeaderFontPx=77, kItemFontPx=48). */
struct SbFont {
    static constexpr int kAtlasW = 2048;
    static constexpr int kAtlasH = 2048;
    static constexpr float kHeaderPx = 77.0f;
    static constexpr float kItemPx   = 48.0f;

    stbtt_fontinfo info{};
    void *data = nullptr;
    GLuint atlas_tex = 0;
    stbtt_bakedchar glyphs_header[224]{};
    stbtt_bakedchar glyphs_item[224]{};
    float scale_header = 0.0f;
    float scale_item = 0.0f;
    int ascent_unscaled = 0;
    bool ok = false;
    bool tried = false;

    bool ensure() {
        if (tried) return ok;
        tried = true;
        int sz = 0;
        data = load_raw_rc(213, &sz);
        if (!data || sz <= 0) return false;
        if (!stbtt_InitFont(&info, static_cast<const unsigned char *>(data), 0)) return false;

        scale_header = stbtt_ScaleForPixelHeight(&info, kHeaderPx);
        scale_item   = stbtt_ScaleForPixelHeight(&info, kItemPx);
        int asc = 0, desc = 0, lg = 0;
        stbtt_GetFontVMetrics(&info, &asc, &desc, &lg);
        ascent_unscaled = asc;

        std::vector<unsigned char> atlas((std::size_t)kAtlasW * kAtlasH, 0);
        stbtt_BakeFontBitmap(static_cast<const unsigned char *>(data), 0, kHeaderPx,
                             atlas.data(), kAtlasW, kAtlasH / 2, 32, 224, glyphs_header);
        stbtt_BakeFontBitmap(static_cast<const unsigned char *>(data), 0, kItemPx,
                             atlas.data() + (std::size_t)kAtlasW * (kAtlasH / 2), kAtlasW, kAtlasH / 2,
                             32, 224, glyphs_item);
        for (int i = 0; i < 224; ++i) {
            glyphs_item[i].y0 += (short)(kAtlasH / 2);
            glyphs_item[i].y1 += (short)(kAtlasH / 2);
        }

        glGenTextures(1, &atlas_tex);
        glBindTexture(GL_TEXTURE_2D, atlas_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, kAtlasW, kAtlasH, 0, GL_ALPHA, GL_UNSIGNED_BYTE, atlas.data());
        ok = true;
        return true;
    }

    void unload() {
        if (atlas_tex) { glDeleteTextures(1, &atlas_tex); atlas_tex = 0; }
        if (data) { SDL_free(data); data = nullptr; }
        ok = false;
        tried = false;
    }
};
SbFont g_sfont;

unsigned int next_utf8_cp(const char **p) {
    const unsigned char c = static_cast<unsigned char>(**p);
    if (!c) return 0;
    ++(*p);
    if (c < 0x80u) return c;
    if ((c & 0xE0u) == 0xC0u) {
        const unsigned char c2 = static_cast<unsigned char>(**p);
        if ((c2 & 0xC0u) != 0x80u) return '?';
        ++(*p);
        return ((unsigned int)(c & 0x1Fu) << 6) | (c2 & 0x3Fu);
    }
    if ((c & 0xF0u) == 0xE0u) {
        const unsigned char c2 = static_cast<unsigned char>(**p);
        if ((c2 & 0xC0u) != 0x80u) return '?';
        ++(*p);
        const unsigned char c3 = static_cast<unsigned char>(**p);
        if ((c3 & 0xC0u) != 0x80u) return '?';
        ++(*p);
        return ((unsigned int)(c & 0x0Fu) << 12) | ((unsigned int)(c2 & 0x3Fu) << 6) | (c3 & 0x3Fu);
    }
    return '?';
}

float measure_baked(const char *text, bool is_header, float ui_s, float font_mul = 1.0f) {
    if (!text || !g_sfont.ensure()) return 0.0f;
    const float scale = ui_s * font_mul;
    const stbtt_bakedchar *bc = is_header ? g_sfont.glyphs_header : g_sfont.glyphs_item;
    float w = 0.0f;
    const char *p = text;
    unsigned int cp = 0;
    while ((cp = next_utf8_cp(&p)) != 0) {
        if (cp < 32 || cp > 255) { w += 8.0f * scale; continue; }
        w += bc[cp - 32].xadvance * scale;
    }
    return w + 1.0f * scale;
}

void draw_baked(const char *text, bool is_header, float x, float baseline_y,
                float cr, float cg, float cb, float ui_s,
                bool shadow = false, float shadow_dx = 0.0f, float shadow_dy = 0.0f,
                float outline_px = 0.0f, float shadow_alpha = 0.25f,
                float text_alpha = 1.0f, float font_mul = 1.0f) {
    if (!text || text_alpha <= 0.0f || !g_sfont.ensure()) return;
    const float scale = ui_s * font_mul;
    const stbtt_bakedchar *bc = is_header ? g_sfont.glyphs_header : g_sfont.glyphs_item;
    const float fw = (float)SbFont::kAtlasW;
    const float fh = (float)SbFont::kAtlasH;

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_sfont.atlas_tex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    auto emit_str = [&](float dx, float dy, float r, float g, float b, float a) {
        const char *p = text;
        float px = x + dx;
        const float py = baseline_y + dy;
        unsigned int cp = 0;
        glColor4f(r, g, b, a);
        glBegin(GL_QUADS);
        while ((cp = next_utf8_cp(&p)) != 0) {
            if (cp < 32 || cp > 255) { px += 8.0f * scale; continue; }
            const stbtt_bakedchar &cd = bc[cp - 32];
            if (cd.x0 == cd.x1) { px += cd.xadvance * scale; continue; }
            const float u0 = cd.x0 / fw, v0 = cd.y0 / fh;
            const float u1 = cd.x1 / fw, v1 = cd.y1 / fh;
            const float gw = (float)(cd.x1 - cd.x0) * scale;
            const float gh = (float)(cd.y1 - cd.y0) * scale;
            for (int pass = 0; pass < 2; ++pass) {
                const float x0 = px + cd.xoff * scale + (pass == 1 ? 1.0f * scale : 0.0f);
                const float y0 = py + cd.yoff * scale;
                glTexCoord2f(u0, v0); glVertex2f(x0,      y0);
                glTexCoord2f(u1, v0); glVertex2f(x0 + gw, y0);
                glTexCoord2f(u1, v1); glVertex2f(x0 + gw, y0 + gh);
                glTexCoord2f(u0, v1); glVertex2f(x0,      y0 + gh);
            }
            px += cd.xadvance * scale;
        }
        glEnd();
    };

    if (shadow) {
        emit_str(shadow_dx, shadow_dy, 0.0f, 0.0f, 0.0f, shadow_alpha * text_alpha);
    }
    if (outline_px > 0.0f) {
        const float o = outline_px;
        const float oa = 0.50f * text_alpha;
        emit_str(-o, -o, 0, 0, 0, oa); emit_str(0, -o, 0, 0, 0, oa); emit_str(o, -o, 0, 0, 0, oa);
        emit_str(-o,  0, 0, 0, 0, oa);                               emit_str(o,  0, 0, 0, 0, oa);
        emit_str(-o,  o, 0, 0, 0, oa); emit_str(0,  o, 0, 0, 0, oa); emit_str(o,  o, 0, 0, 0, oa);
    }
    emit_str(0.0f, 0.0f, cr, cg, cb, text_alpha);
    glDisable(GL_TEXTURE_2D);
}

void fill_rect(float x, float y, float w, float h, float r, float g, float b, float a) {
    glDisable(GL_TEXTURE_2D);
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS);
    glVertex2f(x, y);
    glVertex2f(x + w, y);
    glVertex2f(x + w, y + h);
    glVertex2f(x, y + h);
    glEnd();
}

void fill_vgrad(float x, float y, float w, float h, float r, float g, float b, float a_top, float a_bot) {
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    glColor4f(r, g, b, a_top);
    glVertex2f(x, y);
    glVertex2f(x + w, y);
    glColor4f(r, g, b, a_bot);
    glVertex2f(x + w, y + h);
    glVertex2f(x, y + h);
    glEnd();
}

struct UIRect { float x = 0, y = 0, w = 0, h = 0; };
bool hit(const UIRect &r, float mx, float my) {
    return r.w > 0.0f && r.h > 0.0f && mx >= r.x && mx <= r.x + r.w && my >= r.y && my <= r.y + r.h;
}

enum PressedCtrl {
    kPressNone = 0,
    kPressClose,
    kPressPlay,
    kPressEditorRow,
    kPressLoadRow,
    kPressClearRow,
    kPressCheckRow,
    kPressScrollThumb,
    kPressListDrag,
    kPressLeftBase = 10,  /* 10..17 */
    kPressRightBase = 20, /* 20..27 */
};
int   g_pressed = kPressNone;
float g_scroll = 0.0f;
float g_drag_start_y = 0.0f;
float g_drag_start_scroll = 0.0f;
bool  g_list_dragged = false;

static constexpr int kMaxRows = 10; /* 0 visual editor, 1..7 settings, 8 load .json, 9 unload .json */

int current_row_count() {
    return g_scfg.custom_json.empty() ? 9 : 10;
}

struct UILayout {
    UIRect panel;
    UIRect list_box;
    UIRect list_clip;
    UIRect btn_close;
    UIRect btn_play;
    UIRect scroll_track;
    UIRect scroll_bar;
    float  scroll_travel = 0.0f;
    float  max_scroll = 0.0f;
    bool   has_scrollbar = false;

    int    row_count = 9;
    float  item_x = 0.0f;
    float  item_w = 0.0f;
    float  item_h = 0.0f;
    UIRect row_box[kMaxRows];
    UIRect row_left[8];
    UIRect row_right[kMaxRows];
    UIRect chk_mowers;
    float  scale = 1.0f;
};

UILayout compute_layout(int ww, int wh) {
    ensure_ui_assets();
    UILayout L{};
    const float ref_pw = g_ui.panel.w > 0 ? (float)g_ui.panel.w : 879.0f;
    const float ref_ph = g_ui.panel.h > 0 ? (float)g_ui.panel.h : 936.0f;
    float s = (float)wh / 1080.0f;
    if (ref_pw * s > (float)ww) s = (float)ww / ref_pw;
    L.scale = s;

    /* Snap every container and sprite edge to integer pixels so 1080p renders 1:1 texel-sharp */
    const float pw = std::roundf(ref_pw * s);
    const float ph = std::roundf(ref_ph * s);
    const float px = std::roundf(((float)ww - pw) * 0.5f);
    const float py = std::roundf(((float)wh - ph) * 0.5f);
    L.panel = {px, py, pw, ph};

    /* Exact horizontal symmetry: (879 - 747) / 2 = 66px wood margin on BOTH left and right! */
    const float lw = std::roundf((g_ui.list_bg.w > 0 ? (float)g_ui.list_bg.w : 747.0f) * s);
    const float lh = std::roundf(668.0f * s);
    const float lx = px + std::roundf((pw - lw) * 0.5f);
    const float ly = py + std::roundf(132.0f * s);
    L.list_box = {lx, ly, lw, lh};

    const float rim = std::roundf(6.0f * s);
    L.list_clip = {lx + rim, ly + rim, lw - rim * 2.0f, lh - rim * 2.0f};

    /* Close button right-aligned with list_bg right edge and vertically centered in header */
    const float cw = std::roundf((g_ui.close_up.w > 0 ? (float)g_ui.close_up.w : 84.0f) * s);
    const float ch = std::roundf((g_ui.close_up.h > 0 ? (float)g_ui.close_up.h : 84.0f) * s);
    L.btn_close = {lx + lw - cw, py + std::roundf(31.0f * s), cw, ch};

    /* 1:1 native list_item dimensions (737 x 119 at 1080p) */
    L.row_count = current_row_count();
    L.item_w = std::roundf((g_ui.list_item.w > 0 ? (float)g_ui.list_item.w : 737.0f) * s);
    L.item_h = std::roundf((g_ui.list_item.h > 0 ? (float)g_ui.list_item.h : 119.0f) * s);
    L.item_x = lx + std::roundf((lw - L.item_w) * 0.5f);

    const float content_h = (float)L.row_count * L.item_h;
    const float view_h    = lh - rim * 2.0f;
    L.max_scroll = std::max(0.0f, content_h - view_h);
    if (g_scroll < 0.0f) g_scroll = 0.0f;
    if (g_scroll > L.max_scroll) g_scroll = L.max_scroll;
    const float scroll_px = std::roundf(g_scroll);

    /* Native PvZ2 scrollbar inside list_bg right edge (matching config_screen.cpp) */
    if (L.max_scroll > 0.5f && g_ui.scroll_track.id && g_ui.scroll_bar.id) {
        L.has_scrollbar = true;
        const float tw = std::roundf((float)g_ui.scroll_track.w * s);
        const float tx = lx + lw - std::roundf(11.0f * s) - tw;
        const float ty = ly + std::roundf(14.0f * s);
        const float th = lh - std::roundf(28.0f * s);
        const float bw = std::roundf((float)g_ui.scroll_bar.w * s);
        const float bh = std::roundf((float)g_ui.scroll_bar.h * s);
        const float travel = std::max(1.0f, th - bh);
        const float ratio  = std::min(1.0f, std::max(0.0f, g_scroll / L.max_scroll));
        L.scroll_track  = {tx, ty, tw, th};
        L.scroll_bar    = {tx + std::roundf((tw - bw) * 0.5f), ty + std::roundf(ratio * travel), bw, bh};
        L.scroll_travel = travel;
    }

    /* 1:1 native control sizes (42x39 arrows / red X, 65x65 checkbox), aligned on a shared right column */
    const float aw  = std::roundf((g_ui.arrow_up.w > 0 ? (float)g_ui.arrow_up.w : 42.0f) * s);
    const float ah  = std::roundf((g_ui.arrow_up.h > 0 ? (float)g_ui.arrow_up.h : 39.0f) * s);
    const float ckw = std::roundf((g_ui.chk_on.w > 0 ? (float)g_ui.chk_on.w : 65.0f) * s);
    const float ckh = std::roundf((g_ui.chk_on.h > 0 ? (float)g_ui.chk_on.h : 65.0f) * s);
    const float right_arrow_x = L.item_x + L.item_w - std::roundf(43.0f * s) - aw;
    const float right_axis_cx = right_arrow_x + aw * 0.5f;
    const float val_slot_w    = std::roundf(248.0f * s);

    for (int i = 0; i < L.row_count; ++i) {
        const float iy = ly + rim + (float)i * L.item_h - scroll_px;
        L.row_box[i] = {L.item_x, iy, L.item_w, L.item_h};
        const float ay = iy + std::roundf((L.item_h - ah) * 0.5f);
        if (i == 0 || i >= 8) {
            /* Row 0 (Visual Editor >), Row 8 (Load .json >), Row 9 (Unload .json red X) */
            L.row_right[i] = {right_arrow_x, ay, aw, ah};
        } else if (i == 5) {
            L.chk_mowers = {std::roundf(right_axis_cx - ckw * 0.5f),
                            iy + std::roundf((L.item_h - ckh) * 0.5f), ckw, ckh};
        } else {
            L.row_right[i] = {right_arrow_x, ay, aw, ah};
            L.row_left[i]  = {right_arrow_x - val_slot_w - aw, ay, aw, ah};
        }
    }

    /* Native 195x77 PvZ2 purple glossy PLAY button at 1:1 vertical resolution, centered in bottom wood bar */
    const SandboxStrings *S = sb_strings();
    const float play_tw = measure_baked(S->play, false, s, 0.92f);
    const float play_h  = std::roundf((g_ui.play_up.h > 0 ? (float)g_ui.play_up.h : 77.0f) * s);
    const float play_w  = std::roundf(std::max(320.0f * s, play_tw + 96.0f * s));
    const float bot_bar_top = ly + lh;
    const float bot_bar_bot = py + ph - std::roundf(18.0f * s);
    L.btn_play = {
        px + std::roundf((pw - play_w) * 0.5f),
        bot_bar_top + std::roundf(((bot_bar_bot - bot_bar_top) - play_h) * 0.5f),
        play_w,
        play_h,
    };
    return L;
}

void scroll_row_into_view(int row, SDL_Window *window) {
    if (!window) return;
    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(window, &dw, &dh);
    if (dw <= 0 || dh <= 0) return;
    const UILayout L = compute_layout(dw, dh);
    const float rim = std::roundf(6.0f * L.scale);
    const float view_h = L.list_box.h - rim * 2.0f;
    const float row_top = (float)row * L.item_h;
    const float row_bot = row_top + L.item_h;
    if (row_top < g_scroll) g_scroll = row_top;
    else if (row_bot > g_scroll + view_h) g_scroll = row_bot - view_h;
    if (g_scroll < 0.0f) g_scroll = 0.0f;
    if (g_scroll > L.max_scroll) g_scroll = L.max_scroll;
}

void step_row(int row, int delta) {
    const int nstages = available_stage_count();
    switch (row) {
        case 0:
            if (delta > 0) open_visual_editor();
            return;
        case 1: g_scfg.stage_idx = (g_scfg.stage_idx + delta + nstages) % nstages; break;
        case 2: g_scfg.mode = (g_scfg.mode + delta + 2) % 2; break;
        case 3: g_scfg.sun_idx = (g_scfg.sun_idx + delta + kSunChoiceCount) % kSunChoiceCount; break;
        case 4: g_scfg.plantfood = (g_scfg.plantfood + delta + 6) % 6; break;
        case 5: g_scfg.mowers = !g_scfg.mowers; break;
        case 6: g_scfg.zombie_preset = (g_scfg.zombie_preset + delta + 4) % 4; break;
        case 7: g_scfg.waves_idx = (g_scfg.waves_idx + delta + kWaveChoiceCount) % kWaveChoiceCount; break;
        case 8:
            if (delta > 0) load_custom_json_from_picker();
            return;
        case 9:
            g_scfg.custom_json.clear();
            g_scfg.custom_name.clear();
            g_scfg.custom_path.clear();
            g_ui_status.clear();
            if (g_selected_row >= current_row_count()) g_selected_row = 8;
            return;
        default: break;
    }
    if (!g_scfg.custom_json.empty()) {
        g_scfg.custom_json.clear();
        g_scfg.custom_name.clear();
        g_scfg.custom_path.clear();
        g_ui_status.clear();
    }
}

/* =========================================================================
 * Guest helpers (start_level_fn)
 * ========================================================================= */
std::uint32_t rd32(pvz2_elf_image_t *img, std::uint32_t addr) {
    std::uint32_t v = 0;
    if (addr != 0 && addr + 4 <= img->mem_size) std::memcpy(&v, img->mem + addr, 4);
    return v;
}

void wr32(pvz2_elf_image_t *img, std::uint32_t addr, std::uint32_t v) { std::memcpy(img->mem + addr, &v, 4); }

/* A libc++ std::string (8-bit chars) in guest memory, always in the long form {capacity | 1, size, data}:
 * the start-level function only reads it (and copies it). */
std::uint32_t guest_std_string(pvz2_elf_image_t *img, GuestRuntime *rt, const std::string &text) {
    const std::uint32_t n = static_cast<std::uint32_t>(text.size());
    const std::uint32_t cap = (n + 16u) & ~15u;
    const std::uint32_t data = rt->heap.alloc(cap);
    const std::uint32_t obj = rt->heap.alloc(12);
    if (data == 0 || obj == 0) return 0;
    std::memcpy(img->mem + data, text.data(), n);
    img->mem[data + n] = 0;
    wr32(img, obj, cap | 1u);
    wr32(img, obj + 4, n);
    wr32(img, obj + 8, data);
    return obj;
}

/* Makes the game read its summary of a level again (see level_info_get_fn): with the sandbox's level while one is
 * being started, so its objectives are listed, and with the game's own once back on the map. */
void refresh_level_info(pvz2_elf_image_t *img, GuestRuntime *rt, std::uint32_t name) {
    const auto &p = sym().patch;
    if (p.level_info_manager_fn == 0 || p.level_info_get_fn == 0 || name == 0) return;
    const std::uint32_t owner = runtime::call_guest_quiet_args(img, rt, p.level_info_manager_fn, nullptr, 0);
    if (owner == 0) return;
    std::uint32_t args[3] = {owner, name, 0};
    const std::uint32_t info = runtime::call_guest_quiet_args(img, rt, p.level_info_get_fn, args, 3);
    if (info == 0 || info + 0x19 > img->mem_size) return;
    img->mem[info + 0x18] = 0;
    args[2] = 1;
    runtime::call_guest_quiet_args(img, rt, p.level_info_get_fn, args, 3);
}

/* ---- Saved boards ----
 * "Save and exit" in the game's pause menu leaves the board in userdata/save/<player>_<level>/, and starting that
 * level goes on from it. Every sandbox level runs under the same level name, so each one's board waits in
 * userdata/sandbox/saves/<hash of the level>/ and is only in the game's folder while its level is being played:
 * otherwise a level would go on with the board of another. A level that was edited is a different level. */
constexpr const char kBoardOwnerFile[] = "current.txt"; /* whose board is in the game's folder */

std::uint64_t level_key(const std::vector<std::uint8_t> &rton) {
    std::uint64_t h = 1469598103934665603ull;
    for (const std::uint8_t b : rton) h = (h ^ b) * 1099511628211ull;
    return h;
}

/* The sandbox's board folders in the game's save folder (one per player profile). */
std::vector<std::filesystem::path> game_board_dirs() {
    std::vector<std::filesystem::path> out;
    const std::string tail = std::string("_") + kTemplateLevel;
    std::error_code ec;
    for (std::filesystem::directory_iterator it("userdata/save", ec), end; !ec && it != end; it.increment(ec)) {
        const std::string n = it->path().filename().string();
        if (n.size() > tail.size() && n.compare(n.size() - tail.size(), tail.size(), tail) == 0)
            out.push_back(it->path());
    }
    return out;
}

/* Puts what the game left in its folder away under the level it belongs to. The game drops a board's _save_valid
 * as soon as it goes on from it, so a folder without one is a level that was not saved again. `ended`: back on
 * the map, so that level is over and its kept board goes too; otherwise the game was closed while playing and
 * the kept board stays, to go on from the last save. */
void take_back_board(bool ended) {
    const std::filesystem::path saves = sandbox_dir() / "saves";
    std::string owner;
    std::ifstream(saves / kBoardOwnerFile) >> owner;
    std::error_code ec;
    for (const std::filesystem::path &dir : game_board_dirs()) {
        const bool valid = std::filesystem::exists(dir / "_save_valid", ec);
        const std::filesystem::path kept = saves / owner / dir.filename();
        if (!owner.empty() && valid) {
            std::filesystem::create_directories(kept.parent_path(), ec);
            std::filesystem::remove_all(kept, ec);
            std::filesystem::rename(dir, kept, ec);
            if (ec) pvz2_log("[sandbox] could not put the saved board away: %s", ec.message().c_str());
            else pvz2_log("[sandbox] saved board kept for level %s", owner.c_str());
        } else if (!owner.empty() && ended) {
            std::filesystem::remove_all(kept, ec);
            pvz2_log("[sandbox] level %s is over, its saved board is gone", owner.c_str());
        }
        std::filesystem::remove_all(dir, ec);
    }
    if (!owner.empty()) std::filesystem::remove(saves / owner, ec); /* only when empty */
    std::filesystem::remove(saves / kBoardOwnerFile, ec);
}

/* Before a level starts: a copy of its own saved board, if it has one, goes to the game's folder. */
void hand_over_board(std::uint64_t key) {
    take_back_board(false);
    const std::filesystem::path saves = sandbox_dir() / "saves";
    char owner[17];
    std::snprintf(owner, sizeof owner, "%016llx", (unsigned long long)key);
    std::error_code ec;
    std::filesystem::create_directories(saves, ec);
    std::ofstream(saves / kBoardOwnerFile) << owner;
    if (!std::filesystem::exists(saves / owner, ec)) return;
    std::filesystem::create_directories("userdata/save", ec);
    std::filesystem::copy(saves / owner, "userdata/save", std::filesystem::copy_options::recursive, ec);
    if (ec) pvz2_log("[sandbox] could not bring the saved board back: %s", ec.message().c_str());
    else pvz2_log("[sandbox] going on with the saved board of level %s", owner);
}

/* The level being played, its name in guest memory. */
std::string g_level_started;
std::uint32_t g_guest_level_name = 0;

/* A sandbox level may only reward coins (the usual bag, the big one) or nothing. Any other reward -- a plant, an
 * upgrade, a note, a trophy, a pinata -- would change the player's save for good, so its keys are renamed: the
 * game ignores keys it does not know and the level then gives its usual bag of coins. The game reads the
 * first-win reward on every win, and the replay reward of no level here, so the replay keys always go. */
void replace_all(std::string &s, const std::string &from, const std::string &to) {
    for (std::size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size()))
        s.replace(at, from.size(), to);
}

std::string with_safe_rewards(std::string json) {
    static const std::regex kValue(R"re("(FirstRewardType|FirstRewardParam)"\s*:\s*"([^"\\]*)")re");
    std::size_t keys = 0, safe_values = 0;
    for (std::size_t at = json.find("\"FirstReward"); at != std::string::npos; at = json.find("\"FirstReward", at + 1)) {
        if (json.compare(at, 17, "\"FirstRewardType\"") == 0 || json.compare(at, 18, "\"FirstRewardParam\"") == 0) ++keys;
    }
    for (std::sregex_iterator it(json.begin(), json.end(), kValue), end; it != end; ++it) {
        std::string v = (*it)[2];
        for (char &c : v) c = (char)std::tolower((unsigned char)c);
        const bool ok = (*it)[1] == "FirstRewardType"
                            ? v == "none"
                            : (v.empty() || v == "none" || v == "moneybag" || v == "big_moneybag");
        if (ok) ++safe_values;
    }
    if (keys != safe_values) {
        pvz2_log("[sandbox] level reward dropped (only coins or no reward are allowed)");
        replace_all(json, "\"FirstRewardType\"", "\"SandboxDroppedFirstRewardType\"");
        replace_all(json, "\"FirstRewardParam\"", "\"SandboxDroppedFirstRewardParam\"");
    }
    replace_all(json, "\"ReplayRewardType\"", "\"SandboxDroppedReplayRewardType\"");
    replace_all(json, "\"ReplayRewardParam\"", "\"SandboxDroppedReplayRewardParam\"");
    return json;
}

}  // namespace

std::vector<std::uint8_t> sandbox_json_to_rton(const std::string &json_in, std::string *err_out) {
    const std::string json = with_safe_rewards(json_in);
    JsonToRton p;
    p.src = json.data();
    p.len = json.size();
    p.pos = 0;
    /* Skip UTF-8 BOM if present */
    if (p.len >= 3 && static_cast<unsigned char>(p.src[0]) == 0xEF &&
        static_cast<unsigned char>(p.src[1]) == 0xBB && static_cast<unsigned char>(p.src[2]) == 0xBF) {
        p.pos = 3;
    }

    std::vector<std::uint8_t> out;
    out.reserve(json.size());
    out.insert(out.end(), {'R', 'T', 'O', 'N', 1, 0, 0, 0});
    if (!p.parse_object_body(out)) {
        if (err_out) *err_out = p.err;
        return {};
    }
    out.insert(out.end(), {'D', 'O', 'N', 'E'});
    return out;
}

std::vector<std::uint8_t> sandbox_pending_level_rton() {
    if (!g_active.load(std::memory_order_acquire)) return {};
    std::lock_guard<std::mutex> lk(g_mu);
    return g_level_rton;
}

bool sandbox_dialogue_line(const std::string &key, std::string &text) {
    static const char kIntro[] = "NARRATIVE_PVZ2SANDBOX_INTRO", kOutro[] = "NARRATIVE_PVZ2SANDBOX_OUTRO";
    int which = -1;
    std::size_t at = 0;
    if (key.compare(0, sizeof(kIntro) - 1, kIntro) == 0) which = 0, at = sizeof(kIntro) - 1;
    else if (key.compare(0, sizeof(kOutro) - 1, kOutro) == 0) which = 1, at = sizeof(kOutro) - 1;
    if (which < 0 || !g_active.load(std::memory_order_acquire)) return false;
    if (at < key.size() && key[at] == '_') ++at;
    if (at >= key.size() || key.size() - at > 3) return false;
    int n = 0;
    for (; at < key.size(); ++at) {
        if (key[at] < '0' || key[at] > '9') return false;
        n = n * 10 + (key[at] - '0');
    }
    std::lock_guard<std::mutex> lk(g_mu);
    if (n < 1 || (std::size_t)n > g_dialogue[which].size()) return false;
    text = g_dialogue[which][n - 1];
    return true;
}

/* The turf that is rolled out when a level starts, as in the tutorial. The level's intro takes the camera to the
 * zombies (and the seed chooser) and back: the rolls start when it is back, which leaves them the two seconds they
 * need before the player can plant. Only a level's intro starts them, so a board that is resumed has its turf.
 * Everything here runs on the game's thread. */
enum class Sod { Laid, Waiting, Start, Rolling };
Sod g_sod = Sod::Laid;
bool g_sod_intro = false, g_sod_away = false, g_sod_home_known = false;
float g_sod_home = 0;    /* the camera's place when the intro began */
float g_sod_elapsed = 0; /* seconds since the rolls started, by the level's own clock (pauses, fast forward) */
float g_sod_started = 0;

void watch_sod() {
    const bool intro = pvz2_game_board_in_intro() != 0;
    if (intro && !g_sod_intro) {
        g_sod = Sod::Waiting;
        g_sod_away = g_sod_home_known = false;
    } else if (!intro && g_sod == Sod::Waiting) {
        g_sod = Sod::Start;
    }
    g_sod_intro = intro;
}

int sod_reach(float camera) {
    constexpr int kAll = 100000;
    watch_sod();
    if (g_sod == Sod::Waiting) {
        if (!g_sod_home_known) {
            g_sod_home_known = true;
            g_sod_home = camera;
        }
        if (camera < g_sod_home - 60.f) g_sod_away = true;
        else if (g_sod_away && camera > g_sod_home - 12.f) g_sod = Sod::Start;
    }
    if (g_sod == Sod::Laid) return kAll;
    if (g_sod != Sod::Rolling) return 0;
    /* The animation has 24 frames a second and the roll moves 23.3 of its units (0.64 pixels) in each. It is gone in
     * frame 48, a little before the lawn's end; the last of the turf comes from under it as it vanishes. */
    const float frame = g_sod_elapsed * 24.f;
    return (int)(frame < 44.f ? 13.f + 14.9f * frame : 668.6f + 33.f * (frame - 44.f));
}

void tick_sod(pvz2_elf_image_t *img, GuestRuntime *rt) {
    const auto &p = sym().patch;
    const int rows = pvz2_sandbox_sod_roll_rows();
    watch_sod();
    if (rows == 0 || p.sod_roll_new_fn == 0) {
        g_sod = Sod::Laid;
        return;
    }
    const std::uint32_t clock = rd32(img, img->so_base + p.game_time_ptr), at = rd32(img, clock + 0x24u);
    float now = 0;
    std::memcpy(&now, &at, 4);
    if (g_sod == Sod::Rolling) {
        g_sod_elapsed = now - g_sod_started;
        if (!(g_sod_elapsed >= 0.f && g_sod_elapsed < 2.f)) g_sod = Sod::Laid;
    }
    if (g_sod != Sod::Start) return;
    g_sod = Sod::Laid;
    const std::uint32_t app = rd32(img, rd32(img, img->so_base + p.turf_app_got));
    const std::uint32_t board = app != 0 ? rd32(img, app + sym().global.lawn_app_board) : 0;
    const std::uint32_t ref = img->so_base + p.sod_roll_ref;
    const std::uint32_t anim = runtime::call_guest_quiet_args(img, rt, p.sod_roll_anim_fn, &ref, 1);
    static std::uint32_t s_label = 0, s_place = 0;
    if (s_label == 0) s_label = guest_std_string(img, rt, "animation");
    if (s_place == 0) s_place = rt->heap.alloc(12);
    if (clock == 0 || board == 0 || anim == 0 || s_label == 0 || s_place == 0) {
        pvz2_log("[sandbox] no turf rolls (board 0x%08x, animation 0x%08x)", board, anim);
        return;
    }
    const std::uint32_t kind = runtime::call_guest_quiet_args(img, rt, p.sod_roll_class_fn, nullptr, 0);
    for (int row = 0; row < 5; ++row) {
        if (((rows >> row) & 1) == 0) continue;
        const std::uint32_t make[2] = {board, kind};
        const std::uint32_t roll = runtime::call_guest_quiet_args(img, rt, p.sod_roll_new_fn, make, 2);
        if (roll == 0) continue;
        /* Tiles are 64 x 76 from (200, 160); the tutorial puts its rolls 14 to the left of the row and 108 above. */
        const float place[3] = {200.f - 14.f, 160.f + 76.f * (float)row - 108.f, 0.f};
        std::memcpy(img->mem + s_place, place, sizeof place);
        const std::uint32_t put[3] = {roll, s_place, 0xffffffffu}, use[3] = {roll, anim, 0}, play[3] = {roll, s_label, 0};
        runtime::call_guest_quiet_args(img, rt, p.sod_roll_place_fn, put, 3);
        runtime::call_guest_quiet_args(img, rt, p.sod_roll_use_fn, use, 3);
        runtime::call_guest_quiet_args(img, rt, p.sod_roll_play_fn, play, 3);
    }
    g_sod = Sod::Rolling;
    g_sod_started = now;
    g_sod_elapsed = 0;
}

void sandbox_tick(pvz2_elf_image_t *img, GuestRuntime *rt) {
    tick_sod(img, rt);
    const bool map = pvz2_game_on_world_map() && !pvz2_game_is_in_level();
    const auto now = std::chrono::steady_clock::now();
    if (g_active.load(std::memory_order_acquire)) {
        if (!map) {
            g_left_map_for_sandbox = true;
        } else if (g_left_map_for_sandbox || (now - g_launched_at) > std::chrono::seconds(10)) {
            g_active.store(false, std::memory_order_release);
            g_left_map_for_sandbox = false;
            refresh_level_info(img, rt, g_guest_level_name);
            take_back_board(true);
        }
    }
    /* The map counts from when it has finished coming in: a level started while it still loads leaves 6.6.1's
     * loading flower on the screen, blocking every touch. */
    const bool map_in = map && !pvz2_game_in_transition();
    if (map_in && !g_on_map) g_map_since = now;
    g_on_map = map_in;
    /* Always let go of a button pressed for the player, whatever the screen is by now. */
    if (g_menu_press_down && now - g_menu_press_at >= std::chrono::milliseconds(120)) {
        pvz2_input_push_touch(PVZ2_TOUCH_UP, g_menu_press_x, g_menu_press_y);
        g_menu_press_down = false;
    }
    std::string level;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (g_requested.empty()) return;
        if (!map && g_request_from_menu && !pvz2_game_is_in_level() && now - g_requested_at < kMenuRequestMax) {
            press_towards_map(now);
            return;
        }
        if (map) {
            g_request_from_menu = false;
            g_menu_stop = MenuStop::none;
        }
        if (!map) { /* left the map before the level started: forget the request */
            pvz2_log("[sandbox] request for %s dropped (left the world map)", g_requested.c_str());
            g_requested.clear();
            return;
        }
        if (!map_in || now - g_map_since < kMapSettle) return;
        level.swap(g_requested);
    }
    const auto &p = sym().patch;
    if (p.start_level_fn == 0 || p.start_level_obj_got == 0) {
        pvz2_log("[sandbox] start-level is not mapped for this game version");
        return;
    }
    const std::uint32_t obj = rd32(img, rd32(img, img->so_base + p.start_level_obj_got));
    if (g_guest_level_name == 0 || g_level_started != level) {
        g_guest_level_name = guest_std_string(img, rt, level);
        g_level_started = level;
    }
    const std::uint32_t name = g_guest_level_name;
    if (obj == 0 || name == 0) {
        pvz2_log("[sandbox] cannot start %s (object 0x%08x, name 0x%08x)", level.c_str(), obj, name);
        return;
    }
    pvz2_log("[sandbox] starting level %s (object 0x%08x)", level.c_str(), obj);
    if (level == kTemplateLevel) {
        std::uint64_t key = 0;
        {
            std::lock_guard<std::mutex> lk(g_mu);
            key = level_key(g_level_rton);
        }
        hand_over_board(key);
    }
    g_left_map_for_sandbox = false;
    g_launched_at = now;
    g_active.store(true, std::memory_order_release);
    refresh_level_info(img, rt, name);
    const std::uint32_t args[3] = {obj, name, 1};
    runtime::call_guest_quiet_args(img, rt, p.start_level_fn, args, 3);
    pvz2_log("[sandbox] start-level returned");
}

}  // namespace pvz2native

extern "C" void pvz2_sandbox_request(const char *level_name) {
    if (level_name == nullptr || level_name[0] == '\0') return;
    if (!pvz2_game_on_world_map() || pvz2_game_is_in_level()) {
        pvz2_log("[sandbox] ignored: open the world map first");
        return;
    }
    std::lock_guard<std::mutex> lk(pvz2native::g_mu);
    pvz2native::g_requested = level_name;
}

extern "C" int pvz2_sandbox_active(void) { return pvz2native::g_active.load(std::memory_order_acquire) ? 1 : 0; }

extern "C" int pvz2_sandbox_level_name(char *out, int cap) {
    if (!out || cap <= 0) return 0;
    std::lock_guard<std::mutex> lk(pvz2native::g_mu);
    const std::size_t n = std::min<std::size_t>(pvz2native::g_level_name.size(), (std::size_t)(cap - 1));
    std::memcpy(out, pvz2native::g_level_name.data(), n);
    out[n] = '\0';
    return (int)n;
}

extern "C" int pvz2_sandbox_mold_at(int column, int row) {
    const std::uint64_t mask = pvz2_sandbox_active() ? pvz2native::g_mold.load() : 0;
    if ((mask & pvz2native::kMoldListed) == 0) return -1;
    if (column < 0 || column > 8 || row < 0 || row > 4) return 0;
    return (mask >> (column * 5 + row)) & 1 ? 1 : 0;
}

extern "C" int pvz2_sandbox_sod_rows(void) {
    return pvz2_sandbox_active() ? pvz2native::g_sod_rows.load() : -1;
}

extern "C" int pvz2_sandbox_sod_zombie_rows(void) {
    return pvz2_sandbox_active() ? pvz2native::g_sod_zombie_rows.load() : 0;
}

extern "C" int pvz2_sandbox_sod_roll_rows(void) {
    return pvz2_sandbox_active() ? pvz2native::g_sod_roll_rows.load() : 0;
}

extern "C" int pvz2_sandbox_sod_reach(float camera) { return pvz2native::sod_reach(camera); }

extern "C" void pvz2_sandbox_ui_open(void) {
    pvz2native::g_ui_status.clear();
    pvz2native::g_ui_status_err = false;
    pvz2native::g_pressed = pvz2native::kPressNone;
    pvz2native::g_list_dragged = false;
    if (pvz2native::g_scfg.stage_idx >= pvz2native::available_stage_count()) {
        pvz2native::g_scfg.stage_idx = 0;
    }
    if (pvz2native::g_selected_row >= pvz2native::current_row_count()) {
        pvz2native::g_selected_row = 0;
    }
    pvz2native::g_pad_on_play = false;
    pvz2native::g_pad_held = -1;
    pvz2native::g_ui_open.store(true, std::memory_order_release);
}

extern "C" void pvz2_sandbox_ui_close(void) {
    pvz2native::g_pressed = pvz2native::kPressNone;
    pvz2native::g_list_dragged = false;
    pvz2native::g_ui_open.store(false, std::memory_order_release);
}

extern "C" int pvz2_sandbox_ui_is_open(void) {
    return pvz2native::g_ui_open.load(std::memory_order_acquire) ? 1 : 0;
}

namespace pvz2native {
namespace {
void pad_step(int button) {
    const int n = current_row_count();
    if (button == SDL_CONTROLLER_BUTTON_DPAD_UP || button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
        const int at = (g_pad_on_play ? n : g_selected_row) + (button == SDL_CONTROLLER_BUTTON_DPAD_UP ? n : 1);
        const int to = at % (n + 1);
        g_pad_on_play = to == n;
        if (g_pad_on_play) return;
        g_selected_row = to;
        scroll_row_into_view(to, SDL_GL_GetCurrentWindow());
    } else if (!g_pad_on_play && g_selected_row >= 1 && g_selected_row <= 7) {
        step_row(g_selected_row, button == SDL_CONTROLLER_BUTTON_DPAD_LEFT ? -1 : 1);
    }
}
}  // namespace
}  // namespace pvz2native

extern "C" void pvz2_sandbox_ui_pad_button(int button, int down) {
    using namespace pvz2native;
    if (!pvz2_sandbox_ui_is_open()) return;
    if (!down) {
        if (button == g_pad_held) g_pad_held = -1;
        return;
    }
    switch (button) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP:
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
            g_pad_held = button;
            g_pad_next_ms = SDL_GetTicks() + 380;
            pad_step(button);
            break;
        case SDL_CONTROLLER_BUTTON_A:
            if (g_pad_on_play) launch_sandbox_level();
            else step_row(g_selected_row, 1);
            break;
        case SDL_CONTROLLER_BUTTON_Y:
        case SDL_CONTROLLER_BUTTON_START: launch_sandbox_level(); break;
        case SDL_CONTROLLER_BUTTON_B:
        case SDL_CONTROLLER_BUTTON_BACK: pvz2_sandbox_ui_close(); break;
        default: break;
    }
}

extern "C" int pvz2_sandbox_ui_handle_event(const SDL_Event *e, SDL_Window *window) {
    if (!e || !pvz2_sandbox_ui_is_open()) return 0;

    if (e->type == SDL_KEYDOWN && e->key.repeat == 0) {
        const SDL_Keycode k = e->key.keysym.sym;
        const int nrows = pvz2native::current_row_count();
        if (k == SDLK_ESCAPE) {
            pvz2_sandbox_ui_close();
            return 1;
        }
        if (k == SDLK_UP) {
            pvz2native::g_selected_row = (pvz2native::g_selected_row + nrows - 1) % nrows;
            pvz2native::scroll_row_into_view(pvz2native::g_selected_row, window);
            return 1;
        }
        if (k == SDLK_DOWN) {
            pvz2native::g_selected_row = (pvz2native::g_selected_row + 1) % nrows;
            pvz2native::scroll_row_into_view(pvz2native::g_selected_row, window);
            return 1;
        }
        if (k == SDLK_LEFT) {
            if (pvz2native::g_selected_row >= 1 && pvz2native::g_selected_row <= 7) {
                pvz2native::step_row(pvz2native::g_selected_row, -1);
            }
            return 1;
        }
        if (k == SDLK_RIGHT || k == SDLK_SPACE) {
            pvz2native::step_row(pvz2native::g_selected_row, 1);
            return 1;
        }
        if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
            if (pvz2native::g_selected_row == 0 || pvz2native::g_selected_row == 8 || pvz2native::g_selected_row == 9) {
                pvz2native::step_row(pvz2native::g_selected_row, 1);
            } else {
                pvz2native::launch_sandbox_level();
            }
            return 1;
        }
        return 1;
    }

    if (e->type == SDL_MOUSEWHEEL && window) {
        int dw = 0, dh = 0;
        SDL_GL_GetDrawableSize(window, &dw, &dh);
        const pvz2native::UILayout L = pvz2native::compute_layout(dw, dh);
        float wy = (float)e->wheel.y;
        if (e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED) wy = -wy;
        pvz2native::g_scroll -= wy * L.item_h * 0.65f;
        if (pvz2native::g_scroll < 0.0f) pvz2native::g_scroll = 0.0f;
        if (pvz2native::g_scroll > L.max_scroll) pvz2native::g_scroll = L.max_scroll;
        return 1;
    }

    if (e->type == SDL_MOUSEMOTION && window && pvz2native::g_pressed != pvz2native::kPressNone) {
        int ww = 0, wh = 0, dw = 0, dh = 0;
        SDL_GetWindowSize(window, &ww, &wh);
        SDL_GL_GetDrawableSize(window, &dw, &dh);
        const float sy = (wh > 0) ? ((float)dh / (float)wh) : 1.0f;
        const float my = (float)e->motion.y * sy;
        const pvz2native::UILayout L = pvz2native::compute_layout(dw, dh);

        if (pvz2native::g_pressed == pvz2native::kPressScrollThumb && L.scroll_travel > 0.0f) {
            const float dy = my - pvz2native::g_drag_start_y;
            pvz2native::g_scroll = pvz2native::g_drag_start_scroll + (dy / L.scroll_travel) * L.max_scroll;
            if (pvz2native::g_scroll < 0.0f) pvz2native::g_scroll = 0.0f;
            if (pvz2native::g_scroll > L.max_scroll) pvz2native::g_scroll = L.max_scroll;
        } else if (L.max_scroll > 0.0f &&
                   pvz2native::g_pressed != pvz2native::kPressClose &&
                   pvz2native::g_pressed != pvz2native::kPressPlay) {
            const float dy = my - pvz2native::g_drag_start_y;
            if (pvz2native::g_list_dragged || std::fabs(dy) > 8.0f * L.scale) {
                pvz2native::g_list_dragged = true;
                pvz2native::g_pressed = pvz2native::kPressListDrag;
                pvz2native::g_scroll = pvz2native::g_drag_start_scroll - dy;
                if (pvz2native::g_scroll < 0.0f) pvz2native::g_scroll = 0.0f;
                if (pvz2native::g_scroll > L.max_scroll) pvz2native::g_scroll = L.max_scroll;
            }
        }
        return 1;
    }

    if ((e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP) &&
        e->button.button == SDL_BUTTON_LEFT && window) {
        int ww = 0, wh = 0, dw = 0, dh = 0;
        SDL_GetWindowSize(window, &ww, &wh);
        SDL_GL_GetDrawableSize(window, &dw, &dh);
        const float sx = (ww > 0) ? ((float)dw / (float)ww) : 1.0f;
        const float sy = (wh > 0) ? ((float)dh / (float)wh) : 1.0f;
        const float mx = (float)e->button.x * sx;
        const float my = (float)e->button.y * sy;
        const pvz2native::UILayout L = pvz2native::compute_layout(dw, dh);

        auto hit_ctrl = [&]() -> int {
            if (pvz2native::hit(L.btn_close, mx, my)) return pvz2native::kPressClose;
            if (pvz2native::hit(L.btn_play, mx, my))  return pvz2native::kPressPlay;
            if (L.has_scrollbar && (pvz2native::hit(L.scroll_bar, mx, my) || pvz2native::hit(L.scroll_track, mx, my))) {
                return pvz2native::kPressScrollThumb;
            }
            if (!pvz2native::hit(L.list_clip, mx, my)) return pvz2native::kPressNone;
            for (int i = 0; i < L.row_count; ++i) {
                if (!pvz2native::hit(L.row_box[i], mx, my)) continue;
                if (i == 0) return pvz2native::kPressEditorRow;
                if (i == 5) return pvz2native::kPressCheckRow;
                if (i == 8) return pvz2native::kPressLoadRow;
                if (i == 9) return pvz2native::kPressClearRow;
                if (pvz2native::hit(L.row_left[i], mx, my))  return pvz2native::kPressLeftBase + i;
                if (pvz2native::hit(L.row_right[i], mx, my)) return pvz2native::kPressRightBase + i;
            }
            return pvz2native::hit(L.list_box, mx, my) ? pvz2native::kPressListDrag : pvz2native::kPressNone;
        };

        if (e->type == SDL_MOUSEBUTTONDOWN) {
            pvz2native::g_list_dragged = false;
            pvz2native::g_drag_start_y = my;
            pvz2native::g_drag_start_scroll = pvz2native::g_scroll;
            pvz2native::g_pressed = hit_ctrl();

            if (pvz2native::g_pressed == pvz2native::kPressScrollThumb &&
                !pvz2native::hit(L.scroll_bar, mx, my) && L.scroll_travel > 0.0f) {
                const float target = (my - L.scroll_track.y - L.scroll_bar.h * 0.5f) / L.scroll_travel;
                pvz2native::g_scroll = std::min(L.max_scroll, std::max(0.0f, target * L.max_scroll));
                pvz2native::g_drag_start_scroll = pvz2native::g_scroll;
            }

            if (pvz2native::hit(L.list_clip, mx, my)) {
                for (int i = 0; i < L.row_count; ++i) {
                    if (pvz2native::hit(L.row_box[i], mx, my)) {
                        pvz2native::g_selected_row = i;
                        break;
                    }
                }
            } else if (pvz2native::g_pressed == pvz2native::kPressNone && !pvz2native::hit(L.panel, mx, my)) {
                pvz2_sandbox_ui_close();
            }
            return 1;
        }

        /* SDL_MOUSEBUTTONUP */
        const int was = pvz2native::g_pressed;
        const bool dragged = pvz2native::g_list_dragged;
        pvz2native::g_pressed = pvz2native::kPressNone;
        pvz2native::g_list_dragged = false;
        if (dragged || was == pvz2native::kPressScrollThumb || was == pvz2native::kPressListDrag) {
            return 1;
        }

        const int now = hit_ctrl();
        if (was != pvz2native::kPressNone && was == now) {
            if (was == pvz2native::kPressClose) {
                pvz2_sandbox_ui_close();
            } else if (was == pvz2native::kPressPlay) {
                pvz2native::launch_sandbox_level();
            } else if (was == pvz2native::kPressEditorRow) {
                pvz2native::open_visual_editor();
            } else if (was == pvz2native::kPressLoadRow) {
                pvz2native::load_custom_json_from_picker();
            } else if (was == pvz2native::kPressClearRow) {
                pvz2native::step_row(9, 1);
            } else if (was == pvz2native::kPressCheckRow) {
                pvz2native::g_selected_row = 5;
                pvz2native::step_row(5, 1);
            } else if (was >= pvz2native::kPressLeftBase && was < pvz2native::kPressLeftBase + 8) {
                const int r = was - pvz2native::kPressLeftBase;
                pvz2native::g_selected_row = r;
                pvz2native::step_row(r, -1);
            } else if (was >= pvz2native::kPressRightBase && was < pvz2native::kPressRightBase + 8) {
                const int r = was - pvz2native::kPressRightBase;
                pvz2native::g_selected_row = r;
                pvz2native::step_row(r, 1);
            }
        }
        return 1;
    }
    return 1;
}

extern "C" void pvz2_sandbox_ui_draw(SDL_Window *window) {
    if (!window || !pvz2_sandbox_ui_is_open()) return;
    int ww = 0, wh = 0;
    SDL_GL_GetDrawableSize(window, &ww, &wh);
    if (ww <= 0 || wh <= 0) return;
    if (pvz2native::g_pad_held >= 0 && (Sint32)(SDL_GetTicks() - pvz2native::g_pad_next_ms) >= 0) {
        pvz2native::g_pad_next_ms = SDL_GetTicks() + 90;
        /* The lawn mower box would only flicker. */
        const bool side = pvz2native::g_pad_held == SDL_CONTROLLER_BUTTON_DPAD_LEFT ||
                          pvz2native::g_pad_held == SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
        if (!side || pvz2native::g_selected_row != 5) pvz2native::pad_step(pvz2native::g_pad_held);
    }

    GLint prev_program = 0, prev_fbo = 0, prev_viewport[4]{};
    glGetIntegerv(GL_CURRENT_PROGRAM, &prev_program);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    glGetIntegerv(GL_VIEWPORT, prev_viewport);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glUseProgram(0);
    glViewport(0, 0, ww, wh);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, (double)ww, (double)wh, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glMatrixMode(GL_TEXTURE);
    glPushMatrix();
    glLoadIdentity();

    const pvz2native::SandboxStrings *S = pvz2native::sb_strings();
    pvz2native::g_sfont.ensure();
    const pvz2native::UILayout L = pvz2native::compute_layout(ww, wh);
    const float s = L.scale;

    /* 1. Dimmed backdrop + wooden Settings panel */
    pvz2native::fill_rect(0.0f, 0.0f, (float)ww, (float)wh, 0.0f, 0.0f, 0.0f, 0.58f);
    pvz2native::draw_tex(pvz2native::g_ui.panel, L.panel.x, L.panel.y, L.panel.w, L.panel.h);

    /* Scissor inside the 18px panel wood rim */
    const float border = std::roundf(18.0f * s);
    glEnable(GL_SCISSOR_TEST);
    glScissor((GLint)(L.panel.x + border),
              (GLint)((float)wh - (L.panel.y + L.panel.h - border)),
              (GLsizei)(L.panel.w - border * 2.0f),
              (GLsizei)(L.panel.h - border * 2.0f));

    /* 2. Top-right Close X button (84x84 native, aligned with list_bg right edge) */
    const pvz2native::SbTex &close_tex =
        (pvz2native::g_pressed == pvz2native::kPressClose) ? pvz2native::g_ui.close_dn : pvz2native::g_ui.close_up;
    pvz2native::draw_tex(close_tex, L.btn_close.x, L.btn_close.y, L.btn_close.w, L.btn_close.h);

    /* 3. Header title (exact #FDDC67 color, shadow, outline & baked 77px font from config_screen.cpp) */
    {
        const float clearance = (L.panel.x + L.panel.w - L.btn_close.x) + std::roundf(16.0f * s);
        const float max_tw = std::max(100.0f, L.panel.w - clearance * 2.0f);
        float title_mul = 1.0f;
        float tw = pvz2native::measure_baked(S->title, true, s, title_mul);
        if (tw > max_tw) {
            title_mul = std::max(0.55f, max_tw / tw);
            tw = pvz2native::measure_baked(S->title, true, s, title_mul);
        }
        const float tx = std::roundf(L.panel.x + (L.panel.w - tw) * 0.5f);
        const float ty = std::roundf(L.panel.y + 96.0f * s);
        pvz2native::draw_baked(S->title, true, tx, ty,
                               0xfd / 255.0f, 0xdc / 255.0f, 0x67 / 255.0f, s,
                               true, 5.0f * s * title_mul, 5.0f * s * title_mul,
                               2.0f * s * title_mul, 0.25f, 1.0f, title_mul);
    }

    /* 4. Cream parchment list_bg (vertical 3-slice so rounded corners & 6px rim stay 1:1 sharp)
     *    + Stencil mask eroded 6px inward so rows never bleed over the dark curved border. */
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0xFF);
    glClearStencil(0);
    glClear(GL_STENCIL_BUFFER_BIT);

    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    const pvz2native::SbTex &mask_tex = pvz2native::g_ui.list_mask.id ? pvz2native::g_ui.list_mask : pvz2native::g_ui.list_bg;
    pvz2native::draw_v3slice(mask_tex, L.list_box.x, L.list_box.y, L.list_box.w, L.list_box.h);
    glDisable(GL_ALPHA_TEST);

    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    glStencilFunc(GL_ALWAYS, 0, 0xFF);
    pvz2native::draw_v3slice(pvz2native::g_ui.list_bg, L.list_box.x, L.list_box.y, L.list_box.w, L.list_box.h);

    /* Clip list rows to the 6px-inset stencil interior */
    glStencilFunc(GL_EQUAL, 1, 0xFF);
    glScissor((GLint)L.list_clip.x,
              (GLint)((float)wh - (L.list_clip.y + L.list_clip.h)),
              (GLsizei)L.list_clip.w,
              (GLsizei)L.list_clip.h);

    const char *labels[7] = {S->world, S->mode, S->sun, S->plantfood, S->mowers, S->zombies, S->waves};
    std::string values[7];
    values[0] = pvz2native::stage_display_name(pvz2native::kStages[pvz2native::g_scfg.stage_idx]);
    values[1] = (pvz2native::g_scfg.mode == 1) ? S->mode_last_stand : S->mode_normal;
    values[2] = std::to_string(pvz2native::kSunChoices[pvz2native::g_scfg.sun_idx]);
    values[3] = std::to_string(pvz2native::g_scfg.plantfood);
    values[4] = pvz2native::g_scfg.mowers ? S->on : S->off;
    switch (pvz2native::g_scfg.zombie_preset) {
        case 1: values[5] = S->z_garg; break;
        case 2: values[5] = S->z_horde; break;
        case 3: values[5] = S->z_dummy; break;
        default: values[5] = S->z_basic; break;
    }
    values[6] = std::to_string(pvz2native::g_scfg.zombie_preset == 3
                                   ? 1
                                   : pvz2native::kWaveChoices[pvz2native::g_scfg.waves_idx]);

    const bool custom_active = !pvz2native::g_scfg.custom_json.empty();
    const float cap_h = pvz2native::g_sfont.scale_item * (float)pvz2native::g_sfont.ascent_unscaled * s;
    const float text_pad_x = std::roundf(56.0f * s);

    for (int i = 0; i < L.row_count; ++i) {
        const pvz2native::UIRect &rb = L.row_box[i];
        if (rb.y + rb.h <= L.list_clip.y || rb.y >= L.list_clip.y + L.list_clip.h) continue;

        pvz2native::draw_tex(pvz2native::g_ui.list_item, rb.x, rb.y, rb.w, rb.h);

        const float row_alpha = (custom_active && i >= 1 && i <= 7) ? 0.42f : 1.0f;
        const float baseline = std::roundf(rb.y + (rb.h + cap_h * 0.72f) * 0.5f);

        if (i == 0) {
            /* Row 0: Open Sandbox Editor in browser */
            pvz2native::draw_baked(S->open_editor, false, rb.x + text_pad_x, baseline,
                                   0x3a / 255.0f, 0x1e / 255.0f, 0x72 / 255.0f, s);
            const pvz2native::SbTex &ar =
                (pvz2native::g_pressed == pvz2native::kPressEditorRow) ? pvz2native::g_ui.arrow_dn : pvz2native::g_ui.arrow_up;
            pvz2native::draw_tex(ar, L.row_right[0].x, L.row_right[0].y, L.row_right[0].w, L.row_right[0].h);
        } else if (i >= 1 && i <= 7) {
            const int si = i - 1;
            const float right_limit = (i == 5) ? L.chk_mowers.x : L.row_left[i].x;
            const float max_lbl_w = std::max(60.0f, right_limit - (rb.x + text_pad_x) - std::roundf(14.0f * s));
            float lbl_mul = 1.0f;
            const float lw_raw = pvz2native::measure_baked(labels[si], false, s, 1.0f);
            if (lw_raw > max_lbl_w) lbl_mul = std::max(0.62f, max_lbl_w / lw_raw);

            pvz2native::draw_baked(labels[si], false, rb.x + text_pad_x, baseline,
                                   0x48 / 255.0f, 0x3e / 255.0f, 0.0f, s,
                                   false, 0, 0, 0, 0.25f, row_alpha, lbl_mul);

            if (i == 5) {
                const pvz2native::SbTex &chk =
                    pvz2native::g_scfg.mowers ? pvz2native::g_ui.chk_on : pvz2native::g_ui.chk_off;
                pvz2native::draw_tex(chk, L.chk_mowers.x, L.chk_mowers.y, L.chk_mowers.w, L.chk_mowers.h,
                                     false, row_alpha);
            } else {
                const pvz2native::SbTex &al = (pvz2native::g_pressed == pvz2native::kPressLeftBase + i)
                                                  ? pvz2native::g_ui.arrow_dn
                                                  : pvz2native::g_ui.arrow_up;
                const pvz2native::SbTex &ar = (pvz2native::g_pressed == pvz2native::kPressRightBase + i)
                                                  ? pvz2native::g_ui.arrow_dn
                                                  : pvz2native::g_ui.arrow_up;
                pvz2native::draw_tex(al, L.row_left[i].x, L.row_left[i].y, L.row_left[i].w, L.row_left[i].h,
                                     true, row_alpha);
                pvz2native::draw_tex(ar, L.row_right[i].x, L.row_right[i].y, L.row_right[i].w, L.row_right[i].h,
                                     false, row_alpha);

                const float slot_l = L.row_left[i].x + L.row_left[i].w;
                const float slot_w = L.row_right[i].x - slot_l;
                const float max_vw = std::max(40.0f, slot_w - std::roundf(16.0f * s));
                float val_mul = 0.88f;
                float vw = pvz2native::measure_baked(values[si].c_str(), false, s, val_mul);
                if (vw > max_vw) {
                    val_mul = std::max(0.55f, val_mul * (max_vw / vw));
                    vw = pvz2native::measure_baked(values[si].c_str(), false, s, val_mul);
                }
                const float vx = std::roundf(slot_l + (slot_w - vw) * 0.5f);
                const float vbase = std::roundf(rb.y + (rb.h + cap_h * 0.72f * (val_mul / 0.88f)) * 0.5f);
                pvz2native::draw_baked(values[si].c_str(), false, vx, vbase,
                                       0x24 / 255.0f, 0x62 / 255.0f, 0x10 / 255.0f, s,
                                       false, 0, 0, 0, 0.25f, row_alpha, val_mul);
            }
        } else if (i == 8) {
            /* Row 8: Load custom .json level (native Settings navigation row with 42x39 yellow > arrow) */
            const std::string row8_lbl =
                custom_active ? (std::string("JSON: ") + pvz2native::g_scfg.custom_name) : std::string(S->load_json);
            const float max_w = std::max(60.0f, L.row_right[8].x - (rb.x + text_pad_x) - std::roundf(18.0f * s));
            float mul = 1.0f;
            const float rw = pvz2native::measure_baked(row8_lbl.c_str(), false, s, 1.0f);
            if (rw > max_w) mul = std::max(0.58f, max_w / rw);

            pvz2native::draw_baked(row8_lbl.c_str(), false, rb.x + text_pad_x, baseline,
                                   custom_active ? (0x24 / 255.0f) : (0x48 / 255.0f),
                                   custom_active ? (0x62 / 255.0f) : (0x3e / 255.0f),
                                   custom_active ? (0x10 / 255.0f) : 0.0f,
                                   s, false, 0, 0, 0, 0.25f, 1.0f, mul);

            const pvz2native::SbTex &ar =
                (pvz2native::g_pressed == pvz2native::kPressLoadRow) ? pvz2native::g_ui.arrow_dn : pvz2native::g_ui.arrow_up;
            pvz2native::draw_tex(ar, L.row_right[8].x, L.row_right[8].y, L.row_right[8].w, L.row_right[8].h);
        } else if (i == 9) {
            /* Row 9: Unload custom .json level with 1:1 native 42x39 red X icon (btn_exit_up/down) */
            pvz2native::draw_baked(S->clear_json, false, rb.x + text_pad_x, baseline,
                                   0x7a / 255.0f, 0x1c / 255.0f, 0x12 / 255.0f, s);
            const pvz2native::SbTex &ex =
                (pvz2native::g_pressed == pvz2native::kPressClearRow) ? pvz2native::g_ui.exit_dn : pvz2native::g_ui.exit_up;
            pvz2native::draw_tex(ex, L.row_right[9].x, L.row_right[9].y, L.row_right[9].w, L.row_right[9].h);
        }
    }

    /* Subtle top/bottom inner recessed shadow inside the 6px rim so scrolled items tuck cleanly under the frame */
    const float sh_h = std::roundf(9.0f * s);
    pvz2native::fill_vgrad(L.list_clip.x, L.list_clip.y, L.list_clip.w, sh_h, 0.22f, 0.16f, 0.04f, 0.22f, 0.0f);
    pvz2native::fill_vgrad(L.list_clip.x, L.list_clip.y + L.list_clip.h - sh_h, L.list_clip.w, sh_h,
                           0.22f, 0.16f, 0.04f, 0.0f, 0.16f);

    /* Restore panel interior scissor for scrollbar and bottom PLAY button */
    glDisable(GL_STENCIL_TEST);
    glScissor((GLint)(L.panel.x + border),
              (GLint)((float)wh - (L.panel.y + L.panel.h - border)),
              (GLsizei)(L.panel.w - border * 2.0f),
              (GLsizei)(L.panel.h - border * 2.0f));

    if (L.has_scrollbar) {
        pvz2native::draw_tex(pvz2native::g_ui.scroll_track, L.scroll_track.x, L.scroll_track.y,
                             L.scroll_track.w, L.scroll_track.h);
        pvz2native::draw_tex(pvz2native::g_ui.scroll_bar, L.scroll_bar.x, L.scroll_bar.y,
                             L.scroll_bar.w, L.scroll_bar.h);
    }

    /* 5. Native 195x77 PvZ2 purple glossy PLAY button centered in the bottom wood bar */
    const pvz2native::SbTex &play_tex =
        (pvz2native::g_pressed == pvz2native::kPressPlay) ? pvz2native::g_ui.play_dn : pvz2native::g_ui.play_up;
    pvz2native::draw_h3slice(play_tex, L.btn_play.x, L.btn_play.y, L.btn_play.w, L.btn_play.h, 40.0f);
    {
        const float mul = 0.92f;
        const float plw = pvz2native::measure_baked(S->play, false, s, mul);
        const float plx = std::roundf(L.btn_play.x + (L.btn_play.w - plw) * 0.5f);
        const float ply = std::roundf(L.btn_play.y + L.btn_play.h * 0.5f + cap_h * 0.34f * mul - 1.0f * s);
        pvz2native::draw_baked(S->play, false, plx, ply,
                               1.0f, 1.0f, 1.0f, s,
                               true, 2.0f * s, 2.0f * s, 1.5f * s, 0.45f, 1.0f, mul);
    }

    glDisable(GL_SCISSOR_TEST);

    /* Controller: the box on the row (or Play) in use, and what the other buttons do. */
    {
        constexpr int kB = 1, kY = 3; /* gamepad_icons::Icon */
        const float in = std::roundf(6.0f * s), icon = 44.0f * s;
        pvz2_gamepad_draw_prompt(kB, L.btn_close.x + 6.0f * s, L.btn_close.y + L.btn_close.h - 8.0f * s, icon);
        const int pad = pvz2_gamepad_draw_prompt(kY, L.btn_play.x + L.btn_play.w - 8.0f * s,
                                                 L.btn_play.y + L.btn_play.h - 10.0f * s, icon);
        const pvz2native::UIRect r = pvz2native::g_pad_on_play ? L.btn_play : L.row_box[pvz2native::g_selected_row];
        const bool seen = pvz2native::g_pad_on_play || (r.y >= L.list_clip.y - 2.0f &&
                                                        r.y + r.h <= L.list_clip.y + L.list_clip.h + 2.0f);
        if (pad && seen && !pvz2_gamepad_pointing())
            pvz2_gamepad_draw_focus_box(r.x + in, r.y + in, r.w - 2.0f * in, r.h - 2.0f * in, 1080.0f * s);
    }

    /* Status / error toast centered below the panel if present */
    if (!pvz2native::g_ui_status.empty()) {
        const float mul = 0.68f;
        const float stw = pvz2native::measure_baked(pvz2native::g_ui_status.c_str(), false, s, mul);
        const float stx = std::roundf(L.panel.x + (L.panel.w - stw) * 0.5f);
        const float sty = std::min((float)wh - std::roundf(14.0f * s),
                                   std::roundf(L.panel.y + L.panel.h + 42.0f * s));
        pvz2native::draw_baked(pvz2native::g_ui_status.c_str(), false, stx, sty,
                               pvz2native::g_ui_status_err ? 1.0f : 0.72f,
                               pvz2native::g_ui_status_err ? 0.50f : 1.0f,
                               pvz2native::g_ui_status_err ? 0.50f : 0.62f,
                               s, true, 2.0f * s, 2.0f * s, 1.5f * s, 0.55f, 1.0f, mul);
    }

    glMatrixMode(GL_TEXTURE);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
    glUseProgram(prev_program);
    glBindFramebuffer(GL_FRAMEBUFFER, prev_fbo);
    glViewport(prev_viewport[0], prev_viewport[1], prev_viewport[2], prev_viewport[3]);
}

namespace pvz2native {
namespace {
/* Positions measured with the window 900 high; the menu's corner buttons keep their distance to the window's
 * sides and scale with its height. Sandbox is one button step (153) left of the wrench;
 * the Jukebox follows the left corner's buttons: the cloud and, on 6.6.1 only, the news. */
constexpr float kMenuRef = 900.0f;
constexpr float kMenuBtnY = 781.0f, kMenuBtnW = 106.0f, kMenuBtnH = 78.0f;
struct MenuBtn {
    int rc, rc_pressed;
    SbTex tex, pressed;
};
MenuBtn g_menu_btns[] = {{323, 324, {}, {}}, {325, 326, {}, {}}}; /* Sandbox, Jukebox */
MenuBtn g_settings_btn = {327, 328, {}, {}}; /* over the game's Google Play button, which opens our settings */
int g_menu_btn_down = -1;
bool g_menu_btn_over = false;
float g_menu_btn_vis = 0.0f;
bool g_menu_drawn = false;    /* inside this game frame */
bool g_menu_in_frame = false; /* that way has worked since the game started */
Uint32 g_menu_seen_ms = 0;    /* last time the main menu was the screen in use */

UIRect menu_btn_rect(int button, float w, float h) {
    const float u = h / kMenuRef;
    const float left = std::strcmp(sym().version, "6.6.1") == 0 ? 375.0f : 222.0f;
    return {button == 0 ? w - 479.0f * u : left * u, kMenuBtnY * u, kMenuBtnW * u, kMenuBtnH * u};
}

/* How lit the main menu is, 0..1, from the white frames of its PLAY and wrench buttons with their dark outline
 * just outside: 0 when they are not there, less than 1 under a dialog or a fade. */
float main_menu_light(int ww, int wh) {
    const float u = (float)wh / kMenuRef, w = (float)ww;
    auto read = [&](float x, float y, int rgb[3]) {
        unsigned char p[4] = {};
        const int ix = std::max(0, std::min(ww - 1, (int)x)), iy = std::max(0, std::min(wh - 1, (int)(y * u)));
        glReadPixels(ix, wh - 1 - iy, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        for (int k = 0; k < 3; ++k) rgb[k] = p[k];
    };
    auto frame = [&](float xa, float ya, float xb, float yb, float xo, float yo) {
        int a[3], b[3], o[3];
        read(xa, ya, a);
        read(xb, yb, b);
        read(xo, yo, o);
        const int la = std::min({a[0], a[1], a[2]}), lb = std::min({b[0], b[1], b[2]});
        if (std::max({a[0], a[1], a[2]}) - la > 16 || std::max({b[0], b[1], b[2]}) - lb > 16) return 0.0f;
        const int l = std::min(la, lb);
        if (std::abs(la - lb) > 24 || std::max({o[0], o[1], o[2]}) > l / 2) return 0.0f;
        return std::min(1.0f, (float)l / 250.0f);
    };
    const float c = w * 0.5f;
    return std::max(frame(c - 103.5f * u, 820.0f, c + 104.0f * u, 820.0f, c - 108.0f * u, 820.0f),
                    frame(w - 225.5f * u, 840.0f, w - 321.0f * u, 800.0f, w - 222.0f * u, 840.0f));
}
struct MenuTile {
    MenuBtn *button;
    bool pressed;
    UIRect box;
};

/* Tiles on the bound target, `w` x `h`, tinted; `flip`: its first row is the top one. Leaves the GL state as it was. */
void draw_menu_tiles(const MenuTile *tiles, int count, float w, float h, bool flip, float r, float g, float b, float a) {
    GLint prev_program = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prev_program);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    glActiveTexture(GL_TEXTURE0);
    for (int i = 0; i < count; ++i) {
        MenuBtn &m = *tiles[i].button;
        if (!m.tex.id) m.tex = load_bmp_rc(m.rc);
        if (!m.pressed.id) m.pressed = load_bmp_rc(m.rc_pressed);
    }
    glUseProgram(0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, w, flip ? 0 : h, flip ? h : 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glMatrixMode(GL_TEXTURE);
    glPushMatrix();
    glLoadIdentity();

    /* Pressed like the menu's own buttons: same size and place, the tile's shading turned over. */
    glColor4f(r, g, b, a);
    for (int i = 0; i < count; ++i) {
        if (!tiles[i].button->tex.id || !tiles[i].button->pressed.id) continue;
        const UIRect box = tiles[i].box;
        glBindTexture(GL_TEXTURE_2D, (tiles[i].pressed ? tiles[i].button->pressed : tiles[i].button->tex).id);
        glBegin(GL_QUADS);
        glTexCoord2f(0, 0); glVertex2f(box.x, box.y);
        glTexCoord2f(1, 0); glVertex2f(box.x + box.w, box.y);
        glTexCoord2f(1, 1); glVertex2f(box.x + box.w, box.y + box.h);
        glTexCoord2f(0, 1); glVertex2f(box.x, box.y + box.h);
        glEnd();
    }

    glMatrixMode(GL_TEXTURE);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopClientAttrib();
    glPopAttrib();
    glUseProgram((GLuint)prev_program);
}

void draw_menu_buttons(float w, float h, bool flip, float r, float g, float b, float a) {
    MenuTile t[2];
    for (int i = 0; i < 2; ++i) t[i] = {&g_menu_btns[i], g_menu_btn_down == i && g_menu_btn_over, menu_btn_rect(i, w, h)};
    draw_menu_tiles(t, 2, w, h, flip, r, g, b, a);
}

/* A picture the game is painting on the main menu: 4 floats of position in the target's pixels, an RGBA colour
 * and 2 floats of texture position per corner. */
struct MenuQuad {
    float w, h, u;     /* the target, and one unit of the 900 high menu */
    float cx, cy, qw, qh;
    float tex_left;    /* 0..1 across the texture */
    unsigned char rgba[4];
};

/* Reads a draw about to be made (or just made) and tells whether it is one picture `from_right` units from the right
 * side, on the row of the menu's corner buttons. */
bool menu_corner_quad(unsigned mode, int first, int count, float from_right, MenuQuad &q) {
    if (g_menu_seen_ms == 0 || count != 6 || mode != GL_TRIANGLES) return false;
    GLint on = 0, type = 0, size = 0, stride = 0, buffer = 0;
    glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &on);
    glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_TYPE, &type);
    glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_SIZE, &size);
    glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &stride);
    glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &buffer);
    if (!on || type != GL_FLOAT || size != 4 || stride != 32 || buffer != 0) return false;
    void *at = nullptr;
    glGetVertexAttribPointerv(0, GL_VERTEX_ATTRIB_ARRAY_POINTER, &at);
    if (!at) return false;
    const unsigned char *v = (const unsigned char *)at + (std::size_t)first * (std::size_t)stride;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    q.tex_left = 1.0f;
    for (int i = 0; i < count; ++i) {
        float p[8];
        std::memcpy(p, v + i * stride, sizeof p);
        x0 = std::min(x0, p[0]), x1 = std::max(x1, p[0]);
        y0 = std::min(y0, p[1]), y1 = std::max(y1, p[1]);
        q.tex_left = std::min(q.tex_left, p[6]);
    }
    std::memcpy(q.rgba, v + 16, 4);
    GLint vp[4] = {};
    glGetIntegerv(GL_VIEWPORT, vp);
    q.w = (float)vp[2], q.h = (float)vp[3], q.u = q.h / kMenuRef;
    q.cx = (x0 + x1) * 0.5f, q.cy = (y0 + y1) * 0.5f, q.qw = x1 - x0, q.qh = y1 - y0;
    const float u = q.u;
    return std::fabs(q.cx - (q.w - from_right * u)) <= 14.0f * u && std::fabs(q.cy - 821.0f * u) <= 14.0f * u &&
           q.qw >= 60.0f * u && q.qw <= 130.0f * u && q.qh >= 60.0f * u && q.qh <= 130.0f * u;
}

bool menu_atlas_bound() {
    GLint unit = 0, tex = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
    glActiveTexture((GLenum)unit);
    return menu_banner::is_menu_atlas((std::uint32_t)tex);
}
}  // namespace
}  // namespace pvz2native

extern "C" void pvz2_sandbox_menu_frame_begin(void) {
    using namespace pvz2native;
    g_menu_drawn = false;
    if (pvz2_game_on_main_menu()) g_menu_seen_ms = SDL_GetTicks() | 1;
    /* The menu still fades out for a moment after it stops being the screen in use. */
    else if (g_menu_seen_ms != 0 && SDL_GetTicks() - g_menu_seen_ms > 2000) g_menu_seen_ms = 0;
}

/* The menu's target is painted upside down, hence the flip. */
extern "C" void pvz2_sandbox_menu_after_draw(unsigned mode, int first, int count) {
    using namespace pvz2native;
    MenuQuad q;
    if (g_menu_drawn || !menu_corner_quad(mode, first, count, 273.4f, q) || !menu_atlas_bound()) return;
    g_menu_drawn = g_menu_in_frame = true;
    draw_menu_buttons(q.w, q.h, true, q.rgba[0] / 255.0f, q.rgba[1] / 255.0f, q.rgba[2] / 255.0f, q.rgba[3] / 255.0f);
}

extern "C" int pvz2_sandbox_menu_replace_draw(unsigned mode, int first, int count) {
    using namespace pvz2native;
    MenuQuad q;
    if (!g_menu_drawn || !menu_corner_quad(mode, first, count, 123.0f, q) || menu_atlas_bound()) return 0;
    /* Its atlas keeps the released picture in the first column and the pressed one in the second. */
    const MenuTile t = {&g_settings_btn, q.tex_left > 0.2f,
                        {q.cx - kMenuBtnW * 0.5f * q.u, kMenuBtnY * q.u, kMenuBtnW * q.u, kMenuBtnH * q.u}};
    draw_menu_tiles(&t, 1, q.w, q.h, true, q.rgba[0] / 255.0f, q.rgba[1] / 255.0f, q.rgba[2] / 255.0f,
                    q.rgba[3] / 255.0f);
    return g_settings_btn.tex.id && g_settings_btn.pressed.id ? 1 : 0; /* no picture: the game keeps its own */
}

extern "C" int pvz2_sandbox_menu_button_event(const SDL_Event *e, SDL_Window *window) {
    using namespace pvz2native;
    if (!e || !window || !pvz2_game_on_main_menu() || g_menu_btn_vis < 0.9f) {
        g_menu_btn_down = -1;
        return 0;
    }
    int ww = 0, wh = 0;
    SDL_GetWindowSize(window, &ww, &wh);
    const bool left = (e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP) && e->button.button == SDL_BUTTON_LEFT;
    auto button_at = [&](int x, int y) {
        for (int i = 0; i < 2; ++i) {
            const UIRect r = menu_btn_rect(i, (float)ww, (float)wh);
            if ((float)x >= r.x && (float)x <= r.x + r.w && (float)y >= r.y && (float)y <= r.y + r.h) return i;
        }
        return -1;
    };
    const int at = left ? button_at(e->button.x, e->button.y) : -1;
    if (left && e->type == SDL_MOUSEBUTTONDOWN && at >= 0) {
        g_menu_btn_down = at;
        g_menu_btn_over = true;
        return 1;
    }
    if (g_menu_btn_down < 0) return 0;
    if (left && e->type == SDL_MOUSEBUTTONUP) {
        const int down = g_menu_btn_down;
        g_menu_btn_down = -1;
        if (at == down && down == 0) {
            pvz2_log("[sandbox] opened from the main menu");
            pvz2_sandbox_ui_open();
        } else if (at == down) {
            jukebox_screen_request_open();
        }
        return 1;
    }
    if (e->type != SDL_MOUSEMOTION) return 0;
    g_menu_btn_over = button_at(e->motion.x, e->motion.y) == g_menu_btn_down;
    return 1;
}

extern "C" void pvz2_sandbox_menu_button_draw(SDL_Window *window) {
    using namespace pvz2native;
    g_menu_btn_vis = 0.0f;
    if (!window || !pvz2_game_on_main_menu()) return;
    int ww = 0, wh = 0;
    SDL_GL_GetDrawableSize(window, &ww, &wh);
    if (ww <= 0 || wh <= 0) return;

    GLint prev_program = 0, prev_fbo = 0, prev_viewport[4]{};
    glGetIntegerv(GL_CURRENT_PROGRAM, &prev_program);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    glGetIntegerv(GL_VIEWPORT, prev_viewport);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    g_menu_btn_vis = main_menu_light(ww, wh);
    /* Only if the wrench's draw is never recognised: over the finished frame they would sit on top of a dialog, so
     * they go away under one. */
    if (!g_menu_in_frame && g_menu_btn_vis >= 0.7f) {
        glViewport(0, 0, ww, wh);
        draw_menu_buttons((float)ww, (float)wh, false, g_menu_btn_vis, g_menu_btn_vis, g_menu_btn_vis, 1.0f);
    }
    glPopAttrib();
    glUseProgram(prev_program);
    glBindFramebuffer(GL_FRAMEBUFFER, prev_fbo);
    glViewport(prev_viewport[0], prev_viewport[1], prev_viewport[2], prev_viewport[3]);
}

extern "C" void pvz2_sandbox_ui_shutdown(void) {
    pvz2native::stop_editor_server();
    pvz2native::g_sfont.unload();
    auto del = [](pvz2native::SbTex &t) {
        if (t.id) { glDeleteTextures(1, &t.id); t.id = 0; }
    };
    del(pvz2native::g_ui.panel);
    del(pvz2native::g_ui.list_bg);
    del(pvz2native::g_ui.list_mask);
    del(pvz2native::g_ui.list_item);
    del(pvz2native::g_ui.close_up);
    del(pvz2native::g_ui.close_dn);
    del(pvz2native::g_ui.arrow_up);
    del(pvz2native::g_ui.arrow_dn);
    del(pvz2native::g_ui.chk_on);
    del(pvz2native::g_ui.chk_off);
    del(pvz2native::g_ui.scroll_track);
    del(pvz2native::g_ui.scroll_bar);
    del(pvz2native::g_ui.play_up);
    del(pvz2native::g_ui.play_dn);
    del(pvz2native::g_ui.exit_up);
    del(pvz2native::g_ui.exit_dn);
    pvz2native::g_ui.loaded = false;
}
