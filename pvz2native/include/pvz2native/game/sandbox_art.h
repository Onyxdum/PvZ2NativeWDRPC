#ifndef PVZ2NATIVE_GAME_SANDBOX_ART_H
#define PVZ2NATIVE_GAME_SANDBOX_ART_H

#include <string>

/* The game's own pictures for the Sandbox editor's lawn, cut from the player's .obb while the editor asks for
 * them. Nothing of the game is in the program or written to disk: the finished pictures stay in memory.
 *
 * Names (all sizes are the .obb's largest that is there, 1536 before 768):
 *   lawn/<Stage>    the nine by five tiles of a stage's lawn, and nothing around them (JPEG)
 *   lawn/ModernRows_01011  Modern Day with turf only on the rows marked 1, from the top one (JPEG)
 *   tile/<piece>    a piece as it stands on a tile, on a canvas of one and a half tiles (PNG)
 *   icon/<piece>    the same without the empty edges (PNG)
 *   plank/0, 1      a pirate plank, four tiles wide (PNG)
 *   plant/<type>    a plant at rest, on a canvas of two and a half tiles with its tile in the middle (PNG)
 *   sprout/<type>   the same without the empty edges (PNG) */
namespace pvz2native {
namespace sandbox_art {

/* Modern Day's turf, in pixels of the 768 atlases. ROW_05 is the whole lawn (791 x 498) and rows are cut out of it.
 * The game also has, unused, the lawns of one and of three rows with the grass and the earth of their edges drawn:
 * those edges finish the cuts, from the lawn whose tiles go in the same order as the row's. */
inline constexpr int kTurfRowTop[6] = {0, 101, 198, 295, 391, 498};
struct TurfEdge {
    const char *image;
    int x;           /* where it goes, from ROW_05's left side */
    int top, bottom; /* where its first row begins and its last one ends */
    int w, h;
};
inline constexpr TurfEdge kTurfEdges[2] = {
    {"IMAGE_BACKGROUNDS_MODERN_ROW_01", -14, 13, 110, 779, 213}, /* rows 1, 3 and 5 */
    {"IMAGE_BACKGROUNDS_MODERN_ROW_03", 24, 15, 305, 748, 322},  /* rows 2 and 4 */
};
/* How much of a row comes with its edge: all of it, so the join falls between two tiles; half when the row stands alone
 * and its two edges are of different rows of the picture. */
inline constexpr int turf_edge_in(int first, int last) { return first == last && (first & 1) != 0 ? 48 : 97; }

/* False when this .obb has no such picture or it cannot be read; the page then keeps its own drawing.
 * Slow the first time (it opens the .obb): one worker thread only, never the game's or the server's. */
bool picture(const std::string &obb_path, const std::string &name, std::string &body, const char *&type);

/* Closes the .obb and drops what was unpacked from it; the finished pictures are kept. */
void rest();

}  // namespace sandbox_art
}  // namespace pvz2native

#endif
