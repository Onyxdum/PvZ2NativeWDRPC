#ifndef PVZ2NATIVE_AUDIO_WEM_TO_OGG_H
#define PVZ2NATIVE_AUDIO_WEM_TO_OGG_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace pvz2native {
namespace audio {

/* Converts a Wwise Vorbis (codec 0xFFFF) .WEM buffer into a standard Ogg Vorbis
 * stream in memory suitable for stb_vorbis_open_memory(). */
bool wem_to_ogg(const std::uint8_t *wem, std::size_t wem_size, std::vector<std::uint8_t> &ogg_out);

/* Extracts and converts a WEM from the player's .obb StreamingWave RSG by
 * matching any of `candidate_names` (or optional `fallback_dur_sec` > 0). */
bool load_obb_wem_as_ogg(const char *obb_path,
                         const char *const *candidate_names,
                         std::size_t candidate_count,
                         double fallback_dur_sec,
                         std::vector<std::uint8_t> &ogg_out);

/* Extracts and converts the credits theme ("Zombie Time") directly from the
 * player's .obb StreamingWave RSG (supports 4.5.2, 6.6.1, and fallback match). */
bool load_credits_music_from_obb(const char *obb_path, std::vector<std::uint8_t> &ogg_out);

}  // namespace audio
}  // namespace pvz2native

#endif
