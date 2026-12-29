#include <pvz2native/gfx/chooser_arrow.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace pvz2native {
namespace chooser_arrow {
namespace {

/* Where IMAGE_UI_CHOOSER_SEED_CHOOSER_RECALL_BUTTON_ICON is (resource manifest), and the FNV-1a of the ETC1
 * blocks it touches. */
struct Atlas {
    int dim, x, y, w, h;
    float scale; /* of the 1536 art */
    std::uint64_t hash;
};
constexpr Atlas kAtlases[] = {
    {512, 273, 1, 88, 84, 1.0f, 0xa1c09c86a739ca34ull},
    {256, 139, 1, 44, 42, 0.5f, 0x94185a2e4b07a753ull},
};

/* The white shape in 1536 art pixels, fitted to the game's picture: most of a ring, and a triangle for its head. */
constexpr float kCx = 41.69f, kCy = 41.88f, kOuter = 38.87f, kInner = 27.80f;
constexpr float kTailAngle = 0.51f, kHeadAngle = -0.45f; /* where the ring stops; the head covers the second */
constexpr float kTailRound = 4.5f;
constexpr float kRight = 84.95f, kTop = 7.05f, kBottom = 40.63f, kLeft = 49.62f;
constexpr float kOutline[3] = {43.f, 26.f, 80.f};

/* How far a point is outside the white shape (negative inside). */
float distance_to_arrow(float x, float y) {
    const float dx = x - kCx, dy = y - kCy;
    const float ring = std::fabs(std::hypot(dx, dy) - (kOuter + kInner) / 2) - (kOuter - kInner) / 2;
    float arc = ring;
    if (dx > 0) {
        const float above_tail = dx * std::sin(kTailAngle) - dy * std::cos(kTailAngle);
        const float below_head = dy * std::cos(kHeadAngle) - dx * std::sin(kHeadAngle);
        if (above_tail < below_head) {
            const float a = ring + kTailRound, b = above_tail + kTailRound;
            arc = std::min(std::max(a, b), 0.f) + std::hypot(std::max(a, 0.f), std::max(b, 0.f)) - kTailRound;
        } else {
            arc = std::max(ring, below_head);
        }
    }
    const float side = std::hypot(kRight - kLeft, kBottom - kTop);
    const float slope = -((x - kLeft) * (kBottom - kTop) + (y - kBottom) * (kRight - kLeft)) / side;
    return std::min(arc, std::max({x - kRight, y - kBottom, slope}));
}

}  // namespace

int match_color(const void *etc1, int image_size, int width, int height) {
    if (etc1 == nullptr || width != height || image_size < width * height / 2) return 0;
    const auto *src = static_cast<const std::uint8_t *>(etc1);
    for (const Atlas &a : kAtlases) {
        if (a.dim != width) continue;
        std::uint64_t h = 0xcbf29ce484222325ull;
        for (int by = a.y / 4; by < (a.y + a.h + 3) / 4; ++by)
            for (int i = a.x / 4 * 8; i < (a.x + a.w + 3) / 4 * 8; ++i)
                h = (h ^ src[(std::size_t)by * (a.dim / 4) * 8 + i]) * 0x100000001b3ull;
        return h == a.hash ? a.dim : 0;
    }
    return 0;
}

void paint_atlas(std::uint8_t *rgb, int dim) {
    for (const Atlas &a : kAtlases) {
        if (a.dim != dim) continue;
        for (int y = 0; y < a.h; ++y)
            for (int x = 0; x < a.w; ++x) {
                const float d = distance_to_arrow((x + 0.5f) / a.scale, (y + 0.5f) / a.scale) * a.scale;
                const float white = std::clamp(0.5f - d, 0.f, 1.f);
                std::uint8_t *p = rgb + ((std::size_t)(a.y + y) * dim + a.x + x) * 3;
                for (int k = 0; k < 3; ++k) p[k] = (std::uint8_t)std::lround(kOutline[k] * (1 - white) + 255.f * white);
            }
    }
}

}  // namespace chooser_arrow
}  // namespace pvz2native
