#ifndef PVZ2NATIVE_INPUT_INPUT_QUEUE_H
#define PVZ2NATIVE_INPUT_INPUT_QUEUE_H

#include <stdint.h>

/* Host input -> guest, through the one channel the engine actually has.
 *
 * PvZ2 takes ALL input (touch, keys, text) through a single Java call:
 * AndroidGameApp.UI_ProcessEvents(ByteBuffer). There are no Native_onKey*
 * entry points -- the binary even carries "Unimplemented Android
 * implementation of IAppDriver::KeyDown called - this is an error" -- and the
 * keyboard JNI surface is only ShowKeyboard/HideKeyboard/IsKeyboardShowing,
 * none of which returns text.
 *
 * So the host side queues events here and the UI_ProcessEvents hook serialises
 * them into the engine's buffer once per frame. Going through the JNI method
 * rather than patching the native input path is deliberate: hooks are keyed by
 * (class, method) name, which is stable across game versions, whereas .so
 * offsets are not.
 *
 * The pushers are C-callable because main.c's SDL loop is C. */

#ifdef __cplusplus
extern "C" {
#endif

/* Phases, matching the sub-type sub_9F0298 switches on at record +36.
 *
 * UP is 3 and MOVE is 1 -- NOT the other way round, however much the numbering
 * suggests it. Read out of the handlers themselves:
 *   0 -> sub_9E8208  driver vtable +432  appends the touch, sets app[221]=1
 *   1 -> sub_9E8378  driver vtable +440  overwrites the entry IN PLACE  => MOVE
 *   3 -> sub_9E8528  driver vtable +436  clears app[221] AND erases the
 *                                        entry from the touch vector => UP/END
 *   4 -> sub_9E8828  driver vtable +444  clears the whole vector      => CANCEL
 * The vtable order (down/up/move/cancel) is the giveaway; the dispatch-table
 * index order simply does not match it.
 *
 * Getting these two backwards is what made a click leave its button stuck in
 * the pressed state forever: the engine never saw a TouchUp, so the button
 * never fired, app[221] stayed 1 (dropping every later DOWN under single
 * touch), and the never-erased touches grew the vector without bound. */
#define PVZ2_TOUCH_DOWN 0
#define PVZ2_TOUCH_MOVE 1
#define PVZ2_TOUCH_UP 3
#define PVZ2_TOUCH_CANCEL 4

/* Android keycodes. These are the only ones the engine's CharToKeyCode maps to
 * something non-zero (66->13, 67->8, 82->18, 4->241); every other keycode
 * becomes 0 and is discarded, which is why printable characters have to arrive
 * as text events instead of key events. */
#define PVZ2_KEY_BACK 4
#define PVZ2_KEY_ENTER 66
#define PVZ2_KEY_DEL 67
#define PVZ2_KEY_MENU 82

/* Pointer position in window pixels; the engine rescales to app space itself
 * (sub_9D9390, integer arithmetic -- these really are pixels, not floats). */
void pvz2_input_push_touch(int phase, int x, int y);

/* Atomic DOWN+UP tap tagged as a gamepad auto-pickup sweep (id 0x504Bxxxx) so
 * TouchManager skips interactive plants/grid items while still collecting sun/coins. */
void pvz2_input_push_pickup_tap(int x, int y);

void pvz2_input_push_key(int android_keycode, int down);

/* UTF-8, as SDL_TEXTINPUT delivers it. */
void pvz2_input_push_text(const char *utf8);

/* Returns 1 if the game is currently in a playable level with selected plants
 * (regular level seed bank active, not in seed chooser, not conveyor belt, not vasebreaker, not paused).
 * Used to restrict plant selection shortcuts (e.g. bind_plant_1 .. bind_plant_8). */
int pvz2_game_can_select_plants(void);

/* Returns 1 while the seed chooser (pick your plants before a level) is on screen. */
int pvz2_game_in_seed_chooser(void);

/* Returns 1 while the world map is the current screen. */
int pvz2_game_on_world_map(void);

/* Returns 1 while the main menu (title screen with the "Play" button and the news carousel) is shown. */
int pvz2_game_on_main_menu(void);

/* Returns 1 while the game is changing screens: the new one may already be the current state but still be loading. */
int pvz2_game_in_transition(void);
/* The level is showing its zombies or its seed chooser, paused or not. */
int pvz2_game_board_in_intro(void);

/* 6.6.1 only: the screen after PLAY that asks for Adventure or Battlez. */
int pvz2_game_on_mode_selector(void);

/* Returns 1 while the Zen Garden (the greenhouse with the plant pots) is shown. */
int pvz2_game_in_zen_garden(void);

/* Returns 1 while the store is shown. */
int pvz2_game_in_store(void);

/* Returns 1 when the level being played has a conveyor belt instead of a seed bank (the last level
 * file the game read had a ConveyorSeedBankProperties module). */
int pvz2_game_level_has_conveyor(void);

/* Returns 1 when the level being played is a Last Stand (plant with a fixed sun budget, then press
 * "Let's rock"): the last level file read had a LastStandMinigameProperties module. */
int pvz2_game_level_last_stand(void);

/* The minigame the level being played is, told by the modules of the last level file read. */
enum {
    PVZ2_MINIGAME_NONE = 0,
    PVZ2_MINIGAME_BEGHOULED,   /* swap neighbouring plants; the seed bank sells upgrades */
    PVZ2_MINIGAME_VASEBREAKER, /* break vases; the seed packets lie on the lawn */
    PVZ2_MINIGAME_CAMELS,      /* Mummy Memory: turn over the zombies' tablets */
    PVZ2_MINIGAME_CANNONS,     /* Cannons Away: each row's cannon fires when tapped */
};
int pvz2_game_level_minigame(void);

/* Returns 1 when the level being played has a seed bank or a conveyor belt at all. */
int pvz2_game_level_has_seed_bank(void);

/* Returns 1 when the level being played has minecarts on rails (they are dragged up and down). */
int pvz2_game_level_has_railcarts(void);

/* Returns 1 while a lawn mower stands ready in that row (from 1): 0 in levels without mowers, in the difficulty
 * modes that take them away and once the row's mower has been launched. */
int pvz2_game_mower_in_row(int row);

/* Returns 1 if the game is currently in an active level (PlayingLevel state).
 * Used so pressing Escape pauses the level instead of opening the custom settings menu. */
int pvz2_game_is_in_level(void);

/* The same, and also 1 while a minigame shows how it is played ("Board State" = Tutorial): the lawn already takes
 * touches then, so the controller's box has to be on it. */
int pvz2_game_board_playable(void);

/* Returns 1 while a level is introduced: the look at the lawn, the objectives box and the seed chooser, which
 * levels with a conveyor belt and most minigames do without. */
int pvz2_game_in_level_intro(void);

/* Returns 1 if the current board is paused (pause dialog open). */
int pvz2_game_is_paused(void);

/* Host-side safety reset for stuck touch sequences: emits a synthetic
 * TOUCH_CANCEL and rotates the active touch id so future events cannot match a
 * stale in-guest capture. */
void pvz2_input_force_touch_reset(void);

/* Non-zero while the engine has asked for the soft keyboard, i.e. between
 * Device_ShowKeyboard and Device_HideKeyboard. main.c uses it to drive
 * SDL_StartTextInput/SDL_StopTextInput. */
int pvz2_input_keyboard_wanted(void);

/* Set by the Device_*Keyboard hooks in src/dex/hooks/android_game_app.cpp. */
void pvz2_input_set_keyboard_wanted(int wanted);

/* Incremented every time the keyboard-visible state is explicitly refreshed by
 * the guest, even if the value stays the same (for example clicking from one
 * text field into another). */
uint32_t pvz2_input_keyboard_wanted_generation(void);

#ifdef __cplusplus
}  /* extern "C" */

#include <cstddef>
#include <cstdint>
#include <vector>

namespace pvz2native {
namespace input {

/* Serialises queued events into `out` as the exact bytes the engine expects to
 * find in its ByteBuffer, and returns how many events were written.
 *
 * Stops before exceeding `capacity`; anything that does not fit stays queued
 * for the next frame rather than being dropped, so a burst of typing cannot
 * lose characters. The caller copies `out` into guest memory -- this module
 * deliberately knows nothing about the guest address space. */
std::size_t drain(std::vector<std::uint8_t> &out, std::size_t capacity);

}  // namespace input
}  // namespace pvz2native
#endif

#endif
