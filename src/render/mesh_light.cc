// PERF:kept-light light-helpers
// Keeps the light on a model's corners between frames. A model that walks or moves gets a new pose in every
// frame, but how bright each corner is changes far more slowly than a headset draws. So the light is worked out
// again a fixed number of times a second, whatever the frame rate, and at once when a light near the model
// changed, when the lights that reach it changed, or when the model's own settings did.

#include "core/config.h"
#include "engine/bsp.h"
#include "engine/mesh.h"
#include "engine/props_engine.h"
#include "render/scene_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>

namespace dx {
    namespace {
        bool same(const Vector& a, const Vector& b)
        {
            return a.x == b.x && a.y == b.y && a.z == b.z;
        }

        bool same(const PreparedLight& a, const PreparedLight& b)
        {
            return same(a.location, b.location) && a.radius == b.radius && a.effect == b.effect && a.period == b.period && a.phase == b.phase && same(a.spotDirection, b.spotDirection) && a.outer == b.outer;
        }

        uint8_t flagsOf(UObject* light)
        {
            return static_cast<uint8_t>((actor::bSpecialLit(light) ? 1 : 0) | (actor::bStatic(light) ? 2 : 0) | (actor::bMovable(light) ? 4 : 0));
        }

        // The farthest a light can reach a model, as the choice of lights for a model measures it.
        float reachOf(UObject* light)
        {
            return 25.0f * (static_cast<float>(actor::LightRadius(light)) + 1.0f);
        }

        // Seconds between two fresh calculations. [DeusExXR.Speed] LightRate in DeusEx.ini, 0 for every frame.
        double interval()
        {
            static const double seconds = [] {
                const int rate = std::atoi(config::system().get("DeusExXR.Speed", "LightRate").value_or("36").c_str());
                // A little short, so that a frame arriving a moment early still counts.
                return rate > 0 ? 1.0 / static_cast<double>(rate) - 0.002 : 0.0;
            }();
            return seconds;
        }

        // These lights flicker by the clock and not by their colour.
        bool flickers(uint8_t effect)
        {
            return effect == 5 || effect == 6;
        }
    }

    // Once per frame: which lights appeared, went away, moved or changed.
    void SceneRenderer::findLightChanges()
    {
        if (lightChangesFrame == lightFrameCount) {
            return;
        }
        const bool gap = lightChangesFrame + 1 != lightFrameCount;
        lightChangesFrame = lightFrameCount;
        lightChanges.clear();
        if (gap) {
            lightsSeen.clear();
        }
        for (size_t i = 0; i < lights.size(); i++) {
            UObject* light = lights[i];
            LightSeen now;
            now.frame = lightFrameCount;
            now.prepared = lightPrepared[i];
            now.color = lightColors[i];
            now.flags = flagsOf(light);
            now.reach = reachOf(light);
            auto [found, added] = lightsSeen.try_emplace(light, now);
            if (added) {
                lightChanges.push_back({ now.prepared.location, now.reach * now.reach });
                continue;
            }
            LightSeen& before = found->second;
            if (!same(before.prepared, now.prepared) || !same(before.color, now.color) || before.flags != now.flags || before.reach != now.reach) {
                lightChanges.push_back({ before.prepared.location, before.reach * before.reach });
                lightChanges.push_back({ now.prepared.location, now.reach * now.reach });
            }
            before = now;
        }
        if (lightsSeen.size() != lights.size()) {
            for (auto it = lightsSeen.begin(); it != lightsSeen.end();) {
                if (it->second.frame != lightFrameCount) {
                    lightChanges.push_back({ it->second.prepared.location, it->second.reach * it->second.reach });
                    it = lightsSeen.erase(it);
                } else {
                    ++it;
                }
            }
        }
        // After a gap nothing is known about the frames in between.
        lightChangesKnown = !gap;
    }

    // Fills in the kept light where it is still good, and says so. The lights that reach the model have been chosen
    // for this frame already.
    bool SceneRenderer::useKeptLight(KeptLight& kept, UObject* lightActor, const Vector& ambient, float scaleGlow, bool unlit, std::vector<Vector>& lit, std::vector<uint8_t>& done)
    {
        if (std::exchange(kept.aheadLit, false) && kept.aheadFrame == lightFrameCount && kept.litAhead.size() == lit.size() && !unlit && same(kept.aheadAmbient, ambient) && kept.aheadScaleGlow == scaleGlow && viewEye && same(kept.aheadEye, *viewEye)
            && std::none_of(scratchSlotFlags.begin(), scratchSlotFlags.end(), [](uint32_t flags) { return (flags & bsp::PF_Unlit) != 0; })) {
            // A helper lit this model for this frame already.
            lit = kept.litAhead;
            done = kept.doneAhead;
            keepLight(kept, lightActor, ambient, scaleGlow, unlit, lit, done);
            return true;
        }
        if (kept.lit.size() != lit.size() || !keptStillGood(kept, lightActor, ambient, scaleGlow, unlit)) {
            return false;
        }
        lit = kept.lit;
        done = kept.done;
        return true;
    }

