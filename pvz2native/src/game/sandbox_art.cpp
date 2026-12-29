/* sandbox_art.cpp -- the game's pictures for the Sandbox editor's lawn, from the player's .obb (see sandbox_art.h). */

#include <pvz2native/game/sandbox_art.h>
#include <pvz2native/gfx/etc1.h>
#include <pvz2native/log.h>
#include <pvz2native/rton_tree.h>

#include <zlib.h>

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace pvz2native {
namespace sandbox_art {
namespace {

using Bytes = std::vector<std::uint8_t>;

std::uint32_t rd32(const std::uint8_t *p) {
    return (std::uint32_t)p[0] | ((std::uint32_t)p[1] << 8) | ((std::uint32_t)p[2] << 16) | ((std::uint32_t)p[3] << 24);
}

/* ---- the .obb ---------------------------------------------------------------------------------------- */

struct PackedFile {
    std::string name;
    bool picture = false;
    std::uint32_t off = 0, size = 0;
    int w = 0, h = 0;
};

/* A group's file list: a trie of 32-bit cells, the low byte a character and the rest the cell where the branch
 * with the same prefix goes on. */
std::vector<PackedFile> read_trie(const Bytes &b) {
    std::vector<PackedFile> out;
    const std::size_t cells = b.size() / 4;
    std::unordered_map<std::size_t, std::string> pending;
    std::string name;
    for (std::size_t i = 0; i < cells;) {
        if (auto it = pending.find(i); it != pending.end()) {
            name = std::move(it->second);
            pending.erase(it);
        }
        const std::uint32_t w = rd32(&b[i * 4]);
        ++i;
        if (w >> 8) pending[w >> 8] = name;
        if (const char ch = (char)(w & 0xff)) {
            name.push_back(ch);
            continue;
        }
        PackedFile f;
        f.picture = i < cells && rd32(&b[i * 4]) == 1;
        const std::size_t len = f.picture ? 8 : 3;
        if (i + len > cells) break;
        f.name = std::move(name);
        f.off = rd32(&b[(i + 1) * 4]);
        f.size = rd32(&b[(i + 2) * 4]);
        if (f.picture) {
            f.w = (int)rd32(&b[(i + 6) * 4]);
            f.h = (int)rd32(&b[(i + 7) * 4]);
        }
        out.push_back(std::move(f));
        i += len;
        name.clear();
    }
    return out;
}

/* A picture of the game: a rectangle of an atlas. */
struct Cut {
    std::string group, atlas;
    int x = 0, y = 0, w = 0, h = 0;
};

struct Obb {
    std::string path;
    std::FILE *file = nullptr;
    bool indexed = false, usable = false;
    std::unordered_map<std::string, std::uint32_t> groups; /* name -> offset */
    std::unordered_map<std::string, Cut> cuts[2];          /* picture id -> where; [0] = 1536, [1] = 768 */
    std::unordered_map<std::string, std::string> animations; /* a plant's animation -> its group */
    /* The part of a group unpacked last: the pieces that follow usually come from the same one. */
    std::string part_group;
    int part_index = -1;
    Bytes part;
    std::vector<PackedFile> part_files;

    void read_at(std::uint64_t off, void *dst, std::size_t n) {
        if (!file || std::fseek(file, (long)off, SEEK_SET) != 0 || std::fread(dst, 1, n, file) != n)
            throw std::runtime_error("short read");
    }

    /* Unpacks part 0 (data) or 1 (pictures) of a group into `part`. */
    void unpack(const std::string &group, int index) {
        if (part_group == group && part_index == index) return;
        part_index = -1;
        const auto it = groups.find(group);
        if (it == groups.end()) throw std::runtime_error("no group " + group);
        const std::uint64_t base = it->second;
        std::uint8_t h[0x60];
        read_at(base, h, sizeof(h));
        if (std::memcmp(h, "pgsr", 4) != 0) throw std::runtime_error("not a group: " + group);
        const std::uint8_t *e = h + 0x18 + index * 0x10;
        const std::uint32_t off = rd32(e), packed = rd32(e + 4), size = rd32(e + 8), names = rd32(h + 0x48);
        constexpr std::uint32_t kMax = 128u << 20;
        if (packed > kMax || size > kMax || names > (4u << 20)) throw std::runtime_error("bad sizes in " + group);
        Bytes trie(names);
        read_at(base + rd32(h + 0x4c), trie.data(), trie.size());
        part_files = read_trie(trie);
        Bytes raw(packed);
        read_at(base + off, raw.data(), raw.size());
        if (rd32(h + 0x10) & (index == 0 ? 2u : 1u)) {
            part.resize(size);
            uLongf got = size;
            if (uncompress(part.data(), &got, raw.data(), packed) != Z_OK) throw std::runtime_error("bad data in " + group);
            part.resize(got);
        } else {
            part = std::move(raw);
        }
        part_group = group;
        part_index = index;
    }

    /* The bytes of the file of the unpacked part whose name ends in `tail`. */
    const PackedFile &find(const std::string &tail) const {
        for (const PackedFile &f : part_files)
            if (f.picture == (part_index == 1) && f.name.size() >= tail.size() &&
                f.name.compare(f.name.size() - tail.size(), tail.size(), tail) == 0) {
                if (f.off > part.size() || f.size > part.size() - f.off) break;
                return f;
            }
        throw std::runtime_error("no file " + tail);
    }

    void close() {
        if (file) std::fclose(file);
        file = nullptr;
        part_index = -1;
        part_group.clear();
        Bytes().swap(part);
        part_files.clear();
    }
};

bool wanted(const std::string &id) {
    static const char *const kPrefixes[] = {
        "IMAGE_PLANT_",              "IMAGE_BACKGROUNDS_",         "IMAGE_GRAVESTONES_",
        "IMAGE_RAILCART_COWBOY_",    "IMAGE_MINIGAME_POTION_",     "IMAGE_EFFECTS_TILESLIDER_ICEAGE_",
        "IMAGE_EFFECTS_FROSTBITE_",  "IMAGE_EFFECTS_STAR_OBJECTIVE_",         "IMAGE_EFFECTS_SODROLL_",
    };
    for (const char *p : kPrefixes)
        if (id.compare(0, std::strlen(p), p) == 0) return true;
    return false;
}

int int_of(const RtonNode &n, const char *key) {
    const RtonNode *v = n.get(key);
    return v && v->kind == RtonNode::Int ? (int)v->i : 0;
}

std::string str_of(const RtonNode &n, const char *key) {
    const RtonNode *v = n.get(key);
    return v && v->kind == RtonNode::Str ? v->s : std::string();
}

/* The game's list of resources says which atlas a picture is in, and where. */
void read_index(Obb &o) {
    std::uint8_t h[0x40];
    o.read_at(0, h, sizeof(h));
    const std::uint32_t count = rd32(h + 0x28), at = rd32(h + 0x2c), each = rd32(h + 0x30);
    if (std::memcmp(h, "1bsr", 4) != 0 || count > 100000 || each < 0x88 || each > 0x1000)
        throw std::runtime_error("not an .obb of the game");
    Bytes table((std::size_t)count * each);
    o.read_at(at, table.data(), table.size());
    for (std::uint32_t i = 0; i < count; ++i) {
        const char *name = (const char *)&table[(std::size_t)i * each];
        o.groups[std::string(name, strnlen(name, 0x80))] = rd32(&table[(std::size_t)i * each + 0x80]);
    }

    o.unpack("__MANIFESTGROUP__", 0);
    const PackedFile &f = o.find("RESOURCES.RTON");
    RtonNode root;
    if (!rton_parse(Bytes(o.part.begin() + f.off, o.part.begin() + f.off + f.size), root))
        throw std::runtime_error("the list of resources cannot be read");
    const RtonNode *groups = root.get("groups");
    if (!groups) throw std::runtime_error("the list of resources is empty");
    static const std::string kAtlas = "ATLASIMAGE_ATLAS_";
    for (const RtonNode &g : groups->a) {
        const std::string res = str_of(g, "res");
        const int size = res == "1536" ? 0 : res == "768" ? 1 : -1;
        const RtonNode *list = g.get("resources");
        if (!list) continue;
        const std::string group = str_of(g, "id");
        for (const RtonNode &r : list->a) {
            const std::string id = str_of(r, "id");
            if (id.compare(0, 14, "POPANIM_PLANT_") == 0) o.animations.emplace(id, group);
            const std::string parent = str_of(r, "parent");
            if (size < 0 || !wanted(id) || parent.compare(0, kAtlas.size(), kAtlas) != 0) continue;
            Cut c;
            c.group = group;
            c.atlas = "\\" + parent.substr(kAtlas.size()) + ".PTX";
            c.x = int_of(r, "ax");
            c.y = int_of(r, "ay");
            c.w = int_of(r, "aw");
            c.h = int_of(r, "ah");
            o.cuts[size].emplace(id, std::move(c));
        }
    }
}

/* ---- pictures ---------------------------------------------------------------------------------------- */

struct Image {
    int w = 0, h = 0;
    Bytes px; /* RGBA, the colour not multiplied by the alpha */
};

/* The atlases are RGBA, or ETC1 followed by eight bits of alpha per pixel. */
Image cut_out(Obb &o, const Cut &c, int x, int y, int w, int h) {
    o.unpack(c.group, 1);
    const PackedFile &f = o.find(c.atlas);
    x += c.x;
    y += c.y;
    if (f.w <= 0 || f.h <= 0 || f.w > 8192 || f.h > 8192 || x < 0 || y < 0 || w <= 0 || h <= 0 || w > f.w - x || h > f.h - y)
        throw std::runtime_error("bad rectangle in " + c.atlas);
    const std::uint8_t *src = o.part.data() + f.off;
    const std::size_t area = (std::size_t)f.w * f.h;
    Image im;
    im.w = w;
    im.h = h;
    im.px.resize((std::size_t)w * h * 4);
    if (f.size == area * 4) {
        for (int r = 0; r < h; ++r)
            std::memcpy(&im.px[(std::size_t)r * w * 4], src + ((std::size_t)(y + r) * f.w + x) * 4, (std::size_t)w * 4);
        return im;
    }
    if (f.size != area / 2 + area || f.w % 4 || f.h % 4) throw std::runtime_error("unknown format of " + c.atlas);
    /* Only the 4x4 blocks the rectangle touches. */
    const int bx = x / 4, by = y / 4, bw = (x + w + 3) / 4 - bx, bh = (y + h + 3) / 4 - by;
    Bytes blocks((std::size_t)bw * bh * 8), rgb;
    for (int r = 0; r < bh; ++r)
        std::memcpy(&blocks[(std::size_t)r * bw * 8], src + ((std::size_t)(by + r) * (f.w / 4) + bx) * 8, (std::size_t)bw * 8);
    if (!pvz2_etc1_decode(blocks.data(), (int)blocks.size(), bw * 4, bh * 4, rgb)) throw std::runtime_error("bad ETC1");
    const std::uint8_t *alpha = src + area / 2;
    for (int r = 0; r < h; ++r)
        for (int k = 0; k < w; ++k) {
            std::uint8_t *d = &im.px[((std::size_t)r * w + k) * 4];
            std::memcpy(d, &rgb[((std::size_t)(y - by * 4 + r) * (bw * 4) + (x - bx * 4 + k)) * 3], 3);
            d[3] = alpha[(std::size_t)(y + r) * f.w + x + k];
        }
    return im;
}

const Cut &cut_of(const Obb &o, const std::string &id, int size) {
    const auto it = o.cuts[size].find(id);
    if (it == o.cuts[size].end()) throw std::runtime_error("no picture " + id);
    return it->second;
}

/* x' = a x + b y + tx, y' = c x + d y + ty */
struct Matrix {
    double a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
};

Matrix operator*(const Matrix &m, const Matrix &n) {
    return {m.a * n.a + m.b * n.c, m.a * n.b + m.b * n.d, m.c * n.a + m.d * n.c, m.c * n.b + m.d * n.d,
            m.a * n.tx + m.b * n.ty + m.tx, m.c * n.tx + m.d * n.ty + m.ty};
}

struct Tint {
    float v[4] = {1, 1, 1, 1};
};

/* The canvas of a piece. The game's animations of a tile put its middle at (192, 228.5) and make it 128 by 153;
 * the canvas is the area around it, one and a half tiles each way. What stands on a tile has the tile's middle at
 * the middle of its own animation, (195, 195). */
constexpr double kTileX = 192, kTileTop = 152, kTileBottom = 305;
struct View { double x, y, w, h; };
constexpr View kPieceView{96, 95, 192, 228};
/* A plant can be taller than its tile and lean out of it: two and a half tiles each way. */
constexpr View kPlantView{32, 37.5, 320, 382};
constexpr double kPixels[2] = {1.28, 0.64}; /* per unit, by atlas size */

struct Canvas {
    int w, h;
    double scale;
    View view;
    std::vector<float> px; /* RGBA 0..1, multiplied by the alpha */

    explicit Canvas(int size, const View &v = kPieceView)
        : w((int)std::lround(v.w * kPixels[size])), h((int)std::lround(v.h * kPixels[size])), scale(kPixels[size]), view(v),
          px((std::size_t)w * h * 4) {}

    /* `m` takes the picture's own pixels to animation units; only the rows from `y0` to `y1` (units) are drawn. */
    void draw(const Image &im, const Matrix &m, const Tint &tint, double y0 = -1e9, double y1 = 1e9) {
        const Matrix t = Matrix{scale, 0, 0, scale, -view.x * scale, -view.y * scale} * m;
        const double det = t.a * t.d - t.b * t.c;
        if (std::fabs(det) < 1e-9) return;
        double left = 1e9, right = -1e9, top = 1e9, bottom = -1e9;
        for (int k = 0; k < 4; ++k) {
            const double cx = (k & 1) ? im.w : 0, cy = (k & 2) ? im.h : 0;
            const double X = t.a * cx + t.b * cy + t.tx, Y = t.c * cx + t.d * cy + t.ty;
            left = std::min(left, X), right = std::max(right, X), top = std::min(top, Y), bottom = std::max(bottom, Y);
        }
        const int px0 = (int)std::clamp(std::floor(left), 0.0, (double)w), px1 = (int)std::clamp(std::ceil(right), 0.0, (double)w);
        const int py0 = (int)std::clamp(std::floor(top), 0.0, (double)h), py1 = (int)std::clamp(std::ceil(bottom), 0.0, (double)h);
        for (int y = py0; y < py1; ++y) {
            const double unit = (y + 0.5) / scale + view.y;
            if (unit < y0 || unit >= y1) continue;
            for (int x = px0; x < px1; ++x) {
                const double X = x + 0.5 - t.tx, Y = y + 0.5 - t.ty;
                const double sx = (t.d * X - t.b * Y) / det - 0.5, sy = (t.a * Y - t.c * X) / det - 0.5;
                const int ix = (int)std::floor(sx), iy = (int)std::floor(sy);
                if (ix < -1 || iy < -1 || ix >= im.w || iy >= im.h) continue;
                const float fx = (float)(sx - ix), fy = (float)(sy - iy);
                float s[4] = {};
                for (int k = 0; k < 4; ++k) {
                    const int qx = ix + (k & 1), qy = iy + (k >> 1);
                    if (qx < 0 || qy < 0 || qx >= im.w || qy >= im.h) continue;
                    const std::uint8_t *p = &im.px[((std::size_t)qy * im.w + qx) * 4];
                    const float f = ((k & 1) ? fx : 1 - fx) * ((k >> 1) ? fy : 1 - fy) * p[3] / 255.0f;
                    for (int j = 0; j < 3; ++j) s[j] += f * p[j] / 255.0f;
                    s[3] += f;
                }
                float *d = &px[((std::size_t)y * w + x) * 4];
                const float a = s[3] * tint.v[3];
                for (int j = 0; j < 3; ++j) d[j] = s[j] * tint.v[j] * tint.v[3] + d[j] * (1 - a);
                d[3] = a + d[3] * (1 - a);
            }
        }
    }

    Image finish() const {
        Image im;
        im.w = w;
        im.h = h;
        im.px.resize(px.size());
        for (std::size_t i = 0; i < px.size(); i += 4) {
            const float a = px[i + 3];
            for (int j = 0; j < 3; ++j)
                im.px[i + j] = a > 0 ? (std::uint8_t)std::lround(std::clamp(px[i + j] / a, 0.0f, 1.0f) * 255) : 0;
            im.px[i + 3] = (std::uint8_t)std::lround(std::clamp(a, 0.0f, 1.0f) * 255);
        }
        return im;
    }
};

/* ---- the game's animations (PAM, version 6) ------------------------------------------------------------ */

struct Reader {
    const std::uint8_t *p, *end;
    void need(std::size_t n) const {
        if ((std::size_t)(end - p) < n) throw std::runtime_error("short animation");
    }
    const std::uint8_t *skip(std::size_t n) { need(n); p += n; return p - n; }
    int u8() { return *skip(1); }
    int u16() { const std::uint8_t *q = skip(2); return q[0] | (q[1] << 8); }
    int s16() { return (std::int16_t)u16(); }
    int s32() { return (int)rd32(skip(4)); }
    int count() { const int n = u8(); return n == 255 ? u16() : n; }
    std::string str() { const int n = u16(); return std::string((const char *)skip((std::size_t)n), (std::size_t)n); }
};

struct Pam {
    struct Picture { std::string id; int w, h; Matrix m; };
    struct Add { int layer, what; bool sprite; std::string name; };
    struct Move { int layer; Matrix m; bool tinted; Tint tint; };
    struct Frame { std::vector<int> gone; std::vector<Add> added; std::vector<Move> moved; };
    struct Sprite { std::string name; std::vector<Frame> frames; std::map<std::string, int> labels; };
    std::vector<Picture> pictures;
    std::vector<Sprite> sprites;
    Sprite main;

    static Matrix matrix(Reader &r, double unit) {
        Matrix m;
        m.a = r.s32() / unit;
        m.b = r.s32() / unit;
        m.c = r.s32() / unit;
        m.d = r.s32() / unit;
        return m;
    }

    static Sprite sprite(Reader &r) {
        Sprite s;
        s.name = r.str();
        r.str();
        r.skip(4); /* frames per second */
        const int n = r.u16();
        r.skip(4); /* the part of it that plays */
        s.frames.resize((std::size_t)n);
        for (Frame &f : s.frames) {
            const int has = r.u8();
            if (has & 1)
                for (int k = r.count(); k > 0; --k) {
                    const int id = r.u16() & 0x7ff;
                    f.gone.push_back(id == 0x7ff ? r.s32() : id);
                }
            if (has & 2)
                for (int k = r.count(); k > 0; --k) {
                    const int v = r.u16();
                    Add a;
                    a.layer = (v & 0x7ff) == 0x7ff ? r.s32() : v & 0x7ff;
                    a.what = r.u8();
                    if (a.what == 255) a.what = r.u16();
                    a.sprite = (v & 0x8000) != 0;
                    if (v & 0x2000) r.skip(2);
                    if (v & 0x1000) a.name = r.str();
                    if (v & 0x800) r.skip(4);
                    f.added.push_back(std::move(a));
                }
            if (has & 4)
                for (int k = r.count(); k > 0; --k) {
                    const int v = r.u16();
                    Move m;
                    m.layer = (v & 0x3ff) == 0x3ff ? r.s32() : v & 0x3ff;
                    if (v & 0x1000) {
                        m.m = matrix(r, 65536.0);
                    } else if (v & 0x4000) {
                        const double t = r.s16() / 1000.0;
                        m.m.a = m.m.d = std::cos(t);
                        m.m.c = std::sin(t);
                        m.m.b = -std::sin(t);
                    }
                    m.m.tx = ((v & 0x800) ? r.s32() : r.s16()) / 20.0;
                    m.m.ty = ((v & 0x800) ? r.s32() : r.s16()) / 20.0;
                    if (v & 0x8000) r.skip(8);
                    m.tinted = (v & 0x2000) != 0;
                    if (m.tinted)
                        for (float &c : m.tint.v) c = r.u8() / 255.0f;
                    if (v & 0x400) r.skip(2);
                    f.moved.push_back(m);
                }
            if (has & 8) s.labels.emplace(r.str(), (int)(&f - s.frames.data()));
            if (has & 32)
                for (int k = r.u8(); k > 0; --k) {
                    r.str();
                    r.str();
                }
        }
        return s;
    }

    explicit Pam(Reader r) {
        if (rd32(r.skip(4)) != 0xBAF01954u || r.s32() != 6) throw std::runtime_error("not a known animation");
        r.skip(1 + 4 + 4); /* frames per second, position, size */
        for (int n = r.u16(); n > 0; --n) {
            Picture p;
            const std::string name = r.str(); /* "file|ID" */
            p.id = name.substr(name.find('|') + 1);
            p.w = r.s16();
            p.h = r.s16();
            p.m = matrix(r, 65536.0 * 20.0);
            p.m.tx = r.s16() / 20.0;
            p.m.ty = r.s16() / 20.0;
            pictures.push_back(std::move(p));
        }
        for (int n = r.u16(); n > 0; --n) sprites.push_back(sprite(r));
        if (r.u8()) main = sprite(r);
    }

    /* `hidden` says by its name which layer is left out. */
    template <class Hidden, class Draw>
    void play(const Sprite &s, int frame, const Matrix &m, const Tint &tint, int depth, const Hidden &hidden,
              const Draw &draw) const {
        struct Layer { Add add; Matrix m; Tint tint; int since; };
        if (s.frames.empty() || depth > 16) return;
        frame = std::min(frame, (int)s.frames.size() - 1);
        std::map<int, Layer> layers; /* drawn in the order of their numbers */
        for (int i = 0; i <= frame; ++i) {
            const Frame &f = s.frames[(std::size_t)i];
            for (int id : f.gone) layers.erase(id);
            for (const Add &a : f.added) layers[a.layer] = Layer{a, {}, {}, i};
            for (const Move &v : f.moved)
                if (auto it = layers.find(v.layer); it != layers.end()) {
                    it->second.m = v.m;
                    if (v.tinted) it->second.tint = v.tint;
                }
        }
        for (const auto &[id, l] : layers) {
            Tint t;
            for (int k = 0; k < 4; ++k) t.v[k] = tint.v[k] * l.tint.v[k];
            const Matrix at = m * l.m;
            if (l.add.sprite) {
                if ((std::size_t)l.add.what >= sprites.size()) continue;
                const Sprite &q = sprites[(std::size_t)l.add.what];
                if (hidden(l.add.name.empty() ? q.name : l.add.name)) continue;
                if (!q.frames.empty()) play(q, (frame - l.since) % (int)q.frames.size(), at, t, depth + 1, hidden, draw);
            } else if ((std::size_t)l.add.what < pictures.size()) {
                const Picture &p = pictures[(std::size_t)l.add.what];
                draw(p, at * p.m, t);
            }
        }
    }
};

/* ---- the pieces ---------------------------------------------------------------------------------------- */

enum class On { Ground, Standing };

struct Piece {
    const char *name, *group, *animation;
    int frame;
    On on;
};

const Piece kPieces[] = {
    {"gravestone_egypt", "Egypt_Gravestone", "EGYPT_HIEROGLYPH", 0, On::Standing},
    {"gravestone_dark", "Tombstone_Dark_Base", "DARK_NOOP", 0, On::Standing},
    {"goldtile", "GoldTileModule", "GOLDTILE", 0, On::Ground},
    {"slider_up", "Slider_IceAge", "TILESLIDER_ICEAGE_UP", 0, On::Ground},
    {"slider_down", "Slider_IceAge", "TILESLIDER_ICEAGE_DOWN", 0, On::Ground},
    {"zombiepotion_speed", "GridItemZombiePotion", "POTION_SPEED", 49, On::Standing}, /* grown, out of the ground */
    {"zombiepotion_toughness", "GridItemZombiePotion", "POTION_POWER", 50, On::Standing},
    {"flame_spreader_trap", "FireTrapTileGroup", "FIRETILE", 0, On::Ground},
    {"zomboss_boulder_trap_falling_forward", "BoulderTrapTileGroup", "BOULDERTILE", 0, On::Ground},
    {"pt_alpha", "PowerTileModule", "LINKTILE_01", 65, On::Ground}, /* lit, or the sign is hard to see */
    {"pt_beta", "PowerTileModule", "LINKTILE_02", 65, On::Ground},
    {"pt_delta", "PowerTileModule", "LINKTILE_03", 65, On::Ground},
    {"pt_gamma", "PowerTileModule", "LINKTILE_04", 65, On::Ground},
    {"mold", "LevelCommon", "STAR_OBJECTIVE_MOLD", 0, On::Standing},
    {"flowers", "LevelCommon", "STAR_OBJECTIVE_FLOWER", 0, On::Standing},
    {"ice_back", "FrostbiteIceBlockPlantGroup", "FROSTBITE_ICE_BLOCK_PLANT_BEHIND", 0, On::Standing},
    {"ice_front", "FrostbiteIceBlockPlantGroup", "FROSTBITE_ICE_BLOCK_PLANT", 30, On::Standing},
};

/* A rail's ends are shorter than a tile and leave their open side at its edge. */
bool draw_rail_piece(Obb &o, const std::string &name, int size, Canvas &out) {
    const auto put = [&](const char *id, int edge, double y0, double y1) {
        const Cut &c = cut_of(o, std::string("IMAGE_RAILCART_COWBOY_") + id, size);
        const double k = 1 / kPixels[size], w = c.w * k, h = c.h * k;
        const double y = edge < 0 ? kTileTop : edge > 0 ? kTileBottom - h : (kTileTop + kTileBottom - h) / 2;
        out.draw(cut_out(o, c, 0, 0, c.w, c.h), Matrix{k, 0, 0, k, kTileX - w / 2, y}, Tint{}, y0, y1);
    };
    constexpr double kMiddle = (kTileTop + kTileBottom) / 2;
    if (name == "cart") put("MINING_CART", 0, -1e9, 1e9);
    else if (name == "rail_mid") put("MID", 0, -1e9, 1e9);
    else if (name == "rail_top") put("TOP", 1, -1e9, 1e9);
    else if (name == "rail_bottom") put("BOTTOM", -1, -1e9, 1e9);
    else if (name == "rail_single") {
        put("TOP", 1, -1e9, kMiddle);
        put("BOTTOM", -1, kMiddle, 1e9);
    } else {
        return false;
    }
    return true;
}

template <class Hidden>
void draw_animation(Obb &o, const Pam &pam, int frame, const Matrix &place, int size, const Hidden &hidden, Canvas &out) {
    std::unordered_map<std::string, Image> images;
    pam.play(pam.main, frame, place, Tint{}, 0, hidden, [&](const Pam::Picture &pic, const Matrix &m, const Tint &t) {
        if (t.v[3] <= 0) return;
        Image &im = images[pic.id];
        if (im.w == 0) {
            const Cut &c = cut_of(o, pic.id, size);
            im = cut_out(o, c, 0, 0, c.w, c.h);
        }
        out.draw(im, m * Matrix{(double)pic.w / im.w, 0, 0, (double)pic.h / im.h, 0, 0}, t);
    });
}

constexpr Matrix kStanding{1, 0, 0, 1, -3, 33.5};

Pam read_animation(Obb &o, const std::string &group, const std::string &name) {
    o.unpack(group, 0);
    const PackedFile &f = o.find("\\" + name + ".PAM");
    return Pam(Reader{o.part.data() + f.off, o.part.data() + f.off + f.size});
}

Image draw_piece(Obb &o, const std::string &name, int size) {
    Canvas out(size);
    if (draw_rail_piece(o, name, size, out)) return out.finish();
    if (name == "sodroll") { /* just begun: its left side at 22, its top at 206 */
        draw_animation(o, read_animation(o, "SodRollGroup_Common", "SODROLL"), 1, Matrix{1, 0, 0, 1, kTileX - 45, kTileTop - 206},
                       size, [](const std::string &) { return false; }, out);
        return out.finish();
    }
    for (const Piece &p : kPieces) {
        if (name != p.name) continue;
        const Pam pam = read_animation(o, std::string(p.group) + "_Common", p.animation);
        draw_animation(o, pam, p.frame, p.on == On::Standing ? kStanding : Matrix{}, size,
                       [](const std::string &) { return false; }, out);
        return out.finish();
    }
    throw std::runtime_error("unknown piece");
}

/* Plants whose animation is not called like their type. */
const char *const kPlantAnimations[][2] = {
    {"bloominghearts", "BLOOMING_HEARTS"},   {"blover", "BLOWVER"},
    {"cherry_bomb", "CHERRYBOMB"},           {"coldsnapdragon", "COLD_SNAPDRAGON"},
    {"empea", "EMPEACH"},                    {"holonut", "INFINUT"},
    {"kernelpult", "KERNALPULT"},            {"magnifyinggrass", "MAGNIFYING_GRASS"},
    {"perfumeshroom", "PERFSHROOM"},         {"phatbeet", "PHATBEETS"},
    {"primalpeashooter", "PRIMAL_PEASHOOTER"}, {"primalpotatomine", "PRIMAL_POTATOMINE"},
    {"primalsunflower", "PRIMAL_SUNFLOWER"}, {"primalwallnut", "PRIMAL_WALLNUT"},
    {"shrinkingviolet", "SHRINKING_VIOLET"}, {"twinsunflower", "SUNFLOWER_TWIN"},
    {"xshot", "ROTORUTABAGA"},
};

/* An animation holds every costume, the armour of the plant food and the marks where the game hangs other things;
 * the game shows them when they are needed. */
bool plant_extra(std::string name) {
    for (char &c : name)
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    const auto has = [&](const char *t) { return name.find(t) != std::string::npos; };
    return name.compare(0, 6, "custom") == 0 || name.compare(0, 7, "_custom") == 0 || has("armor") || has("swatch") ||
           has("butter") || has("flame_tag") || has("magnet_item");
}

Image draw_plant(Obb &o, const std::string &type, int size) {
    std::string name;
    for (char ch : type) name.push_back(ch >= 'a' && ch <= 'z' ? (char)(ch - 32) : ch);
    for (const auto &p : kPlantAnimations)
        if (type == p[0]) name = p[1];
    const auto group = o.animations.find("POPANIM_PLANT_" + name);
    if (group == o.animations.end()) throw std::runtime_error("no animation");
    const Pam pam = read_animation(o, group->second, name);
    int frame = 0;
    for (const char *l : {"idle", "idle1", "idle_stage1", "idle1_stage1", "idle1_1", "attack1"})
        if (const auto it = pam.main.labels.find(l); it != pam.main.labels.end()) {
            frame = it->second;
            break;
        }
    if (type == "citron") /* its "idle" starts with the glow of a full charge */
        if (const auto it = pam.main.labels.find("idle2"); it != pam.main.labels.end()) frame = it->second;
    Canvas out(size, kPlantView);
    draw_animation(o, pam, frame, kStanding, size, plant_extra, out);
    return out.finish();
}

Image trim(const Image &im) {
    int x0 = im.w, y0 = im.h, x1 = 0, y1 = 0;
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x)
            if (im.px[((std::size_t)y * im.w + x) * 4 + 3] > 24)
                x0 = std::min(x0, x), x1 = std::max(x1, x + 1), y0 = std::min(y0, y), y1 = std::max(y1, y + 1);
    if (x0 >= x1) throw std::runtime_error("empty picture");
    Image out;
    out.w = x1 - x0;
    out.h = y1 - y0;
    out.px.resize((std::size_t)out.w * out.h * 4);
    for (int y = 0; y < out.h; ++y)
        std::memcpy(&out.px[(std::size_t)y * out.w * 4], &im.px[((std::size_t)(y0 + y) * im.w + x0) * 4], (std::size_t)out.w * 4);
    return out;
}

Image crop(const Image &im, int x, int y, int w, int h) {
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > im.w || y + h > im.h) throw std::runtime_error("bad crop");
    Image out;
    out.w = w;
    out.h = h;
    out.px.resize((std::size_t)w * h * 4);
    for (int r = 0; r < h; ++r)
        std::memcpy(&out.px[(std::size_t)r * w * 4], &im.px[((std::size_t)(y + r) * im.w + x) * 4], (std::size_t)w * 4);
    return out;
}

/* Paints `top` over an opaque picture with its corner at (x, y). */
void paint_over(Image &im, const Image &top, int x, int y) {
    for (int r = std::max(0, -y); r < top.h && y + r < im.h; ++r)
        for (int c = std::max(0, -x); c < top.w && x + c < im.w; ++c) {
            const std::uint8_t *from = &top.px[((std::size_t)r * top.w + c) * 4];
            std::uint8_t *to = &im.px[((std::size_t)(y + r) * im.w + x + c) * 4];
            for (int j = 0; j < 3; ++j) to[j] = (std::uint8_t)((from[j] * from[3] + to[j] * (255 - from[3])) / 255);
        }
}

/* The part of a background that holds the lawn and a little around it, in pixels of the 768 atlases. */
constexpr int kAroundX = 234, kAroundY = 180, kAroundW = 778, kAroundH = 530;

/* The turf of Modern Day (or of the front lawn, always whole) on its bare earth. ROW_05's corner is at (230, 197) of
 * the background. The game does the same in the "sandbox.turf" hook of patches.cpp. */
void lay_turf(Obb &o, Image &im, const std::string &id, unsigned rows, int size, int k) {
    const Cut &whole = cut_of(o, id + "_ROW_05", size);
    const int left = 230 - kAroundX, above = 197 - kAroundY;
    for (int row = 0; row < 5; ++row) {
        if (((rows >> row) & 1u) == 0) continue;
        const int first = row;
        while (row < 4 && ((rows >> (row + 1)) & 1u) != 0) ++row;
        const int in = turf_edge_in(first, row);
        const int top = kTurfRowTop[first] * k, bottom = std::min(kTurfRowTop[row + 1] * k, whole.h);
        paint_over(im, cut_out(o, whole, 0, top, whole.w, bottom - top), left * k, top + above * k);
        if (first > 0) {
            const TurfEdge &e = kTurfEdges[first & 1];
            const Cut &c = cut_of(o, e.image, size);
            paint_over(im, cut_out(o, c, 0, 0, c.w, (e.top + in) * k), (e.x + left) * k, top + (above - e.top) * k);
        }
        if (row < 4) {
            const TurfEdge &e = kTurfEdges[row & 1];
            const Cut &c = cut_of(o, e.image, size);
            const int from = (e.bottom - in) * k;
            paint_over(im, cut_out(o, c, 0, from, c.w, c.h - from), (e.x + left) * k, bottom + (above - in) * k);
        }
    }
}

/* Just the tiles of a world's lawn: the page stretches the picture over its 9 by 5 grid. Every world draws them a
 * little bigger or smaller, so each one has its own edges: left, top, right and bottom, from the corner of the part
 * around the lawn and in pixels of the 1536 atlases. Both versions of the game have the same pictures. */
Image draw_lawn(Obb &o, const std::string &stage, int size) {
    static const struct {
        const char *stage, *image;
        int x0, y0, x1, y1;
    } kStages[] = {
        {"TutorialStage", "FRONTLAWN", 44, 43, 1519, 1006},
        {"EgyptStage", "EGYPT", 45, 43, 1510, 1013},
        {"PirateStage", "PIRATE", 43, 47, 1521, 1013},
        {"WestStage", "OLDWEST", 45, 48, 1502, 1014},
        {"FutureStage", "FUTURE_TEMP", 48, 42, 1518, 1006},
        {"DarkStage", "DARK", 42, 43, 1520, 1013},
        {"BeachStage", "BEACH", 52, 45, 1513, 1003},
        {"IceageStage", "ICEAGE", 46, 50, 1508, 1000},
        {"LostCityStage", "LOSTCITY", 48, 47, 1519, 1011},
        {"EightiesStage", "EIGHTIES", 43, 40, 1526, 1007},
        {"DinoStage", "DINO", 46, 45, 1519, 1012},
        {"ModernStage", "MODERN", 44, 43, 1519, 1006},
        {"JoustStage", "JOUST", 43, 45, 1518, 1004},
    };
    const int k = size == 0 ? 2 : 1;
    unsigned rows = 31;
    std::string name = stage;
    if (stage.size() == 16 && stage.compare(0, 11, "ModernRows_") == 0) {
        rows = 0;
        for (int row = 0; row < 5; ++row) rows |= (stage[11 + (std::size_t)row] == '1' ? 1u : 0u) << row;
        name = "ModernStage";
    }
    for (const auto &s : kStages) {
        if (name != s.stage) continue;
        const std::string id = std::string("IMAGE_BACKGROUNDS_") + s.image;
        Image im = cut_out(o, cut_of(o, id + "_TEXTURE", size), kAroundX * k, kAroundY * k, kAroundW * k, kAroundH * k);
        /* These two are bare earth; the turf is a picture of its own. */
        if (name == "ModernStage" || name == "TutorialStage") lay_turf(o, im, id, rows, size, k);
        /* Bare earth begins a little further in than the turf, which covers its rim of stone. */
        const int x0 = s.x0 + (rows != 31 ? 8 : 0), y0 = s.y0 + ((rows & 1) == 0 ? 8 : 0);
        return crop(im, x0 * k / 2, y0 * k / 2, (s.x1 - x0) * k / 2, (s.y1 - y0) * k / 2);
    }
    throw std::runtime_error("unknown stage");
}

Image draw(Obb &o, const std::string &kind, const std::string &what, int size) {
    if (kind == "lawn") return draw_lawn(o, what, size);
    if (kind == "tile") return draw_piece(o, what, size);
    if (kind == "icon") return trim(draw_piece(o, what, size));
    if (kind == "plank" && (what == "0" || what == "1")) {
        const int k = size == 0 ? 2 : 1;
        const Cut &c = cut_of(o, what == "0" ? "IMAGE_BACKGROUNDS_PIRATE_PLANK" : "IMAGE_BACKGROUNDS_PIRATE_PLANK_02", size);
        return cut_out(o, c, (what == "0" ? 25 : 24) * k, 6 * k, 328 * k, 98 * k);
    }
    if (kind == "plant") return draw_plant(o, what, size);
    if (kind == "sprout") return trim(draw_plant(o, what, size));
    throw std::runtime_error("unknown name");
}

struct Done {
    std::string body;
    const char *type = "";
};

std::mutex g_lock;
Obb g_obb;
std::unordered_map<std::string, Done> g_done; /* an empty body = this .obb does not have it */

void append(void *to, void *data, int n) { static_cast<std::string *>(to)->append((const char *)data, (std::size_t)n); }

}  // namespace

