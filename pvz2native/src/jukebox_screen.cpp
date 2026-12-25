/* jukebox_screen.cpp -- see jukebox_screen.h. Same panel art and font as the friends and achievements lists. */

#include <pvz2native/jukebox_screen.h>

#include <pvz2native/achievement_catalog.h>
#include <pvz2native/audio/jukebox_player.h>
#include <pvz2native/config.h>
#include <pvz2native/config_screen.h>
#include <pvz2native/dex/config_store.h>
#include <pvz2native/host_assets.h>
#include <pvz2native/input/gamepad.h>
#include <pvz2native/log.h>
#include <pvz2native/presence.h>

#include "input/gamepad_icons.h"
#include "stb_truetype.h"

#include <SDL.h>
#include <glad/gl.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

extern "C" void apply_magenta_colorkey(SDL_Surface *surface);

namespace {

using namespace pvz2native;

int lang_idx() {
    const pvz2_config_t *cfg = pvz2_config();
    const char *loc = cfg ? cfg->user_locale : "";
    if (std::strncmp(loc, "es", 2) == 0) return 1;
    if (std::strncmp(loc, "fr", 2) == 0) return 2;
    if (std::strncmp(loc, "de", 2) == 0) return 3;
    if (std::strncmp(loc, "pt", 2) == 0) return 4;
    if (std::strncmp(loc, "it", 2) == 0) return 5;
    return 0;
}

const char *L6(const char *en, const char *es, const char *fr, const char *de, const char *pt, const char *it) {
    const char *t[6] = {en, es, fr, de, pt, it};
    return t[lang_idx()];
}

struct FTex {
    GLuint id = 0;
    int w = 0, h = 0;
};

void *load_raw_from_rc(int rc_id, int *out_size) {
#ifdef _WIN32
    HMODULE self = GetModuleHandle(NULL);
    HRSRC res = FindResourceA(self, MAKEINTRESOURCEA(rc_id), RT_RCDATA);
    if (!res) return nullptr;
    HGLOBAL hg = LoadResource(self, res);
    if (!hg) return nullptr;
    DWORD bytes = SizeofResource(self, res);
    const void *ptr = LockResource(hg);
    if (!ptr || !bytes) return nullptr;
    void *buf = SDL_malloc(bytes);
    SDL_memcpy(buf, ptr, bytes);
    if (out_size) *out_size = (int)bytes;
    return buf;
#else
    return pvz2_load_asset_bytes(rc_id, out_size);
#endif
}

FTex load_bmp_from_rc(int rc_id) {
    FTex t;
    int bytes = 0;
    void *buf = load_raw_from_rc(rc_id, &bytes);
    if (!buf || bytes <= 0) {
        if (buf) SDL_free(buf);
        return t;
    }
    SDL_RWops *rw = SDL_RWFromConstMem(buf, bytes);
    SDL_Surface *bmp = rw ? SDL_LoadBMP_RW(rw, 1) : nullptr;
    SDL_free(buf);
    if (!bmp) return t;
    SDL_Surface *surf = SDL_ConvertSurfaceFormat(bmp, SDL_PIXELFORMAT_RGBA32, 0);
    SDL_FreeSurface(bmp);
    if (!surf) return t;
    apply_magenta_colorkey(surf);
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
    SDL_FreeSurface(surf);
    return t;
}

struct Font {
    stbtt_fontinfo info{};
    void *data = nullptr;
    GLuint tex = 0;
    static const int kW = 2048, kH = 2048;
    std::vector<unsigned char> atlas;
    stbtt_bakedchar big[224]{};   /* 92 px */
    stbtt_bakedchar small[224]{}; /* 48 px */
    bool ok = false;

    void load(int rc_id) {
        int sz = 0;
        data = load_raw_from_rc(rc_id, &sz);
        if (!data || !stbtt_InitFont(&info, (unsigned char *)data, 0)) return;
        atlas.assign((std::size_t)kW * kH, 0);
        stbtt_BakeFontBitmap((unsigned char *)data, 0, 92.0f, atlas.data(), kW, kH / 2, 32, 224, big);
        stbtt_BakeFontBitmap((unsigned char *)data, 0, 48.0f, atlas.data() + (std::size_t)kW * (kH / 2), kW, kH / 2,
                             32, 224, small);
        for (auto &g : small) {
            g.y0 += (short)(kH / 2);
            g.y1 += (short)(kH / 2);
        }
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, kW, kH, 0, GL_ALPHA, GL_UNSIGNED_BYTE, atlas.data());
        atlas.clear();
        atlas.shrink_to_fit();
        ok = true;
    }
    void unload() {
        if (tex) glDeleteTextures(1, &tex);
        tex = 0;
        if (data) SDL_free(data);
        data = nullptr;
        ok = false;
    }
};

Font g_font;

unsigned utf8_next(const char **p) {
    const unsigned char c = (unsigned char)**p;
    if (!c) return 0;
    ++*p;
    if (c < 0x80) return c;
    int extra = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
    unsigned cp = c & (0x3F >> extra);
    for (int i = 0; i < extra; ++i) {
        const unsigned char cc = (unsigned char)**p;
        if ((cc & 0xC0) != 0x80) return '?';
        ++*p;
        cp = (cp << 6) | (cc & 0x3F);
    }
    return cp;
}

float text_width(const char *s, bool big, float scale) {
    if (!g_font.ok) return 0;
    const stbtt_bakedchar *bc = big ? g_font.big : g_font.small;
    float w = 0;
    unsigned cp;
    while ((cp = utf8_next(&s)) != 0) w += (cp < 32 || cp > 255) ? 8.0f * scale : bc[cp - 32].xadvance * scale;
    return w;
}

