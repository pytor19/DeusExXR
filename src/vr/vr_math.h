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

    struct PanelHit {
        bool hit = false;
        // From the top left corner, 0 to 1.
        float u = 0;
        float v = 0;
    };

    // Where a pointer meets an upright panel that is turned around the vertical axis by yaw.
    inline PanelHit pointAtPanel(const dx::Vector& origin, const dx::Vector& direction, const dx::Vector& centre, float yaw, float width, float height)
    {
        const dx::Vector right { std::cos(yaw), 0, -std::sin(yaw) };
        const dx::Vector back { std::sin(yaw), 0, std::cos(yaw) };
        const float towards = direction.dot(back);
        if (towards >= -0.0001f || width <= 0 || height <= 0) {
            return {};
        }
        const float distance = (centre - origin).dot(back) / towards;
        if (distance <= 0) {
            return {};
        }
        const dx::Vector place = origin + direction * distance - centre;
        const float u = 0.5f + place.dot(right) / width;
        const float v = 0.5f - place.y / height;
        if (u < 0 || u > 1 || v < 0 || v > 1) {
            return {};
        }
        return { true, u, v };
    }

    struct Stick {
        float x = 0;
        float y = 0;
    };

    inline Stick shapeMoveStick(float x, float y, float deadzone = 0.2f)
    {
        const float magnitude = std::sqrt(x * x + y * y);
        if (magnitude <= deadzone) {
            return {};
        }
        const float scale = (std::fmin(1.0f, magnitude) - deadzone) / ((1.0f - deadzone) * magnitude);
        return { x * scale, y * scale };
    }

    // Yaw change in game units (65536 per turn). The squared response keeps small pushes precise.
    inline float smoothTurn(float axis, float delta, float degreesPerSecond, float deadzone = 0.25f)
    {
        if (delta <= 0 || std::fabs(axis) < deadzone) {
            return 0;
        }
        return axis * std::fabs(axis) * std::fmin(delta, 0.05f) * degreesPerSecond * 65536.0f / 360.0f;
    }

    // One step per stick push: 1 for up, -1 for down. Mostly sideways pushes are turns.
    // Reaching the side limit makes the whole push a turn until the stick recentres.
    inline int stickStep(bool& armed, float x, float y, float push, float side)
    {
        if (std::fabs(x) >= side) {
            armed = false;
            return 0;
        }
        if (std::fabs(y) < 0.35f) {
            if (side > 1 || std::fabs(x) < 0.25f) {
                armed = true;
            }
            return 0;
        }
        if (!armed || std::fabs(y) < push || std::fabs(y) < 1.5f * std::fabs(x)) {
            return 0;
        }
        armed = false;
        return y > 0 ? 1 : -1;
    }
}
