#ifndef PVZ2NATIVE_CONFIG_H
#define PVZ2NATIVE_CONFIG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PVZ2_MAX_SHORTCUTS 64
#define PVZ2_MAX_BOARD_CELLS 64
#define PVZ2_MAX_GAMEPAD_BINDS 32

typedef struct pvz2_shortcut_binding {
    char name[64];
    char key[32];
    /* Canonical 16:9 tap position (also used by the settings bind preview). */
    float x;
    float y;
    /* Optional 4:3 tap position from the INI. Unused when has_43 == 0. */
    float x43;
    float y43;
    int has_43; /* 1 if a 4:3 pair was present in config.ini */
} pvz2_shortcut_binding_t;

/* Lawn cell center for gamepad focus ([board] position_ROW_COL). */
typedef struct pvz2_board_cell {
    int row; /* 1-based */
    int col; /* 1-based */
    float x;
    float y;
    float x43;
    float y43;
    int has_43;
} pvz2_board_cell_t;

/* Maps a gamepad button name ("start","b",...) to a shortcut id ("bind_pause").
 * bind_name empty means NULL / unmapped. */
typedef struct pvz2_gamepad_bind {
    char button[16];
    char bind_name[64];
} pvz2_gamepad_bind_t;

/* Runtime configuration loaded from config.ini in the portable data folder
 * (next to the .exe / .AppImage; see pvz2_host_data_path()).
 *
 * Debug switches default to 0. config.ini is the only source of settings
 * (PVZ2_* env vars are unused). Exposed as C so main.c and the C++ shims share
 * one header. */
