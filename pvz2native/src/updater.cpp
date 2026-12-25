#include <pvz2native/updater.h>
#include <pvz2native/achievements.h>
#include <pvz2native/config.h>
#include <pvz2native/config_screen.h>
#include <pvz2native/credits_screen.h>
#include <pvz2native/friends_screen.h>
#include <pvz2native/jukebox_screen.h>
#include <pvz2native/game/sandbox.h>
#include <pvz2native/host_assets.h>
#include <pvz2native/host_paths.h>
#include <pvz2native/input/input_queue.h>
#include <pvz2native/log.h>

#include "updater_install.h"

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <wininet.h>
#else
#include <signal.h>
#include <sys/prctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

/* In-game updater, the same on Windows and Linux.
 *
 * At startup a worker thread reads the latest GitHub release (or the feed named by the
 * PVZ2_UPDATE_FEED environment variable: an http(s) URL, a file:// URL or a plain path to a
 * release JSON -- used to test an update without publishing one). When the release is newer
 * than this build and the player has not skipped it, the settings panel offers it on the main
 * menu, with its notes (the setup wizard's look: config_screen.cpp draws pvz2_updater_get_view).
 * Update downloads the right zip in the background with a progress bar, checks its size and
 * SHA-256 and unzips it into <game>/.pvz2_update. It is installed when the game closes
 * (updater_install.cpp: backup, merge of the presence rules, rollback), which then opens again. */

namespace {

const char *kApiUrl = "https://api.github.com/repos/Onyxdum/PvZ2NativeWDRPC/releases/latest";
const char *kReleasesPage = "https://github.com/Onyxdum/PvZ2NativeWDRPC/releases/latest";

/* --- Minimal JSON reader (the release JSON only) ---------------------------------- */

struct Json {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool b = false;
    double num = 0.0;
    std::string str;
    std::vector<Json> arr;
    std::vector<std::pair<std::string, Json>> obj;

    const Json *get(const char *key) const {
        if (type != Object) return nullptr;
        for (const auto &kv : obj)
            if (kv.first == key) return &kv.second;
        return nullptr;
    }
    std::string get_str(const char *key) const {
        const Json *v = get(key);
        return (v && v->type == String) ? v->str : std::string();
    }
    bool get_bool(const char *key) const {
        const Json *v = get(key);
        return v && v->type == Bool && v->b;
    }
    long long get_int(const char *key) const {
        const Json *v = get(key);
        return (v && v->type == Number) ? (long long)v->num : 0;
    }
};

struct JsonParser {
    const char *p;
    const char *end;
    int depth = 0;

    void ws() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p;
    }

