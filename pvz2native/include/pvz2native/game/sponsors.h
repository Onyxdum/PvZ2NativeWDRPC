#ifndef PVZ2NATIVE_GAME_SPONSORS_H
#define PVZ2NATIVE_GAME_SPONSORS_H

#include <string>

namespace pvz2native {
namespace sponsors {

/* The people who sponsor the port, shown in the game's own credits. Their names are a file on the owner's server
 * (cdn/sponsors.txt, one name per line, written from the panel). Like every file there, it is downloaded only when
 * the server's list says it has changed; the rest of the time the copy in userdata/cdn_server/ is used. */

/* Reads the names on a background thread, once per run. */
void start();

/* The game's credits text with the sponsors' section added under its title; empty when there is nothing to add. */
std::string add_to_credits(const std::string &credits);

}  // namespace sponsors
}  // namespace pvz2native

#endif
