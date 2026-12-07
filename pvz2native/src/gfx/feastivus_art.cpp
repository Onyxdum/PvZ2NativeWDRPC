#include <pvz2native/gfx/feastivus_art.h>

#include <pvz2native/config.h>
#include <pvz2native/game/symbols.h>
#include <pvz2native/host_files.h>
#include <pvz2native/log.h>
#include <pvz2native/version_select.h>

#include <glad/gl.h>
#include <zlib.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace pvz2native {
namespace feastivus_art {
namespace {

/* --- where things are (resource manifests of the two OBBs; positions only) ------------------------------- */

struct Rect {
    int x, y, w, h;
};
/* Index 0/1/2 = the 384/768/1536 art (4.5.2 atlas sides 512/1024/2048). */
constexpr const char *kRes[3] = {"384", "768", "1536"};
constexpr int kDim452[3] = {512, 1024, 2048};
/* 4.5.2, ATLAS_UI_WORLDMAP_<res>_00: the default LOD banner's pictures. */
constexpr Rect kCap[3] = {{481, 142, 18, 63}, {965, 278, 35, 125}, {1058, 1011, 70, 250}};       /* LOD_MINI_CAP */
constexpr Rect kStretch[3] = {{502, 81, 3, 63}, {1011, 1, 5, 125}, {2012, 1, 10, 250}};          /* LOD_MINI_STRETCH */
constexpr Rect kPinata[3] = {{383, 142, 50, 63}, {757, 278, 99, 125}, {801, 528, 198, 250}};     /* LOD_PINATA */
constexpr Rect kZombies[3] = {{253, 1, 132, 80}, {503, 1, 264, 159}, {1003, 1, 527, 318}};       /* LOD_ZOMBIES2 */
constexpr Rect kProgPinata[3] = {{372, 285, 22, 21}, {473, 548, 45, 43}, {828, 1066, 89, 85}};   /* PROGRESS_PINATA_SM */
constexpr Rect kProgMega[3] = {{348, 285, 22, 21}, {757, 546, 45, 43}, {737, 1058, 89, 85}};     /* PROGRESS_MEGAPINATA_SM */
/* 6.6.1, ATLAS_UI_WORLDMAP_<res>_00: Feastivus. */
constexpr Rect kGift[3] = {{436, 568, 50, 63}, {520, 1127, 99, 125}, {1029, 2236, 198, 250}};    /* LOD_GIFT */
constexpr Rect kEndcap[3] = {{479, 427, 18, 63}, {968, 446, 35, 125}, {1924, 884, 70, 250}};     /* ..._BG_ENDCAP_ARGYLE */
constexpr Rect kArgyle[3] = {{269, 147, 153, 63}, {533, 289, 306, 125}, {1059, 572, 612, 250}};  /* ..._BG_ARGYLE */
constexpr Rect kCone[3] = {{172, 560, 54, 75}, {910, 1047, 108, 150}, {1805, 2078, 216, 300}};   /* ..._CONE_ZOMBIE */
constexpr Rect kProgPresent[3] = {{242, 740, 23, 22}, {941, 992, 46, 44}, {1644, 1438, 91, 87}}; /* PROGRESS_PRESENT_SM */
constexpr Rect kProgMegaPresent[3] = {{1, 734, 23, 22}, {773, 546, 46, 44}, {1536, 1081, 91, 87}}; /* PROGRESS_MEGAPRESENT_SM */

constexpr char kLodConfig[] = "userdata/cdn_server/lod_config.json.4.5";
constexpr char kHoliday[] = "\"xmas_prizes\"";
constexpr std::size_t kHashSpan = 65536;

/* --- OBB (RSB) reading ------------------------------------------------------------------------------------ */

std::uint32_t le32(const std::uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (std::uint32_t)p[3] << 24; }

bool read_at(std::FILE *f, std::uint64_t off, void *dst, std::size_t n) {
#ifdef _WIN32
    if (_fseeki64(f, (long long)off, SEEK_SET) != 0) return false;
#else
    if (fseeko(f, (off_t)off, SEEK_SET) != 0) return false;
#endif
    return std::fread(dst, 1, n, f) == n;
}

struct Atlas {
    int w = 0, h = 0;
    std::vector<std::uint8_t> etc1, alpha; /* ETC1 blocks, then the 8-bit alpha plane */
};

/* The single atlas of packet `group` (format 147: ETC1 followed by an A8 plane). */
bool read_atlas(const std::string &obb, const std::string &group, Atlas &out) {
    std::FILE *f = std::fopen(obb.c_str(), "rb");
    if (!f) return false;
    bool ok = false;
    std::uint8_t hdr[0x70];
    if (read_at(f, 0, hdr, sizeof(hdr)) && std::memcmp(hdr, "1bsr", 4) == 0) {
        const std::uint32_t n = le32(hdr + 4 + 9 * 4), beg = le32(hdr + 4 + 10 * 4), each = le32(hdr + 4 + 11 * 4);
        const std::uint32_t ptx_beg = le32(hdr + 4 + 21 * 4), ptx_each = le32(hdr + 4 + 22 * 4);
        std::vector<std::uint8_t> e(each);
        for (std::uint32_t i = 0; i < n && !ok && each >= 204; ++i) {
            if (!read_at(f, (std::uint64_t)beg + (std::uint64_t)i * each, e.data(), each)) break;
            if (std::strncmp((const char *)e.data(), group.c_str(), 128) != 0) continue;
            const std::uint32_t off = le32(&e[128]), ptx_n = le32(&e[128 + 17 * 4]), ptx_i = le32(&e[128 + 18 * 4]);
            std::uint8_t p[52], t[16];
            if (ptx_n != 1 || !read_at(f, off, p, sizeof(p)) || std::memcmp(p, "pgsr", 4) != 0) break;
            if (!read_at(f, (std::uint64_t)ptx_beg + (std::uint64_t)ptx_i * ptx_each, t, sizeof(t))) break;
            const int w = (int)le32(t), h = (int)le32(t + 4), fmt = (int)le32(t + 12);
            const std::uint32_t flags = le32(p + 16), part = le32(p + 40), zsize = le32(p + 44), size = le32(p + 48);
            const std::size_t etc_n = (std::size_t)w * h / 2, a_n = (std::size_t)w * h;
            if (fmt != 147 || w <= 0 || h <= 0 || size < etc_n + a_n) break;
            std::vector<std::uint8_t> raw((flags & 2) ? zsize : size), data(size);
            if (!read_at(f, (std::uint64_t)off + part, raw.data(), raw.size())) break;
            if (flags & 2) {
                uLongf got = size;
                if (uncompress(data.data(), &got, raw.data(), (uLong)raw.size()) != Z_OK || got < etc_n + a_n) break;
            } else {
                data.swap(raw);
            }
            out.w = w;
            out.h = h;
            out.etc1.assign(data.begin(), data.begin() + (long)etc_n);
            out.alpha.assign(data.begin() + (long)etc_n, data.begin() + (long)(etc_n + a_n));
            ok = true;
        }
    }
    std::fclose(f);
    return ok;
}

std::uint64_t fnv(const std::uint8_t *p, std::size_t n) {
    std::uint64_t h = 1469598103934665603ull;
    for (std::size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull;
    return h;
}

/* --- ETC1 (only the rectangles needed) ---------------------------------------------------------------------- */

void etc1_block(const std::uint8_t *b, std::uint8_t rgb[16][3]) {
    static const int kMod[8][4] = {{2, 8, -2, -8},     {5, 17, -5, -17},   {9, 29, -9, -29},   {13, 42, -13, -42},
                                   {18, 60, -18, -60}, {24, 80, -24, -80}, {33, 106, -33, -106}, {47, 183, -47, -183}};
    const std::uint32_t hi = (std::uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
    const std::uint32_t lo = (std::uint32_t)b[4] << 24 | b[5] << 16 | b[6] << 8 | b[7];
    int base[2][3];
    if (hi & 2) { /* differential */
        for (int c = 0; c < 3; ++c) {
            const int v = (int)(hi >> (27 - 8 * c)) & 31;
            int d = (int)(hi >> (24 - 8 * c)) & 7;
            if (d >= 4) d -= 8;
            const int v2 = std::clamp(v + d, 0, 31);
            base[0][c] = (v << 3) | (v >> 2);
            base[1][c] = (v2 << 3) | (v2 >> 2);
        }
    } else {
        for (int c = 0; c < 3; ++c) {
            const int a = (int)(hi >> (28 - 8 * c)) & 15, b2 = (int)(hi >> (24 - 8 * c)) & 15;
            base[0][c] = a * 17;
            base[1][c] = b2 * 17;
        }
    }
    const int table[2] = {(int)(hi >> 5) & 7, (int)(hi >> 2) & 7};
    const bool flip = hi & 1;
    for (int x = 0; x < 4; ++x)
        for (int y = 0; y < 4; ++y) {
            const int i = x * 4 + y;
            const int idx = (int)(((lo >> (i + 16)) & 1) << 1 | ((lo >> i) & 1));
            const int sb = flip ? (y >= 2) : (x >= 2);
            const int m = kMod[table[sb]][idx];
            for (int c = 0; c < 3; ++c) rgb[y * 4 + x][c] = (std::uint8_t)std::clamp(base[sb][c] + m, 0, 255);
        }
}

/* RGBA of one rectangle of an atlas. */
std::vector<std::uint8_t> crop(const Atlas &a, const Rect &r) {
    std::vector<std::uint8_t> out((std::size_t)r.w * r.h * 4, 0);
    const int bw = a.w / 4;
    std::uint8_t px[16][3];
    for (int by = r.y / 4; by <= (r.y + r.h - 1) / 4; ++by)
        for (int bx = r.x / 4; bx <= (r.x + r.w - 1) / 4; ++bx) {
            etc1_block(&a.etc1[((std::size_t)by * bw + bx) * 8], px);
            for (int k = 0; k < 16; ++k) {
                const int x = bx * 4 + (k & 3), y = by * 4 + (k >> 2);
                if (x < r.x || y < r.y || x >= r.x + r.w || y >= r.y + r.h) continue;
                std::uint8_t *o = &out[((std::size_t)(y - r.y) * r.w + (x - r.x)) * 4];
                o[0] = px[k][0];
                o[1] = px[k][1];
                o[2] = px[k][2];
                o[3] = a.alpha[(std::size_t)y * a.w + x];
            }
        }
    return out;
}

/* src (sw x sh RGBA) into a w x h area: `fit` keeps the aspect (bottom-centred, transparent around), else
 * stretches. Bilinear. Splits into RGB and alpha planes. */
void place(const std::vector<std::uint8_t> &src, int sw, int sh, int w, int h, bool fit, std::vector<std::uint8_t> &rgb,
           std::vector<std::uint8_t> &alpha) {
    rgb.assign((std::size_t)w * h * 3, 0);
    alpha.assign((std::size_t)w * h, 0);
    float sx = (float)sw / (float)w, sy = (float)sh / (float)h, ox = 0.f, oy = 0.f;
    if (fit) {
        const float s = std::max(sx, sy);
        sx = sy = s;
        ox = ((float)w - (float)sw / s) * 0.5f;
        oy = (float)h - (float)sh / s;
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float fx = ((float)x + 0.5f - ox) * sx - 0.5f, fy = ((float)y + 0.5f - oy) * sy - 0.5f;
            if (fx < -0.5f || fy < -0.5f || fx > (float)sw - 0.5f || fy > (float)sh - 0.5f) continue;
            const int x0 = std::clamp((int)std::floor(fx), 0, sw - 1), y0 = std::clamp((int)std::floor(fy), 0, sh - 1);
            const int x1 = std::min(x0 + 1, sw - 1), y1 = std::min(y0 + 1, sh - 1);
            const float tx = std::clamp(fx - (float)x0, 0.f, 1.f), ty = std::clamp(fy - (float)y0, 0.f, 1.f);
            for (int c = 0; c < 4; ++c) {
                const auto at = [&](int xx, int yy) { return (float)src[((std::size_t)yy * sw + xx) * 4 + c]; };
                const float v = (at(x0, y0) * (1 - tx) + at(x1, y0) * tx) * (1 - ty) + (at(x0, y1) * (1 - tx) + at(x1, y1) * tx) * ty;
                const auto b = (std::uint8_t)std::lround(std::clamp(v, 0.f, 255.f));
                if (c < 3) rgb[((std::size_t)y * w + x) * 3 + c] = b;
                else alpha[(std::size_t)y * w + x] = b;
            }
        }
}

/* --- state -------------------------------------------------------------------------------------------------- */

struct Patch {
    Rect to;
    std::vector<std::uint8_t> rgb, alpha;
};

std::mutex g_lock;
bool g_checked = false, g_on = false; /* a Feastivus day now (checked once per run) */
bool g_own_loaded = false;
std::uint64_t g_own_etc[3] = {}, g_own_alpha[3] = {}; /* hashes of this OBB's atlases (0 = not read) */
std::uint32_t g_color[3] = {}, g_alpha_tex[3] = {};
bool g_dirty[3] = {};
bool g_loading[3] = {};
std::vector<Patch> g_patches[3];

bool is_452() { return std::strcmp(sym().version, "4.5.2") == 0; }

/* Today is a day of a "xmas_prizes" schedule in the server's lod_config for 4.5.2. */
bool feastivus_today() {
    const std::vector<std::uint8_t> bytes = host_files::read(kLodConfig);
    if (bytes.empty()) return false;
    const std::string t(bytes.begin(), bytes.end());
    const long long now = (long long)std::time(nullptr);
    for (std::size_t at = t.find(kHoliday); at != std::string::npos; at = t.find(kHoliday, at + 1)) {
        /* the schedule object around it */
        int depth = 0;
        std::size_t b = at;
        while (b > 0) {
            --b;
            if (t[b] == '}') ++depth;
            else if (t[b] == '{' && depth-- == 0) break;
        }
        std::size_t e = at;
        depth = 0;
        while (e < t.size()) {
            if (t[e] == '{') ++depth;
            else if (t[e] == '}' && depth-- == 0) break;
            ++e;
        }
        const std::string o = t.substr(b, e - b);
        const auto num = [&](const char *key, long long dflt) {
            const std::size_t k = o.find(key);
            if (k == std::string::npos) return dflt;
            const std::size_t c = o.find(':', k);
            return c == std::string::npos ? dflt : std::atoll(o.c_str() + c + 1);
        };
        const long long start = num("\"StartDate\"", -1), days = num("\"NumberOfDaysAvailable\"", 1);
        if (start >= 0 && now >= start && now < start + days * 86400) return true;
    }
    return false;
}

std::string own_obb() { return pvz2_config()->obb_path; }

/* [paths] obb_661, else versions/6.6.1/<the .obb there>, else "" */
std::string obb_661() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const char *set = pvz2_config()->obb_661_path;
    if (set[0] != '\0' && fs::is_regular_file(fs::u8path(set), ec)) return set;
    const char *dir = pvz2_version_dir();
    if (dir == nullptr || dir[0] == '\0') return {};
    const fs::path d = fs::path(dir).parent_path().parent_path() / "6.6.1";
    for (const auto &it : fs::directory_iterator(d, ec)) {
        if (it.path().extension() == ".obb") return it.path().string();
    }
    return {};
}

/* Once per run (on the first possible upload): is it Feastivus, and what do this OBB's atlases look like. */
void prepare() {
    if (g_checked) return;
    g_checked = true;
    if (!is_452()) return;
    g_on = feastivus_today();
    if (!g_on) return;
    if (obb_661().empty()) {
        pvz2_log("[feastivus-art] Feastivus today, but no 6.6.1 install next to this one: default banner stays");
        g_on = false;
        return;
    }
    for (int r = 0; r < 3; ++r) {
        Atlas a;
        if (!read_atlas(own_obb(), std::string("UI_WorldMap_") + kRes[r], a) || a.w != kDim452[r]) continue;
        g_own_etc[r] = fnv(a.etc1.data(), std::min(kHashSpan, a.etc1.size()));
        g_own_alpha[r] = fnv(a.alpha.data(), std::min(kHashSpan, a.alpha.size()));
    }
    pvz2_log("[feastivus-art] Feastivus today: the map banner takes 6.6.1's Feastivus pictures");
}

int res_of_dim(int dim) {
    for (int r = 0; r < 3; ++r)
        if (kDim452[r] == dim) return r;
    return -1;
}

/* Worker: 6.6.1's atlas of the same resolution, cropped and fitted into 4.5.2's rectangles. */
void load_patches(int r) {
    Atlas a;
    std::vector<Patch> out;
    if (read_atlas(obb_661(), std::string("UI_WorldMap_") + kRes[r], a)) {
        const auto add = [&](const Rect &from, const Rect &to, bool fit) {
            const std::vector<std::uint8_t> src = crop(a, from);
            Patch p;
            p.to = to;
            place(src, from.w, from.h, to.w, to.h, fit, p.rgb, p.alpha);
            out.push_back(std::move(p));
        };
        add(kGift[r], kPinata[r], false);
        add(kEndcap[r], kCap[r], false);
        /* the stretched middle: a slice of the argyle as wide as the stretch image */
        const Rect slice = {kArgyle[r].x + kArgyle[r].w / 2 - kStretch[r].w / 2, kArgyle[r].y, kStretch[r].w, kArgyle[r].h};
        add(slice, kStretch[r], false);
        add(kCone[r], kZombies[r], true);
        /* the banner's row of prizes still to win: gifts instead of piñatas */
        add(kProgPresent[r], kProgPinata[r], true);
        add(kProgMegaPresent[r], kProgMega[r], true);
        pvz2_log("[feastivus-art] %s pictures read from 6.6.1 (%dx%d atlas)", kRes[r], a.w, a.h);
    } else {
        pvz2_log("[feastivus-art] could not read UI_WorldMap_%s from the 6.6.1 OBB", kRes[r]);
    }
    std::lock_guard<std::mutex> lk(g_lock);
    g_patches[r] = std::move(out);
    g_loading[r] = false;
    g_dirty[r] = true;
}

}  // namespace

int match_color(const void *etc1, int image_size, int width, int height) {
    if (width != height || res_of_dim(width) < 0 || etc1 == nullptr) return 0;
    std::lock_guard<std::mutex> lk(g_lock);
    prepare();
    const int r = res_of_dim(width);
    if (!g_on || g_own_etc[r] == 0 || (std::size_t)image_size < kHashSpan) return 0;
    return fnv((const std::uint8_t *)etc1, kHashSpan) == g_own_etc[r] ? width : 0;
}

int match_alpha(const void *alpha, int width, int height) {
    if (width != height || res_of_dim(width) < 0 || alpha == nullptr) return 0;
    std::lock_guard<std::mutex> lk(g_lock);
    prepare();
    const int r = res_of_dim(width);
    if (!g_on || g_own_alpha[r] == 0) return 0;
    return fnv((const std::uint8_t *)alpha, kHashSpan) == g_own_alpha[r] ? width : 0;
}

void uploaded(int dim, bool alpha, std::uint32_t texture) {
    const int r = res_of_dim(dim);
    if (r < 0) return;
    std::lock_guard<std::mutex> lk(g_lock);
    (alpha ? g_alpha_tex : g_color)[r] = texture;
    g_dirty[r] = true;
    pvz2_log("[feastivus-art] world map atlas %dpx %s -> texture %u", dim, alpha ? "alpha" : "colour", texture);
    if (g_patches[r].empty() && !g_loading[r]) {
        g_loading[r] = true;
        std::thread(load_patches, r).detach();
    }
}

void deleted(std::uint32_t texture) {
    if (texture == 0) return;
    std::lock_guard<std::mutex> lk(g_lock);
    for (int r = 0; r < 3; ++r) {
        if (g_color[r] == texture) g_color[r] = 0;
        if (g_alpha_tex[r] == texture) g_alpha_tex[r] = 0;
    }
}

void tick_gl() {
    std::lock_guard<std::mutex> lk(g_lock);
    if (!g_on) return;
    for (int r = 0; r < 3; ++r) {
        if (!g_dirty[r] || g_color[r] == 0 || g_alpha_tex[r] == 0 || g_patches[r].empty()) continue;
        g_dirty[r] = false;
        GLint prev_tex = 0, prev_align = 4;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev_tex);
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &prev_align);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        for (const Patch &p : g_patches[r]) {
            glBindTexture(GL_TEXTURE_2D, g_color[r]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, p.to.x, p.to.y, p.to.w, p.to.h, GL_RGB, GL_UNSIGNED_BYTE, p.rgb.data());
            glBindTexture(GL_TEXTURE_2D, g_alpha_tex[r]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, p.to.x, p.to.y, p.to.w, p.to.h, GL_ALPHA, GL_UNSIGNED_BYTE, p.alpha.data());
        }
        glBindTexture(GL_TEXTURE_2D, (GLuint)prev_tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, prev_align);
        const GLenum err = glGetError();
        pvz2_log("[feastivus-art] banner painted into the %s atlas%s", kRes[r],
                 err != GL_NO_ERROR ? " (GL error)" : "");
    }
}

}  // namespace feastivus_art
}  // namespace pvz2native