    static void put_utf8(std::string &out, unsigned cp) {
        if (cp < 0x80) {
            out.push_back((char)cp);
        } else if (cp < 0x800) {
            out.push_back((char)(0xC0 | (cp >> 6)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back((char)(0xE0 | (cp >> 12)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        } else {
            out.push_back((char)(0xF0 | (cp >> 18)));
            out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        }
    }

    bool hex4(unsigned &out) {
        if (end - p < 4) return false;
        out = 0;
        for (int i = 0; i < 4; ++i) {
            char c = *p++;
            out <<= 4;
            if (c >= '0' && c <= '9') out |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') out |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') out |= (unsigned)(c - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool string(std::string &out) {
        if (p >= end || *p != '"') return false;
        ++p;
        while (p < end) {
            char c = *p++;
            if (c == '"') return true;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (p >= end) return false;
            char e = *p++;
            switch (e) {
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'u': {
                unsigned cp = 0;
                if (!hex4(cp)) return false;
                if (cp >= 0xD800 && cp < 0xDC00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                    p += 2;
                    unsigned lo = 0;
                    if (!hex4(lo)) return false;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                put_utf8(out, cp);
                break;
            }
            default: out.push_back(e); break;
            }
        }
        return false;
    }

    bool value(Json &v) {
        if (++depth > 64) return false;
        ws();
        if (p >= end) return false;
        bool ok = true;
        if (*p == '{') {
            v.type = Json::Object;
            ++p;
            ws();
            if (p < end && *p == '}') {
                ++p;
            } else {
                for (;;) {
                    ws();
                    std::string key;
                    if (!string(key)) { ok = false; break; }
                    ws();
                    if (p >= end || *p != ':') { ok = false; break; }
                    ++p;
                    v.obj.emplace_back(std::move(key), Json());
                    if (!value(v.obj.back().second)) { ok = false; break; }
                    ws();
                    if (p < end && *p == ',') { ++p; continue; }
                    if (p < end && *p == '}') { ++p; break; }
                    ok = false;
                    break;
                }
            }
        } else if (*p == '[') {
            v.type = Json::Array;
            ++p;
            ws();
            if (p < end && *p == ']') {
                ++p;
            } else {
                for (;;) {
                    v.arr.emplace_back();
                    if (!value(v.arr.back())) { ok = false; break; }
                    ws();
                    if (p < end && *p == ',') { ++p; continue; }
                    if (p < end && *p == ']') { ++p; break; }
                    ok = false;
                    break;
                }
            }
        } else if (*p == '"') {
            v.type = Json::String;
            ok = string(v.str);
        } else if (end - p >= 4 && !strncmp(p, "true", 4)) {
            v.type = Json::Bool; v.b = true; p += 4;
        } else if (end - p >= 5 && !strncmp(p, "false", 5)) {
            v.type = Json::Bool; v.b = false; p += 5;
        } else if (end - p >= 4 && !strncmp(p, "null", 4)) {
            v.type = Json::Null; p += 4;
        } else {
            std::string num;
            while (p < end && (strchr("+-.eE", *p) || (*p >= '0' && *p <= '9'))) num.push_back(*p++);
            if (num.empty()) {
                ok = false;
            } else {
                v.type = Json::Number;
                v.num = strtod(num.c_str(), nullptr);
            }
        }
        --depth;
        return ok;
    }
};

bool parse_json(const std::string &text, Json &out) {
    JsonParser jp{text.data(), text.data() + text.size()};
    return jp.value(out);
}

/* --- Versions --------------------------------------------------------------------- */

struct Version {
    int part[4] = {0, 0, 0, 0};
    bool valid = false;
    bool prerelease = false; /* "v1.7.0-beta1" sorts before "v1.7.0" */
};

Version parse_version(const std::string &s) {
    Version v;
    size_t i = s.find_first_of("0123456789");
    if (i == std::string::npos) return v;
    v.valid = true;
    for (int k = 0; k < 4 && i < s.size(); ++k) {
        long n = 0;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') n = n * 10 + (s[i++] - '0');
        v.part[k] = (int)n;
        if (i < s.size() && s[i] == '.' && i + 1 < s.size() && s[i + 1] >= '0' && s[i + 1] <= '9') {
            ++i;
            continue;
        }
        break;
    }
    v.prerelease = i < s.size() && (s[i] == '-' || s[i] == '+' || isalpha((unsigned char)s[i]));
    return v;
}

bool is_newer_version(const std::string &remote, const std::string &current) {
    Version r = parse_version(remote), c = parse_version(current);
    if (!r.valid) return false;
    for (int k = 0; k < 4; ++k)
        if (r.part[k] != c.part[k]) return r.part[k] > c.part[k];
    return c.prerelease && !r.prerelease;
}

/* --- Small helpers ---------------------------------------------------------------- */

std::string lower(std::string s) {
    for (char &c : s) c = (char)tolower((unsigned char)c);
    return s;
}

bool ends_with(const std::string &s, const char *suffix) {
    size_t n = strlen(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

bool spanish_ui() {
    const pvz2_config_t *cfg = pvz2_config();
    return cfg && (cfg->user_locale[0] == 'e' || cfg->user_locale[0] == 'E') &&
           (cfg->user_locale[1] == 's' || cfg->user_locale[1] == 'S');
}

std::string data_dir() {
    std::string dir;
    if (char *base = pvz2_host_data_path()) {
        dir = base;
        SDL_free(base);
    }
    return dir;
}

/* fopen for UTF-8 paths. */
FILE *open_u8(const std::string &path, const char *mode) {
#ifdef _WIN32
    return _wfopen(pvz2_updater::u8path(path).c_str(), std::wstring(mode, mode + strlen(mode)).c_str());
#else
    return fopen(path.c_str(), mode);
#endif
}

std::string skip_file_path() {
    return data_dir() + "userdata/updater_skipped_version.txt";
}

std::string read_skipped_version() {
    std::string out;
    if (FILE *f = open_u8(skip_file_path(), "rb")) {
        char buf[128] = {0};
        size_t n = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        out.assign(buf, n);
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
    }
    return out;
}

void write_skipped_version(const std::string &tag) {
    std::string dir = data_dir() + "userdata";
    std::error_code ec;
    fs::create_directories(pvz2_updater::u8path(dir), ec);
    if (FILE *f = open_u8(skip_file_path(), "wb")) {
        fwrite(tag.data(), 1, tag.size(), f);
        fclose(f);
    }
}

bool read_local_file(std::string path, std::string &out) {
    if (path.rfind("file://", 0) == 0) {
        path = path.substr(7);
#ifdef _WIN32
        if (path.size() > 2 && path[0] == '/' && path[2] == ':') path = path.substr(1);
#endif
    }
    FILE *f = open_u8(path, "rb");
    if (!f) return false;
    char buf[8192];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    fclose(f);
    return !out.empty();
}

/* "### What's New in v1.6.0" / "### Novedades en v1.6.0" -> its top-level bullets, without
 * the markdown. Falls back to the first lines of the notes. */
std::string release_highlights(const std::string &body, bool spanish) {
    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos <= body.size()) {
        size_t nl = body.find('\n', pos);
        if (nl == std::string::npos) nl = body.size();
        std::string line = body.substr(pos, nl - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
        pos = nl + 1;
    }

    auto clean = [](std::string s) {
        std::string out;
        /* [text](link) -> text */
        for (size_t a = 0; (a = s.find('[', a)) != std::string::npos;) {
            const size_t m = s.find("](", a), e = m == std::string::npos ? m : s.find(')', m);
            if (e == std::string::npos) break;
            s = s.substr(0, a) + s.substr(a + 1, m - a - 1) + s.substr(e + 1);
        }
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '*' || s[i] == '`' || (s[i] == '_' && (i == 0 || s[i - 1] == ' '))) continue;
            out.push_back(s[i]);
        }
        while (!out.empty() && (out.back() == ':' || out.back() == ' ')) out.pop_back();
        if (out.size() > 170) {
            const size_t sp = out.rfind(' ', 165); /* at a word: never inside a UTF-8 letter */
            out = out.substr(0, sp == std::string::npos ? 0 : sp) + "...";
        }
        return out;
    };

    const char *heading = spanish ? "### novedades" : "### what's new";
    size_t start = lines.size();
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lower(lines[i]).rfind(heading, 0) == 0) {
            start = i + 1;
            break;
        }
    }
    if (start == lines.size() && spanish) return release_highlights(body, false);

    std::string out;
    int count = 0;
    if (start < lines.size()) {
        for (size_t i = start; i < lines.size() && count < 6 && out.size() < 620; ++i) {
            const std::string &l = lines[i];
            if (l.rfind("#", 0) == 0 || l.rfind("---", 0) == 0) break;
            if (l.rfind("- ", 0) == 0 || l.rfind("* ", 0) == 0) {
                out += "- " + clean(l.substr(2)) + "\n";
                ++count;
            }
        }
    } else {
        for (size_t i = 0; i < lines.size() && count < 6; ++i) {
            if (lines[i].empty() || lines[i].rfind("---", 0) == 0) continue;
            out += clean(lines[i]) + "\n";
            ++count;
        }
    }
    return out;
}

/* --- Release feed ------------------------------------------------------------------ */

struct Asset {
    std::string name, url, sha256;
    long long size = 0;
};

struct Release {
    std::string tag, page, body;
    bool draft = false, prerelease = false;
    std::vector<Asset> assets;
};

#ifdef _WIN32
bool http_get(const std::string &url, std::string &out, DWORD &status) {
    status = 0;
    HINTERNET net = InternetOpenA("PvZ2Native-Updater", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!net) {
        pvz2_log("[updater] InternetOpenA failed: %lu", GetLastError());
        return false;
    }
    DWORD timeout_ms = 15000;
    InternetSetOptionA(net, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout_ms, sizeof(timeout_ms));
    InternetSetOptionA(net, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout_ms, sizeof(timeout_ms));
    InternetSetOptionA(net, INTERNET_OPTION_SEND_TIMEOUT, &timeout_ms, sizeof(timeout_ms));

    DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_DONT_CACHE | INTERNET_FLAG_NO_COOKIES;
    if (url.rfind("https://", 0) == 0) flags |= INTERNET_FLAG_SECURE;
    HINTERNET req = InternetOpenUrlA(net, url.c_str(),
                                     "Accept: application/vnd.github+json\r\n", (DWORD)-1L, flags, 0);
    if (!req) {
        pvz2_log("[updater] no connection to %s (error %lu)", url.c_str(), GetLastError());
        InternetCloseHandle(net);
        return false;
    }
    DWORD len = sizeof(status);
    HttpQueryInfoA(req, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &len, NULL);

    char buffer[8192];
    DWORD got = 0;
    out.clear();
    while (InternetReadFile(req, buffer, sizeof(buffer), &got) && got > 0) out.append(buffer, got);

    InternetCloseHandle(req);
    InternetCloseHandle(net);
    return true;
}
#else
bool http_get(const std::string &url, std::string &out, unsigned long &status) {
    status = 0;
    for (char c : url)
        if (c == '\'' || c == '\\') return false;
    std::string cmd = "curl -sS -L -m 15 -A PvZ2Native-Updater -H 'Accept: application/vnd.github+json' "
                      "-w '\\n%{http_code}' '" + url + "' 2>/dev/null";
    FILE *p = popen(cmd.c_str(), "r");
    if (!p) return false;
    char buf[8192];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof(buf), p)) > 0) out.append(buf, n);
    pclose(p);
    size_t nl = out.rfind('\n');
    if (nl == std::string::npos) return false;
    status = strtoul(out.c_str() + nl + 1, nullptr, 10);
    out.resize(nl);
    return status != 0;
}
#endif

bool fetch_release(Release &rel) {
    const char *env = getenv("PVZ2_UPDATE_FEED");
    std::string feed = (env && *env) ? env : kApiUrl;
    std::string text;

    if (feed.rfind("http://", 0) == 0 || feed.rfind("https://", 0) == 0) {
#ifdef _WIN32
        DWORD status = 0;
#else
        unsigned long status = 0;
#endif
        if (!http_get(feed, text, status)) {
            pvz2_log("[updater] could not reach the release feed (offline?)");
            return false;
        }
        if (status == 403 || status == 429) {
            pvz2_log("[updater] GitHub refused the check (HTTP %lu, rate limit?) -- trying again next start",
                     (unsigned long)status);
            return false;
        }
        if (status != 200) {
            pvz2_log("[updater] release feed answered HTTP %lu", (unsigned long)status);
            return false;
        }
    } else if (!read_local_file(feed, text)) {
        pvz2_log("[updater] cannot read the local release feed %s", feed.c_str());
        return false;
    }
    if (env && *env) pvz2_log("[updater] using test feed %s", feed.c_str());

    Json root;
    if (!parse_json(text, root) || root.type != Json::Object) {
        pvz2_log("[updater] release feed is not valid JSON");
        return false;
    }
    rel.tag = root.get_str("tag_name");
    rel.page = root.get_str("html_url");
    rel.body = root.get_str("body");
    rel.draft = root.get_bool("draft");
    rel.prerelease = root.get_bool("prerelease");
    if (const Json *assets = root.get("assets")) {
        for (const Json &a : assets->arr) {
            Asset as;
            as.name = a.get_str("name");
            as.url = a.get_str("browser_download_url");
            as.size = a.get_int("size");
            std::string digest = a.get_str("digest");
            if (lower(digest).rfind("sha256:", 0) == 0) as.sha256 = lower(digest.substr(7));
            if (!as.url.empty()) rel.assets.push_back(as);
        }
    }
    if (rel.page.empty()) rel.page = kReleasesPage;
    return !rel.tag.empty();
}

/* --- Notifications from worker threads (shown on the main thread) --------------------- */

std::mutex g_toast_mutex;
std::string g_pending_toast;

void queue_toast(const std::string &text) {
    std::lock_guard<std::mutex> lock(g_toast_mutex);
    g_pending_toast = text;
}

/* --- Texts ------------------------------------------------------------------------------ */

const char *L6(const char *en, const char *es, const char *fr, const char *de, const char *pt, const char *it) {
    const pvz2_config_t *cfg = pvz2_config();
    const std::string l = cfg ? lower(std::string(cfg->user_locale).substr(0, 2)) : std::string();
    return l == "es" ? es : l == "fr" ? fr : l == "de" ? de : l == "pt" ? pt : l == "it" ? it : en;
}

/* `fmt` with its "%s" replaced. */
std::string with(const char *fmt, const std::string &a) {
    std::string s(fmt);
    const size_t p = s.find("%s");
    if (p != std::string::npos) s.replace(p, 2, a);
    return s;
}

/* --- Download ----------------------------------------------------------------------------- */

struct Sha256 {
    std::uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    unsigned char buf[64];
    std::uint64_t total = 0;

    void block(const unsigned char *p) {
        static const std::uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        auto rot = [](std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (std::uint32_t)p[i * 4] << 24 | (std::uint32_t)p[i * 4 + 1] << 16 | (std::uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
        for (int i = 16; i < 64; ++i)
            w[i] = w[i - 16] + (rot(w[i - 15], 7) ^ rot(w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 7] +
                   (rot(w[i - 2], 17) ^ rot(w[i - 2], 19) ^ (w[i - 2] >> 10));
        std::uint32_t v[8];
        memcpy(v, h, sizeof(v));
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t t1 = v[7] + (rot(v[4], 6) ^ rot(v[4], 11) ^ rot(v[4], 25)) +
                                     ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i];
            const std::uint32_t t2 = (rot(v[0], 2) ^ rot(v[0], 13) ^ rot(v[0], 22)) +
                                     ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            memmove(v + 1, v, 7 * sizeof(v[0]));
            v[4] += t1;
            v[0] = t1 + t2;
        }
        for (int i = 0; i < 8; ++i) h[i] += v[i];
    }
    void add(const unsigned char *p, size_t n) {
        while (n > 0) {
            const size_t at = (size_t)(total & 63), take = std::min(n, (size_t)64 - at);
            memcpy(buf + at, p, take);
            total += take;
            p += take;
            n -= take;
            if ((total & 63) == 0) block(buf);
        }
    }
    std::string hex() {
        const std::uint64_t bits = total * 8;
        unsigned char pad[72] = {0x80};
        const size_t n = 1 + (size_t)((119 - (total & 63)) & 63);
        for (int i = 0; i < 8; ++i) pad[n + i] = (unsigned char)(bits >> (56 - 8 * i));
        add(pad, n + 8);
        char out[65];
        for (int i = 0; i < 8; ++i) snprintf(out + i * 8, 9, "%08x", h[i]);
        return out;
    }
};

std::string sha256_of(const fs::path &path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return std::string();
    Sha256 sha;
    std::vector<char> buf(1 << 18);
    while (f) {
        f.read(buf.data(), (std::streamsize)buf.size());
        sha.add((const unsigned char *)buf.data(), (size_t)f.gcount());
    }
    return sha.hex();
}

std::atomic<bool> g_cancel{false};
std::atomic<long long> g_done{0}, g_total{0};

#ifdef _WIN32
bool download_file(const std::string &url, const fs::path &to) {
    HINTERNET net = InternetOpenA("PvZ2Native-Updater", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!net) return false;
    DWORD ms = 30000;
    InternetSetOptionA(net, INTERNET_OPTION_CONNECT_TIMEOUT, &ms, sizeof(ms));
    InternetSetOptionA(net, INTERNET_OPTION_SEND_TIMEOUT, &ms, sizeof(ms));
    InternetSetOptionA(net, INTERNET_OPTION_RECEIVE_TIMEOUT, &ms, sizeof(ms));
    DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_COOKIES;
    if (url.rfind("https://", 0) == 0) flags |= INTERNET_FLAG_SECURE;
    bool ok = false;
    if (HINTERNET req = InternetOpenUrlA(net, url.c_str(), NULL, 0, flags, 0)) {
        DWORD status = 0, len = sizeof(status);
        HttpQueryInfoA(req, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &len, NULL);
        std::ofstream f(to, std::ios::binary | std::ios::trunc);
        std::vector<char> buf(1 << 18);
        DWORD got = 0;
        ok = status == 200 && (bool)f;
        while (ok && !g_cancel) {
            if (!InternetReadFile(req, buf.data(), (DWORD)buf.size(), &got)) {
                ok = false;
                break;
            }
            if (got == 0) break;
            f.write(buf.data(), (std::streamsize)got);
            ok = (bool)f;
            g_done += got;
        }
        f.close();
        ok = ok && (bool)f;
        if (!ok) pvz2_log("[updater] download stopped: HTTP %lu, error %lu", status, GetLastError());
        InternetCloseHandle(req);
    } else {
        pvz2_log("[updater] no connection for the download (error %lu)", GetLastError());
    }
    InternetCloseHandle(net);
    return ok && !g_cancel;
}
#else
bool download_file(const std::string &url, const fs::path &to) {
    const std::string out = to.string();
    const char *argv[] = {"curl", "-fsSL", "--retry", "2", "--connect-timeout", "20", "-m", "1800",
                          "-A", "PvZ2Native-Updater", "-o", out.c_str(), "--", url.c_str(), nullptr};
    const pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGTERM); /* no download left running when the game closes */
        execvp("curl", (char *const *)argv);
        _exit(127);
    }
    int st = 0;
    while (waitpid(pid, &st, WNOHANG) == 0) {
        std::error_code ec;
        const auto n = fs::file_size(to, ec);
        if (!ec) g_done = (long long)n;
        if (g_cancel) {
            kill(pid, SIGTERM);
            waitpid(pid, &st, 0);
            return false;
        }
        SDL_Delay(100);
    }
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        pvz2_log("[updater] download stopped: curl exit %d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
        return false;
    }
    return true;
}
#endif

/* --- State ---------------------------------------------------------------------------------- */

enum class Page { None, Offer, Downloading, Ready, Failed };

std::mutex g_mutex;                /* everything below, except the atomics */
Page g_page = Page::None;          /* what the panel shows now */
Page g_waiting = Page::None;       /* to be shown once the player is on the main menu */
Release g_release;
std::string g_reason;              /* why the download failed */
struct Staged {
    fs::path root, game, work;
    std::string tag;
} g_staged;
std::atomic<int> g_stage{0};       /* 0 nothing, 1 downloading, 2 ready to install at exit, 3 installing */

fs::path game_dir() {
    const std::string d = data_dir();
    return d.empty() ? fs::path(".") : pvz2_updater::u8path(d);
}

/* The program to start again: the AppImage, or the binary that is running. */
fs::path running_exe() {
#ifdef _WIN32
    std::vector<wchar_t> buf(32768, L'\0');
    GetModuleFileNameW(NULL, buf.data(), (DWORD)buf.size() - 1);
    return fs::path(buf.data());
#else
    const char *ai = getenv("APPIMAGE");
    return (ai && *ai) ? fs::path(ai) : game_dir() / "pvz2";
#endif
}

const Asset *pick_asset(const Release &rel) {
#ifndef _WIN32
    const char *ai = getenv("APPIMAGE");
    const bool appimage = ai && *ai;
#endif
    for (const Asset &a : rel.assets) {
        const std::string n = lower(a.name.empty() ? a.url : a.name);
        if (!ends_with(n, ".zip")) continue;
#ifdef _WIN32
        if (n.find("windows") != std::string::npos) return &a;
#else
        if (n.find("linux") != std::string::npos && (n.find("appimage") != std::string::npos) == appimage) return &a;
#endif
    }
    return nullptr;
}

/* Downloads, checks and unzips the package into <game>/.pvz2_update (worker thread). */
void download_worker(Release rel, Asset asset) {
    const fs::path game = game_dir(), work = game / ".pvz2_update", zip = work / "update.zip";
    std::error_code ec;
    fs::remove_all(work, ec);
    fs::create_directories(work, ec);

    std::string reason;
    if (!fs::is_directory(work, ec) || !std::ofstream(zip, std::ios::binary)) {
        reason = L6("The game's folder cannot be written to. Move the game out of protected folders such as Program Files.",
                    "No se puede escribir en la carpeta del juego. Sácalo de carpetas protegidas como Archivos de programa.",
                    "Impossible d'écrire dans le dossier du jeu. Sors-le des dossiers protégés comme Program Files.",
                    "In den Spielordner kann nicht geschrieben werden. Verschiebe das Spiel aus geschützten Ordnern wie Programme.",
                    "Não é possível gravar na pasta do jogo. Tire-o de pastas protegidas como Arquivos de Programas.",
                    "Impossibile scrivere nella cartella del gioco. Spostalo fuori da cartelle protette come Programmi.");
    } else if (asset.url.rfind("https://", 0) != 0 && asset.url.rfind("http://", 0) != 0) {
        reason = "bad url";
    }
    if (reason.empty()) {
        pvz2_log("[updater] downloading %s", asset.url.c_str());
        /* A connection that drops can also look like a normal, shorter download. */
        const bool got = download_file(asset.url, zip);
        const long long size = got ? (long long)fs::file_size(zip, ec) : 0;
        if (got && asset.size > 0 && size != asset.size)
            pvz2_log("[updater] got %lld bytes, expected %lld", size, asset.size);
        if (!got || (asset.size > 0 && size < asset.size))
            reason = L6("No connection, or the download was cut off.", "Sin conexión, o la descarga se cortó.",
                        "Pas de connexion, ou téléchargement interrompu.",
                        "Keine Verbindung, oder der Download wurde unterbrochen.",
                        "Sem conexão, ou o download foi interrompido.",
                        "Nessuna connessione, o il download si è interrotto.");
    }
    const char *damaged = L6("The downloaded file is damaged.", "El archivo descargado está dañado.",
                             "Le fichier téléchargé est endommagé.", "Die heruntergeladene Datei ist beschädigt.",
                             "O arquivo baixado está danificado.", "Il file scaricato è danneggiato.");
    if (reason.empty() && asset.size > 0 && (long long)fs::file_size(zip, ec) != asset.size) {
        reason = damaged;
    }
    if (reason.empty()) {
        if (asset.sha256.empty()) {
            pvz2_log("[updater] the release has no SHA-256, only the size was checked");
        } else if (sha256_of(zip) != asset.sha256) {
            pvz2_log("[updater] the SHA-256 is not the release's");
            reason = damaged;
        }
    }
    fs::path root;
    if (reason.empty()) {
        std::string err;
        if (!pvz2_updater::extract_zip(zip, work / "files", err)) {
            pvz2_log("[updater] could not unzip: %s", err.c_str());
            reason = damaged;
        } else {
            root = pvz2_updater::package_root(work / "files");
            if (root.empty()) {
                pvz2_log("[updater] the package has no game binary");
                reason = damaged;
            }
        }
    }
    fs::remove(zip, ec);
    if (reason.empty() && !g_cancel) {
        /* The version, next to the package: if this run never gets to install it (a crash, a kill), the next
         * start offers this copy instead of downloading it again (see resume_staged). */
        std::ofstream(work / "tag", std::ios::binary) << rel.tag;
    }

    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_cancel || !reason.empty()) {
        fs::remove_all(work, ec);
        g_stage = 0;
        if (g_cancel) {
            pvz2_log("[updater] %s: download cancelled", rel.tag.c_str());
            return;
        }
        pvz2_log("[updater] %s download failed: %s", rel.tag.c_str(), reason.c_str());
        if (g_page == Page::Downloading) {
            g_reason = reason;
            g_page = Page::Failed;
        } else {
            queue_toast(std::string(L6("The update could not be downloaded. ", "No se pudo descargar la actualización. ",
                                       "Impossible de télécharger la mise à jour. ",
                                       "Das Update konnte nicht geladen werden. ",
                                       "Não foi possível baixar a atualização. ",
                                       "Impossibile scaricare l'aggiornamento. ")) + reason);
        }
        return;
    }
    g_staged = {root, game, work, rel.tag};
    g_stage = 2;
    pvz2_log("[updater] %s ready, installs when the game closes", rel.tag.c_str());
    if (g_page == Page::Downloading) {
        g_page = Page::Ready;
    } else {
        queue_toast(with(L6("PvZ2Native %s is ready: it installs when you close the game",
                            "PvZ2Native %s descargado: se instalará al cerrar el juego",
                            "PvZ2Native %s est prêt : il s'installera à la fermeture du jeu",
                            "PvZ2Native %s ist bereit: Es wird beim Beenden des Spiels installiert",
                            "PvZ2Native %s baixado: será instalado ao fechar o jogo",
                            "PvZ2Native %s è pronto: verrà installato alla chiusura del gioco"), rel.tag));
    }
}

