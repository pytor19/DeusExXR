#pragma once

#include "engine/canvas.h"
#include "render/scene_renderer.h"

#include <array>
#include <string>
#include <vector>

// The completion tracker: a panel beside the goals screen, and faint rays to what is still to be found.
namespace game::vrtracker {
    struct Ray {
        const dx::UObject* target = nullptr;
        // Where it leaves the invisible circle around the player, as an angle in the world.
        float angle = 0;
        dx::Vector start;
        dx::Vector end;
        // In metres.
        float distance = 0;
        // One is as bright as white is.
        dx::Vector colour { 1, 1, 1 };
    };

    // Places the start of every ray one metre around the middle of the body. The old rays keep their
    // angle while the target is almost straight above or below.
    void placeRays(std::vector<Ray>& rays, const std::vector<Ray>& old, const dx::Vector& body, float metre);

    // Adds triangles for SceneRenderer::drawEyeGlow. The head is the same for both eyes, so the numbers are too.
    void addRay(std::vector<dx::GlowPoint>& out, const Ray& ray, const dx::Vector& eye, const dx::Vector& head, float pixel, float metre);

    struct Colours {
        dx::LinearColor background;
        dx::LinearColor border;
        dx::LinearColor title;
        dx::LinearColor header;
        dx::LinearColor text;
        dx::LinearColor face;
        dx::LinearColor focus;
        // The player can choose see-through screens in the game's settings.
        bool seeThrough = false;
    };

    struct Group {
        std::string name;
        int found = 0;
        // Below zero when there is nothing to complete, only what is nearby.
        int total = 0;
        bool rays = false;
    };

    struct Entry {
        std::string name;
        std::string worth;
        std::string distance;
        bool tracked = false;
    };

    struct Page {
        std::string place;
        std::string summary;
        // Off, Nearest, Nearest 3, Tracked.
        int choice = 0;
        std::vector<Group> groups;
        // The group whose entries are listed.
        int shown = 0;
        std::string listed;
        std::string elsewhere;
        // The part of the list that is in view, where it starts, and how long the list is.
        std::vector<Entry> entries;
        int first = 0;
        int count = 0;
    };

    // In the units of the game's own screens, which are shown at twice their size.
    constexpr int PageWidth = 320;
    constexpr int PageHeight = 400;
    constexpr int PageEntries = 6;

    // Something on the page that can be pressed.
    struct Spot {
        enum Kind { Nothing, Choice, Box, Group, Entry, Bar };
        Kind kind = Nothing;
        int index = 0;
        bool operator==(const Spot&) const = default;
    };
    Spot spotAt(const Page& page, float x, float y);
    // The first entry in view when the middle of the scroll bar's handle is dragged to this height.
    int firstAt(const Page& page, float y);

    struct Pointer {
        bool shown = false;
        float x = 0;
        float y = 0;
    };
    // A line of text in a box that belongs to no screen.
    void drawNotice(dx::Canvas2D& canvas, const std::string& words, float strength);
    void drawPage(dx::Canvas2D& canvas, const Page& page, const Colours& colours, const Pointer& pointer);
}
