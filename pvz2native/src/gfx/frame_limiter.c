/* Frame pacing (see include/pvz2native/gfx/frame_limiter.h). */

#include <pvz2native/gfx/frame_limiter.h>
#include <pvz2native/log.h>

#include <pvz2native/config.h>

#include <SDL.h>

#include <stdio.h>
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <immintrin.h>
#endif

/* Target ticks per frame (0 = uncapped). */
static Uint64 g_frame_ticks = 0;
static Uint64 g_perf_freq = 1;

/* Absolute deadline for the next present in performance-counter ticks (0 until
 * anchored on the first wait). Advancing an absolute deadline by one frame
 * keeps the long-run average accurate despite SDL_Delay's ~1 ms granularity. */
static Uint64 g_next_frame = 0;

/* Keep vsync on whenever a finite FPS cap is active to prevent tearing
 * (effective rate = min(cap, monitor refresh); on 60 Hz panels the 120 FPS
 * default is a no-op, while 120/144/240 Hz panels are capped). Prefer adaptive
 * vsync (-1) to avoid stutter on missed vblanks, falling back to plain vsync (1).
 * When uncapped (0), disable vsync too so "unlimited" isn't silently monitor-capped. */
static void apply_swap_interval(void) {
    if (g_frame_ticks == 0) {
        SDL_GL_SetSwapInterval(0);
    } else if (SDL_GL_SetSwapInterval(-1) != 0) {
        SDL_GL_SetSwapInterval(1);
    }
}

void pvz2_frame_limit_init(void) {
    const int fps = pvz2_config()->fps_limit;

    g_perf_freq = SDL_GetPerformanceFrequency();
    if (g_perf_freq == 0) g_perf_freq = 1;
    g_next_frame = 0;
    g_frame_ticks = fps <= 0 ? 0 : g_perf_freq / (Uint64)fps;
    apply_swap_interval();

    if (fps <= 0) {
        pvz2_log("[video] frame limit off (vsync off, presenting as fast as the machine manages)");
    } else {
        pvz2_log("[video] frame limit %d FPS (vsync on, so the display's refresh rate can cap it lower)", fps);
    }
}

void pvz2_frame_limit_vsync_suspend(void) { SDL_GL_SetSwapInterval(0); }

void pvz2_frame_limit_vsync_resume(void) { apply_swap_interval(); }

void pvz2_frame_limit_wait(void) {
    if (g_frame_ticks == 0) return;

    Uint64 now = SDL_GetPerformanceCounter();
    if (g_next_frame == 0) { /* first frame: nothing to wait for, just anchor */
        g_next_frame = now + g_frame_ticks;
        return;
    }

    if (now < g_next_frame) {
        /* Hybrid wait for steadier frame pacing:
         *  - coarse SDL_Delay(1) while we're still clearly early
         *  - short spin in the last sub-millisecond slice for precision */
        const Uint64 fine_window = g_perf_freq / 2000; /* ~0.5 ms */
        while (now + fine_window < g_next_frame) {
            SDL_Delay(1);
            now = SDL_GetPerformanceCounter();
        }
        while (now < g_next_frame) {
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
            _mm_pause();
#endif
            now = SDL_GetPerformanceCounter();
        }
    }

    g_next_frame += g_frame_ticks;

    /* If we fell behind (slow hardware, loading stall, window drag), re-anchor
     * instead of bursting unpaced frames to catch up. */
    const Uint64 after = SDL_GetPerformanceCounter();
    if (g_next_frame < after) g_next_frame = after + g_frame_ticks;
}