/* Text with a drop shadow; glyphs outside [clip_top, clip_bot] are skipped. */
void draw_text(const char *s, bool big, float x, float y, float scale, float r, float g, float b,
               float clip_top = -1e9f, float clip_bot = 1e9f) {
    if (!g_font.ok || !s) return;
    const stbtt_bakedchar *bc = big ? g_font.big : g_font.small;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_font.tex);
    for (int pass = 0; pass < 2; ++pass) {
        const float off = pass == 0 ? 2.0f * scale * (big ? 2.0f : 1.0f) : 0.0f;
        const float a = pass == 0 ? 0.35f : 1.0f;
        float px = x + off;
        const char *p = s;
        unsigned cp;
        glBegin(GL_QUADS);
        while ((cp = utf8_next(&p)) != 0) {
            if (cp < 32 || cp > 255) {
                px += 8.0f * scale;
                continue;
            }
            const stbtt_bakedchar *cd = &bc[cp - 32];
            const float x0 = px + cd->xoff * scale, y0 = y + off + cd->yoff * scale;
            const float x1 = x0 + (cd->x1 - cd->x0) * scale, y1 = y0 + (cd->y1 - cd->y0) * scale;
            if (y0 >= clip_top && y1 <= clip_bot) {
                if (pass == 0) glColor4f(0, 0, 0, a);
                else glColor4f(r, g, b, a);
                const float fw = (float)Font::kW, fh = (float)Font::kH;
                glTexCoord2f(cd->x0 / fw, cd->y0 / fh); glVertex2f(x0, y0);
                glTexCoord2f(cd->x1 / fw, cd->y0 / fh); glVertex2f(x1, y0);
                glTexCoord2f(cd->x1 / fw, cd->y1 / fh); glVertex2f(x1, y1);
                glTexCoord2f(cd->x0 / fw, cd->y1 / fh); glVertex2f(x0, y1);
            }
            px += cd->xadvance * scale;
        }
        glEnd();
    }
}

/* Cut to fit `max_w`, with "..." when it does not. */
std::string fit(const std::string &s, bool big, float scale, float max_w) {
    if (text_width(s.c_str(), big, scale) <= max_w) return s;
    std::string cut = s;
    while (!cut.empty()) {
        do cut.pop_back();
        while (!cut.empty() && ((unsigned char)cut.back() & 0xC0) == 0x80);
        if (text_width((cut + "...").c_str(), big, scale) <= max_w) return cut + "...";
    }
    return "...";
}

void draw_tex(const FTex &t, float x, float y, float w, float h, float a = 1.0f) {
    if (!t.id) return;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glColor4f(1, 1, 1, a);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(x, y);
    glTexCoord2f(1, 0); glVertex2f(x + w, y);
    glTexCoord2f(1, 1); glVertex2f(x + w, y + h);
    glTexCoord2f(0, 1); glVertex2f(x, y + h);
    glEnd();
}

/* Horizontal 3-slice for PvZ2 glossy buttons: preserves rounded caps at any width. */
void draw_button_tex(const FTex &t, float x, float y, float w, float h, float src_cap = 36.0f) {
    if (!t.id || t.w <= 0 || t.h <= 0 || w <= 0.0f || h <= 0.0f) return;
    const float bu = std::min(src_cap / (float)t.w, 0.5f);
    const float cap = std::min(src_cap * (h / (float)t.h), w * 0.5f);
    const float xs[4] = {x, x + cap, x + w - cap, x + w};
    const float us[4] = {0.0f, bu, 1.0f - bu, 1.0f};
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glColor4f(1, 1, 1, 1);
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

void fill_round_rect(float x, float y, float w, float h, float r, float cr, float cg, float cb, float ca) {
    r = std::min(r, std::min(w, h) * 0.5f);
    constexpr int kArc = 12, kPts = 4 * (kArc + 1);
    float dir[kPts][2], mid[kPts][2];
    const float cx[4] = {x + w - r, x + w - r, x + r, x + r};
    const float cy[4] = {y + r, y + h - r, y + h - r, y + r};
    for (int c = 0, n = 0; c < 4; ++c)
        for (int i = 0; i <= kArc; ++i, ++n) {
            const float a = (-0.5f + 0.5f * (float)c + 0.5f * (float)i / kArc) * 3.14159265f;
            dir[n][0] = std::cos(a), dir[n][1] = std::sin(a);
            mid[n][0] = cx[c] + r * dir[n][0], mid[n][1] = cy[c] + r * dir[n][1];
        }
    /* The edge fades out over one pixel, so curves are smooth. */
    auto vertex = [&](int n, float out, float alpha) {
        n %= kPts;
        glColor4f(cr, cg, cb, alpha);
        glVertex2f(mid[n][0] + out * dir[n][0], mid[n][1] + out * dir[n][1]);
    };
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_TRIANGLE_FAN);
    glColor4f(cr, cg, cb, ca);
    glVertex2f(x + w * 0.5f, y + h * 0.5f);
    for (int n = 0; n <= kPts; ++n) vertex(n, -0.5f, ca);
    glEnd();
    glBegin(GL_TRIANGLE_STRIP);
    for (int n = 0; n <= kPts; ++n) {
        vertex(n, -0.5f, ca);
        vertex(n, 0.5f, 0);
    }
    glEnd();
    glEnable(GL_TEXTURE_2D);
}

bool g_loaded = false;
FTex g_tex_menu, g_tex_btn_up, g_tex_btn_down, g_tex_on_up;

void ensure_loaded() {
    if (g_loaded) return;
    g_loaded = true;
    g_tex_menu = load_bmp_from_rc(achievements::kRcAchievementMenu);
    g_tex_btn_up = load_bmp_from_rc(220);   /* RC_CFG_BTN_SAVE_UP */
    g_tex_btn_down = load_bmp_from_rc(221); /* RC_CFG_BTN_SAVE_DOWN */
    g_tex_on_up = load_bmp_from_rc(229);    /* RC_CFG_BTN_CANCEL_UP */
    g_font.load(213);                       /* RC_CFG_FONT */
}

