#pragma once

#include "render/scene_renderer.h"
#include <vector>

// Glowing shapes that show in VR what an augmentation is doing. Each function adds triangles
// for SceneRenderer::drawEyeGlow.
namespace game::vreffects {
    struct ShieldHit {
        // Points from the player to where the hit came from. Zero means from everywhere.
        dx::Vector from;
        dx::Vector color;
        double start = 0;
        float strength = 1;
    };

    constexpr float ShieldSeconds = 0.7f;

    // Ripples over a shell around the head, from the side that was hit.
    void addShieldHit(std::vector<dx::GlowPoint>& out, const ShieldHit& hit, const dx::Vector& head, double now);

    // A soft light around the hand.
    void addHandGlow(std::vector<dx::GlowPoint>& out, const dx::Vector& hand, const dx::Vector& eye, const dx::Vector& color, float amount);

    // Small sparks that fly from the tip of a tool at work.
    void addSparks(std::vector<dx::GlowPoint>& out, const dx::Vector& tip, const dx::Vector& eye, const dx::Vector& color, double now);

    // Thin lines that stay still in the world while the player runs past them, away from the middle of the view.
    void addSpeedStreaks(std::vector<dx::GlowPoint>& out, const dx::Vector& head, const dx::Vector& gaze, const dx::Vector& velocity, float travelled, float amount);
}