typedef struct pvz2_config {
    /* [log] */
    int verbose;        /* boot banners + frame-stamped [java]/[engine]/[state] timeline; implies input logging */
    int trace;          /* per-import-call trace (~57MB/run, very loud) */
    int pc_sample;      /* [pc-sample]/[HOT] instruction sampling + hot-frame slicing */
    int input;          /* per-event touch/key logging + a frame heartbeat */
    int console;        /* show console/log output (1) or stay quiet (0); on Windows also shows/hides the console window */
    /* Empty unless [log] logfile is set. Relative paths resolve from the exe dir. */
    char log_file[512];

    /* [runtime] */
    int no_page_table;        /* route guest memory through the slow callback path */
    unsigned heap_quarantine; /* hold the N most-recently-freed heap blocks out of reuse */
    /* 1 = re-copy OBB Packages into userdata/CDN.<tag> every launch (overwrite).
     * 0 = seed only when the CDN folder is missing / not yet .seeded. */
    int rewrite_cdn;
    int no_fix_save_dates;  /* 1 = do not reset future-dated quest-pick times in the save at launch */
    int use_cdn;            /* [runtime] use_cdn: 0 = do not serve the emulated CDN (default 1) */
    int allow_repeat_quests; /* [runtime] allow_repeat_quests: 1 = repeatable quests you already claimed count kills again instead of completing by themselves (default 1) */
    char force_date[32];    /* [runtime] force_date: "YYYY-MM-DD [HH:MM[:SS]]" local time the game sees; empty = real clock */
    int lod_force_repeat;   /* 1 = the daily pinata party can be replayed (progress/uid-order patches + completed-field reset) */

    /* [gl] */
    int gl_debug_clear;     /* force a loud clear colour instead of the engine's black */
    int gl_no_viewport_fix; /* disable the zero-size viewport substitution */
    int gl_flat_fragment;   /* replace every fragment shader body with a constant colour */
    int gl_strict;          /* query GL state on every suspicious call */
    int gl_no_etc2;         /* always decode ETC1 on the CPU, never hand it to the GPU as ETC2 */
    int cloud_icon;         /* draw the cloud icon instead of the PopCap "P" on the main menu */

    /* [game]
     * Java locale (e.g. "en_US", "es_AR"). Returned by Info_SysGetUserLocale;
     * Info_SysGetCountryCodeString takes the part after '_'. Controls currency,
     * store region, and text (unknown locales fall back to English). Empty -> "en_US". */
    char user_locale[32];

    /* Emulated in-app purchases. When on, the store reports itself available and
     * every purchase the engine requests completes immediately (the item is
     * granted). When off, the store reports "not supported" and nothing is
     * purchasable. Defaults ON -- see pvz2_config_load. */
    int emulate_iap;
    int check_updates;

    /* Host-side achievement unlock toast + sound. Achievements are still
     * recorded when off; only the popup/SFX are suppressed. Default on. */
    int achievement_notifications;

    /* Silence all game audio while the window is unfocused or minimized. Default off. */
    int mute_in_background;
    int jukebox_volume; /* 0..100; -1 = not chosen yet */

    /* Device/app identity strings returned to the engine (used in saves,
     * receipts, and analytics). package_name must match the .obb configured in
     * [paths] obb or ResourceManager fails with "RSB Initialization failed".
     * Also read by dex/hooks/purchase_driver.cpp for receipt JSON. */
    char package_name[64];
    char activity_name[96];
    char device_name[64];
    char hardware_model[64];
    char os_version[16];
    char currency_symbol[8];
    char currency_code[8];
    char product_version_string[32];
    char player_uuid[64];

    /* Dynamic Difficulty override: "auto", "off", "1".."8", "hard_plus", "hard_plus_plus", "point_zero" */
    char difficulty[32];
    /* [game] difficulty_minigames: 1 = the difficulty modes also change minigame levels (cannons, Mummy
     * Memory, bowling...). 0 (default) = minigames are played as the game made them. */
    int difficulty_minigames;
    /* [game] battlez_live: 1 (default) = matchmake live against connected players in Battlez (falls back to
     * replay if nobody is searching). 0 = always play against recorded replays / AI. */
    int battlez_live;

    /* [video]
     * Launch resolution when width/height are 0:
     *   "auto"   - match display aspect at PVZ2_AUTO_BASE_HEIGHT (default)
     *   "native" - full display resolution
     * Explicit width & height (> 0) override mode. The window is always
     * resizable; fullscreen starts borderless-fullscreen (F11 toggles). */
    char video_mode[16];
    int video_width;
    int video_height;
    int video_fullscreen;

    /* Target SDL display index (0 = primary). Validated via
     * pvz2_effective_display() so an unplugged monitor falls back to 0. */
    int video_display;

    /* FPS cap (simulation runs on wall clock via gettimeofday, so capping
     * doesn't slow the game):
     *   > 0 : cap to min(fps_limit, display refresh) with vsync on
     *   <= 0: uncapped with vsync off
     * Default 60 (defined in kSettings in config.cpp). */
    int fps_limit;
    int lock_cursor; /* Confine cursor to game window (0=off, 1=on) */

    /* Return value of AndroidHttpProxy.GetNetworkStatus():
     *   0 = none, 1 = mobile, 2 = Wi-Fi
     * Defaults to 0 so boot stays offline (otherwise loading hangs waiting on
     * downloads). After DidBecomeActive the hook promotes 0 -> 2 so LoD/map
     * gates work against OBB Packages. Purchases don't need this (see patches.h). */
    int network_status;

    /* Persist the engine's SharedPreferences key/value store to save_dir (e.g.
     * age gate). 0 starts every launch fresh. Default 1. */
    int persist_saves;

    /* [discord] Rich Presence (see presence.h). Requires enabled=1 and a valid
     * client_id. Relative file paths resolve from the executable directory. */
    int discord_enabled;
    char discord_client_id[32];
    char discord_image[64];  /* large_image key uploaded under Rich Presence > Art Assets */
    int discord_trace;       /* dump every asset path / log line seen, to discord_trace_file */
    char discord_rules[512];
    char discord_trace_file[512];
    int discord_world_icons;
    char discord_world_icon_url[256];
    char discord_button_url[256];
    char discord_button_label[64];

    /* [paths] -- keys `so`, `obb` and `save`. Always concrete after load: a value
     * left unset in the .ini is filled with <exe_dir>/<default filename>
     * (so/obb) or the executable's own folder (save_dir), and a relative one is
     * resolved against the executable's folder. */
    char so_path[512];
    char obb_path[512];
    char obb_661_path[512]; /* [paths] obb_661: a 6.6.1 OBB for 4.5.2's Feastivus banner (optional) */
    char save_dir[512];

    /* [shortcuts] -- dynamic binds parsed from keys `bind_*` with format
     * `KEY / x16,y16 [/ x43,y43]`, where x/y are normalized (0..1). */
    unsigned shortcut_count;
    pvz2_shortcut_binding_t shortcuts[PVZ2_MAX_SHORTCUTS];

    /* [board] -- lawn cell centers for gamepad D-pad / R1 (no keys). */
    unsigned board_count;
    pvz2_board_cell_t board[PVZ2_MAX_BOARD_CELLS];

    /* [gamepad] -- host gamepad options. */
    int gamepad_enabled;
    int gamepad_port;
    float gamepad_stick_speed;
    float gamepad_stick_deadzone;
    float gamepad_trigger_threshold;
    int gamepad_manual_mowers; /* the player has the mower upgrade: the lawn selector reaches the mowers */
    int gamepad_rumble;              /* the controller vibrates at all (default on) */
    int gamepad_rumble_game_sounds;  /* ...also for game events: plants, explosions, world hazards (default on) */
    int gamepad_rumble_strength;     /* percent of the full vibration, 0..100 (default 100) */
    char gamepad_rumble_off[512];    /* comma-separated plants / sound names that never vibrate */

    /* [gamepad_binds] -- button -> bind_* name (empty bind_name = NULL). */
    unsigned gamepad_bind_count;
    pvz2_gamepad_bind_t gamepad_binds[PVZ2_MAX_GAMEPAD_BINDS];
} pvz2_config_t;