/* =========================================================================
 * State
 * ========================================================================= */
struct Row {
    int song; /* -1 = the name of a group */
    int group;
};

bool g_open = false;
std::vector<jukebox::SongInfo> g_songs;
std::vector<Row> g_rows;
int g_sel = 0; /* song under the keyboard's / controller's focus */
bool g_show_sel = false;
bool g_scroll_to_sel = false;
float g_scroll = 0;
float g_win_w = 1920, g_win_h = 1080; /* as last drawn: what the clicks are measured against */
bool g_repeat = false;
int g_volume = 70; /* 0..100 */
Uint32 g_volume_ms = 0; /* the percentage shows until +1.5 s */

enum Button { kNone = -1, kRepeat, kPrev, kPlay, kNext, kButtons };
int g_btn_down = kNone;
enum class Drag { None, List, Seek, Volume } g_drag = Drag::None;
bool g_drag_moved = false;
float g_drag_y = 0, g_drag_scroll = 0;
double g_seek_to = 0;

int g_pad_held = -1; /* D-pad direction being held */
Uint32 g_pad_next_ms = 0;

/* Layout, in the panel's own 1080p units (the achievements panel art). */
struct Rect {
    float x, y, w, h;
    bool has(float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; }
};
constexpr Rect kList{187.5f, 345.0f, 1040.0f, 412.0f};
constexpr Rect kBar{197.0f, 772.0f, 1021.0f, 220.0f};
constexpr Rect kSeek{330.0f, 838.0f, 755.0f, 14.0f};
constexpr Rect kVolume{985.0f, 919.0f, 185.0f, 14.0f};
constexpr Rect kBtn[kButtons] = {
    {232.0f, 884.0f, 96.0f, 84.0f}, {516.0f, 884.0f, 104.0f, 84.0f}, {638.0f, 880.0f, 138.0f, 92.0f}, {794.0f, 884.0f, 104.0f, 84.0f}};
constexpr float kSongH = 62.0f, kGroupH = 70.0f, kRowPad = 10.0f;

struct Layout {
    float s, mx, my, mw, mh;
    Rect at(const Rect &r) const { return {mx + r.x * s, my + r.y * s, r.w * s, r.h * s}; }
};

Layout layout(float win_w, float win_h) {
    Layout L{};
    L.s = win_h / 1080.0f;
    const float pw = g_tex_menu.id ? (float)g_tex_menu.w : 1415.0f;
    const float ph = g_tex_menu.id ? (float)g_tex_menu.h : 1047.0f;
    if (pw * L.s > win_w) L.s = win_w / pw;
    L.mw = pw * L.s;
    L.mh = ph * L.s;
    L.mx = (win_w - L.mw) * 0.5f;
    L.my = (win_h - L.mh) * 0.5f;
    return L;
}

float row_height(const Row &r) { return r.song < 0 ? kGroupH : kSongH; }

/* Top of a song's row inside the list, unscrolled, in panel units. */
float song_top(int song) {
    float y = kRowPad;
    for (const Row &r : g_rows) {
        if (r.song == song) return y;
        y += row_height(r);
    }
    return y;
}

float max_scroll() {
    float h = kRowPad * 2;
    for (const Row &r : g_rows) h += row_height(r);
    return std::max(0.0f, h - kList.h);
}

void load_songs() {
    if (!g_songs.empty()) return;
    g_songs = jukebox::player_songs();
    g_rows.clear();
    for (int i = 0; i < (int)g_songs.size(); ++i) {
        const int group = g_songs[(std::size_t)i].group;
        if (i == 0 || group != g_songs[(std::size_t)i - 1].group) g_rows.push_back({-1, group});
        g_rows.push_back({i, group});
    }
}

/* =========================================================================
 * Actions
 * ========================================================================= */
void play(int song) {
    if (song < 0 || song >= (int)g_songs.size()) return;
    g_sel = song;
    g_scroll_to_sel = true;
    jukebox::player_play(song);
    pvz2_log("[jukebox] playing %s - %s", jukebox::group_name(g_songs[(std::size_t)song].group, 0),
             g_songs[(std::size_t)song].name[0].c_str());
}

void toggle_play() {
    const jukebox::PlayerState st = jukebox::player_state();
    if (st.song < 0 || st.failed) play(g_sel);
    else if (st.playing) jukebox::player_pause(true);
    else if (st.total > 0 && st.position >= st.total - 0.05) play(st.song);
    else jukebox::player_pause(false);
}

/* The song before / after; "before" goes back to the start of one that is already under way. */
void skip(int by) {
    const int n = (int)g_songs.size();
    if (n == 0) return;
    const jukebox::PlayerState st = jukebox::player_state();
    if (st.song < 0) return play(g_sel);
    if (by < 0 && st.position > 4.0) return play(st.song);
    play((st.song + by + n) % n);
}

void set_volume(int v, bool save) {
    g_volume = std::max(0, std::min(100, v));
    g_volume_ms = SDL_GetTicks() | 1u;
    jukebox::player_set_volume((float)g_volume / 100.0f);
    if (save) pvz2_config_update_jukebox_volume(g_volume);
}

void press(int button) {
    if (button == kRepeat) g_repeat = !g_repeat;
    else if (button == kPrev) skip(-1);
    else if (button == kPlay) toggle_play();
    else if (button == kNext) skip(1);
}

void move_sel(int by) {
    if (g_songs.empty()) return;
    if (g_show_sel) g_sel = std::max(0, std::min((int)g_songs.size() - 1, g_sel + by));
    g_show_sel = true;
    g_scroll_to_sel = true;
}

void move_group(int by) {
    if (g_songs.empty()) return;
    auto group = [](int i) { return g_songs[(std::size_t)i].group; };
    int i = g_sel;
    const int n = (int)g_songs.size(), from = group(i);
    while (i + by >= 0 && i + by < n && group(i) == from) i += by;
    while (i > 0 && group(i - 1) == group(i)) --i; /* first song of that world */
    g_sel = i;
    g_show_sel = g_scroll_to_sel = true;
}

