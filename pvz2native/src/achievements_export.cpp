/* achievements_export.cpp — local achievements as a "nonsteam-achievements/1" file.
 *
 * <folder>/com.onyxdum.pvz2native.json   the game and every catalog achievement (6 languages, unlock state/time);
 *                                named like a reversed domain so no other game picks the same file name
 *                                (builds before this wrote pvz2native.json: it is removed once the new one exists)
 * <folder>/pvz2native/icons/    one PNG per achievement, taken once from the exe's own resources
 * userdata/achievement_times.txt "catalog_id<TAB>unix seconds" of unlocks seen by this port. It lives outside
 *                                the game's save: an achievement listed here stays unlocked in the file even if
 *                                the save is deleted, replaced or older (like Steam), until the game resets them.
 *
 * <folder> = $NONSTEAM_ACHIEVEMENTS_DIR, else %APPDATA%\NonSteamAchievements (Windows),
 * else $XDG_DATA_HOME/NonSteamAchievements (default ~/.local/share/NonSteamAchievements).
 * The JSON is written to a temporary file and renamed over the old one, on a worker thread.
 *
 * Global percentages: with a linked Discord account the unlocked ids are also sent to the cloud server
 * (POST <server>/achievements/v1/report); the file names the public totals (<server>/achievements/v1/
 * pvz2native.json) in "stats", which the plugin shows as Steam's "x % of players" line. */

#include <pvz2native/achievements_export.h>
#include <pvz2native/achievement_catalog.h>
#include <pvz2native/cloud_save.h>
#include <pvz2native/host_assets.h>
#include <pvz2native/log.h>

#include <SDL.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <cctype>
#include <algorithm>
#include <condition_variable>
#include <cstring>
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
    /* In an AppImage the running file sits in a mount point that changes on every start: the .AppImage is what the
     * player added to Steam. */
    if (const char *image = std::getenv("APPIMAGE"); image && image[0]) return fs::path(image);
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

/* The cloud server (Settings > Cloud save), without a trailing slash. */
std::string server_base() {
    const Pvz2CloudConfig *c = pvz2_cloud_config();
    std::string base = (c && c->nas_server_url[0]) ? c->nas_server_url : PVZ2_DEFAULT_NAS_SERVER_URL;
    while (!base.empty() && base.back() == '/') base.pop_back();
    return base;
}

bool plain(const char *s, const char *extra) {
    if (!s || !*s) return false;
    for (const char *p = s; *p; ++p)
        if (!std::isalnum((unsigned char)*p) && !std::strchr(extra, *p)) return false;
    return true;
}

