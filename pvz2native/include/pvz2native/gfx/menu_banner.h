#ifndef PVZ2NATIVE_GFX_MENU_BANNER_H
#define PVZ2NATIVE_GFX_MENU_BANNER_H

#include <cstddef>
#include <cstdint>

/* The owner's main menu banner.
 *
 * The big picture in the middle of the main menu ("welcome back, time traveller") is
 * IMAGE_UI_MAINMENU_MAINMENU_CONTENT_OFFLINE, the one the game shows when EA's promotion carousel has nothing:
 * a 1554x538 area at (1,541) of UI_MainMenu_1536_00 (777x269 at (1,272) in the 768 atlas), the same place in
 * 4.5.2 and 6.6.1. Its two lines of text are the strings [PERSISTENT_MESSAGING_OFFLINE] and
 * [PERSISTENT_MESSAGING_OFFLINE_CONTENT].
 *
 * The owner's server describes the banner in `menu_banner.txt` (written by the panel): one or more pictures
 * (`image=<cdn file>`, shown in turn every `interval=` seconds) and the two lines per language (`title.es=`,
 * `subtitle.es=`, `title.en=`, `subtitle.en=`; English covers every language but Spanish; a key that is
 * absent keeps the game's line, an empty one hides it). Without it, a lone `menu_banner.img` is the picture.
 *
 * Pictures: both main menu atlas uploads are recognised with cloud_icon's hashes, the colour one is decoded
 * to RGB8, and the picture is painted over the area between frames. Text: the strings files reach the game
 * through zlib, which the port runs on the host; the block holding those keys is rewritten in place when it
 * is inflated, the new lines taking the room of the old ones plus the unused OFFLINE_DESCRIPTION line (the
 * file must keep its size). */

namespace pvz2native {
namespace menu_banner {

/* Session start: begins fetching the banner description from the server. */
void start();

/* libgles.cpp, with the engine's own data (before cloud_icon patches it): the atlas side or 0. */
int match_color(const void *etc1, int image_size, int width, int height);
int match_alpha(const void *alpha, int width, int height);
void uploaded(int dim, bool alpha, std::uint32_t texture);
void deleted(std::uint32_t texture);
/* Whether `texture` is the main menu atlas (its colour half). */
bool is_menu_atlas(std::uint32_t texture);

/* GL thread, between frames. */
void tick_gl();

/* libz.cpp: `n` bytes the guest just got out of inflate/uncompress. */
void patch_inflated(std::uint8_t *data, std::size_t n);

}  // namespace menu_banner
}  // namespace pvz2native

#endif
