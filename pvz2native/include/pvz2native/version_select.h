#pragma once
/* One install, several game versions.
 *
 *   <root>/pvz2.exe, config.ini, assets/, presence_rules*.txt   shared
 *   <root>/versions/<ver>/libPVZ2.so, data.obb, libNimble.so     the game files of one version
 *   <root>/versions/<ver>/userdata/, prefs.dat, cloud_backups/   that version's saves
 *
 * At startup pvz2_versions_prepare() moves an older single-version install (so/obb/userdata at the
 * top) into versions/<ver>/ (saves are copied to pvz2_migration_backup/ first), lists the versions
 * present and picks one: the only one, the one remembered in config.ini [launcher], or -- with two
 * and nothing remembered, Shift held, or --pick-version -- the one the player chooses in the picker
 * (config_screen_run_version_picker). The process then works inside versions/<ver>/ (it becomes the
 * current directory), so every relative "userdata/..." path in the port lands in that version's
 * folder. config.ini stays at the top; [v<ver>] sections override the shared game settings.
 *
 * With no versions/ folder and nothing to migrate the port behaves as before (legacy layout). */

#ifdef __cplusplus
extern "C" {
#endif

/* Migrate, scan and pick (without the picker). Call before pvz2_config_load. argv is scanned for
 * --pick-version and --boot-version=<ver>. Returns 0 only on a fatal error (never in practice). */
int pvz2_versions_prepare(int argc, char **argv);

/* The active version ("4.5.2", "6.6.1") and its folder (absolute, trailing '/'), or "" in the legacy
 * layout. */
const char *pvz2_version_active(void);
const char *pvz2_version_dir(void);

/* The versions found under versions/ (sorted). */
int pvz2_version_count(void);
const char *pvz2_version_at(int index);

/* Non-zero when the picker must be shown before the game boots. */
int pvz2_version_picker_pending(void);
/* Whether config.ini asks to remember the choice. */
int pvz2_version_remember(void);

/* Make `ver` the active version: chdir into its folder and store it (and `remember`) in config.ini
 * [launcher]. Returns 0 if that version is not installed. */
int pvz2_version_activate(const char *ver, int remember);

/* Folder a new version's files go to while the setup wizard extracts them (created, emptied). */
const char *pvz2_version_staging_dir(void);
/* Move the staged files into versions/<ver>/ (detected from the .so) and rescan. Writes the detected
 * version into out. Returns 0 on failure or if that version is already installed. */
int pvz2_version_commit_staging(char *out_ver, int out_cap);

/* Writes `key = value` into config.ini [v<ver>] (key is `section.key`). */
void pvz2_version_set_key(const char *ver, const char *key, const char *value);

/* Version of a libPVZ2.so on disk ("6.6.1" if it links libNimble.so, else "4.5.2"). */
const char *pvz2_version_detect_so(const char *so_path);

/* Restart the program and show the version picker (Settings -> Game version). Does not return. */
void pvz2_version_relaunch_to_picker(void);

#ifdef __cplusplus
}
#endif