bool picture(const std::string &obb_path, const std::string &name, std::string &body, const char *&type) {
    std::lock_guard<std::mutex> lk(g_lock);
    if (const auto it = g_done.find(name); it != g_done.end()) {
        body = it->second.body;
        type = it->second.type;
        return !body.empty();
    }
    const std::size_t slash = name.find('/');
    if (slash == std::string::npos || name.size() > 80) return false;
    if (!g_obb.indexed) {
        g_obb.indexed = true;
        g_obb.path = obb_path;
        try {
            g_obb.file = std::fopen(obb_path.c_str(), "rb");
            read_index(g_obb);
            g_obb.usable = true;
            pvz2_log("[sandbox] editor pictures: %zu in the .obb", g_obb.cuts[0].size());
        } catch (const std::exception &e) {
            pvz2_log("[sandbox] the editor goes without the game's pictures: %s", e.what());
        }
    }
    if (!g_obb.usable) return false;
    if (!g_obb.file) g_obb.file = std::fopen(g_obb.path.c_str(), "rb");

    Done d;
    std::string why;
    for (int size = 0; size < 2 && d.body.empty(); ++size) {
        try {
            const Image im = draw(g_obb, name.substr(0, slash), name.substr(slash + 1), size);
            if (name.compare(0, slash, "lawn") == 0) {
                d.type = "image/jpeg";
                stbi_write_jpg_to_func(append, &d.body, im.w, im.h, 4, im.px.data(), 90);
            } else {
                d.type = "image/png";
                stbi_write_png_to_func(append, &d.body, im.w, im.h, 4, im.px.data(), im.w * 4);
            }
        } catch (const std::exception &e) {
            if (why.empty()) why = e.what();
        }
    }
    if (d.body.empty()) pvz2_log("[sandbox] no editor picture for %s: %s", name.c_str(), why.c_str());
    body = d.body;
    type = d.type;
    if (g_done.size() < 400) g_done.emplace(name, std::move(d));
    return !body.empty();
}

void rest() {
    std::lock_guard<std::mutex> lk(g_lock);
    g_obb.close();
}

}  // namespace sandbox_art
}  // namespace pvz2native
