#pragma once
/* Config screen -- in-game settings overlay + quit-confirmation dialog.
 *
 * Activated by the Google Play button (Play_Connect hook).
 * While open (settings or quit confirm), main.c must suppress all
 * touch/mouse events to the game.
 *
 * Lifecycle (called from main.c):
 *   config_screen_open()         -- open the settings screen (idempotent if already open)
 *   config_screen_request_open() -- deferred open (no window pointer)
 *   config_screen_request_open_cloud() -- deferred open directly into Cloud Save screen ("P" button)
 *   config_screen_request_quit_confirm() -- show quit dialog (ESC / Exit Program);
 *                                          if already showing, dismisses it
 *   config_screen_request_escape() -- Escape key / controller Back: nothing open -> settings (plays exit_click);
 *                                    settings open -> quit dialog; quit dialog open -> dismiss it;
 *                                    achievements -> close them
 *   config_screen_is_open()      -- non-zero while settings OR quit confirm is visible
 *   config_screen_handle_event() -- forward SDL events while open
 *   config_screen_draw()         -- render the overlay (call after game draw, before SDL_GL_SwapWindow)
 *
 * On settings close: if any setting changed, config.ini is rewritten. Most
 * options apply live (FPS, resolution, currency, IAP, binds). A process
 * relaunch only happens when the game locale, free purchases or an Events
 * switch changes, because the engine reads those at boot.
 *
 * Window close (SDL_QUIT / title-bar X) bypasses the quit dialog and exits
 * immediately from main.c.
 */

#ifdef __cplusplus
extern "C" {
#endif

#include <SDL.h>

/* Open the config screen for the given window. Safe to call when already open. */
void config_screen_open(SDL_Window *window);

/* Request the config screen to open on the next frame (no window pointer needed).
 * The window is taken from the draw call. Useful when called from contexts that
 * do not have access to the SDL_Window pointer (e.g. dex hooks). */
void config_screen_request_open(void);

/* Request the Cloud Save screen to open on the next frame (used by the main menu "P" button). */
void config_screen_request_open_cloud(void);

/* Show the quit-confirmation panel. If it is already visible, dismiss it
 * (so a second Escape cancels). Safe to call with no window pointer; resources
 * load on the next draw. */
void config_screen_request_quit_confirm(void);

/* Escape key handling (see the lifecycle notes above). */
void config_screen_request_escape(void);

/* Tell the overlay that the game session has finished booting. Releases any
 * temporary UI audio device opened during the splash so the game's OpenSL→SDL
 * sink can claim the output cleanly. */
void config_screen_notify_booted(void);

/* Close UI audio (and related samples) before SDL_Quit. Idempotent. */
void config_screen_shutdown(void);

/* Returns non-zero while the settings screen OR the quit-confirm dialog is visible. */
int config_screen_is_open(void);

/* Forward an SDL_Event to the config screen. Call this instead of game input
 * processing while config_screen_is_open() is non-zero. */
void config_screen_handle_event(const SDL_Event *e);

/* Controller navigation of the settings screen (D-pad rows, A click, B back; A/B in the quit dialog).
 * Takes an SDL_GameControllerButton pressed down; returns 1 if it was used. */
int config_screen_pad_button(int sdl_controller_button);

/* Startup game-version picker (one install, several versions -- version_select.h), drawn as the settings
 * panel in `window` (GL context current) over paint_background (may be NULL). Blocks until the player
 * picks. Returns the index into pvz2_version_at, or -1 if the window was closed. *remember_io is the
 * "remember my choice" checkbox, in and out. */
int config_screen_run_version_picker(SDL_Window *window, int *remember_io, void (*paint_background)(void));

/* First-boot setup wizard (first_boot_wizard.h) on the settings panel, the same way. Blocks until it ends:
 * 1 = a version was installed (its name in ver_out), -1 = the player left. */
int config_screen_run_setup(SDL_Window *window, void (*paint_background)(void), char *ver_out, int ver_cap);

/* Render the config screen overlay. Must be called each frame while open,
 * after the game has rendered its frame but before SDL_GL_SwapWindow. */
void config_screen_draw(SDL_Window *window);

/* Shared image utility: set R=255,G=0,B=255 pixels to fully transparent.
 * Surface must be in SDL_PIXELFORMAT_RGBA32. */
void apply_magenta_colorkey(SDL_Surface *surface);

/* Play the same SFX used when opening the quit-confirm dialog (exit_click).
 * Used by the achievements screen open so they share that cue for now. */
void config_screen_play_exit_sound(void);

/* Show a one-line notification at the top of the window (main thread only). */
void config_screen_toast(const char *text);

/* Once per frame, main thread: handles a pending invite-button click and returns non-zero while a
 * notification is on screen, so config_screen_draw() is called even with the settings closed. */
int config_screen_has_toast(void);

/* Render active toast notifications above all overlays (settings, friends, achievements, credits). */
void config_screen_draw_toast(SDL_Window *window);

/* Draw a centered PvZ2-styled waiting banner (used for Live Battlez start sync). */
void config_screen_draw_live_banner(SDL_Window *window, const char *text);

/* Blocking modal prompt (called from Battlez worker thread when 15s live search finds nobody):
 * asks what to do next. Returns 2 = Keep searching, 1 = Play random replay, 0 = Cancel. */
int config_screen_ask_battlez_replay(void);
void config_screen_cancel_battlez_replay_prompt(void);

/* Play achievement_unlock.wav (also refreshes SfxVolume/Muted from prefs). */
void config_screen_play_achievement_unlock_sound(void);

#ifdef __cplusplus
}
#endif
