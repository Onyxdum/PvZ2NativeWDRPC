#ifndef PVZ2NATIVE_AUDIO_JUKEBOX_PLAYER_H
#define PVZ2NATIVE_AUDIO_JUKEBOX_PLAYER_H

#include <pvz2native/audio/jukebox_library.h>

#include <string>
#include <vector>

/* Plays the songs of a jukebox::Library on an SDL device of its own.
 *
 * A worker thread reads the .obb, converts each .WEM when the song reaches it and mixes about two seconds
 * ahead; the audio callback only copies. Nothing is written to disk, and only the current song's files are kept
 * in memory. While a song sounds the game's own audio is silenced (pvz2_audio_silence_game).
 *
 * Every function here is for the main thread. */
namespace pvz2native {
namespace jukebox {

struct PlayerState {
    enum class Library { Loading, Ready, Failed } library = Library::Loading;
    int song = -1; /* the one playing or paused */
    bool playing = false;
    bool loading = false; /* chosen, nothing to hear yet */
    bool failed = false;  /* this song could not be read */
    double position = 0, total = 0;
};

/* Starts the worker (once) and reads the list of songs. */
void player_start(const std::string &obb_path);
/* Empty until the state says Ready. */
std::vector<SongInfo> player_songs();
PlayerState player_state();

void player_play(int song, double from = 0.0);
void player_pause(bool paused);
void player_seek(double seconds);
/* Fades out and gives the game its sound back. */
void player_stop();
void player_set_volume(float v); /* 0..1 */

/* Every frame, also with the Jukebox closed. Returns true once when a song has played to its end. */
bool player_tick();
void player_shutdown();

}  // namespace jukebox
}  // namespace pvz2native

#endif