/* Runs curl with these arguments (no shell); true when it exits with 0. */
bool run_curl(const std::vector<std::string> &args) {
#ifdef _WIN32
    std::string cmd = "curl.exe";
    for (const std::string &a : args) cmd += " \"" + a + "\"";
    STARTUPINFOA si{};
    PROCESS_INFORMATION pi{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    std::vector<char> buf(cmd.begin(), cmd.end());
    buf.push_back('\0');
    if (!CreateProcessA(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return false;
    DWORD code = 1;
    if (WaitForSingleObject(pi.hProcess, 30000) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 28);
    else GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return code == 0;
#else
    std::vector<char *> argv;
    argv.push_back(const_cast<char *>("curl"));
    for (const std::string &a : args) argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        execvp("curl", argv.data());
        _exit(127);
    }
    int status = 0;
    return waitpid(pid, &status, 0) >= 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

/* Sends the unlocked ids to the cloud server, as the linked Discord account (nothing without one). */
void report_unlocks(const std::vector<std::string> &unlocked) {
    const Pvz2CloudConfig *c = pvz2_cloud_config();
    if (!c || !plain(c->auth_discord_id, "") || !plain(c->auth_discord_token, "._-")) return;
    const std::string base = server_base();
    if (!plain(base.c_str(), ":/._-")) return; /* goes on curl's command line */
    std::ostringstream body;
    body << "{\"game\": \"pvz2native\", \"unlocked\": [";
    for (std::size_t i = 0; i < unlocked.size(); ++i) {
        if (i) body << ", ";
        json_str(body, unlocked[i].c_str());
    }
    body << "]}";
    std::error_code ec;
    const fs::path tmp = fs::temp_directory_path(ec) / "pvz2_achievements_report.json";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!(f << body.str())) return;
    }
    const bool ok = run_curl({"-fsS", "-m", "20", "-o", fs::path(tmp).concat(".out").string(), "-X", "POST",
                              "-H", "Content-Type: application/json",
                              "-H", std::string("X-Discord-Id: ") + c->auth_discord_id,
                              "-H", std::string("Authorization: Bearer ") + c->auth_discord_token,
                              "--data-binary", "@" + tmp.string(), base + "/achievements/v1/report"});
    fs::remove(tmp, ec);
    fs::remove(fs::path(tmp).concat(".out"), ec);
    pvz2_log("[achievements] report of %d unlocked to %s: %s", (int)unlocked.size(), base.c_str(), ok ? "ok" : "failed");
}

/* Notes every unlocked id the times file does not have yet (time 0 = unknown date), so unlocks from
 * before this file existed also outlive the save. Caller does not hold g_mtx. */
void remember(const std::vector<std::string> &unlocked) {
    std::lock_guard<std::mutex> lk(g_mtx);
    const std::map<std::string, long long> times = load_times();
    std::string add;
    for (const std::string &id : unlocked)
        if (!times.count(id) && add.find(id + "\t") == std::string::npos) add += id + "\t0\n";
    if (add.empty()) return;
    std::error_code ec;
    fs::create_directories("userdata", ec);
    std::ofstream f(kTimesPath, std::ios::app);
    f << add;
}

void write_file(const std::vector<std::string> &unlocked, bool icons) {
    remember(unlocked);
    const fs::path dir = folder();
    if (dir.empty()) return;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) return;
    if (icons) export_icons(dir / "pvz2native" / "icons");

    const std::map<std::string, long long> times = load_times();
    std::set<std::string> done(unlocked.begin(), unlocked.end());
    for (const auto &t : times) done.insert(t.first); /* unlocks stay, whatever the save says now */

    std::ostringstream o;
    o << "{\n  \"format\": \"nonsteam-achievements/1\",\n";
    o << "  \"game\": {\n    \"name\": \"Plants vs. Zombies 2\",\n";
    o << "    \"aliases\": [\"PvZ2Native\", \"PvZ2 Native\", \"Plants vs Zombies 2\"],\n";
    o << "    \"exe\": ";
    json_str(o, to_utf8(exe_path()).c_str());
    o << "\n  },\n  \"stats\": {\"url\": ";
    json_str(o, (server_base() + "/achievements/v1/pvz2native.json").c_str());
    o << "},\n  \"achievements\": [\n";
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

    const fs::path target = dir / "com.onyxdum.pvz2native.json";
    const fs::path tmp = dir / "com.onyxdum.pvz2native.json.tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return;
        f << o.str();
        if (!f) return;
    }
    fs::rename(tmp, target, ec);
    if (ec) {
        std::fprintf(stderr, "[achievements] could not write %s: %s\n", to_utf8(target).c_str(), ec.message().c_str());
        return;
    }
    fs::remove(dir / "pvz2native.json", ec); /* the old name, from earlier builds: would compete for the same game */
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
        std::vector<std::string> all = unlocked;
        for (const auto &t : load_times())
            for (int i = 0; i < kAchievementCount; ++i)
                if (t.first == kAchievements[i].id && std::find(all.begin(), all.end(), t.first) == all.end()) {
                    all.push_back(t.first);
                    break;
                }
        report_unlocks(all);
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

void reset_local() {
    std::lock_guard<std::mutex> lk(g_mtx);
    std::error_code ec;
    fs::remove(kTimesPath, ec);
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