/* =========================================================================
 * Drawing
 * ========================================================================= */
enum Icon { kIconPlay, kIconPause, kIconPrev, kIconNext, kIconRepeat, kIconMute, kIconLow, kIconLoud, kIcons };
GLuint g_icons[kIcons] = {};
constexpr float kIconReach = 1.5f; /* the picture goes from -1.5 to 1.5; the symbol, from -1 to 1 */

struct Pt {
    float x, y;
};

float segment_distance(Pt p, Pt a, Pt b) {
    const float dx = b.x - a.x, dy = b.y - a.y, len = dx * dx + dy * dy;
    const float t = len > 0 ? std::max(0.0f, std::min(1.0f, ((p.x - a.x) * dx + (p.y - a.y) * dy) / len)) : 0.0f;
    return std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy);
}

/* Distance to a line of that thickness with round ends. */
float line_distance(Pt p, const std::vector<Pt> &line, float thick) {
    float d = 1e9f;
    for (std::size_t i = 1; i < line.size(); ++i) d = std::min(d, segment_distance(p, line[i - 1], line[i]));
    return d - thick * 0.5f;
}

/* Distance to a shape (negative inside) grown by `round`, which rounds its corners. */
float shape_distance(Pt p, const std::vector<Pt> &v, float round) {
    float d = 1e9f;
    bool in = false;
    for (std::size_t i = 0, j = v.size() - 1; i < v.size(); j = i++) {
        d = std::min(d, segment_distance(p, v[j], v[i]));
        if ((v[i].y > p.y) != (v[j].y > p.y) && p.x < (v[j].x - v[i].x) * (p.y - v[i].y) / (v[j].y - v[i].y) + v[i].x) in = !in;
    }
    return (in ? -d : d) - round;
}

std::vector<Pt> arc_line(float cx, float cy, float r, float from, float to) {
    std::vector<Pt> v;
    for (int i = 0; i <= 16; ++i) {
        const float a = (from + (to - from) * (float)i / 16) * 6.2831853f; /* turns, clockwise from the right */
        v.push_back({cx + r * std::cos(a), cy + r * std::sin(a)});
    }
    return v;
}

float icon_distance(int icon, Pt p) {
    switch (icon) {
        case kIconPlay: return shape_distance(p, {{-0.50f, -0.74f}, {0.80f, 0.0f}, {-0.50f, 0.74f}}, 0.18f);
        case kIconPause:
            p.x = std::fabs(p.x);
            return shape_distance(p, {{0.30f, -0.76f}, {0.54f, -0.76f}, {0.54f, 0.76f}, {0.30f, 0.76f}}, 0.13f);
        case kIconPrev:
            p.x = -p.x;
            [[fallthrough]];
        case kIconNext:
            return std::min(shape_distance(p, {{-0.72f, -0.62f}, {0.34f, 0.0f}, {-0.72f, 0.62f}}, 0.17f),
                            shape_distance(p, {{0.72f, -0.66f}, {0.80f, -0.66f}, {0.80f, 0.66f}, {0.72f, 0.66f}}, 0.12f));
        case kIconRepeat: {
            /* The usual loop: each half ends in an arrow, and the second one is the first turned round. */
            static const std::vector<Pt> path = [] {
                std::vector<Pt> v = arc_line(-0.50f, -0.10f, 0.46f, 0.5f, 0.75f);
                v.insert(v.begin(), Pt{-0.96f, 0.04f});
                v.push_back({0.50f, -0.56f});
                return v;
            }();
            float d = 1e9f;
            for (int half = 0; half < 2; ++half, p = {-p.x, -p.y})
                d = std::min({d, line_distance(p, path, 0.27f),
                              shape_distance(p, {{0.44f, -0.88f}, {0.88f, -0.56f}, {0.44f, -0.24f}}, 0.08f)});
            return d;
        }
        default: {
            float d = shape_distance(p, {{-0.98f, -0.24f}, {-0.64f, -0.24f}, {-0.18f, -0.68f}, {-0.18f, 0.68f},
                                         {-0.64f, 0.24f}, {-0.98f, 0.24f}}, 0.10f);
            if (icon == kIconMute)
                return std::min({d, line_distance(p, {{0.28f, -0.30f}, {0.88f, 0.30f}}, 0.20f),
                                 line_distance(p, {{0.28f, 0.30f}, {0.88f, -0.30f}}, 0.20f)});
            d = std::min(d, line_distance(p, arc_line(-0.12f, 0, 0.48f, -0.13f, 0.13f), 0.18f));
            if (icon == kIconLoud) d = std::min(d, line_distance(p, arc_line(-0.12f, 0, 0.92f, -0.14f, 0.14f), 0.18f));
            return d;
        }
    }
}

/* Each symbol as a picture: white, a little darker at the foot, with a dark edge and a soft shadow, like the
 * game's own buttons. Drawn big, with mipmaps, so the edges are smooth at any window size. */