/* Base height the "auto" video mode scales the display aspect to. 540 keeps the
 * fragment load close to the original fixed 960x540 while giving 4:3/16:10/16:9
 * displays each their correct proportions. */
#define PVZ2_AUTO_BASE_HEIGHT 540

/* Loads config.ini from `ini_path` (may be NULL or missing -> all defaults).
 * Any path left unset in the file is resolved against `base_dir` (the
 * executable's directory, normally with a trailing separator) as
 * base_dir + default name. Older/incomplete files are migrated in place:
 * missing required sections/keys are added with defaults, and values that
 * fail the expected type/format are rewritten to the default. Call once,
 * early, before pvz2_session_start. Safe to call again to reload. */
void pvz2_config_load(const char *ini_path, const char *base_dir);

/* Applies a single runtime override (used for command-line options).
 *
 * Accepted names:
 *   - key only:       "fullscreen", "fps_limit", "so", ...
 *   - section + key:  "video.fullscreen", "paths.so", ...
 *
 * Returns 1 if the key exists and was applied, 0 otherwise. `bind_*` and the
 * [shortcuts] section are intentionally not supported here. */
int pvz2_config_override(const char *name, const char *value);

/* Seconds to ADD to the host clock to get the time the guest sees: 0 unless [runtime] force_date
 * is set. The forced date is where the clock starts; it then runs normally. Computed once, on the
 * first call. */
long long pvz2_time_offset_sec(void);

/* The loaded config. Never NULL: before pvz2_config_load runs it returns an
 * all-defaults (all-off, empty paths) instance, so shim code can read it
 * unconditionally without an init check. */
const pvz2_config_t *pvz2_config(void);

/* Updates the key string of shortcut entry at position `idx` (0-based) both
 * in the in-memory config and in config.ini on disk.  `idx` must be less than
 * pvz2_config()->shortcut_count.  Returns 1 on success, 0 on failure. */
int pvz2_config_update_bind_key(unsigned idx, const char *new_key);

/* Sets [gamepad_binds] mapping for `button` (e.g. "x","b","l3") to `bind_name`
 * ("bind_pause", "NULL"/empty to clear). Persists to config.ini. Clears the
 * same bind_name from other remappable buttons (b/x/y/l3/r3) for UI uniqueness.
 * Returns 1 on success. */
int pvz2_config_update_gamepad_bind(const char *button, const char *bind_name);

/* Sets [gamepad] enabled + port and persists to config.ini. Returns 1 on success. */
int pvz2_config_update_gamepad_device(int enabled, int port);

/* Sets [discord] enabled and persists to config.ini. Returns 1 on success. */
int pvz2_config_update_discord_enabled(int enabled);

/* Sets [game] achievement_notifications (the port's own unlock popup) and persists it to config.ini. */
int pvz2_config_update_achievement_notifications(int enabled);