/* Main thread, g_mutex held. */
void start_download() {
    const Asset *asset = pick_asset(g_release);
    if (!asset) {
        pvz2_log("[updater] %s has no package for this system, opening the release page", g_release.tag.c_str());
        SDL_OpenURL(g_release.page.c_str());
        g_page = Page::None;
        return;
    }
    int idle = 0;
    if (!g_stage.compare_exchange_strong(idle, 1)) return;
    g_cancel = false;
    g_done = 0;
    g_total = asset->size;
    g_page = Page::Downloading;
    std::thread(download_worker, g_release, *asset).detach();
}

/* --- Install, when the game closes ------------------------------------------------------------ */

/* Result of the last install, shown as a notification on the next start. */
void report_last_install() {
    const std::string path = data_dir() + "userdata/updater_result.txt";
    std::string text;
    if (!read_local_file(path, text)) return;
    std::error_code ec;
    fs::remove(pvz2_updater::u8path(path), ec);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    if (!text.empty()) queue_toast(text);
}

void start_game_again(const fs::path &exe, const fs::path &game) {
#ifdef _WIN32
    STARTUPINFOW si = {0};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {0};
    if (CreateProcessW(exe.c_str(), NULL, NULL, NULL, FALSE, 0, NULL, game.c_str(), &si, &pi)) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
#else
    const pid_t pid = fork();
    if (pid == 0) {
        setsid();
        if (chdir(game.c_str()) != 0) _exit(127);
        execl(exe.c_str(), exe.c_str(), (char *)nullptr);
        _exit(127);
    }
#endif
}

