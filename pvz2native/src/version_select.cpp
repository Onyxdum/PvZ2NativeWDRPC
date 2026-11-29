/* version_select.cpp -- one install holding several game versions (see version_select.h). */

#include <pvz2native/version_select.h>
#include <pvz2native/host_assets.h>
#include <pvz2native/host_paths.h>
#include <pvz2native/log.h>

#include <SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#else
#include <limits.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {

std::string g_root;        /* data folder, trailing '/' */
std::string g_active;      /* "" = legacy layout */
std::string g_active_dir;  /* absolute, trailing '/' */
std::string g_staging;
std::vector<std::string> g_found;
bool g_picker_pending = false;
bool g_remember = true;

fs::path u8(const std::string &s) {
#if defined(__cpp_char8_t)
    return fs::path(std::u8string(s.begin(), s.end()));
#else
    return fs::u8path(s);
#endif
}

std::string from_path(const fs::path &p) {
#if defined(__cpp_char8_t)
    const std::u8string s = p.generic_u8string();
    return std::string(s.begin(), s.end());
#else
    return p.generic_u8string();
#endif
}

std::string lower(std::string s) {
    for (char &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string trim(const std::string &s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

bool non_empty_file(const fs::path &p) {
    std::error_code ec;
    return fs::is_regular_file(p, ec) && fs::file_size(p, ec) > 0;
}

std::string ini_path() { return g_root + "config.ini"; }

/* --- config.ini line editing (the file is rewritten in place, comments kept) --- */

std::vector<std::string> read_lines(const std::string &path) {
    std::vector<std::string> lines;
    if (std::FILE *f = std::fopen(path.c_str(), "rb")) {
        char buf[1024];
        while (std::fgets(buf, sizeof(buf), f)) lines.push_back(buf);
        std::fclose(f);
    }
    return lines;
}

bool write_lines(const std::string &path, const std::vector<std::string> &lines) {
    const std::string tmp = path + ".tmp";
    std::FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    for (const auto &l : lines) std::fputs(l.c_str(), f);
    const bool ok = std::fclose(f) == 0;
    std::error_code ec;
    if (ok) fs::rename(u8(tmp), u8(path), ec);
    return ok && !ec;
}

std::string section_of(const std::string &line) {
    const std::string t = trim(line);
    if (t.size() >= 2 && t.front() == '[' && t.back() == ']') return lower(trim(t.substr(1, t.size() - 2)));
    return std::string();
}

/* Value of an active `key = value` line in [section]; empty when absent. */
std::string ini_get(const std::vector<std::string> &lines, const std::string &section, const std::string &key) {
    std::string cur;
    for (const auto &l : lines) {
        const std::string s = section_of(l);
        if (!s.empty()) { cur = s; continue; }
        if (cur != section) continue;
        const std::string t = trim(l);
        if (t.empty() || t[0] == ';' || t[0] == '#') continue;
        const std::size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        if (lower(trim(t.substr(0, eq))) == key) return trim(t.substr(eq + 1));
    }
    return std::string();
}

void ini_set(std::vector<std::string> &lines, const std::string &section, const std::string &key,
             const std::string &value) {
    const std::string new_line = key + " = " + value + "\n";
    std::string cur;
    std::size_t sect_end = std::string::npos;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string s = section_of(lines[i]);
        if (!s.empty()) { cur = s; if (cur == section) sect_end = i + 1; continue; }
        if (cur != section) continue;
        const std::string t = trim(lines[i]);
        if (!t.empty()) sect_end = i + 1;
        if (t.empty() || t[0] == ';' || t[0] == '#') continue;
        const std::size_t eq = t.find('=');
        if (eq != std::string::npos && lower(trim(t.substr(0, eq))) == key) {
            lines[i] = new_line;
            return;
        }
    }
    if (sect_end != std::string::npos) {
        lines.insert(lines.begin() + (std::ptrdiff_t)sect_end, new_line);
        return;
    }
    if (!lines.empty() && !lines.back().empty() && lines.back().back() != '\n') lines.back() += "\n";
    if (!lines.empty() && trim(lines.back()).size() > 0) lines.push_back("\n");
    lines.push_back("[" + section + "]\n");
    lines.push_back(new_line);
}

/* Turns an active `key = ...` in [section] into a comment with a note. */
void ini_comment_out(std::vector<std::string> &lines, const std::string &section, const std::string &key,
                     const std::string &note) {
    std::string cur;
    for (auto &l : lines) {
        const std::string s = section_of(l);
        if (!s.empty()) { cur = s; continue; }
        if (cur != section) continue;
        const std::string t = trim(l);
        if (t.empty() || t[0] == ';' || t[0] == '#') continue;
        const std::size_t eq = t.find('=');
        if (eq != std::string::npos && lower(trim(t.substr(0, eq))) == key) l = "; " + t + "   ; " + note + "\n";
    }
}

/* --- detection ---------------------------------------------------------------- */

std::string detect_so(const fs::path &so) {
    /* 6.6.1 links libNimble.so (4.5.2 does not); the name sits in the dynamic string table. */
    std::error_code ec;
    if (non_empty_file(so.parent_path() / "libNimble.so")) return "6.6.1";
    std::FILE *f = nullptr;
#ifdef _WIN32
    f = _wfopen(so.wstring().c_str(), L"rb");
#else
    f = std::fopen(so.string().c_str(), "rb");
#endif
    if (!f) return "4.5.2";
    static const char kNeedle[] = "libNimble.so";
    const std::size_t nlen = sizeof(kNeedle) - 1;
    std::vector<char> buf(1 << 20);
    std::string carry;
    bool hit = false;
    std::size_t n;
    while (!hit && (n = std::fread(buf.data(), 1, buf.size(), f)) > 0) {
        std::string chunk = carry + std::string(buf.data(), n);
        if (chunk.find(kNeedle) != std::string::npos) hit = true;
        carry = chunk.size() > nlen ? chunk.substr(chunk.size() - nlen) : chunk;
    }
    std::fclose(f);
    return hit ? "6.6.1" : "4.5.2";
}

fs::path version_folder(const std::string &ver) { return u8(g_root) / "versions" / u8(ver); }

void scan_versions() {
    g_found.clear();
    std::error_code ec;
    const fs::path vroot = u8(g_root) / "versions";
    if (!fs::is_directory(vroot, ec)) return;
    for (const auto &e : fs::directory_iterator(vroot, ec)) {
        if (!e.is_directory(ec)) continue;
        const std::string name = from_path(e.path().filename());
        if (name.empty() || name[0] == '_' || name[0] == '.') continue;
        if (!non_empty_file(e.path() / "libPVZ2.so")) continue;
        g_found.push_back(name);
    }
    std::sort(g_found.begin(), g_found.end());
}

bool is_found(const std::string &v) { return std::find(g_found.begin(), g_found.end(), v) != g_found.end(); }

/* --- migration of an older single-version install -------------------------------- */

fs::path resolve_root_rel(const std::string &v) {
    if (v.empty()) return fs::path();
    fs::path p = u8(v);
    return p.is_absolute() ? p : u8(g_root) / p;
}

bool copy_tree(const fs::path &from, const fs::path &to) {
    std::error_code ec;
    if (fs::is_directory(from, ec)) {
        fs::create_directories(to, ec);
        fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    } else {
        fs::create_directories(to.parent_path(), ec);
        fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    }
    if (ec) pvz2_log("[versions] backup of %s failed: %s", from_path(from).c_str(), ec.message().c_str());
    return !ec;
}

/* Per-version settings copied into [v<ver>] when an install is migrated, so the version keeps them
 * even after the shared values change for another version. Must match kPerVersionKeys in config.cpp. */
const char *const kCopyKeys[][2] = {
    {"game", "package_name"},       {"game", "difficulty"},   {"game", "difficulty_minigames"},
    {"game", "battlez_live"},       {"game", "emulate_iap"},  {"video", "fps_limit"},
    {"runtime", "use_cdn"},         {"runtime", "rewrite_cdn"}, {"runtime", "force_date"},
    {"runtime", "allow_repeat_quests"},
};

void migrate_legacy() {
    std::vector<std::string> lines = read_lines(ini_path());
    const fs::path root = u8(g_root);
    std::error_code ec;

    /* Where the legacy files are: [paths] in config.ini, else the defaults main used to look at. */
    fs::path so = resolve_root_rel(ini_get(lines, "paths", "so"));
    if (!non_empty_file(so)) so = root / "libPVZ2.so";
    if (!non_empty_file(so)) so = root / "lib" / "libPVZ2.so";
    if (!non_empty_file(so)) return; /* nothing at the top: nothing to migrate */

    fs::path obb = resolve_root_rel(ini_get(lines, "paths", "obb"));
    if (!non_empty_file(obb)) obb = root / "data.obb";
    if (!non_empty_file(obb)) obb = root / "lib" / "main.147.com.ea.game.pvz2_row.obb";
    if (!non_empty_file(obb)) {
        obb.clear();
        for (const fs::path &d : {so.parent_path(), root, root / "lib"}) {
            for (const auto &e : fs::directory_iterator(d, ec)) {
                if (e.is_regular_file(ec) && lower(from_path(e.path().extension())) == ".obb") {
                    obb = e.path();
                    break;
                }
            }
            if (!obb.empty()) break;
        }
    }
    if (obb.empty()) {
        pvz2_log("[versions] %s has no .obb next to it: not moved into versions/", from_path(so).c_str());
        return;
    }

    fs::path nimble = so.parent_path() / "libNimble.so";
    if (!non_empty_file(nimble)) nimble = root / "libNimble.so";
    if (!non_empty_file(nimble)) nimble.clear();

    const std::string ver = detect_so(so);
    const fs::path dest = version_folder(ver);
    if (non_empty_file(dest / "libPVZ2.so")) {
        pvz2_log("[versions] versions/%s already exists: the %s files at the top are left where they are",
                 ver.c_str(), from_path(so).c_str());
        return;
    }

    /* Save folder: [paths] save, else save/ when it holds prefs.dat, else the top folder itself. */
    fs::path save = resolve_root_rel(ini_get(lines, "paths", "save"));
    if (save.empty()) save = fs::exists(root / "save" / "prefs.dat", ec) ? root / "save" : root;
    const bool save_is_root = fs::equivalent(save, root, ec);

    /* 1. Backup of everything that is a save, before anything moves. */
    char stamp[32];
    const std::time_t now = std::time(nullptr);
    std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", std::localtime(&now));
    const fs::path backup = root / "pvz2_migration_backup" / (ver + "_" + stamp);
    bool ok = true;
    if (fs::is_directory(root / "userdata", ec)) ok = ok && copy_tree(root / "userdata", backup / "userdata");
    if (save_is_root) {
        if (fs::is_regular_file(root / "prefs.dat", ec)) ok = ok && copy_tree(root / "prefs.dat", backup / "prefs.dat");
    } else if (fs::is_directory(save, ec)) {
        ok = ok && copy_tree(save, backup / from_path(save.filename()));
    }
    if (fs::is_directory(root / "cloud_backups", ec)) ok = ok && copy_tree(root / "cloud_backups", backup / "cloud_backups");
    if (fs::is_regular_file(root / "config.ini", ec)) ok = ok && copy_tree(root / "config.ini", backup / "config.ini");
    if (!ok) {
        pvz2_log("[versions] the backup could not be made: the install is left as it is");
        return;
    }

    /* 2. Move. Every move is undone if one fails. */
    fs::create_directories(dest, ec);
    std::vector<std::pair<fs::path, fs::path>> moved;
    auto move = [&](const fs::path &from, const fs::path &to) {
        std::error_code e;
        if (from.empty() || !fs::exists(from, e)) return true;
        fs::create_directories(to.parent_path(), e);
        fs::rename(from, to, e);
        if (e) {
            pvz2_log("[versions] could not move %s -> %s: %s", from_path(from).c_str(), from_path(to).c_str(),
                     e.message().c_str());
            return false;
        }
        moved.push_back({from, to});
        return true;
    };
    ok = move(so, dest / "libPVZ2.so") && move(obb, dest / "data.obb") &&
         (nimble.empty() || move(nimble, dest / "libNimble.so")) && move(root / "userdata", dest / "userdata");
    if (ok) {
        if (save_is_root) ok = move(root / "prefs.dat", dest / "prefs.dat");
        else ok = move(save, dest / "save");
    }
    if (ok) ok = move(root / "cloud_backups", dest / "cloud_backups");
    if (ok) {
        /* Engine metrics files written next to the save; harmless if missing. */
        move(root / "MetricsCache", dest / "MetricsCache");
        move(root / "MetricsReports", dest / "MetricsReports");
    }
    if (!ok) {
        for (auto it = moved.rbegin(); it != moved.rend(); ++it) {
            std::error_code e;
            fs::rename(it->second, it->first, e);
        }
        pvz2_log("[versions] migration undone; backup kept in %s", from_path(backup).c_str());
        return;
    }
    fs::remove(root / "lib", ec); /* only removed when empty */

    /* 3. config.ini: the old [paths] point at files that moved; the version keeps its game settings. */
    const std::string vsec = "v" + ver;
    for (const char *k : {"so", "obb", "save"})
        ini_comment_out(lines, "paths", k, "moved to versions/" + ver + "/");
    for (const auto &kv : kCopyKeys) {
        const std::string v = ini_get(lines, kv[0], kv[1]);
        if (!v.empty() && ini_get(lines, vsec, std::string(kv[0]) + "." + kv[1]).empty())
            ini_set(lines, vsec, std::string(kv[0]) + "." + kv[1], v);
    }
    ini_set(lines, vsec, "game.product_version_string", ver);
    ini_set(lines, "launcher", "version", ver);
    if (!write_lines(ini_path(), lines)) pvz2_log("[versions] config.ini could not be updated");

    pvz2_log("[versions] moved the %s install into versions/%s/ (backup of the saves in %s)", ver.c_str(),
             ver.c_str(), from_path(backup).c_str());
}

bool shift_held() {
#ifdef _WIN32
    return (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
#else
    SDL_PumpEvents();
    return (SDL_GetModState() & KMOD_SHIFT) != 0;
#endif
}

bool enter_folder(const std::string &ver) {
    std::error_code ec;
    const fs::path dir = version_folder(ver);
    fs::current_path(dir, ec);
    if (ec) {
        pvz2_log("[versions] cannot enter %s: %s", from_path(dir).c_str(), ec.message().c_str());
        return false;
    }
    g_active = ver;
    g_active_dir = from_path(dir);
    if (!g_active_dir.empty() && g_active_dir.back() != '/') g_active_dir.push_back('/');
    return true;
}

}  // namespace

extern "C" {

int pvz2_versions_prepare(int argc, char **argv) {
    if (char *b = pvz2_host_data_path()) {
        g_root = b;
        SDL_free(b);
    }
    for (char &c : g_root) if (c == '\\') c = '/';
    if (!g_root.empty() && g_root.back() != '/') g_root.push_back('/');
    g_staging = g_root + "versions/_new/";

    bool force_pick = false;
    std::string forced;
    for (int i = 1; i < argc; ++i) {
        if (!argv[i]) continue;
        if (std::strcmp(argv[i], "--pick-version") == 0) force_pick = true;
        else if (std::strncmp(argv[i], "--boot-version=", 15) == 0) forced = argv[i] + 15;
    }

    migrate_legacy();
    scan_versions();
    if (g_found.empty()) {
        pvz2_log("[versions] no versions/ folder: single-version layout");
        return 1;
    }

    const std::vector<std::string> lines = read_lines(ini_path());
    const std::string remembered = ini_get(lines, "launcher", "version");
    const std::string rem = lower(ini_get(lines, "launcher", "remember"));
    g_remember = !(rem == "0" || rem == "false" || rem == "no" || rem == "off");

    std::string pick;
    if (!forced.empty() && is_found(forced)) pick = forced;
    else if (is_found(remembered)) pick = remembered;
    else pick = g_found.back();

    g_picker_pending = forced.empty() &&
                       (force_pick || (g_found.size() > 1 && (!g_remember || !is_found(remembered) || shift_held())));
    if (!enter_folder(pick)) return 1;
    pvz2_log("[versions] %zu installed; %s %s", g_found.size(), pick.c_str(),
             g_picker_pending ? "(picker pending)" : "selected");
    return 1;
}

const char *pvz2_version_active(void) { return g_active.c_str(); }
const char *pvz2_version_dir(void) { return g_active_dir.c_str(); }
int pvz2_version_count(void) { return (int)g_found.size(); }
const char *pvz2_version_at(int i) { return (i >= 0 && i < (int)g_found.size()) ? g_found[(std::size_t)i].c_str() : ""; }
int pvz2_version_picker_pending(void) { return g_picker_pending ? 1 : 0; }
int pvz2_version_remember(void) { return g_remember ? 1 : 0; }

int pvz2_version_activate(const char *ver, int remember) {
    if (!ver || !is_found(ver)) return 0;
    if (!enter_folder(ver)) return 0;
    g_picker_pending = false;
    g_remember = remember != 0;
    std::vector<std::string> lines = read_lines(ini_path());
    ini_set(lines, "launcher", "version", ver);
    ini_set(lines, "launcher", "remember", remember ? "1" : "0");
    write_lines(ini_path(), lines);
    pvz2_log("[versions] booting %s%s", ver, remember ? " (remembered)" : "");
    return 1;
}

const char *pvz2_version_staging_dir(void) {
    std::error_code ec;
    fs::remove_all(u8(g_staging), ec);
    fs::create_directories(u8(g_staging), ec);
    return g_staging.c_str();
}

int pvz2_version_commit_staging(char *out_ver, int out_cap) {
    const fs::path st = u8(g_staging);
    if (!non_empty_file(st / "libPVZ2.so") || !non_empty_file(st / "data.obb")) return 0;
    const std::string ver = detect_so(st / "libPVZ2.so");
    if (out_ver && out_cap > 0) std::snprintf(out_ver, (std::size_t)out_cap, "%s", ver.c_str());
    std::error_code ec;
    const fs::path dest = version_folder(ver);
    if (non_empty_file(dest / "libPVZ2.so")) {
        pvz2_log("[versions] %s is already installed; the new files are discarded", ver.c_str());
        fs::remove_all(st, ec);
        return 0;
    }
    fs::create_directories(dest, ec);
    for (const auto &e : fs::directory_iterator(st, ec)) {
        std::error_code e2;
        fs::rename(e.path(), dest / e.path().filename(), e2);
        if (e2) {
            pvz2_log("[versions] could not move %s: %s", from_path(e.path()).c_str(), e2.message().c_str());
            return 0;
        }
    }
    fs::remove_all(st, ec);
    scan_versions();
    pvz2_log("[versions] installed %s in versions/%s/", ver.c_str(), ver.c_str());
    return is_found(ver) ? 1 : 0;
}

void pvz2_version_set_key(const char *ver, const char *key, const char *value) {
    if (!ver || !key || !value) return;
    std::vector<std::string> lines = read_lines(ini_path());
    ini_set(lines, std::string("v") + ver, lower(key), value);
    write_lines(ini_path(), lines);
}

const char *pvz2_version_detect_so(const char *so_path) {
    static std::string s;
    s = detect_so(u8(so_path ? so_path : ""));
    return s.c_str();
}

void pvz2_version_relaunch_to_picker(void) {
#ifdef _WIN32
    wchar_t exe_path[MAX_PATH];
    GetModuleFileNameW(NULL, exe_path, MAX_PATH);
    std::wstring dir = exe_path;
    const std::size_t slash = dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos) dir.resize(slash);
    ShellExecuteW(NULL, L"open", exe_path, L"--pick-version", dir.c_str(), SW_SHOWNORMAL);
#else
    char exe_path[PATH_MAX];
    const ssize_t n = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);
    if (n > 0) {
        exe_path[n] = '\0';
        if (fork() == 0) {
            execl(exe_path, exe_path, "--pick-version", (char *)NULL);
            _exit(127);
        }
    }
#endif
    pvz2_host_pre_sdl_quit();
    SDL_Quit();
    std::exit(0);
}

}  // extern "C"
