// Keeps the light on a model's corners between frames. A model that walks or moves gets a new pose in every
// frame, but how bright each corner is changes far more slowly than a headset draws. So the light is worked out
// again a fixed number of times a second, whatever the frame rate, and at once when a light near the model
// changed, when the lights that reach it changed, or when the model's own settings did.

#include "core/config.h"
#include "engine/props_engine.h"
#include "render/scene_renderer.h"

#include <algorithm>
#include <cstdlib>
#include <string>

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
    bool SceneRenderer::useKeptLight(const KeptLight& kept, UObject* lightActor, const Vector& ambient, float scaleGlow, bool unlit, std::vector<Vector>& lit, std::vector<uint8_t>& done)
    {
        findLightChanges();
        if (!eyeView || interval() <= 0 || kept.time < 0 || kept.lit.size() != lit.size() || !lightChangesKnown) {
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
        lit = kept.lit;
        done = kept.done;
        return true;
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