void make_icons() {
    constexpr int kSize = 128;
    glGenTextures(kIcons, g_icons);
    std::vector<std::uint8_t> px((std::size_t)kSize * kSize * 4);
    auto cover = [](float d, float soft) { return std::max(0.0f, std::min(1.0f, 0.5f - d / soft)); };
    for (int icon = 0; icon < kIcons; ++icon) {
        for (int y = 0; y < kSize; ++y) {
            for (int x = 0; x < kSize; ++x) {
                const float unit = 2 * kIconReach / kSize;
                const Pt p{((float)x + 0.5f) * unit - kIconReach, ((float)y + 0.5f) * unit - kIconReach};
                const float d = icon_distance(icon, p);
                const float face = cover(d, unit * 1.5f), edge = cover(d - 0.11f, unit * 1.5f) * 0.80f;
                const float shadow = cover(icon_distance(icon, {p.x, p.y - 0.12f}) - 0.10f, 0.22f) * 0.45f;
                const float under = edge + shadow * (1 - edge), alpha = face + under * (1 - face);
                const float white = 1.0f - 0.13f * std::max(0.0f, std::min(1.0f, p.y * 0.5f + 0.5f));
                const float dark[3] = {0.10f, 0.05f, 0.17f}, lit[3] = {white, white, std::min(1.0f, white + 0.05f)};
                std::uint8_t *o = &px[((std::size_t)y * kSize + (std::size_t)x) * 4];
                for (int k = 0; k < 3; ++k) {
                    const float c = alpha > 0 ? (lit[k] * face + dark[k] * under * (1 - face)) / alpha : dark[k];
                    o[k] = (std::uint8_t)std::lrint(c * 255);
                }
                o[3] = (std::uint8_t)std::lrint(alpha * 255);
            }
        }
        glBindTexture(GL_TEXTURE_2D, g_icons[icon]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kSize, kSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glGenerateMipmap(GL_TEXTURE_2D);
    }
}

/* A symbol `h` high around (cx, cy). */
void draw_icon(int icon, float cx, float cy, float h) {
    if (!g_icons[0]) make_icons();
    const float r = h * 0.5f * kIconReach;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_icons[icon]);
    glColor4f(1, 1, 1, 1);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(cx - r, cy - r);
    glTexCoord2f(1, 0); glVertex2f(cx + r, cy - r);
    glTexCoord2f(1, 1); glVertex2f(cx + r, cy + r);
    glTexCoord2f(0, 1); glVertex2f(cx - r, cy + r);
    glEnd();
}

std::string clock_text(double seconds) {
    const int t = std::max(0, (int)seconds);
    char b[16];
    std::snprintf(b, sizeof(b), "%d:%02d", t / 60, t % 60);
    return b;
}

void draw_slider(const Rect &r, float t, float s, float cr, float cg, float cb) {
    t = std::max(0.0f, std::min(1.0f, t));
    fill_round_rect(r.x - 2 * s, r.y - 2 * s, r.w + 4 * s, r.h + 4 * s, r.h, 0.05f, 0.08f, 0.10f, 0.9f);
    fill_round_rect(r.x, r.y, r.w, r.h, r.h * 0.5f, 0.22f, 0.28f, 0.33f, 1);
    if (r.w * t >= r.h) fill_round_rect(r.x, r.y, r.w * t, r.h, r.h * 0.5f, cr, cg, cb, 1);
    const float k = 13 * s, kx = r.x + r.w * t, ky = r.y + r.h * 0.5f;
    fill_round_rect(kx - k - 2 * s, ky - k - 2 * s, k * 2 + 4 * s, k * 2 + 4 * s, k * 2, 0.05f, 0.08f, 0.10f, 0.9f);
    fill_round_rect(kx - k, ky - k, k * 2, k * 2, k, 1, 1, 1, 1);
}

void draw_list(const Layout &L, const jukebox::PlayerState &st, float win_h) {
    const float s = L.s;
    const Rect box = L.at(kList);
    fill_round_rect(box.x, box.y, box.w, box.h, 18 * s, 0.04f, 0.08f, 0.10f, 0.45f);
    if (g_rows.empty()) {
        const char *msg =
            st.library == jukebox::PlayerState::Library::Failed
                ? L6("The music could not be read from the game's data file", "No se pudo leer la música del archivo de datos del juego",
                     "Impossible de lire la musique du fichier de données du jeu",
                     "Die Musik konnte nicht aus der Spieldatei gelesen werden",
                     "Não foi possível ler a música do arquivo de dados do jogo",
                     "Impossibile leggere la musica dal file di dati del gioco")
                : L6("Loading...", "Cargando...", "Chargement...", "Laden...", "Carregando...", "Caricamento...");
        const float fs = s * 0.7f;
        const std::string line = fit(msg, false, fs, box.w - 40 * s);
        draw_text(line.c_str(), false, box.x + (box.w - text_width(line.c_str(), false, fs)) * 0.5f, box.y + box.h * 0.52f,
                  fs, 1, 1, 1);
        return;
    }
    if (g_scroll_to_sel) {
        const float top = song_top(g_sel);
        const bool first = g_sel == 0 || g_songs[(std::size_t)g_sel].group != g_songs[(std::size_t)g_sel - 1].group;
        const float above = top - (first ? kGroupH : 0.0f) - kRowPad;
        if (g_scroll > above) g_scroll = above;
        if (g_scroll < top + kSongH + kRowPad - kList.h) g_scroll = top + kSongH + kRowPad - kList.h;
        g_scroll_to_sel = false;
    }
    const float ms = max_scroll();
    g_scroll = std::max(0.0f, std::min(ms, g_scroll));

    glEnable(GL_SCISSOR_TEST);
    glScissor((GLint)box.x, (GLint)(win_h - box.y - box.h), (GLsizei)box.w, (GLsizei)box.h);
    const int lang = lang_idx();
    float y = box.y + (kRowPad - g_scroll) * s;
    Rect focus{};
    for (const Row &r : g_rows) {
        const float h = row_height(r) * s, top = y;
        y += h;
        if (top + h < box.y || top > box.y + box.h) continue;
        if (r.song < 0) {
            draw_text(jukebox::group_name(r.group, lang), false, box.x + 26 * s, top + 50 * s, s * 0.86f, 0xfd / 255.f,
                      0xdc / 255.f, 0x67 / 255.f);
            continue;
        }
        const Rect row{box.x + 18 * s, top + 3 * s, box.w - 56 * s, h - 6 * s};
        const bool now = r.song == st.song;
        if (now) fill_round_rect(row.x, row.y, row.w, row.h, 12 * s, 0.27f, 0.50f, 0.18f, 0.95f);
        else fill_round_rect(row.x, row.y, row.w, row.h, 12 * s, 0.20f, 0.36f, 0.37f, 0.85f);
        const float fs = s * 0.66f;
        const std::string name = fit(g_songs[(std::size_t)r.song].name[lang], false, fs, row.w - 100 * s);
        draw_text(name.c_str(), false, row.x + 60 * s, row.y + row.h * 0.5f + 11 * s, fs, 1, 1, 1);
        if (now) draw_icon(st.playing ? kIconPlay : kIconPause, row.x + 32 * s, row.y + row.h * 0.5f, 24 * s);
        if (g_show_sel && r.song == g_sel) focus = row;
    }
    if (focus.w > 0 && !pvz2_gamepad_pointing()) pvz2_gamepad_draw_focus_box(focus.x, focus.y, focus.w, focus.h, 1080.0f * s);
    glDisable(GL_SCISSOR_TEST);

    if (ms > 0) {
        const float th = box.h - 24 * s, bh = std::max(40 * s, th * kList.h / (ms + kList.h));
        const float x = box.x + box.w - 24 * s;
        fill_round_rect(x, box.y + 12 * s, 10 * s, th, 5 * s, 0.04f, 0.08f, 0.10f, 0.7f);
        fill_round_rect(x, box.y + 12 * s + (th - bh) * g_scroll / ms, 10 * s, bh, 5 * s, 0.62f, 0.72f, 0.75f, 1);
    }
}

