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

    // Magnification relative to the game's normal 75 degree view.
    inline float scopeZoom(float fov)
    {
        constexpr float half = dx::Pi / 360.0f;
        if (!std::isfinite(fov) || fov < 1.0f || fov >= 75.0f) {
            return 1.0f;
        }
        return std::tan(75.0f * half) / std::tan(fov * half);
    }

    // Steadies a magnified aim: small hand tremor is damped, larger movement follows quickly.
    // Angles are game units. The result is the change to apply this frame.
    inline int32_t steadyAim(int32_t current, int32_t target, float delta)
    {
        const auto difference = static_cast<float>(static_cast<int16_t>(target - current));
        const float degrees = std::fabs(difference) * 360.0f / 65536.0f;
        const float follow = 1.0f - std::exp(-std::fmax(0.0f, std::fmin(delta, 0.05f)) * (1.0f + degrees * 2.0f) / 0.12f);
        return static_cast<int32_t>(std::lround(difference * follow));
    }

    // How far the head is tilted to the right, in degrees, wherever it is looking.
    inline float headTilt(const EyePose& head)
    {
        return std::atan2(-head.right.y, head.up.y) * 180.0f / dx::Pi;
    }

    // The eyes move sideways when the head only turns. The neck does not.
    inline dx::Vector neckOf(const EyePose& head)
    {
        return head.position + head.back * 0.09f - head.up * 0.08f;
    }

    constexpr float LeanLimit = 12.0f;

    // How far the character should lean to the right, in game units, for a head that has moved
    // sideways by that many units and is tilted by that many degrees. The stronger one counts.
    inline float leanTarget(float sideways, float tilt)
    {
        constexpr float sidewaysStart = 0.05f * UnitsPerMetre;
        constexpr float tiltStart = 8.0f;
        const float moved = std::fabs(sideways) > sidewaysStart ? sideways : 0.0f;
        const float tilted = std::fabs(tilt) > tiltStart ? (tilt - std::copysign(tiltStart, tilt)) * 0.75f : 0.0f;
        const float lean = std::fabs(moved) >= std::fabs(tilted) ? moved : tilted;
        return std::fmax(-LeanLimit, std::fmin(LeanLimit, lean));
    }

    // 1 for a stick pushed fully and nearly straight up, -1 for down, otherwise 0.
    inline int verticalPush(float x, float y)
    {
        if (std::fabs(y) < 0.9f || std::fabs(x) > std::fabs(y) * 0.27f) {
            return 0;
        }
        return y > 0 ? 1 : -1;
    }

    // A headset shows pictures at even intervals, but SteamVR's forecast of when it shows the next one wanders
    // by a millisecond or so. Moving the player by that would make running look rough. This gives each frame
    // the headset's even interval, and makes up any difference slowly, so that no time is lost.
    class FramePace {
    public:
        // Seconds since the last frame by the forecast, and the interval that the headset claims.
        double step(double elapsed, double claimed)
        {
            if (interval <= 0) {
                interval = claimed;
            }
            if (elapsed <= 0 || elapsed > 0.25 || interval <= 0) {
                owed = 0;
                return std::fmin(std::fmax(elapsed, 0.0), 0.25);
            }
            const double shown = std::fmax(1.0, std::round((elapsed + owed) / interval));
            if (elapsed > interval * 0.6 && elapsed < interval * 1.6) {
                interval += (elapsed - interval) * 0.03;
            }
            owed += elapsed - shown * interval;
            const double repaid = owed * 0.05;
            owed -= repaid;
            return shown * interval + repaid;
        }

    private:
        double interval = 0;
        double owed = 0;
    };

    // Yaw change in game units (65536 per turn). The squared response keeps small pushes precise.
    inline float smoothTurn(float axis, float delta, float degreesPerSecond, float deadzone = 0.25f)
    {
        if (delta <= 0 || std::fabs(axis) < deadzone) {
            return 0;
        }
        return axis * std::fabs(axis) * std::fmin(delta, 0.05f) * degreesPerSecond * 65536.0f / 360.0f;
    }
}