/* The Jukebox's volume, 0..100: takes effect in memory and is saved to config.ini. */
int pvz2_config_update_jukebox_volume(int volume);

/* Sets [video] display and persists to config.ini. `index` is clamped to
 * [0, SDL_GetNumVideoDisplays()) by the caller's own check (see
 * pvz2_effective_display); an out-of-range value here is still stored as-is so
 * a monitor unplugged and reconnected later is remembered. Returns 1 on
 * success. */
int pvz2_config_update_display(int index);

/* The configured [video] display, re-validated against how many displays SDL
 * currently reports -- 0 if the stored index no longer exists. Every call site
 * that indexes SDL_GetCurrentDisplayMode/SDL_CreateWindow's display argument
 * must go through this rather than reading video_display directly. */
int pvz2_effective_display(void);

/* which: 0 = stick_speed, 1 = stick_deadzone.
 * persist!=0 writes [gamepad] to config.ini; 0 only updates live memory. */
int pvz2_config_update_gamepad_stick_param(int which, float value, int persist);

/* which: 0 = rumble, 1 = rumble_game_sounds (0/1), 2 = rumble_strength (0..100).
 * persist as above. */
int pvz2_config_update_gamepad_rumble(int which, int value, int persist);

/* Reloads the runtime shortcut table from the current live config.
 * Must be called after pvz2_config_update_bind_key for changes to take effect
 * immediately without restarting. */
void pvz2_reload_shortcuts(void);

/* Writes the settings-overlay fields into the in-memory config. Does not touch
 * disk. Returns 1 if a restart is required (locale, emulate_iap, use_cdn or
 * rewrite_cdn changed),
 * 0 if everything else can be applied live. achievement_notifications is always
 * applied live (no relaunch). */
int pvz2_config_apply_overlay_settings(int fullscreen, int width, int height,
                                       int fps_limit, const char *locale,
                                       const char *currency_symbol,
                                       const char *currency_code,
                                       int emulate_iap,
                                       int achievement_notifications,
                                       int use_cdn, int rewrite_cdn);

/* Applies fullscreen / window size on the live SDL window and notifies the
 * guest of the new drawable size. Defined in main.c. */
void pvz2_host_apply_video_settings(int fullscreen, int width, int height);

/* Moves the live window onto `display_index` (already validated by the caller,
 * normally via pvz2_effective_display()) without requiring a restart. Defined
 * in main.c. */
void pvz2_host_apply_display_settings(int display_index);

/* Confine cursor to game window when enabled. Defined in main.c. */
void pvz2_host_update_cursor_lock(void);

/* Update lock_cursor setting in runtime memory. Defined in config.cpp. */
void pvz2_config_set_lock_cursor(int lock_cursor);

/* Update mute_in_background setting in runtime memory. Defined in config.cpp. */
void pvz2_config_set_mute_in_background(int mute);

/* Window focus notification for background audio muting. Defined in audio_output.cpp. */
void pvz2_audio_set_window_focused(int focused);
int pvz2_audio_is_bg_muted(void);
/* The Jukebox is playing: the game's own sound fades out (1) or back in (0). Any thread. */
void pvz2_audio_silence_game(int silent);
int pvz2_audio_is_game_silenced(void);

/* Updates [paths] so/obb, [game] package_name, and [game] product_version_string in memory and persists to config.ini. */
void pvz2_config_set_paths_and_package(const char *so_path, const char *obb_path, const char *package_name, const char *version_str);

/* When one install holds several game versions and [section] key is one of the settings each version
 * keeps for itself, gives the name it is stored under in config.ini ([v<ver>], `section.key`) and returns 1. */
int pvz2_config_version_key(const char *section, const char *key, char *out_section, int section_cap,
                            char *out_key, int key_cap);

/* Difficulty mode accessors */
const char *pvz2_config_get_difficulty(void);
void pvz2_config_set_difficulty(const char *mode);
int pvz2_config_get_difficulty_minigames(void);
void pvz2_config_set_difficulty_minigames(int on);
int pvz2_config_get_battlez_live(void);
void pvz2_config_set_battlez_live(int on);

#ifdef __cplusplus
}  /* extern "C" */
#endif

#endif
