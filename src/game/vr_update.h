#pragma once

#include <string>
#include <string_view>

// Tells the player once when there is a newer version on GitHub. Installing it is up to the player.
namespace game::vrupdate {
    // Below zero when a is older than b. "0.2.0-alpha" is older than "0.2.0".
    int compare(std::string_view a, std::string_view b);
    // The newest version in GitHub's list of releases that is newer than the current one and has a file
    // whose name contains this. Empty if there is none.
    std::string newerVersion(const std::string& releases, std::string_view current, std::string_view file);

    // Looks in the background. Tests pass another version and file.
    void start(std::string current = {}, std::string file = {});
    // What to show for this long, or empty. The time starts when there is something to show.
    std::string notice(double now, float& strength);
    // Shows a line of its own in the same place.
    void say(std::string words);
}
