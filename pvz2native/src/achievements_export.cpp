/* achievements_export.cpp — local achievements as a "nonsteam-achievements/1" file.
 *
 * <folder>/pvz2native.json      the game and every catalog achievement (6 languages, unlock state/time)
 * <folder>/pvz2native/icons/    one PNG per achievement, taken once from the exe's own resources
 * userdata/achievement_times.txt "catalog_id<TAB>unix seconds" of unlocks seen by this port
 *
 * <folder> = $NONSTEAM_ACHIEVEMENTS_DIR, else %APPDATA%\NonSteamAchievements (Windows),
 * else $XDG_DATA_HOME/NonSteamAchievements (default ~/.local/share/NonSteamAchievements).
 * The JSON is written to a temporary file and renamed over the old one, on a worker thread. */

#include <pvz2native/achievements_export.h>
#include <pvz2native/achievement_catalog.h>
#include <pvz2native/host_assets.h>

#include <SDL.h>

#ifdef _WIN32
#include <windows.h>
#endif

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

extern "C" void apply_magenta_colorkey(SDL_Surface *surface);

namespace fs = std::filesystem;
using namespace pvz2native::achievements;

namespace pvz2native {
namespace achievements_export {
namespace {

const char *kTimesPath = "userdata/achievement_times.txt";
const char *kLangKeys[kLangCount] = {"de", "en", "es", "fr", "it", "pt"};

std::mutex g_mtx;
std::condition_variable g_cv;
bool g_pending = false;
bool g_worker = false;
std::vector<std::string> g_unlocked;
bool g_icons_done = false;

std::string to_utf8(const fs::path &p) {
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

fs::path from_env(const char *name) {
#ifdef _WIN32
    wchar_t buf[32768];
    wchar_t wname[64];
    std::mbstowcs(wname, name, 63);
    const DWORD n = GetEnvironmentVariableW(wname, buf, 32768);
    if (n == 0 || n >= 32768) return {};
    return fs::path(std::wstring(buf, n));
#else
    const char *v = std::getenv(name);
    return (v && v[0]) ? fs::path(v) : fs::path();
#endif
}

fs::path folder() {
    fs::path p = from_env("NONSTEAM_ACHIEVEMENTS_DIR");
    if (!p.empty()) return p;
#ifdef _WIN32
    p = from_env("APPDATA");
    if (!p.empty()) return p / "NonSteamAchievements";
#endif
    p = from_env("XDG_DATA_HOME");
    if (p.empty()) {
        const fs::path home = from_env("HOME");
        if (home.empty()) return {};
        p = home / ".local" / "share";
    }
    return p / "NonSteamAchievements";
}

fs::path exe_path() {
#ifdef _WIN32
    wchar_t buf[32768];
    const DWORD n = GetModuleFileNameW(nullptr, buf, 32768);
    return (n > 0 && n < 32768) ? fs::path(std::wstring(buf, n)) : fs::path();
#else
    std::error_code ec;
    fs::path p = fs::read_symlink("/proc/self/exe", ec);
    return ec ? fs::path() : p;
#endif
}

std::map<std::string, long long> load_times() {
    std::map<std::string, long long> out;
    std::ifstream in(kTimesPath);
    std::string line;
    while (std::getline(in, line)) {
        const std::size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        out[line.substr(0, tab)] = std::atoll(line.c_str() + tab + 1);
    }
    return out;
}

void json_str(std::ostringstream &o, const char *s) {
    o << '"';
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(s ? s : ""); *p; ++p) {
        switch (*p) {
        case '"': o << "\\\""; break;
        case '\\': o << "\\\\"; break;
        case '\n': o << "\\n"; break;
        case '\r': o << "\\r"; break;
        case '\t': o << "\\t"; break;
        default:
            if (*p < 0x20) {
                char b[8];
                std::snprintf(b, sizeof(b), "\\u%04x", *p);
                o << b;
            } else {
                o << static_cast<char>(*p);
            }
        }
    }
    o << '"';
}

void json_langs(std::ostringstream &o, const char *const *texts) {
    o << '{';
    for (int l = 0; l < kLangCount; ++l) {
        if (l) o << ", ";
        o << '"' << kLangKeys[l] << "\": ";
        json_str(o, texts[l]);
    }
    o << '}';
}

/* The achievement icons live in the exe's resources as BMPs with a magenta key; write PNGs. */
bool write_icon(int rc_id, const fs::path &out) {
    int bytes = 0;
    void *buf = nullptr;
#ifdef _WIN32
    HMODULE self = GetModuleHandle(NULL);
    HRSRC res = FindResourceA(self, MAKEINTRESOURCEA(rc_id), RT_RCDATA);
    HGLOBAL h = res ? LoadResource(self, res) : nullptr;
    const void *ptr = h ? LockResource(h) : nullptr;
    bytes = res ? static_cast<int>(SizeofResource(self, res)) : 0;
    if (!ptr || bytes <= 0) return false;
    SDL_RWops *rw = SDL_RWFromConstMem(ptr, bytes);
#else
    buf = pvz2_load_asset_bytes(rc_id, &bytes);
    if (!buf || bytes <= 0) { if (buf) SDL_free(buf); return false; }
    SDL_RWops *rw = SDL_RWFromConstMem(buf, bytes);
#endif
    SDL_Surface *bmp = rw ? SDL_LoadBMP_RW(rw, 1) : nullptr;
    if (buf) SDL_free(buf);
    if (!bmp) return false;
    SDL_Surface *s = SDL_ConvertSurfaceFormat(bmp, SDL_PIXELFORMAT_RGBA32, 0);
    SDL_FreeSurface(bmp);
    if (!s) return false;
    apply_magenta_colorkey(s);
    const fs::path tmp = fs::path(out).concat(".tmp");
    const int ok = stbi_write_png(to_utf8(tmp).c_str(), s->w, s->h, 4, s->pixels, s->pitch);
    SDL_FreeSurface(s);
    std::error_code ec;
    if (ok) fs::rename(tmp, out, ec);
    return ok && !ec;
}

void export_icons(const fs::path &dir) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    int written = 0;
    for (int i = 0; i < kAchievementCount; ++i) {
        const fs::path p = dir / (std::string(kAchievements[i].id) + ".png");
        if (fs::exists(p, ec)) continue;
        if (write_icon(kAchievements[i].icon_rc_id, p)) ++written;
    }
    if (written) std::fprintf(stderr, "[achievements] exported %d icon(s) to %s\n", written, to_utf8(dir).c_str());
}

void write_file(const std::vector<std::string> &unlocked, bool icons) {
    const fs::path dir = folder();
    if (dir.empty()) return;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) return;
    if (icons) export_icons(dir / "pvz2native" / "icons");

