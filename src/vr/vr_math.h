#pragma once

// Turns headset poses into game cameras.
//
// Adapted from view_math.h and tracking_math.h of the Deus Ex VR mod for PC:
//   MIT License, Copyright (c) 2026 Deus Ex VR contributors
//   https://github.com/gholtorf/deus-ex-vr
//   Full licence text: LICENSE-deus-ex-vr.txt
//
// Headset space: +X right, +Y up, -Z forward, metres.
// Game space: +X forward, +Y right, +Z up, 48 units per metre.

#include "core/math.h"

#include <cmath>

namespace vr {
    constexpr float UnitsPerMetre = 48.0f;

    struct EyePose {
        dx::Vector position;
        dx::Vector right { 1, 0, 0 };
        dx::Vector up { 0, 1, 0 };
        dx::Vector back { 0, 0, 1 };
        // Tangents of the view edges. Left and down are normally negative.
        float tanLeft = -1;
        float tanRight = 1;
        float tanUp = 1;
        float tanDown = -1;
    };

    inline dx::Vector rotateByQuaternion(float x, float y, float z, float w, const dx::Vector& v)
    {
        const dx::Vector axis { x, y, z };
        const dx::Vector t = axis.cross(v) * 2.0f;
        return v + t * w + axis.cross(t);
    }

    inline dx::Vector toGame(const dx::Vector& v)
    {
        return { -v.z, v.x, v.y };
    }

    // Recentring keeps pitch, roll and physical movement. Only the origin and heading change.
    struct Anchor {
        dx::Vector position;
        float yaw = 0;

        void recenter(const dx::Vector& head, const dx::Vector& back)
        {
            position = head;
            // Looking almost straight up or down gives no reliable heading, so keep the old one.
            if (back.x * back.x + back.z * back.z > 0.0001f) {
                yaw = std::atan2(back.x, back.z);
            }
        }

        dx::Vector direction(const dx::Vector& v) const
        {
            const float c = std::cos(-yaw);
            const float s = std::sin(-yaw);
            return { c * v.x + s * v.z, v.y, -s * v.x + c * v.z };
        }
    };

    struct EyeCamera {
        dx::Vector location;
        dx::Coords axes;
    };

    // Only the body's heading is used, so the horizon always matches the real one.
    inline EyeCamera composeEye(const dx::Vector& bodyLocation, int32_t bodyYaw, const Anchor& anchor, const EyePose& eye)
    {
        const dx::Coords body = dx::rotationAxes({ 0, bodyYaw, 0 });
        auto world = [&](const dx::Vector& v) {
            return dx::untransformVector(body, toGame(anchor.direction(v)));
        };
        EyeCamera camera;
        camera.location = bodyLocation + world(eye.position - anchor.position) * UnitsPerMetre;
        camera.axes.xAxis = -world(eye.back);
        camera.axes.yAxis = world(eye.right);
        camera.axes.zAxis = world(eye.up);
        return camera;
    }
}
