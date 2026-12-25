#include <pvz2native/gfx/menu_banner.h>

#include <pvz2native/dex/dex.h>
#include <pvz2native/gfx/cloud_icon.h>
#include <pvz2native/gfx/joust_avatars.h>
#include <pvz2native/host_files.h>
#include <pvz2native/log.h>

#include <glad/gl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace pvz2native {
namespace menu_banner {
namespace {

struct Area {
    int dim, x, y, w, h;
};
/* IMAGE_UI_MAINMENU_MAINMENU_CONTENT_OFFLINE in the 1536 and 768 atlases (resource manifest of both OBBs). */
constexpr Area kAreas[] = {{2048, 1, 541, 1554, 538}, {1024, 1, 272, 777, 269}};
constexpr int kAreaCount = (int)(sizeof(kAreas) / sizeof(kAreas[0]));
constexpr char kDescription[] = "menu_banner.txt";
constexpr char kLoneImage[] = "menu_banner.img";
constexpr char kKeptDescription[] = "userdata/cdn_server/menu_banner.txt";

int area_of(int dim) {
    for (int i = 0; i < kAreaCount; ++i)
        if (kAreas[i].dim == dim) return i;
    return -1;
}

struct Picture {
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba;
    /* Scaled per area on first use: RGB and alpha planes. */
    std::vector<std::uint8_t> rgb[kAreaCount], alpha[kAreaCount];
};

std::mutex g_lock;
std::condition_variable g_cv;
bool g_started = false;
bool g_described = false; /* the description is known (or there is none) */
std::map<std::string, std::string> g_text;
int g_interval_s = 8;
std::vector<Picture> g_pictures;
int g_current = 0;
std::chrono::steady_clock::time_point g_switched{};
std::uint32_t g_color[kAreaCount] = {}, g_alpha[kAreaCount] = {};
bool g_dirty[kAreaCount] = {};

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
}

/* key=value lines; repeated `image=` keys are numbered image.0, image.1, ... */
void parse_description(const std::string &txt, std::map<std::string, std::string> &out, std::vector<std::string> &images,
                       int &interval) {
    std::size_t pos = 0;
    while (pos <= txt.size()) {
        std::size_t end = txt.find('\n', pos);
        if (end == std::string::npos) end = txt.size();
        const std::string line = txt.substr(pos, end - pos);
        pos = end + 1;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        if (key == "image") images.push_back(value);
        else if (key == "interval") interval = std::clamp(std::atoi(value.c_str()), 2, 600);
        else out[key] = value;
    }
}

void fetch() {
    std::vector<std::uint8_t> bytes;
    std::string source;
    std::map<std::string, std::string> text;
    std::vector<std::string> images;
    int interval = 8;
    if (dex::cdn_server_file(kDescription, bytes, source)) {
        parse_description(std::string(bytes.begin(), bytes.end()), text, images, interval);
        pvz2_log("[menu-banner] description from %s: %zu picture(s), %zu text line(s)", source.c_str(), images.size(),
                 text.size());
    } else {
        images.push_back(kLoneImage);
    }
    {
        std::lock_guard<std::mutex> lk(g_lock);
        g_text = text;
        g_interval_s = interval;
        g_described = true;
    }
    g_cv.notify_all();

    std::vector<Picture> pictures;
    for (const std::string &name : images) {
        std::vector<std::uint8_t> raw;
        std::string src;
        Picture p;
        if (!dex::cdn_server_file(name, raw, src)) continue;
        if (!joust_avatars::decode_image(raw, p.w, p.h, p.rgba)) {
            pvz2_log("[menu-banner] %s is not a PNG/JPEG picture -- skipped", src.c_str());
            continue;
        }
        pvz2_log("[menu-banner] picture %dx%d from %s", p.w, p.h, src.c_str());
        pictures.push_back(std::move(p));
    }
    if (pictures.empty()) {
        pvz2_log("[menu-banner] no picture on the server -- the game's own banner stays");
        return;
    }
    std::lock_guard<std::mutex> lk(g_lock);
    g_pictures = std::move(pictures);
    g_current = 0;
    g_switched = std::chrono::steady_clock::now();
    for (bool &d : g_dirty) d = true;
}

/* The picture scaled to cover w x h (bilinear), centred and cropped (the panel already sends 1554x538). */
void scale(const Picture &p, int w, int h, std::vector<std::uint8_t> &rgb, std::vector<std::uint8_t> &alpha) {
    rgb.resize((std::size_t)w * h * 3);
    alpha.resize((std::size_t)w * h);
    const int sw = p.w, sh = p.h;
    const float s = std::max((float)w / (float)sw, (float)h / (float)sh);
    const float ox = ((float)sw * s - (float)w) * 0.5f, oy = ((float)sh * s - (float)h) * 0.5f;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const float sx = ((float)x + 0.5f + ox) / s - 0.5f, sy = ((float)y + 0.5f + oy) / s - 0.5f;
            const int x0 = std::clamp((int)std::floor(sx), 0, sw - 1), y0 = std::clamp((int)std::floor(sy), 0, sh - 1);
            const int x1 = std::min(x0 + 1, sw - 1), y1 = std::min(y0 + 1, sh - 1);
            const float fx = std::clamp(sx - (float)x0, 0.f, 1.f), fy = std::clamp(sy - (float)y0, 0.f, 1.f);
            for (int c = 0; c < 4; ++c) {
                const auto at = [&](int xx, int yy) { return (float)p.rgba[((std::size_t)yy * sw + xx) * 4 + c]; };
                const float v = (at(x0, y0) * (1 - fx) + at(x1, y0) * fx) * (1 - fy) +
                                (at(x0, y1) * (1 - fx) + at(x1, y1) * fx) * fy;
                const auto b = (std::uint8_t)std::lround(std::clamp(v, 0.f, 255.f));
                if (c < 3) rgb[((std::size_t)y * w + x) * 3 + c] = b;
                else alpha[(std::size_t)y * w + x] = b;
            }
        }
    }
}

