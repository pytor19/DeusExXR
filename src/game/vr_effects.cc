#include "game/vr_effects.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace game::vreffects {
    namespace {
        // The same number between 0 and 1 for the same input.
        float scatter(int a, int b)
        {
            const float value = std::sin(static_cast<float>(a) * 12.9898f + static_cast<float>(b) * 78.233f) * 43758.547f;
            return value - std::floor(value);
        }

        float ease(float from, float to, float value)
        {
            const float part = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
            return part * part * (3.0f - 2.0f * part);
        }

        // Two directions at right angles to a third.
        std::array<dx::Vector, 2> sidesOf(const dx::Vector& along)
        {
            const dx::Vector up = std::abs(along.z) < 0.9f ? dx::Vector { 0, 0, 1 } : dx::Vector { 1, 0, 0 };
            const dx::Vector right = up.cross(along).normal();
            return { right, along.cross(right) };
        }
    }

    void addShieldHit(std::vector<dx::GlowPoint>& out, const ShieldHit& hit, const dx::Vector& head, double now)
    {
        const float part = static_cast<float>(now - hit.start) / ShieldSeconds;
        if (part < 0.0f || part >= 1.0f) {
            return;
        }
        constexpr float radius = 42.0f;
        constexpr int rings = 26;
        constexpr int spokes = 40;
        const bool everywhere = hit.from.dot(hit.from) < 0.01f;
        const dx::Vector pole = everywhere ? dx::Vector { 0, 0, 1 } : hit.from.normal();
        const auto [right, up] = sidesOf(pole);
        const float front = part * 2.4f;
        const float fade = (1.0f - part) * (1.0f - part) * hit.strength;
        const int flicker = static_cast<int>(part * 14.0f);
        std::vector<dx::GlowPoint> grid;
        grid.reserve(static_cast<size_t>((rings + 1) * (spokes + 1)));
        for (int ring = 0; ring <= rings; ring++) {
            const float angle = dx::Pi * static_cast<float>(ring) / static_cast<float>(rings);
            const float gap = (angle - front) / 0.22f;
            const float glow = everywhere ? 0.45f : std::exp(-gap * gap) + 0.6f * std::exp(-angle * angle / 0.3f);
            for (int spoke = 0; spoke <= spokes; spoke++) {
                const float around = 2.0f * dx::Pi * static_cast<float>(spoke) / static_cast<float>(spokes);
                const dx::Vector direction = pole * std::cos(angle) + (right * std::cos(around) + up * std::sin(around)) * std::sin(angle);
                const float grain = 0.25f + 0.75f * scatter(ring * 57 + spoke % spokes, flicker);
                grid.push_back({ head + direction * radius, hit.color * (glow * grain * fade) });
            }
        }
        for (int ring = 0; ring < rings; ring++) {
            for (int spoke = 0; spoke < spokes; spoke++) {
                const auto a = static_cast<size_t>(ring * (spokes + 1) + spoke);
                const size_t b = a + 1;
                const size_t c = a + static_cast<size_t>(spokes) + 1;
                for (const size_t corner : { a, b, c, b, c + 1, c }) {
                    out.push_back(grid[corner]);
                }
            }
        }
    }

    void addHealing(std::vector<dx::GlowPoint>& out, const dx::Vector& hand, const dx::Vector& eye, float amount, double now)
    {
        constexpr int spokes = 32;
        constexpr int rings = 6;
        constexpr float radius = 9.0f;
        const float beat = 0.5f - 0.5f * std::cos(static_cast<float>(std::fmod(now, 1.0)) * 2.0f * dx::Pi);
        const dx::Vector color = dx::Vector { 0.10f, 0.30f, 0.75f } * (amount * (0.25f + 0.75f * beat));
        const dx::Vector toEye = eye - hand;
        if (toEye.dot(toEye) < 1.0f) {
            return;
        }
        const auto [right, up] = sidesOf(toEye.normal());
        const float reach = radius * (0.85f + 0.15f * beat);
        auto point = [&](int ring, int spoke) {
            const float out01 = static_cast<float>(ring) / static_cast<float>(rings);
            const float around = 2.0f * dx::Pi * static_cast<float>(spoke) / static_cast<float>(spokes);
            const float glow = (1.0f - out01 * out01) * (1.0f - out01 * out01);
            return dx::GlowPoint { hand + (right * std::cos(around) + up * std::sin(around)) * (reach * out01), color * glow };
        };
        for (int ring = 0; ring < rings; ring++) {
            for (int spoke = 0; spoke < spokes; spoke++) {
                const dx::GlowPoint a = point(ring, spoke);
                const dx::GlowPoint b = point(ring, spoke + 1);
                const dx::GlowPoint c = point(ring + 1, spoke);
                const dx::GlowPoint d = point(ring + 1, spoke + 1);
                out.insert(out.end(), { a, b, c, b, d, c });
            }
        }
    }

    void addSpeedStreaks(std::vector<dx::GlowPoint>& out, const dx::Vector& head, const dx::Vector& gaze, const dx::Vector& velocity, float travelled, float amount)
    {
        const float speed = std::sqrt(velocity.dot(velocity));
        if (amount <= 0.01f || speed < 1.0f) {
            return;
        }
        constexpr int count = 36;
        constexpr float span = 420.0f;
        const dx::Vector along = velocity / speed;
        const auto [right, up] = sidesOf(along);
        const float half = std::clamp(speed * 0.045f, 8.0f, 40.0f);
        for (int i = 0; i < count; i++) {
            // Once a line has gone by, it comes back ahead in another place.
            const float run = scatter(i, 1) + travelled / span;
            const int turn = static_cast<int>(std::floor(run));
            const float ahead = (0.5f - (run - std::floor(run))) * span;
            const float around = 2.0f * dx::Pi * (static_cast<float>(i) + scatter(i, turn + 7)) / static_cast<float>(count);
            const float away = 55.0f + 45.0f * scatter(i, turn + 31);
            const dx::Vector side = right * std::cos(around) + up * std::sin(around);
            const dx::Vector middle = side * away + along * ahead;
            // Nothing within about 25 degrees of where the player looks.
            const float edge = 1.0f - ease(0.80f, 0.91f, middle.normal().dot(gaze));
            const float ends = 1.0f - ease(0.55f, 1.0f, std::abs(ahead) / (span * 0.5f));
            const float glow = amount * edge * ends;
            if (glow <= 0.01f) {
                continue;
            }
            const dx::Vector color = dx::Vector { 0.20f, 0.26f, 0.32f } * glow;
            const dx::Vector place = head + middle;
            const dx::Vector width = along.cross(middle).normal() * 0.35f;
            for (const float end : { -half, half }) {
                for (const float across : { -1.0f, 1.0f }) {
                    out.push_back({ place, color });
                    out.push_back({ place + width * across, {} });
                    out.push_back({ place + along * end, {} });
                }
            }
        }
    }
}
