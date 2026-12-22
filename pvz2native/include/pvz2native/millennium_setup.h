#ifndef PVZ2NATIVE_MILLENNIUM_SETUP_H
#define PVZ2NATIVE_MILLENNIUM_SETUP_H

/* Offers the "Non-Steam Achievements" Millennium plugin (github.com/Onyxdum/nonsteam-achievements), which
 * shows the achievements this port writes (achievements_export.cpp) with Steam's own achievement UI.
 * Millennium is a third-party Steam client mod: on Windows its signed installer is downloaded and opened,
 * on Linux its guide is opened (its installer needs sudo in a terminal). Nothing is installed unasked. */

#ifdef __cplusplus
extern "C" {
#endif

/* At start-up, after the setup wizard: asks once (config.ini [steam] asked_millennium) when Steam is
 * installed and the plugin is not. When the player said yes before, puts the plugin back in the
 * background if Millennium is there and the plugin is missing. */
void pvz2_millennium_startup(void);

/* Settings row label ("Steam achievements (Millennium)") in the given locale. */
const char *pvz2_millennium_settings_label(const char *locale);

/* Settings row action: asks, installs, explains. A short result line goes to status. */
void pvz2_millennium_setup_interactive(char *status, int status_cap, const char *locale);

/* The same offer as a page of the setup wizard: whether to ask, the question, the two button labels, and the
 * answer (yes downloads and installs, which takes a while: call it off the main thread). What to tell the
 * player goes to `said`. */
int pvz2_millennium_should_ask(void);
const char *pvz2_millennium_question(const char *locale);
const char *pvz2_millennium_button(int yes, const char *locale);
void pvz2_millennium_answer(int yes, char *said, int said_cap, const char *locale);

/* The page after installing the plugin: turn off the port's own unlock popup, now that Steam shows one?
 * Asked only when the plugin is in place and the popup is on; the answer is
 * pvz2_config_update_achievement_notifications(0). */
int pvz2_millennium_should_ask_popup(void);
const char *pvz2_millennium_popup_question(const char *locale);
const char *pvz2_millennium_popup_button(int turn_off, const char *locale);

#ifdef __cplusplus
}
#endif

#endif /* PVZ2NATIVE_MILLENNIUM_SETUP_H */
