#ifndef PVZ2NATIVE_GFX_ETC1_H
#define PVZ2NATIVE_GFX_ETC1_H

#include <cstdint>
#include <vector>

namespace pvz2native {

/* Decodes a whole ETC1 image to row-major RGB8 (libgles.cpp). `rgb` only ever grows. False when `src` is too
 * small for the size. */
bool pvz2_etc1_decode(const std::uint8_t *src, int src_size, int width, int height, std::vector<std::uint8_t> &rgb);

}  // namespace pvz2native

#endif