/* --- text ---------------------------------------------------------------- */

std::u16string utf16(const std::string &s) {
    std::u16string out;
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        std::uint32_t cp = c;
        int n = 1;
        if (c >= 0xF0) { cp = c & 7; n = 4; }
        else if (c >= 0xE0) { cp = c & 15; n = 3; }
        else if (c >= 0xC0) { cp = c & 31; n = 2; }
        for (int k = 1; k < n && i + k < s.size(); ++k) cp = (cp << 6) | ((unsigned char)s[i + k] & 63);
        i += n;
        if (cp == '\n' || cp == '\r') cp = ' ';
        if (cp >= 0x10000) {
            cp -= 0x10000;
            out.push_back((char16_t)(0xD800 + (cp >> 10)));
            out.push_back((char16_t)(0xDC00 + (cp & 0x3FF)));
        } else {
            out.push_back((char16_t)cp);
        }
    }
    return out;
}

const char16_t *find16(const char16_t *b, const char16_t *e, const std::u16string &needle) {
    const auto it = std::search(b, e, needle.begin(), needle.end());
    return it == e ? nullptr : it;
}

}  // namespace

void start() {
    std::lock_guard<std::mutex> lk(g_lock);
    if (g_started) return;
    g_started = true;
    std::thread(fetch).detach();
}

int match_color(const void *etc1, int image_size, int width, int height) {
    const int dim = cloud_icon_menu_atlas_etc1(etc1, image_size, width, height);
    return area_of(dim) >= 0 ? dim : 0;
}

int match_alpha(const void *alpha, int width, int height) {
    const int dim = cloud_icon_menu_atlas_alpha(alpha, width, height);
    return area_of(dim) >= 0 ? dim : 0;
}

void uploaded(int dim, bool alpha, std::uint32_t texture) {
    const int a = area_of(dim);
    if (a < 0) return;
    {
        std::lock_guard<std::mutex> lk(g_lock);
        (alpha ? g_alpha : g_color)[a] = texture;
        g_dirty[a] = true;
    }
    pvz2_log("[menu-banner] main menu atlas %dpx %s -> texture %u", dim, alpha ? "alpha" : "colour", texture);
    start();
}

bool is_menu_atlas(std::uint32_t texture) {
    if (texture == 0) return false;
    std::lock_guard<std::mutex> lk(g_lock);
    return std::find(g_color, g_color + kAreaCount, texture) != g_color + kAreaCount;
}

void deleted(std::uint32_t texture) {
    if (texture == 0) return;
    std::lock_guard<std::mutex> lk(g_lock);
    for (int a = 0; a < kAreaCount; ++a) {
        if (g_color[a] == texture) g_color[a] = 0;
        if (g_alpha[a] == texture) g_alpha[a] = 0;
    }
}

