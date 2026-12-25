#ifndef PVZ2NATIVE_INPUT_GAMEPAD_H
#define PVZ2NATIVE_INPUT_GAMEPAD_H

#include <SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Host gamepad support (SDL_GameController). All logic lives in gamepad.cpp;
 * main.c only calls these entry points.
 *
 * Safe with no controller: init/open failures are non-fatal.
 * Runs in parallel with mouse and keyboard. */

/* use_43: 1 if launch aspect latched as 4:3 (same latch as keyboard shortcuts). */
void pvz2_gamepad_init(SDL_Window *window, int use_43);
void pvz2_gamepad_shutdown(void);

/* Rebuild focus points / binds from the live config (e.g. after reload). */
void pvz2_gamepad_reload(void);

/* Returns 1 if the event was consumed by the gamepad module. */
int pvz2_gamepad_handle_event(const SDL_Event *e);

/* Per-frame: left stick, D-pad repeat, right-stick drag, trigger edges. */
void pvz2_gamepad_tick(float dt_sec);

/* Draws the lawn-mode box and the chosen seed packet over the game frame (no-op outside lawn mode).
 * Call after the game frame, before the overlays and the swap. */
void pvz2_gamepad_draw(SDL_Window *window);

/* Vibrates the controller (strengths 0..1 for the low / high frequency motors). Safe from any thread:
 * it is applied on the next pvz2_gamepad_tick. */
void pvz2_gamepad_rumble(float low, float high, unsigned ms);

/* The game played a lawn mower's launch sound (any thread). Tells the controller whether holding A on a
 * mower launched it, which is how it learns whether the player owns the store's mower upgrade. */
void pvz2_gamepad_note_mower_sound(void);

/* Draws PvZ2-styled sculpted gold focus brackets around (x, y, w, h) in the caller's ortho projection. */
void pvz2_gamepad_draw_focus_box(float x, float y, float w, float h, float ref_h);

/* A button prompt (gamepad_icons::Icon) `h` high around (cx, cy), in the caller's ortho projection. Draws
 * nothing and returns 0 while the controller is not the device in use. */
int pvz2_gamepad_draw_prompt(int icon, float cx, float cy, float h);

/* 1 while the left stick is aiming the pointer in the Sandbox or Jukebox panel (A clicks there); the D-pad goes
 * back to the panel's own selection. */
int pvz2_gamepad_pointing(void);

/* 1 while the controller is the device in use (not the mouse or the keyboard). */
int pvz2_gamepad_in_use(void);

#ifdef __cplusplus
}
#endif

#endif