void install_on_exit() {
    int ready = 2;
    if (!g_stage.compare_exchange_strong(ready, 3)) return;
    Staged st;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        st = g_staged;
    }
    pvz2_log("[updater] installing %s before exit", st.tag.c_str());
    if (SDL_WasInit(SDL_INIT_VIDEO))
        if (SDL_Window *w = SDL_GL_GetCurrentWindow()) SDL_HideWindow(w);

    const fs::path exe = running_exe();
    std::string log, err;
    const bool ok = pvz2_updater::install_package(st.root, st.game, exe, log, err);
    std::error_code ec;
    fs::remove_all(st.work, ec);

    std::ofstream(st.game / "pvz2_updater.log", std::ios::binary | std::ios::trunc)
        << "PvZ2Native updater: " << PVZ2NATIVE_APP_VERSION << " -> " << st.tag << "\n"
        << log << (ok ? "done" : "FAILED: " + err) << "\n";
    fs::create_directories(st.game / "userdata", ec);
    std::ofstream(st.game / "userdata" / "updater_result.txt", std::ios::binary | std::ios::trunc)
        << with(ok ? L6("PvZ2Native updated to %s", "PvZ2Native actualizado a %s", "PvZ2Native mis à jour vers %s",
                        "PvZ2Native auf %s aktualisiert", "PvZ2Native atualizado para %s", "PvZ2Native aggiornato a %s")
                   : L6("%s could not be installed. You keep the version you had",
                        "No se pudo instalar la %s. Sigues con la que tenías",
                        "Impossible d'installer %s. Tu gardes l'ancienne",
                        "%s konnte nicht installiert werden. Die alte Version bleibt",
                        "Não foi possível instalar %s. A versão atual continua",
                        "Impossibile installare %s. Resta quella che avevi"),
                st.tag);
    start_game_again(exe, st.game);
}