    const std::set<std::string> done(unlocked.begin(), unlocked.end());
    const std::map<std::string, long long> times = load_times();

    std::ostringstream o;
    o << "{\n  \"format\": \"nonsteam-achievements/1\",\n";
    o << "  \"game\": {\n    \"name\": \"Plants vs. Zombies 2\",\n";
    o << "    \"aliases\": [\"PvZ2Native\", \"PvZ2 Native\", \"Plants vs Zombies 2\"],\n";
    o << "    \"exe\": ";
    json_str(o, to_utf8(exe_path()).c_str());
    o << "\n  },\n  \"achievements\": [\n";
    for (int i = 0; i < kAchievementCount; ++i) {
        const AchievementDef &a = kAchievements[i];
        const bool is_done = done.count(a.id) != 0;
        o << "    {\"id\": ";
        json_str(o, a.id);
        o << ", \"name\": ";
        json_langs(o, a.title);
        o << ", \"description\": ";
        json_langs(o, a.desc);
        o << ", \"icon\": \"pvz2native/icons/" << a.id << ".png\"";
        o << ", \"unlocked\": " << (is_done ? "true" : "false");
        const auto t = times.find(a.id);
        if (is_done && t != times.end() && t->second > 0) o << ", \"unlocked_at\": " << t->second;
        o << '}' << (i + 1 < kAchievementCount ? "," : "") << '\n';
    }
    o << "  ]\n}\n";

    const fs::path target = dir / "pvz2native.json";
    const fs::path tmp = dir / "pvz2native.json.tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return;
        f << o.str();
        if (!f) return;
    }
    fs::rename(tmp, target, ec);
    if (ec) std::fprintf(stderr, "[achievements] could not write %s: %s\n", to_utf8(target).c_str(), ec.message().c_str());
}

void worker() {
    std::unique_lock<std::mutex> lk(g_mtx);
    while (g_pending) {
        g_pending = false;
        const std::vector<std::string> unlocked = g_unlocked;
        const bool icons = !g_icons_done;
        g_icons_done = true;
        lk.unlock();
        write_file(unlocked, icons);
        lk.lock();
    }
    g_worker = false;
}

}  // namespace

void record_unlock(const char *catalog_id) {
    if (!catalog_id || !catalog_id[0]) return;
    std::lock_guard<std::mutex> lk(g_mtx);
    const std::map<std::string, long long> times = load_times();
    if (times.count(catalog_id)) return;
    std::error_code ec;
    fs::create_directories("userdata", ec);
    std::ofstream f(kTimesPath, std::ios::app);
    f << catalog_id << '\t' << static_cast<long long>(std::time(nullptr)) << '\n';
}

void request(const std::vector<std::string> &unlocked_catalog_ids) {
    std::lock_guard<std::mutex> lk(g_mtx);
    g_unlocked = unlocked_catalog_ids;
    g_pending = true;
    if (!g_worker) {
        g_worker = true;
        std::thread(worker).detach();
    }
}

}  // namespace achievements_export
}  // namespace pvz2native
