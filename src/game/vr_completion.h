#pragma once

#include "engine/world.h"
#include "game/vr_tracker.h"

#include <algorithm>
#include <array>
#include <set>
#include <string>
#include <vector>

// Counts what the player has found in this mission. The game keeps no record of most of it, so it is noted
// in the game's own flags, which are saved with the game and dropped when the mission ends.
namespace game::vrcompletion {
    // Notes every award from now on. Call once, after the game's scripts are loaded.
    void watchAwards();

    class Tracker {
    public:
        void update(dx::World& world, dx::UObject* player, float metre);
        void forget();
        // What this level holds now, and what the table says, for tests.
        std::string check() const;
        vrtracker::Page page(const dx::Vector& body, float metre) const;
        // What the player chose to have rays to, the nearest first.
        std::vector<vrtracker::Ray> rays(const dx::Vector& body, float metre) const;
        // Returns whether there was something to press.
        bool press(const vrtracker::Spot& spot, const dx::Vector& body);
        // Moves the list so that this entry is the first in view, as far as the list goes.
        void scrollTo(int entry) { firstShown = std::max(entry, 0); }

    private:
        // The numbers are kept in saved games, so new ones go last.
        enum Type { Experience, Upgrades, DataCubes, Nanokeys, Weapons, Supplies, TypeCount };

        struct Left {
            Type type = Experience;
            std::string name;
            int points = 0;
            // Null when it is not known where it will be given.
            const dx::UObject* actor = nullptr;
            dx::Vector place;
            std::string key;
        };

        std::vector<const Left*> listed(const dx::Vector& body) const;
        void readChoices();
        void keepChoices() const;

        bool choicesRead = false;
        int choice = 0;
        int types = 1;
        Type shown = Experience;
        int firstShown = 0;
        std::set<std::string> tracked;

        bool known = false;
        double scannedAt = -1;
        std::string map;
        std::string title;
        std::vector<Left> left;
        std::array<int, TypeCount> found {};
        std::array<int, TypeCount> total {};
        int points = 0;
        int allPoints = 0;
    };

    // "Credits", "Items", both or "Empty", for a body.
    std::string bodyContents(dx::UObject* carcass);
}