void draw_controls(const Layout &L, const jukebox::PlayerState &st) {
    using namespace pvz2native::gamepad_icons;
    const float s = L.s;
    const int lang = lang_idx();
    const Rect bar = L.at(kBar);
    fill_round_rect(bar.x, bar.y, bar.w, bar.h, 18 * s, 0.04f, 0.08f, 0.10f, 0.55f);

    std::string title;
    if (st.song >= 0 && st.song < (int)g_songs.size()) {
        const jukebox::SongInfo &i = g_songs[(std::size_t)st.song];
        title = std::string(jukebox::group_name(i.group, lang)) + " - " + i.name[lang];
        if (st.failed)
            title += std::string(": ") + L6("could not be played", "no se pudo reproducir", "lecture impossible",
                                            "nicht abspielbar", "não foi possível reproduzir", "impossibile riprodurlo");
    } else {
        title = L6("Pick a song", "Elige una canción", "Choisissez un morceau", "Wähle ein Lied", "Escolha uma música",
                   "Scegli un brano");
    }
    float fs = s * 0.72f;
    title = fit(title, false, fs, bar.w - 60 * s);
    draw_text(title.c_str(), false, bar.x + (bar.w - text_width(title.c_str(), false, fs)) * 0.5f, bar.y + 42 * s, fs,
              0xfd / 255.f, 0xdc / 255.f, 0x67 / 255.f);

    const Rect seek = L.at(kSeek);
    const double at = g_drag == Drag::Seek ? g_seek_to : st.position;
    fs = s * 0.56f;
    const std::string a = clock_text(at), b = clock_text(st.total);
    draw_text(a.c_str(), false, seek.x - 24 * s - text_width(a.c_str(), false, fs), seek.y + seek.h * 0.5f + 9 * s, fs, 1, 1, 1);
    draw_text(b.c_str(), false, seek.x + seek.w + 24 * s, seek.y + seek.h * 0.5f + 9 * s, fs, 1, 1, 1);
    draw_slider(seek, st.total > 0 ? (float)(at / st.total) : 0.0f, s, 0.45f, 0.78f, 0.25f);

    static const int kPrompt[kButtons] = {X, LB, Y, RB};
    for (int i = 0; i < kButtons; ++i) {
        const Rect r = L.at(kBtn[i]);
        const bool down = g_btn_down == i;
        draw_button_tex(i == kRepeat && g_repeat ? g_tex_on_up : down ? g_tex_btn_down : g_tex_btn_up, r.x, r.y, r.w, r.h);
        const int icon = i == kRepeat ? kIconRepeat : i == kPrev ? kIconPrev : i == kNext ? kIconNext
                         : st.playing ? kIconPause : kIconPlay;
        draw_icon(icon, r.x + r.w * 0.5f, r.y + r.h * 0.5f + (down ? 2 * s : 0.0f), (i == kPlay ? 50 : 42) * s);
        pvz2_gamepad_draw_prompt(kPrompt[i], r.x + r.w - 4 * s, r.y + r.h - 6 * s, 40 * s);
    }
    /* What the repeat button does, next to it. */
    {
        const char *t = g_repeat ? L6("Repeat: on", "Repetir: sí", "Répéter : oui", "Wiederholen: an", "Repetir: sim", "Ripeti: sì")
                                 : L6("Repeat: off", "Repetir: no", "Répéter : non", "Wiederholen: aus", "Repetir: não", "Ripeti: no");
        const Rect r = L.at(kBtn[kRepeat]);
        fs = s * 0.52f;
        const std::string line = fit(t, false, fs, 168 * s);
        draw_text(line.c_str(), false, r.x + r.w + 16 * s, r.y + r.h * 0.5f + 7 * s, fs, 0.9f, 0.9f, 0.9f);
    }

    const Rect vol = L.at(kVolume);
    draw_icon(g_volume == 0 ? kIconMute : g_volume < 50 ? kIconLow : kIconLoud, vol.x - 43 * s, vol.y + vol.h * 0.5f, 40 * s);
    draw_slider(vol, (float)g_volume / 100.0f, s, 0.60f, 0.45f, 0.95f);
    pvz2_gamepad_draw_prompt(DPAD_H, vol.x + vol.w * 0.5f, vol.y + 42 * s, 38 * s);
    if (g_volume_ms != 0 && SDL_GetTicks() - g_volume_ms < 1500) {
        const std::string pct = std::to_string(g_volume) + "%";
        fs = s * 0.46f;
        draw_text(pct.c_str(), false, vol.x + (vol.w - text_width(pct.c_str(), false, fs)) * 0.5f, vol.y - 18 * s, fs, 1, 1, 1);
    }
}

