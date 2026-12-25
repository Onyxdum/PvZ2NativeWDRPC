#ifndef PVZ2NATIVE_UPDATER_H
#define PVZ2NATIVE_UPDATER_H

#include <pvz2native/first_boot_wizard.h> /* pvz2_setup_view */

#ifdef __cplusplus
extern "C" {
#endif

#define PVZ2NATIVE_APP_VERSION "v1.10.2"

/* Checks the latest GitHub release on a worker thread (never blocks the start). A newer one, not
 * skipped by the player, is offered on the settings panel when the main menu is reached: Update
 * downloads it in the background and it is installed when the game closes (pvz2_updater_on_exit).
 * PVZ2_UPDATE_FEED (URL or path of a release JSON) replaces the GitHub feed, for testing. */
void pvz2_check_updates_async(void);

/* Main thread, once per frame: opens the panel at a good moment and shows pending notifications. */
void pvz2_updater_tick(void);

/* The panel (config_screen.cpp draws it like the setup wizard): whether it is up, what it shows, a
 * pressed button, and the button Escape / B stands for. */
int pvz2_updater_panel_open(void);
void pvz2_updater_get_view(pvz2_setup_view *v);
void pvz2_updater_press(int index);
int pvz2_updater_escape_button(void);

/* Last thing main() does, after SDL_Quit (or pvz2_session_end, right before its hard exit when a
 * guest thread will not stop): installs a downloaded update, once, and starts the game again. */
void pvz2_updater_on_exit(void);

#ifdef __cplusplus
}
#endif

#endif /* PVZ2NATIVE_UPDATER_H */
