#pragma once
/* The "Welcome!" window of a new profile (4.5.2 only: 6.6.1 has no such box) offers to sign in to Facebook,
 * which cannot connect here. The box is turned into a Discord sign-in, the account cloud saves and friends
 * use: its texts are answered here, its picture is recoloured as the main menu atlas loads, and its button
 * opens the port's own Discord sign-in. Linking an account moves no save by itself. */

#include <cstdint>
#include <string>

namespace pvz2native {
namespace discord_welcome {

/* The text for one of the box's keys (without brackets). False = the game's own text. */
bool text_for_key(const std::string &key, std::string &text);

/* Button pressed. Safe from the guest thread: the browser opens on the next frame (pvz2_discord_welcome_tick). */
void clicked();

/* Changes whenever the box has to be built again: the game translates the button's text only once. */
std::uint32_t state();

/* Paints Discord's colours and logo over the box's three pictures in the 4.5.2 main menu atlas, `dim` pixels
 * on a side, already decoded to RGB8. */
void paint_atlas(std::uint8_t *rgb, int dim);

}  // namespace discord_welcome
}  // namespace pvz2native