void draw_screen(float win_w, float win_h) {
    ensure_loaded();
    g_win_w = win_w;
    g_win_h = win_h;
    const Layout L = layout(win_w, win_h);
    const float s = L.s;
    const jukebox::PlayerState st = jukebox::player_state();

    glDisable(GL_TEXTURE_2D);
    glColor4f(0, 0, 0, 0.5f);
    glRectf(0, 0, win_w, win_h);
    glEnable(GL_TEXTURE_2D);
    draw_tex(g_tex_menu, L.mx, L.my, L.mw, L.mh);
    const char *title = "Jukebox";
    draw_text(title, true, L.mx + (L.mw - text_width(title, true, s)) * 0.5f, L.my + 126 * s, s, 0xfd / 255.f,
              0xdc / 255.f, 0x67 / 255.f);
    draw_list(L, st, win_h);
    draw_controls(L, st);
}

void draw_all(SDL_Window *window) {
    int ww, wh;
    SDL_GL_GetDrawableSize(window, &ww, &wh);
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
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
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

    draw_screen((float)ww, (float)wh);

    glDisable(GL_SCISSOR_TEST);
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

float slider_value(const Rect &r, float x) { return std::max(0.0f, std::min(1.0f, (x - r.x) / r.w)); }

/* A slider answers a little beyond its thin bar. */
bool on_slider(const Rect &r, float x, float y, float s) {
    return Rect{r.x - 16 * s, r.y - 18 * s, r.w + 32 * s, r.h + 36 * s}.has(x, y);
}

void close_with_sound() {
    jukebox_screen_close();
    config_screen_play_exit_sound();
}

void mouse(const SDL_Event *e) {
    const Layout L = layout(g_win_w, g_win_h);
    const Rect list = L.at(kList), seek = L.at(kSeek), vol = L.at(kVolume);
    const bool left = e->type != SDL_MOUSEMOTION && e->button.button == SDL_BUTTON_LEFT;
    if (e->type == SDL_MOUSEBUTTONDOWN && left) {
        const float x = (float)e->button.x, y = (float)e->button.y;
        g_show_sel = false;
        if (!Rect{L.mx, L.my, L.mw, L.mh}.has(x, y)) return close_with_sound();
        for (int i = 0; i < kButtons; ++i)
            if (L.at(kBtn[i]).has(x, y)) g_btn_down = i;
        if (g_btn_down != kNone) return;
        const jukebox::PlayerState st = jukebox::player_state();
        if (on_slider(seek, x, y, L.s) && st.song >= 0 && st.total > 0) {
            g_drag = Drag::Seek;
            g_seek_to = st.total * slider_value(seek, x);
        } else if (on_slider(vol, x, y, L.s)) {
            g_drag = Drag::Volume;
            set_volume((int)std::lrint(slider_value(vol, x) * 100), false);
        } else if (list.has(x, y)) {
            g_drag = Drag::List;
            g_drag_moved = false;
            g_drag_y = y;
            g_drag_scroll = g_scroll;
        }
    } else if (e->type == SDL_MOUSEMOTION) {
        const float x = (float)e->motion.x, y = (float)e->motion.y;
        if (g_drag == Drag::Seek) {
            g_seek_to = jukebox::player_state().total * slider_value(seek, x);
        } else if (g_drag == Drag::Volume) {
            set_volume((int)std::lrint(slider_value(vol, x) * 100), false);
        } else if (g_drag == Drag::List) {
            if (std::fabs(y - g_drag_y) > 10 * L.s) g_drag_moved = true;
            if (g_drag_moved) g_scroll = std::max(0.0f, std::min(max_scroll(), g_drag_scroll + (g_drag_y - y) / L.s));
        }
    } else if (e->type == SDL_MOUSEBUTTONUP && left) {
        const float x = (float)e->button.x, y = (float)e->button.y;
        const int b = g_btn_down;
        const Drag d = g_drag;
        g_btn_down = kNone;
        g_drag = Drag::None;
        if (b != kNone) {
            if (L.at(kBtn[b]).has(x, y)) press(b);
        } else if (d == Drag::Seek) {
            jukebox::player_seek(jukebox::player_state().total * slider_value(seek, x));
        } else if (d == Drag::Volume) {
            set_volume((int)std::lrint(slider_value(vol, x) * 100), true);
        } else if (d == Drag::List && !g_drag_moved && list.has(x, y)) {
            float top = list.y + (kRowPad - g_scroll) * L.s;
            for (const Row &r : g_rows) {
                const float h = row_height(r) * L.s;
                if (r.song >= 0 && y >= top && y < top + h) {
                    const jukebox::PlayerState st = jukebox::player_state();
                    if (r.song == st.song && !st.failed) toggle_play();
                    else play(r.song);
                    break;
                }
                top += h;
            }
        }
    }
}

/* Four times a second: the presence thread only looks once per second. */
void tell_discord() {
    static Uint32 s_next = 0;
    if ((Sint32)(SDL_GetTicks() - s_next) < 0) return;
    s_next = SDL_GetTicks() + 250;
    const jukebox::PlayerState st = jukebox::player_state();
    if (st.song < 0 || st.song >= (int)g_songs.size() || st.failed)
        return pvz2_presence_set_jukebox(PVZ2_JUKEBOX_CHOOSING, nullptr, nullptr, nullptr, 0, 0);
    const jukebox::SongInfo &i = g_songs[(std::size_t)st.song];
    const int lang = lang_idx();
    pvz2_presence_set_jukebox(st.playing ? PVZ2_JUKEBOX_PLAYING : PVZ2_JUKEBOX_PAUSED, i.name[lang].c_str(),
                              i.group == 0 ? "Plants vs. Zombies 2" : jukebox::group_name(i.group, lang),
                              jukebox::group_name(i.group, 0), st.position, st.total);
}

}  // namespace

