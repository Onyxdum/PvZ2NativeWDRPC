#ifndef PVZ2NATIVE_JUKEBOX_SCREEN_H
#define PVZ2NATIVE_JUKEBOX_SCREEN_H
/* The Jukebox: listens to the game's music, read from the player's .obb (audio/jukebox_player.h). Opened from
 * the Settings row and from the button next to the Sandbox one on the main menu. The game's own sound is silent
 * while a song plays and comes back on pause and on closing.
 *
 * Keyboard: Up / Down and Page Up / Page Down (world) walk the list, Enter plays, Space pauses, Left / Right
 * change song, + / - the volume, R repeats, Esc closes. */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SDL_Window SDL_Window;
typedef union SDL_Event SDL_Event;

void jukebox_screen_request_open(void);
void jukebox_screen_close(void);
int jukebox_screen_is_open(void);
void jukebox_screen_handle_event(const SDL_Event *e);
/* A controller button (SDL_GameControllerButton), pressed or let go, while the Jukebox is open. */
void jukebox_screen_pad_button(int button, int down);
/* Every frame, open or not: it also looks after the player. */
void jukebox_screen_draw(SDL_Window *window);
void jukebox_screen_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif /* PVZ2NATIVE_JUKEBOX_SCREEN_H */
