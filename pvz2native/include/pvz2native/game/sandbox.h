#ifndef PVZ2NATIVE_GAME_SANDBOX_H
#define PVZ2NATIVE_GAME_SANDBOX_H

#include <SDL.h>

/* Sandbox mode: a level the player configures (world, starting sun, mowers, mode, waves) or loads from
 * an external PvZ2 .json file (e.g. exported by blazingzephyr/level-editor) and plays with no campaign
 * progress at stake. The level is opened via the engine's own start-level function (start_level_* in
 * symbols.cpp), and its RTON buffer is replaced in memory by the rton_open_memory_fn hook. */

#ifdef __cplusplus
extern "C" {
#endif

/* From any thread: start the level `level_name` (e.g. "egypt2") on the next frame the world map shows. */
void pvz2_sandbox_request(const char *level_name);

/* Whether a sandbox level is currently running (set when started, cleared on return to the world map). */
int pvz2_sandbox_active(void);

/* Copies the active sandbox level's display name (if any) into `out`. Returns length written. */
int pvz2_sandbox_level_name(char *out, int cap);

/* 4.5.2's mold challenge covers whole columns; the sandbox's level may name its tiles instead ("MoldTiles").
 * 1 = mold on this tile, 0 = none, -1 = the level names no tiles (the game decides). */
int pvz2_sandbox_mold_at(int column, int row);
/* The rows with grass of the sandbox's Modern Day level ("SandboxSodRows"), bit 0 = the top one; -1 = the level does
 * not say (all of them, as the game does it). */
int pvz2_sandbox_sod_rows(void);
/* The rows without grass that zombies come along all the same ("SandboxSodZombieRows"): only planting is refused. */
int pvz2_sandbox_sod_zombie_rows(void);
/* The rows of those whose turf is rolled out when the level starts ("SandboxSodRollRows"), 0 = none. */
int pvz2_sandbox_sod_roll_rows(void);
/* How far the turf of those rows is laid, in pixels of the 768 atlases from its left side: 0 before it is rolled out,
 * a large number once it is all there. Called while the lawn is drawn, with the camera's place on the screen: the
 * rolls start when it is back from the zombies' side. */
int pvz2_sandbox_sod_reach(float camera);

/* Native Sandbox configuration overlay, opened from the main menu's button or from Settings. */
void pvz2_sandbox_ui_open(void);
void pvz2_sandbox_ui_close(void);
int  pvz2_sandbox_ui_is_open(void);
int  pvz2_sandbox_ui_handle_event(const SDL_Event *e, SDL_Window *window);
/* The controller in the panel: the D-pad walks and changes the rows, A uses one, Y / Start play, B / Back close. */
void pvz2_sandbox_ui_pad_button(int button, int down);
void pvz2_sandbox_ui_draw(SDL_Window *window);
void pvz2_sandbox_ui_shutdown(void);

/* The Sandbox button on the game's main menu, left of the settings wrench (both versions lay that menu out
 * the same). Shown only while the menu itself is; the event call returns 1 when the button took the event. */
int  pvz2_sandbox_menu_button_event(const SDL_Event *e, SDL_Window *window);
void pvz2_sandbox_menu_button_draw(SDL_Window *window);
/* Those buttons belong under the game's windows and fades, so they are drawn inside its frame: libgles.cpp calls
 * _after_draw behind every glDrawArrays, and the one that paints the wrench is followed by ours. _frame_begin
 * goes before each game frame. */
void pvz2_sandbox_menu_frame_begin(void);
/* The corner button that opens the port's settings is the game's Google Play one: its quad is replaced by a gear in
 * the menu's own style. Goes before each glDrawArrays; 1 = drawn, skip the game's. */
int  pvz2_sandbox_menu_replace_draw(unsigned mode, int first, int count);
void pvz2_sandbox_menu_after_draw(unsigned mode, int first, int count);

#ifdef __cplusplus
}

#include <cstdint>
#include <string>
#include <vector>

#include <pvz2native/elf32/elf32_loader.h>
#include <pvz2native/runtime/guest_runtime.h>

namespace pvz2native {

/* Main thread, between top-level guest calls (session.cpp): starts a requested sandbox level. */
void sandbox_tick(pvz2_elf_image_t *img, GuestRuntime *rt);

/* Converts a PvZ2 JSON level text into an RTON v1 binary buffer. Returns empty on error. */
std::vector<std::uint8_t> sandbox_json_to_rton(const std::string &json, std::string *err_out = nullptr);

/* Returns the current Sandbox level RTON to substitute in rton_open_memory_fn, or empty if none. */
std::vector<std::uint8_t> sandbox_pending_level_rton();

/* While a sandbox level runs: the text of one of its dialogue lines, `key` being the game's text key without the
 * brackets ("NARRATIVE_PVZ2SANDBOX_INTRO_2"). The level file names the narratives PVZ2SANDBOX_INTRO / _OUTRO and
 * carries their lines in LevelDefinition's SandboxIntroLines / SandboxOutroLines (UTF-8, with the game's own
 * tags: {NPC_ENTER:crazydave}{SAY:winnie}...). False for any other key. */
bool sandbox_dialogue_line(const std::string &key, std::string &text);

}  // namespace pvz2native
#endif

#endif /* PVZ2NATIVE_GAME_SANDBOX_H */
