// Reuses a model's finished triangles as early as possible. The usual way works out detail, lights and textures
// for every model in every frame and only then notices that nothing changed. Here the same question is answered
// from a few plain values, and from a list of the lights that changed in this frame.

#include "core/config.h"
#include "engine/props_engine.h"
#include "engine/world.h"
#include "render/procedural.h"
#include "render/scene_renderer.h"
#include "render/screen_clip.h"

#include <algorithm>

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

        uint8_t lightFlags(UObject* actor)
        {
            return static_cast<uint8_t>((actor::bSpecialLit(actor) ? 1 : 0) | (actor::bStatic(actor) ? 2 : 0) | (actor::bMovable(actor) ? 4 : 0) | (actor::bUnlit(actor) ? 8 : 0));
        }

        // The farthest a light can reach a model, as the choice of lights for a model measures it.
        float reachOf(UObject* light)
        {
            return 25.0f * (static_cast<float>(actor::LightRadius(light)) + 1.0f);
        }

        bool switchedOn()
        {
            static const bool on = config::system().get("DeusExXR.Speed", "ReuseModels").value_or("True") != "False";
            return on;
        }

        // A texture that stays the same picture, so that nothing has to be refreshed for it in each frame.
        bool still(UTexture* texture)
        {
            return !texture || !texture->data || (!texture::AnimNext(texture) && !ProceduralTextures::isProcedural(texture));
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
            now.flags = lightFlags(light);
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

    // Fills in the plain values, at the moment the usual way found the triangles still good.
    void SceneRenderer::settle(MeshDrawCache& cache, UObject* actor, UObject* lightActor, UMesh* mesh)
    {
        if (!switchedOn()) {
            return;
        }
        MeshReuse& reuse = cache.reuse;
        reuse.frame = lightFrameCount;
        reuse.skins = scratchSkins;
        reuse.plain = std::all_of(reuse.skins.begin(), reuse.skins.end(), still);
        reuse.lightPlace = actor::Location(lightActor);
        reuse.zoneLight = zoneAmbient(zoneForActor(lightActor));
        reuse.style = actor::Style(actor);
        reuse.glow = actor::AmbientGlow(actor);
        reuse.lightFlags = lightFlags(lightActor);
        reuse.unlit = actor::bUnlit(actor) != 0;
        reuse.scaleGlow = actor::ScaleGlow(actor);
        (void)mesh;
    }

    // True when the triangles of the last frame were drawn again. The place, the pose and the detail are already
    // known to be the same.
    bool SceneRenderer::reuseSettled(MeshDrawCache& cache, UObject* actor, UObject* lightActor, UMesh* mesh, const View& view, std::vector<Vector>* worldOut)
    {
        MeshReuse& reuse = cache.reuse;
        if (!cache.cacheable || !reuse.plain || reuse.frame + 1 < lightFrameCount || reuse.frame > lightFrameCount) {
            return false;
        }
        if (!sameEye(cache.eye, view.location, actor::Location(actor), eyeView != nullptr) || (view.fog && !volumetrics.empty())) {
            return false;
        }
        if (reuse.style != actor::Style(actor) || reuse.glow != actor::AmbientGlow(actor) || reuse.unlit != (actor::bUnlit(actor) != 0) || reuse.scaleGlow != actor::ScaleGlow(actor) || reuse.lightFlags != lightFlags(lightActor)) {
            return false;
        }
        const Vector lightPlace = actor::Location(lightActor);
        if (!same(reuse.lightPlace, lightPlace) || !same(reuse.zoneLight, zoneAmbient(zoneForActor(lightActor)))) {
            return false;
        }
        UTexture* matrix = matrixTexture(World::current ? World::current->player() : nullptr);
        const size_t count = std::max<size_t>(mesh->textures.size(), 8);
        if (reuse.skins.size() != count + 1) {
            return false;
        }
        for (size_t i = 0; i < count; i++) {
            if (reuse.skins[i] != (matrix && i < mesh->textures.size() ? matrix : meshSkin(actor, mesh, i))) {
                return false;
            }
        }
        if (reuse.skins[count] != meshEnvironmentMap(actor, mesh, zoneForActor(actor), levelData.levelInfo, matrix)) {
            return false;
        }
        findLightChanges();
        if (!lightChangesKnown) {
            return false;
        }
        for (const LightChange& change : lightChanges) {
            if ((change.place - lightPlace).sizeSquared() < change.reachSquared) {
                return false;
            }
        }
        reuse.frame = lightFrameCount;
        if (worldOut) {
            *worldOut = cache.world;
        }
        appendGroups(cache.groups, meshBatches);
        return true;
    }

    // A shiny surface mirrors its surroundings by where the eye is. In a headset the eye counts as unmoved within
    // about one degree, so those triangles can stay as well.
    bool SceneRenderer::shinyStays() const
    {
        return eyeView != nullptr && switchedOn();
    }
}
