#ifndef PVZ2NATIVE_SURFACE_H
#define PVZ2NATIVE_SURFACE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Shared drawing surface dimensions.
 *
 * Read by four separate layers that don't include each other:
 *   runtime  - passed to onSurfaceChanged
 *   dex      - returned by Graphics_GetScreenSizeInPixels
 *   libgles  - fallback in gl_glViewport when the composite viewport is 0x0
 *   main.c   - denominator for touch coordinate mapping
 *
 * Written on the SDL thread and read on the frame thread. Exposed as C so
 * main.c can call it directly alongside the C++ readers (same as config.h).
 */

/* Current surface size in pixels. Set once before the session starts and
 * updated on window resize. Thread-safe. */
void pvz2_surface_set(uint32_t width, uint32_t height);
uint32_t pvz2_surface_width(void);
uint32_t pvz2_surface_height(void);

/* Touch coordinate space, latched on the first pvz2_surface_set() call (the
 * launch resolution) and never changed on resize.
 *
 * LawnApp's touch scaler uses mOrigScreenWidth, which SetWidthHeight sets once
 * at startup and never updates on resize (onSurfaceChanged only updates the
 * projection). Window coordinates therefore always need to be mapped back into
 * this initial space, or clicks drift after any resize. */
uint32_t pvz2_touch_space_width(void);
uint32_t pvz2_touch_space_height(void);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif
