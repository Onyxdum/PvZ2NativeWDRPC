/* sponsors.cpp - the sponsors' section of the game's credits (see sponsors.h). */
#include <pvz2native/game/sponsors.h>

#include <pvz2native/config.h>
#include <pvz2native/dex/dex.h>
#include <pvz2native/log.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace pvz2native {
namespace sponsors {
namespace {

constexpr char kFile[] = "sponsors.txt";
constexpr std::size_t kMaxNames = 500, kMaxNameBytes = 120;

std::mutex g_lock;
std::vector<std::string> g_names;
std::atomic<bool> g_started{false};

/* One name per line. '{' and '[' start the credits' own tags and '^' a colour change, so a line with them is
 * not a name. */
std::vector<std::string> parse(const std::vector<std::uint8_t> &raw) {
    std::vector<std::string> out;
    std::string line;
    for (std::size_t i = 0; i <= raw.size() && out.size() < kMaxNames; ++i) {
        const char ch = i < raw.size() ? (char)raw[i] : '\n';
        if (ch != '\n') {
            if (ch != '\r') line.push_back(ch);
            continue;
        }
        while (!line.empty() && line.back() == ' ') line.pop_back();
        if (!line.empty() && line.size() <= kMaxNameBytes && line.find_first_of("{}[]^") == std::string::npos)
            out.push_back(line);
        line.clear();
    }
    return out;
}

const char *title() {
    const pvz2_config_t *cfg = pvz2_config();
    const char *loc = (cfg && cfg->user_locale[0]) ? cfg->user_locale : "es";
    const auto is = [&](const char *lang) { return std::strncmp(loc, lang, 2) == 0; };
    if (is("en")) return "PvZ2NativeWDRPC Sponsors";
    if (is("fr")) return "Sponsors de PvZ2NativeWDRPC";
    if (is("de")) return "Sponsoren von PvZ2NativeWDRPC";
    if (is("it")) return "Sponsor di PvZ2NativeWDRPC";
    if (is("pt")) return "Patrocinadores do PvZ2NativeWDRPC";
    return "Patrocinadores de PvZ2NativeWDRPC";
}

}  // namespace

void start() {
    if (g_started.exchange(true)) return;
    std::thread([] {
        std::vector<std::uint8_t> raw;
        std::string source;
        if (!dex::cdn_server_file(kFile, raw, source)) return;
        std::vector<std::string> names = parse(raw);
        pvz2_log("[sponsors] %zu name(s) from %s", names.size(), source.c_str());
        std::lock_guard<std::mutex> lk(g_lock);
        g_names = std::move(names);
    }).detach();
}

std::string add_to_credits(const std::string &credits) {
    std::lock_guard<std::mutex> lk(g_lock);
    if (g_names.empty()) return {};
    /* The file starts with the game's title and an empty line. */
    const std::size_t at = credits.find("{TITLE}");
    if (at == std::string::npos) return {};
    std::string section = std::string("{HEADER}") + title() + "\r\n\r\n";
    for (const std::string &name : g_names) section += name + "\r\n";
    section += "\r\n\r\n";
    return credits.substr(0, at) + section + credits.substr(at);
}

}  // namespace sponsors
}  // namespace pvz2native
