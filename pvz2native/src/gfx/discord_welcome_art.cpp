#include <pvz2native/discord_welcome.h>

#include "discord_logo.h"

#include <algorithm>
#include <cmath>

namespace pvz2native {
namespace discord_welcome {
namespace {

/* Where the pictures are in one atlas (resource manifest of the 4.5.2 OBB; the 768 one measured). */
struct Atlas {
    int dim, scale; /* scale: 1 = the 1536 art, 2 = half of it */
    int button_x, button_y, pressed_x, pressed_y, box_x, box_y;
};
constexpr Atlas kAtlases[] = {
    {2048, 1, 1557, 887, 1735, 784, 1937, 479},
    {1024, 2, 799, 514, 780, 462, 960, 241},
};

/* In 1536 art pixels. */
constexpr int kButtonW = 246, kButtonH = 101;
constexpr int kBoxW = 96, kBoxHeaderH = 100;
constexpr int kLetterX0 = 33, kLetterX1 = 71, kLetterY0 = 17, kLetterY1 = 83; /* Facebook's "f" and its edge */
constexpr int kLogoX = 21, kLogoY = 31;

std::uint8_t to_byte(float v) { return (std::uint8_t)std::lround(std::clamp(v, 0.f, 255.f)); }

struct Canvas {
    std::uint8_t *rgb;
    int dim;
    std::uint8_t *at(int x, int y) const { return rgb + ((std::size_t)y * dim + x) * 3; }
};

/* Facebook's blue (59,89,152) becomes Discord's (88,101,242), shading kept; greys, white and the dark outline
 * stay as they are. */
void recolour(const Canvas &c, int x0, int y0, int w, int h) {
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x) {
            std::uint8_t *p = c.at(x, y);
            const float k = std::clamp(((float)p[2] - (float)p[0] - 20.f) / 20.f, 0.f, 1.f);
            p[0] = to_byte(p[0] * (1.f + 0.49f * k));
            p[1] = to_byte(p[1] * (1.f + 0.13f * k));
            p[2] = to_byte(p[2] * (1.f + 0.59f * k));
        }
}

/* The background behind the letter only changes from top to bottom: each row is filled from its two sides. */
void erase_letter(const Canvas &c, int bx, int by, int s) {
    const int x0 = bx + kLetterX0 / s, x1 = bx + (kLetterX1 + s - 1) / s;
    for (int y = by + kLetterY0 / s; y <= by + kLetterY1 / s; ++y)
        for (int x = x0 + 1; x < x1; ++x) {
            const float t = (float)(x - x0) / (float)(x1 - x0);
            for (int k = 0; k < 3; ++k) c.at(x, y)[k] = to_byte(c.at(x0, y)[k] * (1 - t) + c.at(x1, y)[k] * t);
        }
}

void draw_logo(const Canvas &c, int x0, int y0, int s, const float (&ink)[3], float opacity) {
    for (int y = 0; y < kDiscordLogoH / s; ++y)
        for (int x = 0; x < kDiscordLogoW / s; ++x) {
            int sum = 0;
            for (int j = 0; j < s; ++j)
                for (int i = 0; i < s; ++i) sum += kDiscordLogo[(y * s + j) * kDiscordLogoW + x * s + i];
            const float a = (float)sum / (float)(s * s) / 255.f * opacity;
            std::uint8_t *p = c.at(x0 + x, y0 + y);
            for (int k = 0; k < 3; ++k) p[k] = to_byte(p[k] * (1 - a) + ink[k] * a);
        }
}

}  // namespace

void paint_atlas(std::uint8_t *rgb, int dim) {
    for (const Atlas &a : kAtlases) {
        if (a.dim != dim) continue;
        const Canvas c{rgb, dim};
        const int s = a.scale;
        const auto button = [&](int x, int y, const float (&ink)[3]) {
            constexpr float kShadow[3] = {24.f, 26.f, 70.f};
            erase_letter(c, x, y, s);
            recolour(c, x, y, kButtonW / s, kButtonH / s);
            draw_logo(c, x + kLogoX / s, y + (kLogoY - 2) / s, s, kShadow, 0.6f);
            draw_logo(c, x + kLogoX / s, y + kLogoY / s, s, ink, 1.f);
        };
        button(a.button_x, a.button_y, {255.f, 255.f, 255.f});
        button(a.pressed_x, a.pressed_y, {214.f, 219.f, 235.f});
        recolour(c, a.box_x, a.box_y, kBoxW / s, kBoxHeaderH / s);
    }
}

}  // namespace discord_welcome
}  // namespace pvz2native
