#include "render/glow_cover.h"

#include "core/objects.h"
#include "engine/mesh.h"
#include "engine/actor.h"
#include "engine/props_engine.h"
#include "engine/resources.h"
#include "engine/world.h"
#include "render/scene_renderer.h"

#include <algorithm>
#include <cmath>

namespace dx {
    namespace {
        constexpr uint32_t Masked = 0x00000002;
        constexpr uint32_t SeeThrough = 0x00000001 | 0x00000004 | 0x00000040;
    }

    float GlowCover::seen(const World& world, const void* level, const Vector& eye, const Vector& lamp)
    {
        if (level != collectedLevel || world.timeSeconds < collectedTime) {
            collect(world);
            collectedLevel = level;
        }
        collectedTime = world.timeSeconds;
        // The middle of the lamp and four places around it.
        const Vector way = lamp - eye;
        const Coords axes = rotationAxes(vectorRotation(way));
        constexpr float around = 10.0f;
        const Vector places[] = { {}, axes.yAxis * around, axes.yAxis * -around, axes.zAxis * around, axes.zAxis * -around };
        int clear = 0;
        for (const Vector& place : places) {
            clear += std::none_of(trees.begin(), trees.end(), [&](const Tree& tree) { return hides(tree, eye, way + place); }) ? 1 : 0;
        }
        // A glow is drawn over the leaves, so a few small gaps are not enough for one.
        const float share = static_cast<float>(clear) / static_cast<float>(std::size(places));
        return std::max(share * 2.0f - 1.0f, 0.0f);
    }

    void GlowCover::collect(const World& world)
    {
        trees.clear();
        masks.clear();
        UClass* outdoors = objects::findClass("DeusEx.OutdoorThings");
        if (!outdoors) {
            return;
        }
        for (UObject* actor : world.actors) {
            if (actor && !actor->destroyed && actor->data && actor->cls && actor->cls->isChildOf(outdoors) && !actor::bHidden(actor) && actor::DrawType(actor) == DT_Mesh) {
                addTree(actor);
            }
        }
    }

    void GlowCover::addTree(UObject* actor)
    {
        UObject* object = actor::Mesh(actor);
        if (!object) {
            return;
        }
        objects::ensureLoaded(object);
        auto* mesh = cast<UMesh>(object);
        if (!mesh || mesh->frameVerts <= 0) {
            return;
        }
        std::vector<Vector> pose;
        mesh->framePose(actor::AnimSequence(actor), actor::AnimFrame(actor), pose);
        const Vector origin = actor::Location(actor) + actor::PrePivot(actor);
        const Coords axes = rotationAxes(actor::Rotation(actor));
        const float size = actor::DrawScale(actor);
        for (Vector& place : pose) {
            place = origin + untransformVector(axes, place) * size;
        }
        Tree tree;
        for (const MeshTriangle& triangle : mesh->triangles()) {
            if (triangle.polyFlags & SeeThrough) {
                continue;
            }
            Leaf leaf;
            Vector corners[3];
            bool valid = true;
            for (size_t i = 0; i < 3; i++) {
                const auto corner = static_cast<size_t>(triangle.vertex[i]);
                valid = valid && corner < pose.size();
                corners[i] = valid ? pose[corner] : Vector {};
                leaf.u[i] = triangle.u[i] / 256.0f;
                leaf.v[i] = triangle.v[i] / 256.0f;
            }
            if (!valid) {
                continue;
            }
            leaf.corner = corners[0];
            leaf.side[0] = corners[1] - corners[0];
            leaf.side[1] = corners[2] - corners[0];
            UTexture* skin = meshSkin(actor, mesh, static_cast<size_t>(triangle.textureIndex));
            if (skin) {
                objects::ensureLoaded(skin);
                leaf.mask = (triangle.polyFlags & Masked) || skin->masked() ? maskOf(skin) : nullptr;
            }
            tree.leaves.push_back(leaf);
        }
        if (tree.leaves.empty()) {
            return;
        }
        for (const Leaf& leaf : tree.leaves) {
            tree.middle = tree.middle + leaf.corner * (1.0f / static_cast<float>(tree.leaves.size()));
        }
        for (const Leaf& leaf : tree.leaves) {
            for (const Vector& corner : { leaf.corner, leaf.corner + leaf.side[0], leaf.corner + leaf.side[1] }) {
                tree.radius = std::max(tree.radius, (corner - tree.middle).size());
            }
        }
        trees.push_back(std::move(tree));
    }

    // Small pictures are enough to know where the gaps are.
    const GlowCover::Mask* GlowCover::maskOf(const UTexture* texture)
    {
        if (const auto found = masks.find(texture); found != masks.end()) {
            return found->second.get();
        }
        std::unique_ptr<Mask>& mask = masks[texture];
        if (texture->mips.empty() || !texture->decodable()) {
            return nullptr;
        }
        size_t level = 0;
        while (level + 1 < texture->mips.size() && texture->mips[level].width > 128) {
            level++;
        }
        const std::vector<uint8_t> colors = texture->rgba(level);
        mask = std::make_unique<Mask>();
        mask->width = static_cast<uint32_t>(texture->mips[level].width);
        mask->height = static_cast<uint32_t>(texture->mips[level].height);
        mask->solid.resize(static_cast<size_t>(mask->width) * mask->height);
        for (size_t i = 0; i < mask->solid.size(); i++) {
            mask->solid[i] = colors[i * 4 + 3] > 127;
        }
        return mask.get();
    }

    bool GlowCover::hides(const Tree& tree, const Vector& eye, const Vector& way)
    {
        const float nearest = std::clamp((tree.middle - eye).dot(way) / std::max(way.sizeSquared(), 1.0f), 0.0f, 1.0f);
        if ((eye + way * nearest - tree.middle).sizeSquared() > tree.radius * tree.radius) {
            return false;
        }
        for (const Leaf& leaf : tree.leaves) {
            const Vector across = way.cross(leaf.side[1]);
            const float slope = leaf.side[0].dot(across);
            if (std::fabs(slope) < 1e-6f) {
                continue;
            }
            const Vector from = eye - leaf.corner;
            const float a = from.dot(across) / slope;
            if (a < 0.0f || a > 1.0f) {
                continue;
            }
            const Vector other = from.cross(leaf.side[0]);
            const float b = way.dot(other) / slope;
            const float along = leaf.side[1].dot(other) / slope;
            if (b < 0.0f || a + b > 1.0f || along <= 0.0f || along >= 1.0f) {
                continue;
            }
            if (!leaf.mask) {
                return true;
            }
            const float u = leaf.u[0] + (leaf.u[1] - leaf.u[0]) * a + (leaf.u[2] - leaf.u[0]) * b;
            const float v = leaf.v[0] + (leaf.v[1] - leaf.v[0]) * a + (leaf.v[2] - leaf.v[0]) * b;
            const auto x = static_cast<size_t>((u - std::floor(u)) * static_cast<float>(leaf.mask->width)) % leaf.mask->width;
            const auto y = static_cast<size_t>((v - std::floor(v)) * static_cast<float>(leaf.mask->height)) % leaf.mask->height;
            if (leaf.mask->solid[y * leaf.mask->width + x]) {
                return true;
            }
        }
        return false;
    }
}
