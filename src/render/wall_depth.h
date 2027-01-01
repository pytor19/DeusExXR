#pragma once

// PERF:wall-depth

#include "render/screen_clip.h"

#include <cstdint>
#include <vector>

// Finds the objects behind walls for a headset, on the processor. Asking the graphics chip instead, in the middle of a picture
// for both eyes with foveation, makes the Quest's driver fail.
namespace dx {
    // One over the distance to a wall, for every point of the grid: start + x * across + y * down.
    struct WallPlane {
        float start = 0;
        float across = 0;
        float down = 0;
    };

    // A wall that can hide nothing, such as the sky, gives all zeros.
    WallPlane wallPlane(const Plane& plane, const GridView& view);

    class WallDepth {
    public:
        void reset(const GridView& view, int32_t width, int32_t height, int32_t step);
        void forget() { known = false; }
        // The wall is the first one that covers these places of the row.
        void cover(int32_t y, int32_t x0, int32_t x1, const WallPlane& wall);
        // True if the eye cannot see any of the box.
        bool hides(const BoundingBox& box) const;

    private:
        struct Tile {
            int32_t open = 0; // places that no wall covers yet
            float nearest = 0; // one over the distance to the farthest wall in the tile
        };

        GridView view;
        std::vector<Tile> tiles;
        int32_t size = 1;
        int32_t columns = 0;
        int32_t lines = 0;
        bool known = false;
    };
}
