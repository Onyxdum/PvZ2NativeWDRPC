#ifndef PVZ2NATIVE_AUDIO_JUKEBOX_LIBRARY_H
#define PVZ2NATIVE_AUDIO_JUKEBOX_LIBRARY_H

#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

/* The game's music as a list of songs, read from the player's .obb.
 *
 * The game describes its music in one Wwise bank (SOUNDBANKS\GLOBAL_DATA.BNK): segments with an entry and an
 * exit marker, each with tracks that place pieces of .WEM files on a time line. A song is an intro (segments
 * played once) and a loop. The segment ids are the same in 4.5.2 and 6.6.1 (the WEM ids are not), so one table
 * serves both; a song whose segments are missing from this .obb is left out.
 *
 * Not thread-safe: the player's worker thread owns it. */
namespace pvz2native {
namespace jukebox {

constexpr int kLangs = 6; /* en, es, fr, de, pt, it */

struct SongInfo {
    int group = 0;
    std::string name[kLangs]; /* without the group's name */
};

const char *group_name(int group, int lang);

/* A piece of a .WEM on the song's time line. Times in seconds. */
struct Clip {
    struct Point {
        double t; /* from the clip's start */
        float v;
        bool hold; /* constant until the next point */
    };
    std::uint32_t wem = 0;
    double at = 0, skip = 0, len = 0;
    float gain = 1.0f;
    std::vector<Point> volume, fade_in, fade_out;
};

struct Timeline {
    std::vector<Clip> clips;
    double total = 0;
    double fade_from = -1; /* the final fade out, up to `total`; -1 = none */
};

class Library {
public:
    ~Library() { close(); }
    bool open(const std::string &obb_path);
    void close();
    const std::vector<SongInfo> &songs() const { return songs_; }
    bool timeline(int song, Timeline &out) const;
    /* The .WEM converted to Ogg Vorbis, in memory. */
    bool read_ogg(std::uint32_t wem, std::vector<std::uint8_t> &ogg);

private:
    struct Rsg {
        std::uint32_t off = 0, size = 0;
    };
    struct Entry {
        std::uint32_t off = 0, size = 0;
    };
    struct SrcClip {
        std::uint32_t wem = 0;
        double at = 0, skip = 0, len = 0; /* `at` from the segment's start */
        std::vector<Clip::Point> volume, fade_in, fade_out;
    };
    struct Track {
        std::uint32_t parent = 0;
        float db = 0;
        std::vector<SrcClip> clips;
    };
    struct Node { /* segment, playlist or switch */
        std::uint32_t parent = 0;
        float db = 0;
        bool segment = false;
        double entry = 0, exit = 0, length = 0;
        std::vector<std::uint32_t> children;
    };

    bool read_at(std::uint64_t off, void *dst, std::size_t n);
    /* One sound bank out of an RSG (its first part, usually compressed). */
    bool read_bank(const char *rsg_name, const char *bank, std::vector<std::uint8_t> &out);
    void parse_music(const std::vector<std::uint8_t> &bank);
    std::vector<const Track *> music_tracks(const Node &seg) const;
    bool playable(std::uint32_t seg) const;
    void place(std::uint32_t seg, double &t, Timeline &out) const;

    std::FILE *f_ = nullptr;
    std::unordered_map<std::string, Rsg> rsgs_;
    std::unordered_map<std::uint32_t, Entry> wems_; /* StreamingWave, absolute offsets */
    std::unordered_map<std::uint32_t, Track> tracks_;
    std::unordered_map<std::uint32_t, Node> nodes_;
    std::vector<SongInfo> songs_;
    std::vector<int> rows_; /* songs_[i] -> row of the table */
};

}  // namespace jukebox
}  // namespace pvz2native

#endif
