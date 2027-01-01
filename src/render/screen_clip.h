#pragma once

// PERF:screen-clip

#include "engine/resources.h"
#include "render/span_buffer.h"

#include <cstdint>

// The arithmetic for finding what an eye can see. Same results as testing every corner and edge by itself, in less time.
namespace dx {
    // Cuts the polygon to the inside of all planes and returns how many corners are left. The two buffers hold 64 points
    // each, and trade places, so that the result is in the first.
    int32_t clipPolygon(const Plane* planes, int32_t planeCount, Vector*& points, Vector*& spare, int32_t count);

    // How an eye turns places into points on its grid.
    struct GridView {
        Vector eye;
        Coords axes;
        float halfWidth = 0;
        float halfHeight = 0;
        float scaleX = 0;
        float scaleY = 0;
        float nearPlane = 0;
    };

    enum class BoxPlace : uint8_t {
        Outside,
        AroundEye, // part of it is too near or behind, so it has no outline
        Ahead,
    };

    struct BoxOutline {
        float left = 0;
        float right = 0;
        float top = 0;
        float bottom = 0;
    };

    BoxPlace placeBox(const BoundingBox& box, const Plane* planes, int32_t planeCount, const GridView& view, BoxOutline& outline);

    // For a headset, where the eye never rests. True while the light on an object there still looks the same from the new place.
    bool sameEye(const Vector& before, const Vector& now, const Vector& object, bool headset);
    // True if a figure that was made with the first amount of detail still does for the second one.
    bool sameDetail(float before, float now, bool headset);
}
