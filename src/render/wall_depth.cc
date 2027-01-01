// PERF:wall-depth
#include "render/wall_depth.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace dx {
    WallPlane wallPlane(const Plane& plane, const GridView& view)
    {
        const Vector normal { plane.x, plane.y, plane.z };
        const float away = plane.w - normal.dot(view.eye);
        if (std::abs(away) < 0.01f) {
            return {}; // seen edge-on
        }
        WallPlane wall;
        wall.across = normal.dot(view.axes.yAxis) / (view.scaleX * away);
        wall.down = -normal.dot(view.axes.zAxis) / (view.scaleY * away);
        wall.start = normal.dot(view.axes.xAxis) / away - wall.across * view.halfWidth - wall.down * view.halfHeight;
        return wall;
    }

    void WallDepth::reset(const GridView& from, int32_t width, int32_t height, int32_t step)
    {
        view = from;
        size = std::max(32 / step, 1);
        columns = (width + size - 1) / size;
        lines = (height + size - 1) / size;
        tiles.resize(static_cast<size_t>(columns) * static_cast<size_t>(lines));
        for (int32_t line = 0; line < lines; line++) {
            const int32_t high = std::min(size, height - line * size);
            for (int32_t column = 0; column < columns; column++) {
                const int32_t wide = std::min(size, width - column * size);
                tiles[static_cast<size_t>(line * columns + column)] = { high * wide, std::numeric_limits<float>::max() };
            }
        }
        known = true;
    }

    void WallDepth::cover(int32_t y, int32_t x0, int32_t x1, const WallPlane& wall)
    {
        Tile* row = tiles.data() + static_cast<ptrdiff_t>(y / size) * columns;
        // The farthest corner of each place counts.
        const float base = wall.start + wall.down * static_cast<float>(wall.down < 0 ? y + 1 : y);
        for (int32_t x = x0; x < x1;) {
            const int32_t column = x / size;
            const int32_t end = std::min((column + 1) * size, x1);
            Tile& tile = row[column];
            tile.open -= end - x;
            tile.nearest = std::min(tile.nearest, base + wall.across * static_cast<float>(wall.across < 0 ? end : x));
            x = end;
        }
    }

    bool WallDepth::hides(const BoundingBox& box) const
    {
        if (!known) {
            return false;
        }
        BoxOutline outline;
        if (placeBox(box, nullptr, 0, view, outline) != BoxPlace::Ahead) {
            return false;
        }
        const auto tileOf = [this](float place) {
            return static_cast<int32_t>(std::floor(std::clamp(place, -1e6f, 1e6f) / static_cast<float>(size)));
        };
        const int32_t left = std::max(tileOf(outline.left - 1), 0);
        const int32_t right = std::min(tileOf(outline.right + 1), columns - 1);
        const int32_t top = std::max(tileOf(outline.top - 1), 0);
        const int32_t bottom = std::min(tileOf(outline.bottom + 1), lines - 1);
        const Vector half = (box.max - box.min) * 0.5f;
        const Vector& ahead = view.axes.xAxis;
        const float front = ((box.min + box.max) * 0.5f - view.eye).dot(ahead) - std::abs(ahead.x) * half.x - std::abs(ahead.y) * half.y - std::abs(ahead.z) * half.z;
        const float needed = 1.0f / front;
        for (int32_t line = top; line <= bottom; line++) {
            for (int32_t column = left; column <= right; column++) {
                const Tile& tile = tiles[static_cast<size_t>(line * columns + column)];
                if (tile.open > 0 || tile.nearest < needed) {
                    return false;
                }
            }
        }
        return true;
    }
}
