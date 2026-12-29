#ifndef PVZ2NATIVE_GFX_CHOOSER_ARROW_H
#define PVZ2NATIVE_GFX_CHOOSER_ARROW_H

#include <cstdint>

/* The arrow of the seed chooser's "same plants again" button. The game's own picture has dark bites in its white
 * edge, left by the ETC1 compression, so it is drawn again while its atlas is uploaded. Both versions have the
 * same atlas. */
namespace pvz2native {
namespace chooser_arrow {

/* The side of the seed chooser's atlas when this ETC1 upload is it, else 0. */
int match_color(const void *etc1, int image_size, int width, int height);

/* Draws the arrow into the decoded atlas (row-major RGB8). The alpha is a separate picture, and is clean. */
void paint_atlas(std::uint8_t *rgb, int dim);

}  // namespace chooser_arrow
}  // namespace pvz2native

#endif
