#ifndef PVZ2NATIVE_PRESENCE_H
#define PVZ2NATIVE_PRESENCE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Discord Rich Presence.
 *
 * Talks to the local Discord client over its IPC socket directly (named pipe on
 * Windows, unix socket elsewhere), so there is no extra library to build or ship.
 * Everything runs on its own worker thread: the taps below only append to a
 * queue, so the JIT/frame threads never wait on Discord.
 *
 * What the presence says is NOT hardcoded. The engine reports what it is doing
 * only indirectly -- which resource files it opens and what it logs -- so this
 * module is fed those as "events" (pvz2_presence_note) and a rules file maps them
 * to text. See presence.cpp for the rules format.
 *
 * All three functions are no-ops unless [discord] enabled = 1 and a client_id is
 * set, and pvz2_presence_note is a single atomic load in that case, so the taps
 * are free to sit on hot paths. */

/* Reads [discord] from the loaded config and starts the worker. Call after
 * pvz2_config_load, before the guest boots. Safe to call when disabled. */
void pvz2_presence_start(void);

/* Reports one engine event. `source` is "asset" (a resource path the engine
 * asked for) or "log" (a line the guest wrote through liblog). Thread-safe. */
void pvz2_presence_note(const char *source, const char *text);

/* 1 when presence is running. Lets a caller skip building the text for a tap. */
int pvz2_presence_enabled(void);

/* Clears the activity, closes the connection and joins the worker. */
void pvz2_presence_stop(void);

/* Toggles Discord Rich Presence dynamically, updates config and starts or stops worker. */
void pvz2_presence_set_enabled(int enable);

/* Copies the authenticated Discord user ID and username (from Discord IPC READY)
 * into the caller buffers. Returns 1 if a Discord user is connected, 0 otherwise. */
int pvz2_presence_get_user(char *id_out, unsigned id_cap, char *name_out, unsigned name_cap);

/* Attempts an immediate Discord IPC handshake if not already authenticated, and
 * fills `id_out` / `name_out`. Returns 1 on success, 0 if Discord is not running. */
int pvz2_presence_auth_now(char *id_out, unsigned id_cap, char *name_out, unsigned name_cap);

/* The world on the world map and the level being played (empty when not in one), as the presence
 * thread last saw them. Returns 0 when it knows neither (presence off, or nothing seen yet). */
int pvz2_presence_location(char *world_out, unsigned world_cap, char *level_out, unsigned level_cap);

/* The Jukebox, shown instead of what the game is doing while it is open ("Listening to", with Discord's own progress
 * bar while a song plays). `song` and `world` are in the player's language, `world_en` picks the picture; seconds. */
enum { PVZ2_JUKEBOX_CLOSED = 0, PVZ2_JUKEBOX_CHOOSING, PVZ2_JUKEBOX_PLAYING, PVZ2_JUKEBOX_PAUSED };
void pvz2_presence_set_jukebox(int state, const char *song, const char *world, const char *world_en, double position,
                               double total);

/* Discord "Ask to Join" / "Invite to play" (presence.cpp). Main thread, once per frame: the next
 * notification about a join (request received, joined, accepted), 0 when there is none. */
int pvz2_presence_take_toast(char *out, unsigned cap);

/* Answers the pending "Ask to Join" request (F7 = accept, F8 = decline). Returns 1 when one was pending. */
int pvz2_presence_answer_join(int accept);

#ifdef __cplusplus
}  /* extern "C" */
#endif

#endif
