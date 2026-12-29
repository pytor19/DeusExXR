#pragma once

#include <filesystem>
#include <string>

// What StartActivity does on the Quest: finds the game and prepares its scripts before it starts.
namespace vr::windows {
    // Writes the log to a file, as a PC game has no console.
    void startLog();
    // Looks for the player's Deus Ex: the given folder, the one chosen before, Steam, GOG. Asks for it if there is none.
    // Empty when the player gives up.
    std::filesystem::path locateGame(const std::string& given);
    // Installs DXController, and makes the DeusEx.u it needs from the player's own copy.
    // Returns what to tell the player if that is not possible.
    std::string prepareScripts(const std::filesystem::path& gameRoot);
}