    // True while the light kept for a model may still be shown. The lights that reach the model have been chosen
    // for this frame already.
    bool SceneRenderer::keptStillGood(const KeptLight& kept, UObject* lightActor, const Vector& ambient, float scaleGlow, bool unlit)
    {
        findLightChanges();
        if (!eyeView || interval() <= 0 || kept.time < 0 || !lightChangesKnown) {
            return false;
        }
        const double age = currentTime - kept.time;
        if (age < 0 || age >= interval()) {
            return false;
        }
        if (!same(kept.ambient, ambient) || kept.scaleGlow != scaleGlow || kept.unlit != unlit || kept.lights != actorLights || kept.colors.size() != actorLightColors.size()) {
            return false;
        }
        for (size_t i = 0; i < actorLightColors.size(); i++) {
            if (!same(kept.colors[i], actorLightColors[i]) || flickers(actorLightPrepared[i].effect)) {
                return false;
            }
        }
        const Vector place = actor::Location(lightActor);
        for (const LightChange& change : lightChanges) {
            if ((change.place - place).sizeSquared() < change.reachSquared) {
                return false;
            }
        }
        return true;
    }

    // Takes the lights that were chosen for the model ahead of the drawing, once. Choosing them a second time in
    // the same frame would move the fading of lights on by two steps.
    bool SceneRenderer::lightsChosenAhead(KeptLight& kept)
    {
        if (!std::exchange(kept.aheadChosen, false) || kept.aheadFrame != lightFrameCount) {
            return false;
        }
        actorLights = kept.chosen;
        actorLightPrepared = kept.chosenPrepared;
        actorLightColors = kept.chosenColors;
        return true;
    }

    // Chooses the lights for a model ahead of the drawing and says whether a helper should light its corners.
    bool SceneRenderer::chooseLightsAhead(KeptLight& kept, UObject* actor, const Vector& eye)
    {
        selectActorLights(actor);
        kept.aheadFrame = lightFrameCount;
        kept.aheadChosen = true;
        kept.aheadLit = false;
        kept.chosen = actorLights;
        kept.chosenPrepared = actorLightPrepared;
        kept.chosenColors = actorLightColors;
        // As SceneRenderer::drawMeshWith works them out.
        Vector ambient = zoneAmbient(zoneForActor(actor));
        uint8_t glow = actor::AmbientGlow(actor);
        float glowAmount = glow == 255 ? static_cast<float>(0.25 + 0.2 * std::sin(8.0 * currentTime)) : static_cast<float>(glow) / 255.0f;
        ambient += Vector { glowAmount, glowAmount, glowAmount };
        kept.aheadAmbient = ambient;
        kept.aheadScaleGlow = actor::ScaleGlow(actor);
        kept.aheadEye = eye;
        const bool unlit = actor::bUnlit(actor) != 0;
        return !unlit && !keptStillGood(kept, actor, ambient, kept.aheadScaleGlow, unlit);
    }

    // The light on every corner of a model, from the lights chosen for it. Runs on a helper; the arithmetic is
    // that of SceneRenderer::actorLight. Corners of triangles that are drawn unlit are left to the drawing thread.
    void lightCornersAhead(KeptLight& kept, UObject* actor, const std::vector<Vector>& world, const std::vector<Vector>& normals, const std::vector<MeshTriangle>& triangles)
    {
        std::vector<Vector>& out = kept.litAhead;
        out.resize(world.size());
        kept.doneAhead.assign(world.size(), 1);
        const Vector& eye = kept.aheadEye;
        for (size_t v = 0; v < world.size(); v++) {
            const Vector& point = world[v];
            const Vector& normal = normals[v];
            Vector lit;
            for (size_t i = 0; i < kept.chosen.size(); i++) {
                if (kept.chosen[i] == actor) {
                    continue;
                }
                const PreparedLight& prepared = kept.chosenPrepared[i];
                Vector delta = prepared.location - point;
                float distance = delta.size();
                if (distance >= prepared.radius || distance <= 0) {
                    continue;
                }
                float incidence = 1.0f + delta.dot(normal) / distance;
                float g = std::max(incidence * incidence - 1.5f, 0.0f);
                Vector toPoint = point - eye;
                Vector mirrored = prepared.location - normal * (2.0f * normal.dot(prepared.location - point));
                float specular = (mirrored - point).dot(toPoint);
                float pointSquared = toPoint.sizeSquared();
                if (specular > 0 && pointSquared > 0) {
                    g += 6.0f * specular * specular / (distance * distance * pointSquared);
                }
                g *= 1.0f - distance / prepared.radius;
                if (g > 0) {
                    lit += kept.chosenColors[i] * g;
                }
            }
            Vector color = lit * (1.4f * kept.aheadScaleGlow) + kept.aheadAmbient;
            out[v] = { std::min(color.x, 1.0f), std::min(color.y, 1.0f), std::min(color.z, 1.0f) };
        }
        for (const MeshTriangle& triangle : triangles) {
            if (triangle.polyFlags & bsp::PF_Unlit) {
                for (int i = 0; i < 3; i++) {
                    if (static_cast<size_t>(triangle.vertex[i]) < world.size()) {
                        kept.doneAhead[static_cast<size_t>(triangle.vertex[i])] = 0;
                    }
                }
            }
        }
        kept.aheadLit = true;
    }

    // Keeps what was just worked out. Models take turns, so that they are not all due in the same frame.
    void SceneRenderer::keepLight(KeptLight& kept, UObject* lightActor, const Vector& ambient, float scaleGlow, bool unlit, const std::vector<Vector>& lit, const std::vector<uint8_t>& done)
    {
        if (!eyeView || interval() <= 0) {
            return;
        }
        const bool first = kept.time < 0;
        kept.time = currentTime - (first && (lightActor->handle & 1) ? interval() * 0.5 : 0.0);
        kept.lit = lit;
        kept.done = done;
        kept.lights = actorLights;
        kept.colors = actorLightColors;
        kept.ambient = ambient;
        kept.scaleGlow = scaleGlow;
        kept.unlit = unlit;
    }
}