/* A package an earlier run downloaded but never installed: offer to install it. True when there is one. */
bool resume_staged() {
    const fs::path game = game_dir(), work = game / ".pvz2_update";
    std::error_code ec;
    if (!fs::exists(work, ec)) return false;
    std::string tag;
    {
        std::ifstream f(work / "tag", std::ios::binary);
        std::getline(f, tag);
    }
    while (!tag.empty() && isspace((unsigned char)tag.back())) tag.pop_back();
    const fs::path root = tag.empty() ? fs::path() : pvz2_updater::package_root(work / "files");
    if (root.empty() || !is_newer_version(tag, PVZ2NATIVE_APP_VERSION)) {
        /* unknown, broken, or already installed: not worth keeping */
        pvz2_log("[updater] removing an old update folder (%s)", tag.empty() ? "no version" : tag.c_str());
        fs::remove_all(work, ec);
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_staged = {root, game, work, tag};
    g_release.tag = tag;
    g_stage = 2;
    g_waiting = Page::Ready;
    pvz2_log("[updater] %s was downloaded earlier and not installed yet", tag.c_str());
    return true;
}

void check_updates_worker() {
    report_last_install();
    pvz2_updater::remove_leftovers(game_dir());
    if (resume_staged()) return;
    Release rel;
    if (!fetch_release(rel)) return;

    pvz2_log("[updater] installed %s, latest release %s", PVZ2NATIVE_APP_VERSION, rel.tag.c_str());
    if (rel.draft || rel.prerelease) {
        pvz2_log("[updater] %s is a draft or pre-release, ignored", rel.tag.c_str());
        return;
    }
    if (!is_newer_version(rel.tag, PVZ2NATIVE_APP_VERSION)) {
        pvz2_log("[updater] up to date");
        return;
    }
    if (read_skipped_version() == rel.tag) {
        pvz2_log("[updater] %s was skipped by the player", rel.tag.c_str());
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_release = rel;
    g_waiting = Page::Offer;
}

/* Nothing else on screen, and the game is waiting for the player anyway. */
bool good_moment() {
    return pvz2_game_on_main_menu() && !pvz2_game_in_transition() && !config_screen_is_open() &&
           !achievements_screen_is_open() && !credits_screen_is_open() && !friends_screen_is_open() &&
           !pvz2_sandbox_ui_is_open() && !jukebox_screen_is_open();
}

}  // namespace

extern "C" void pvz2_check_updates_async(void) {
    const pvz2_config_t *cfg = pvz2_config();
    if (cfg && cfg->check_updates == 0) {
        pvz2_log("[updater] update checks disabled via config");
        return;
    }
    std::thread(check_updates_worker).detach();
}

extern "C" void pvz2_updater_tick(void) {
    bool waiting;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        waiting = g_waiting != Page::None && g_page == Page::None;
    }
    /* Outside the lock: good_moment asks config_screen_is_open, which asks pvz2_updater_panel_open. */
    if (waiting && good_moment()) {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_waiting != Page::None && g_page == Page::None) {
            g_page = g_waiting;
            g_waiting = Page::None;
            pvz2_log("[updater] showing %s to the player", g_release.tag.c_str());
        }
    }
    /* Not over the loading bar: nobody would see it. */
    static bool s_loaded = false;
    if (!s_loaded) s_loaded = pvz2_game_on_main_menu() || pvz2_game_on_world_map() || pvz2_game_is_in_level();
    if (!s_loaded) return;
    std::string toast;
    {
        std::lock_guard<std::mutex> lock(g_toast_mutex);
        if (g_pending_toast.empty()) return;
        toast.swap(g_pending_toast);
    }
    config_screen_toast(toast.c_str());
}

