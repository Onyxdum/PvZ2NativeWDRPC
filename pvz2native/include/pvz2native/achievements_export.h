#pragma once
/* achievements_export — writes the local achievements in the "nonsteam-achievements/1" format
 * (one JSON per game in %APPDATA%\NonSteamAchievements, or $XDG_DATA_HOME/NonSteamAchievements)
 * so tools such as the Millennium plugin "Non-Steam Achievements" can show them in Steam.
 * Local files only: nothing is sent anywhere and no Steam API is used. */

#include <string>
#include <vector>

namespace pvz2native {
namespace achievements_export {

/* Records the first unlock time of a catalog id (userdata/achievement_times.txt). */
void record_unlock(const char *catalog_id);

/* Forgets the local unlock times (the game asked to reset its achievements). The server keeps its count. */
void reset_local();

/* Writes the file again in the background with these unlocked catalog ids. Cheap to call often:
 * requests made while a write is running are folded into one more write. */
void request(const std::vector<std::string> &unlocked_catalog_ids);

}  // namespace achievements_export
}  // namespace pvz2native