extern "C" {

void jukebox_screen_request_open(void) {
    if (g_open) return;
    const pvz2_config_t *cfg = pvz2_config();
    jukebox::player_start(cfg ? cfg->obb_path : "");
    g_open = true;
    g_show_sel = pvz2_gamepad_in_use() != 0;
    g_btn_down = kNone;
    g_drag = Drag::None;
    g_pad_held = -1;
    /* The first time it is as loud as the game's music. */
    int v = cfg ? cfg->jukebox_volume : -1;
    if (v < 0) {
        std::int64_t music = 0;
        v = dex::config_store_get_int64("MusicVolume", music) && music > 0 ? (int)std::min<std::int64_t>(music, 100) : 70;
    }
    set_volume(v, false);
    g_volume_ms = 0;
    config_screen_play_exit_sound();
    pvz2_log("[jukebox] opened");
}

void jukebox_screen_close(void) {
    if (!g_open) return;
    pvz2_presence_set_jukebox(PVZ2_JUKEBOX_CLOSED, nullptr, nullptr, nullptr, 0, 0);
    if (g_drag == Drag::Volume) pvz2_config_update_jukebox_volume(g_volume);
    g_open = false;
    jukebox::player_stop();
    pvz2_log("[jukebox] closed");
}

int jukebox_screen_is_open(void) { return g_open ? 1 : 0; }

void jukebox_screen_pad_button(int button, int down) {
    if (!g_open) return;
    const bool dpad = button >= SDL_CONTROLLER_BUTTON_DPAD_UP && button <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
    if (!down) {
        if (button == g_pad_held) {
            if (button == SDL_CONTROLLER_BUTTON_DPAD_LEFT || button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT)
                pvz2_config_update_jukebox_volume(g_volume);
            g_pad_held = -1;
        }
        return;
    }
    if (dpad) {
        g_pad_held = button;
        g_pad_next_ms = SDL_GetTicks() + 380;
    }
    switch (button) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP: move_sel(-1); break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: move_sel(1); break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: set_volume(g_volume - 5, false); break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: set_volume(g_volume + 5, false); break;
        case SDL_CONTROLLER_BUTTON_A: {
            const jukebox::PlayerState st = jukebox::player_state();
            g_show_sel = true;
            if (g_sel == st.song && !st.failed) toggle_play();
            else play(g_sel);
            break;
        }
        case SDL_CONTROLLER_BUTTON_X: press(kRepeat); break;
        case SDL_CONTROLLER_BUTTON_Y: press(kPlay); break;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: press(kPrev); break;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: press(kNext); break;
        case SDL_CONTROLLER_BUTTON_B:
        case SDL_CONTROLLER_BUTTON_BACK: close_with_sound(); break;
        default: break;
    }
}

void jukebox_screen_handle_event(const SDL_Event *e) {
    if (!g_open || !e) return;
    if (e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP || e->type == SDL_MOUSEMOTION) return mouse(e);
    if (e->type == SDL_MOUSEWHEEL) {
        g_scroll = std::max(0.0f, std::min(max_scroll(), g_scroll - (float)e->wheel.y * kSongH * 1.5f));
        return;
    }
    if (e->type != SDL_KEYDOWN) return;
    switch (e->key.keysym.sym) {
        case SDLK_UP: return move_sel(-1);
        case SDLK_DOWN: return move_sel(1);
        case SDLK_PAGEUP: return move_group(-1);
        case SDLK_PAGEDOWN: return move_group(1);
        case SDLK_PLUS:
        case SDLK_KP_PLUS:
        case SDLK_EQUALS: return set_volume(g_volume + 5, true);
        case SDLK_MINUS:
        case SDLK_KP_MINUS: return set_volume(g_volume - 5, true);
        default: break;
    }
    if (e->key.repeat) return;
    switch (e->key.keysym.sym) {
        case SDLK_RETURN:
        case SDLK_KP_ENTER: return play(g_sel);
        case SDLK_SPACE: return press(kPlay);
        case SDLK_LEFT: return press(kPrev);
        case SDLK_RIGHT: return press(kNext);
        case SDLK_r: return press(kRepeat);
        default: break;
    }
}

void jukebox_screen_draw(SDL_Window *window) {
    if (jukebox::player_tick() && g_open) {
        const int song = jukebox::player_state().song;
        if (g_repeat) play(song);
        else skip(1);
    }
    if (!g_open || !window) return;
    load_songs();
    if (g_pad_held >= 0 && (Sint32)(SDL_GetTicks() - g_pad_next_ms) >= 0) {
        g_pad_next_ms = SDL_GetTicks() + 75;
        if (g_pad_held == SDL_CONTROLLER_BUTTON_DPAD_UP) move_sel(-1);
        else if (g_pad_held == SDL_CONTROLLER_BUTTON_DPAD_DOWN) move_sel(1);
        else set_volume(g_volume + (g_pad_held == SDL_CONTROLLER_BUTTON_DPAD_LEFT ? -5 : 5), false);
    }
    tell_discord();
    draw_all(window);
}

void jukebox_screen_shutdown(void) {
    jukebox::player_shutdown();
    g_open = false;
    if (!g_loaded) return;
    for (FTex *t : {&g_tex_menu, &g_tex_btn_up, &g_tex_btn_down, &g_tex_on_up}) {
        if (t->id) glDeleteTextures(1, &t->id);
        *t = FTex{};
    }
    if (g_icons[0]) glDeleteTextures(kIcons, g_icons);
    g_icons[0] = 0;
    g_font.unload();
    g_loaded = false;
}

}  // extern "C"
