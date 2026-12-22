#ifndef PVZ2NATIVE_STEAM_SHORTCUT_H
#define PVZ2NATIVE_STEAM_SHORTCUT_H

#ifdef __cplusplus
extern "C" {
#endif

/* Checks if the user should be prompted to add PvZ2 to their Steam library.
 * MUST be called AFTER check_required_files() so missing OBB/SO errors
 * are displayed first! */
void pvz2_check_steam_shortcut_prompt(void);

/* The same question asked by the setup wizard on its own page: whether to ask (Windows, Steam installed, not
 * started from Steam, not asked before, not already in the library), its text (UTF-8), and the answer (records
 * that it was asked; yes adds the shortcut and writes what to tell the player into msg_out). */
int pvz2_steam_shortcut_should_ask(void);
const char *pvz2_steam_shortcut_question(const char *locale);
void pvz2_steam_shortcut_answer(int yes, char *msg_out, int msg_cap, const char *locale);

/* Manually add the current game executable to Steam library shortcuts.
 * Returns 1 on success, 0 on failure. If msg_out is non-null, writes status message. */
int pvz2_add_to_steam(char *msg_out, int msg_cap, const char *locale);

#ifdef __cplusplus
}
#endif

#endif // PVZ2NATIVE_STEAM_SHORTCUT_H
