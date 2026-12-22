#ifndef PVZ2NATIVE_FIRST_BOOT_WIZARD_H
#define PVZ2NATIVE_FIRST_BOOT_WIZARD_H

#include <pvz2native/config.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Checks if required game files (libPVZ2.so and data.obb) exist.
 * 1 = ready (also when an older install's files are found next to the exe and set up without asking).
 * 2 = they are missing: run the setup wizard (below) in the settings panel once the window is up.
 * 0 = no configuration at all. */
int pvz2_ensure_required_files(const pvz2_config_t *cfg);

/* The setup wizard, drawn by the settings panel (config_screen_run_setup, or "Add another version" in the
 * version picker). It asks for the APK/XAPK/ZIP, recognises the game build in it, finds or asks for the
 * OBB of that same version (checked by its header and size; optionally pulled from a phone with adb when
 * the player presses that button) and installs both into versions/<ver>/.
 *
 * The panel shows what pvz2_setup_get_view says and reports clicks with pvz2_setup_press (button index).
 * File dialogs open from pvz2_setup_press (main thread); copies run on a worker thread. */
typedef struct pvz2_setup_view {
    char title[128];
    char steps[4][32];  /* "Game", "Data", ("Steam"), "Ready" */
    int step_count;
    int step;           /* which of them is current */
    char body[2048];    /* paragraphs separated by '\n' */
    char status[512];
    int status_kind;    /* 0 none, 1 info, 2 ok, 3 warning, 4 error */
    float progress;     /* 0..1, or < 0 for no bar */
    int busy;           /* a copy is running: no buttons */
    char buttons[3][64];
    int button_count;   /* button 0 is the main action */
} pvz2_setup_view;

void pvz2_setup_begin(int add_version);
void pvz2_setup_get_view(pvz2_setup_view *v);
void pvz2_setup_press(int index);
/* 0 still running, 1 installed (its version in ver_out), -1 cancelled. */
int pvz2_setup_result(char *ver_out, int cap);
int pvz2_setup_is_busy(void);

#ifdef __cplusplus
}
#endif

#endif /* PVZ2NATIVE_FIRST_BOOT_WIZARD_H */
