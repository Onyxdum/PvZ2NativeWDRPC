#ifndef PVZ2NATIVE_GFX_FEASTIVUS_ART_H
#define PVZ2NATIVE_GFX_FEASTIVUS_ART_H

#include <cstdint>

/* 4.5.2 Feastivus map banner, from the player's own 6.6.1 files.
 *
 * 4.5.2's OBB has none of Feastivus's world map art (it was downloadable content then), so the owner's server
 * runs a 4.5.2 Feastivus as "xmas_prizes": the default holiday with Feastivus's gift boxes (see
 * cloud-server/server.py). When such a day is on (read from the server's lod_config.json.4.5 kept in
 * userdata/cdn_server/) and a 6.6.1 OBB is at hand ([paths] obb_661, or versions/6.6.1/ next to this
 * install), the default banner's
 * pictures in 4.5.2's UI_WorldMap atlas are painted over with 6.6.1's Feastivus ones, read from that
 * install's OBB at run time: piñata -> gift, end cap -> argyle end cap, the stretched middle -> a slice of
 * the argyle, the zombies -> the cone zombie. No picture is stored in the port.
 *
 * The 4.5.2 atlas upload is recognised by comparing it with the same atlas read from this install's own OBB. */

namespace pvz2native {
namespace feastivus_art {

/* libgles.cpp, with the engine's own data: the atlas side (512/1024/2048) or 0. */
int match_color(const void *etc1, int image_size, int width, int height);
int match_alpha(const void *alpha, int width, int height);
void uploaded(int dim, bool alpha, std::uint32_t texture);
void deleted(std::uint32_t texture);

/* GL thread, between frames. */
void tick_gl();

}  // namespace feastivus_art
}  // namespace pvz2native

#endif
