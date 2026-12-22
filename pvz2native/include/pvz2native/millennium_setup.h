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

#ifdef __cplusplus
}
#endif

#endif /* PVZ2NATIVE_MILLENNIUM_SETUP_H */
