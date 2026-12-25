#pragma once
/* Installs a downloaded release package over the game folder. Every file it replaces is backed up
 * first and put back if anything fails. Saves (userdata/), the game data (.obb, libPVZ2.so), an
 * existing config.ini and custom files are never touched; presence_rules*.txt are merged, not
 * overwritten. */

#include <filesystem>
#include <string>

namespace pvz2_updater {

/* A path from UTF-8 text (plain std::string paths are ANSI on Windows). */
std::filesystem::path u8path(const std::string &utf8);

/* Extracts a .zip into dest_dir (created). False + err on a damaged archive. */
bool extract_zip(const std::filesystem::path &zip_path, const std::filesystem::path &dest_dir, std::string &err);

/* The folder inside an extracted package that holds the game's binary (the zip root or its single
 * top folder). Empty when the package has none for this system. */
std::filesystem::path package_root(const std::filesystem::path &extracted_dir);

/* Copies the package over game_dir. `exe` is the program that is running: the AppImage, whatever its
 * name, or on Windows a copy of pvz2.exe with another name. log gets one line per step. */
bool install_package(const std::filesystem::path &pkg_root, const std::filesystem::path &game_dir,
                     const std::filesystem::path &exe, std::string &log, std::string &err);

/* Windows cannot delete a program while it runs: the replaced one is renamed and goes on the next start. */
void remove_leftovers(const std::filesystem::path &game_dir);

}  // namespace pvz2_updater