extern "C" int pvz2_updater_panel_open(void) {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_page != Page::None ? 1 : 0;
}

extern "C" void pvz2_updater_get_view(pvz2_setup_view *v) {
    std::lock_guard<std::mutex> lock(g_mutex);
    memset(v, 0, sizeof(*v));
    v->progress = -1.0f;
    auto put = [](char *dst, size_t cap, const std::string &s) { snprintf(dst, cap, "%s", s.c_str()); };
    auto button = [&](const char *t) { put(v->buttons[v->button_count++], sizeof(v->buttons[0]), t); };
    const std::string &tag = g_release.tag;

    v->step_count = 3;
    put(v->steps[0], sizeof(v->steps[0]), L6("What's new", "Novedades", "Nouveautés", "Neues", "Novidades", "Novità"));
    put(v->steps[1], sizeof(v->steps[1]), L6("Download", "Descarga", "Téléchargement", "Download", "Download", "Download"));
    put(v->steps[2], sizeof(v->steps[2]), L6("Install", "Instalar", "Installer", "Installieren", "Instalar", "Installa"));
    put(v->title, sizeof(v->title), with(L6("Update %s", "Actualización %s", "Mise à jour %s", "Update %s",
                                           "Atualização %s", "Aggiornamento %s"), tag));
    const char *kept = L6("Your saves, settings and presence rules are kept.",
                          "Tus partidas, ajustes y reglas de presencia se conservan.",
                          "Tes sauvegardes, réglages et règles de présence sont conservés.",
                          "Deine Spielstände, Einstellungen und Presence-Regeln bleiben erhalten.",
                          "Seus jogos salvos, ajustes e regras de presença são mantidos.",
                          "I tuoi salvataggi, le impostazioni e le regole di presenza restano.");
    switch (g_page) {
    case Page::None:
        break;
    case Page::Offer: {
        const std::string notes = release_highlights(g_release.body, spanish_ui());
        std::string body = with(L6("There is a new version of PvZ2Native (you have %s).",
                                   "Hay una versión nueva de PvZ2Native (tienes la %s).",
                                   "Une nouvelle version de PvZ2Native est disponible (tu as la %s).",
                                   "Es gibt eine neue Version von PvZ2Native (du hast %s).",
                                   "Há uma nova versão do PvZ2Native (você tem a %s).",
                                   "C'è una nuova versione di PvZ2Native (hai la %s)."), PVZ2NATIVE_APP_VERSION);
        if (!notes.empty()) body += "\n \n" + notes;
        put(v->body, sizeof(v->body), body);
        put(v->status, sizeof(v->status), kept);
        v->status_kind = 1;
        button(L6("Update", "Actualizar", "Mettre à jour", "Aktualisieren", "Atualizar", "Aggiorna"));
        button(L6("Skip version", "Omitir versión", "Ignorer", "Überspringen", "Ignorar versão", "Salta versione"));
        button(L6("Not now", "Ahora no", "Plus tard", "Nicht jetzt", "Agora não", "Non ora"));
        break;
    }
    case Page::Downloading: {
        v->step = 1;
        const long long done = g_done, total = g_total;
        const bool all = total > 0 && done >= total;
        v->progress = total > 0 ? (float)((double)done / (double)total) : 0.0f;
        put(v->body, sizeof(v->body),
            L6("You can keep playing: it downloads in the background and you will be told when it is ready.",
               "Puedes seguir jugando: se descarga en segundo plano y te avisará cuando esté lista.",
               "Tu peux continuer à jouer : le téléchargement se fait en arrière-plan et tu seras prévenu.",
               "Du kannst weiterspielen: Der Download läuft im Hintergrund und du wirst benachrichtigt.",
               "Você pode continuar jogando: o download é feito em segundo plano e você será avisado.",
               "Puoi continuare a giocare: il download avviene in background e verrai avvisato."));
        char mb[96];
        snprintf(mb, sizeof(mb), "%.1f / %.1f MB", (double)done / 1048576.0, (double)total / 1048576.0);
        put(v->status, sizeof(v->status),
            all ? L6("Checking the download...", "Comprobando la descarga...", "Vérification du téléchargement...",
                     "Download wird geprüft...", "Verificando o download...", "Verifica del download...")
                : mb);
        v->status_kind = 1;
        button(L6("Keep playing", "Seguir jugando", "Continuer à jouer", "Weiterspielen", "Continuar jogando",
                  "Continua a giocare"));
        button(L6("Cancel", "Cancelar", "Annuler", "Abbrechen", "Cancelar", "Annulla"));
        break;
    }
    case Page::Ready:
        v->step = 2;
        put(v->body, sizeof(v->body),
            L6("The update is downloaded and checked.\nTo install it the game closes for a few seconds and opens again by itself. "
               "You can also leave it for when you finish playing.",
               "La actualización está descargada y comprobada.\nPara instalarla, el juego se cierra unos segundos y se vuelve a "
               "abrir solo. También puedes dejarla para cuando termines de jugar.",
               "La mise à jour est téléchargée et vérifiée.\nPour l'installer, le jeu se ferme quelques secondes et se rouvre tout "
               "seul. Tu peux aussi attendre d'avoir fini de jouer.",
               "Das Update ist heruntergeladen und geprüft.\nZum Installieren schließt sich das Spiel für einige Sekunden und "
               "öffnet sich von selbst wieder. Du kannst damit auch warten, bis du fertig gespielt hast.",
               "A atualização foi baixada e verificada.\nPara instalá-la, o jogo fecha por alguns segundos e abre de novo sozinho. "
               "Você também pode deixar para quando terminar de jogar.",
               "L'aggiornamento è scaricato e verificato.\nPer installarlo il gioco si chiude per qualche secondo e si riapre da "
               "solo. Puoi anche farlo quando avrai finito di giocare."));
        put(v->status, sizeof(v->status), kept);
        v->status_kind = 2;
        button(L6("Install now", "Instalar ahora", "Installer", "Jetzt installieren", "Instalar agora", "Installa ora"));
        button(L6("When I close it", "Al cerrar el juego", "À la fermeture", "Beim Beenden", "Ao fechar o jogo",
                  "Alla chiusura"));
        break;
    case Page::Failed:
        v->step = 1;
        put(v->body, sizeof(v->body),
            L6("The update could not be downloaded. Nothing has changed: your game is as it was.",
               "No se pudo descargar la actualización. No ha cambiado nada: tu juego sigue como estaba.",
               "Impossible de télécharger la mise à jour. Rien n'a changé : ton jeu est comme avant.",
               "Das Update konnte nicht geladen werden. Es wurde nichts geändert: Dein Spiel ist wie zuvor.",
               "Não foi possível baixar a atualização. Nada mudou: seu jogo continua como estava.",
               "Impossibile scaricare l'aggiornamento. Non è cambiato nulla: il gioco è come prima."));
        put(v->status, sizeof(v->status), g_reason);
        v->status_kind = 4;
        button(L6("Try again", "Reintentar", "Réessayer", "Erneut versuchen", "Tentar de novo", "Riprova"));
        button(L6("Open GitHub", "Abrir GitHub", "Ouvrir GitHub", "GitHub öffnen", "Abrir GitHub", "Apri GitHub"));
        button(L6("Close", "Cerrar", "Fermer", "Schließen", "Fechar", "Chiudi"));
        break;
    }
}

extern "C" int pvz2_updater_escape_button(void) {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_page == Page::Downloading ? 0 : g_page == Page::Ready ? 1 : 2; /* never the one that cancels or installs */
}

extern "C" void pvz2_updater_press(int index) {
    bool quit = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        const Page page = g_page;
        if (page == Page::Offer) {
            if (index == 0) {
                start_download();
            } else {
                g_page = Page::None;
                if (index == 1) write_skipped_version(g_release.tag);
                pvz2_log("[updater] %s: %s", g_release.tag.c_str(),
                         index == 1 ? "skipped, will not ask again for this version" : "not now");
            }
        } else if (page == Page::Downloading) {
            if (index == 1) g_cancel = true;
            g_page = Page::None;
        } else if (page == Page::Ready) {
            g_page = Page::None;
            quit = index == 0;
        } else if (page == Page::Failed) {
            if (index == 0) {
                start_download();
            } else {
                g_page = Page::None;
                if (index == 1) SDL_OpenURL(g_release.page.c_str());
            }
        }
    }
    /* The way the window's X does it: saves and the cloud upload run, then pvz2_updater_on_exit installs. */
    if (quit) pvz2_request_app_quit();
}

extern "C" void pvz2_updater_on_exit(void) {
    install_on_exit();
}