void tick_gl() {
    std::vector<int> todo;
    std::uint32_t color[kAreaCount], alpha[kAreaCount];
    std::unique_lock<std::mutex> lk(g_lock);
    if (g_pictures.empty()) return;
    const auto now = std::chrono::steady_clock::now();
    if (g_pictures.size() > 1 && now - g_switched >= std::chrono::seconds(g_interval_s)) {
        g_current = (g_current + 1) % (int)g_pictures.size();
        g_switched = now;
        for (bool &d : g_dirty) d = true;
    }
    for (int a = 0; a < kAreaCount; ++a) {
        color[a] = g_color[a];
        alpha[a] = g_alpha[a];
        if (g_dirty[a] && color[a] != 0 && alpha[a] != 0) {
            g_dirty[a] = false;
            todo.push_back(a);
        }
    }
    if (todo.empty()) return;
    Picture &p = g_pictures[g_current];
    GLint prev_tex = 0, prev_align = 4;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev_tex);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &prev_align);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int a : todo) {
        const Area &r = kAreas[a];
        if (p.rgb[a].empty()) scale(p, r.w, r.h, p.rgb[a], p.alpha[a]);
        glBindTexture(GL_TEXTURE_2D, color[a]);
        glTexSubImage2D(GL_TEXTURE_2D, 0, r.x, r.y, r.w, r.h, GL_RGB, GL_UNSIGNED_BYTE, p.rgb[a].data());
        glBindTexture(GL_TEXTURE_2D, alpha[a]);
        glTexSubImage2D(GL_TEXTURE_2D, 0, r.x, r.y, r.w, r.h, GL_ALPHA, GL_UNSIGNED_BYTE, p.alpha[a].data());
    }
    glBindTexture(GL_TEXTURE_2D, (GLuint)prev_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, prev_align);
    const GLenum err = glGetError();
    if (err != GL_NO_ERROR) pvz2_log("[menu-banner] GL error 0x%04x", (unsigned)err);
}

void patch_inflated(std::uint8_t *data, std::size_t n) {
    static const std::u16string kTitle = u"[PERSISTENT_MESSAGING_OFFLINE]\n";
    static const std::u16string kContent = u"\n\n[PERSISTENT_MESSAGING_OFFLINE_CONTENT]\n";
    static const std::u16string kDesc = u"\n\n[PERSISTENT_MESSAGING_OFFLINE_DESCRIPTION]\n";
    static const std::uint8_t kProbe[] = {'[', 0, 'P', 0, 'E', 0, 'R', 0, 'S', 0, 'I', 0, 'S', 0, 'T', 0};
    if (data == nullptr || n < 256) return;
    const std::uint8_t *hit = std::search(data, data + n, kProbe, kProbe + sizeof(kProbe));
    if (hit == data + n) return;
    /* UTF-16 text: work on the even-aligned view that contains the hit. */
    const std::size_t shift = (std::size_t)(hit - data) & 1;
    auto *b = reinterpret_cast<char16_t *>(data + shift);
    auto *e = b + (n - shift) / 2;
    char16_t *t = const_cast<char16_t *>(find16(b, e, kTitle));
    if (t == nullptr) return;
    char16_t *t1 = t + kTitle.size();
    char16_t *c = const_cast<char16_t *>(find16(t1, e, kContent));
    if (c == nullptr) return;
    char16_t *t2 = c + kContent.size();
    char16_t *d = const_cast<char16_t *>(find16(t2, e, kDesc));
    if (d == nullptr) return;
    char16_t *t3 = d + kDesc.size();
    char16_t *t3e = t3;
    while (t3e < e && *t3e != u'\n') ++t3e;

    /* The description of the server's banner: waits for it a little (this runs once, at boot), then uses the
     * copy kept from the last run. */
    std::map<std::string, std::string> text;
    {
        std::unique_lock<std::mutex> lk(g_lock);
        if (!g_started) {
            g_started = true;
            std::thread(fetch).detach();
        }
        g_cv.wait_for(lk, std::chrono::milliseconds(2500), [] { return g_described; });
        if (g_described) {
            text = g_text;
        } else {
            std::vector<std::uint8_t> kept = host_files::read(kKeptDescription);
            std::vector<std::string> images;
            int interval = 8;
            parse_description(std::string(kept.begin(), kept.end()), text, images, interval);
        }
    }
    const std::u16string old1(t1, c), old2(t2, d), old3(t3, t3e);
    const bool spanish = old1.find(u"caminante") != std::u16string::npos || old1.find(u"Hola") != std::u16string::npos;
    const std::string lang = spanish ? "es" : "en";
    const auto pick = [&](const char *what, const std::u16string &old) {
        const auto it = text.find(std::string(what) + "." + lang);
        return it == text.end() ? old : utf16(it->second);
    };
    std::u16string n1 = pick("title", old1), n2 = pick("subtitle", old2);
    if (n1 == old1 && n2 == old2) return;
    /* Same room: title + content + description. The description (shown only while content downloads,
     * which never happens here) gives its room up, padded with spaces. */
    const std::size_t room = old1.size() + old2.size() + old3.size();
    if (n1.size() + n2.size() > room) {
        if (n1.size() > room) n1.resize(room);
        n2.resize(room - n1.size());
    }
    std::u16string block = n1 + kContent + n2 + kDesc;
    block.append(room - n1.size() - n2.size(), u' ');
    const std::size_t span = (std::size_t)(t3e - t1);
    if (block.size() != span) return; /* never change the file's size */
    std::memcpy(t1, block.data(), span * 2);
    pvz2_log("[menu-banner] main menu text replaced (%s): %zu + %zu characters", lang.c_str(), n1.size(), n2.size());
}

}  // namespace menu_banner
}  // namespace pvz2native
