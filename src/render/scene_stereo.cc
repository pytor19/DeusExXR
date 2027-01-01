// PERF:one-pass-eyes
// Draws both eyes of a headset in one pass. The scene is gathered once, for a view from the middle of the head, and
// the graphics card draws every triangle into both pictures. What each eye can see is still worked out for that eye.

#include "engine/props_engine.h"
#include "render/gl_math.h"
#include "render/scene_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace dx {
    namespace {
        constexpr float eyeNearPlane = 4.0f;
    }

    bool SceneRenderer::setBothEyes(bool on)
    {
        return device->setBothEyes(on);
    }

    void SceneRenderer::shiftRightEye(float x, float y)
    {
        device->shiftRightEye(x, y);
    }

    // The eyes keep their places relative to the head, also in a mirror. The sky is so far away that they share one place.
    void SceneRenderer::addSides(View& view, float nearPlane, float farPlane, bool distant) const
    {
        const Coords& head = eyeView->axes;
        view.sides.resize(2);
        view.tanHalfWidth = 0;
        view.tanHalfHeight = 0;
        for (size_t i = 0; i < 2; i++) {
            const EyeView& eye = eyeView->eyes[i];
            View& side = view.sides[i];
            const auto placed = [&](const Vector& v) { return untransformVector(view.axes, transformVector(head, v)); };
            side.fov = view.fov;
            side.location = distant ? view.location : view.location + placed(eye.location - eyeView->location);
            side.axes = view.axes;
            side.axes.xAxis = placed(eye.axes.xAxis);
            side.axes.yAxis = placed(eye.axes.yAxis);
            side.axes.zAxis = placed(eye.axes.zAxis);
            side.tanHalfWidth = std::max(-eye.tanLeft, eye.tanRight);
            side.tanHalfHeight = std::max(-eye.tanDown, eye.tanUp);
            side.viewProj = mat4Multiply(projectionMatrix(eye.tanLeft, eye.tanRight, eye.tanDown, eye.tanUp, nearPlane, farPlane), viewMatrix(side.location, side.axes));
            view.tanHalfWidth = std::max(view.tanHalfWidth, side.tanHalfWidth);
            view.tanHalfHeight = std::max(view.tanHalfHeight, side.tanHalfHeight);
        }
        view.viewProj = view.sides[0].viewProj;
        view.viewProj2 = view.sides[1].viewProj;
    }

    // Planes from the eyes through the edges of a mirror. For each edge, the eye that sees more behind it counts.
    std::vector<Plane> SceneRenderer::sidePlanes(const View& view, const std::vector<Vector>& polygon)
    {
        std::vector<Plane> planes;
        if (polygon.size() < 3) {
            return planes;
        }
        Vector middle;
        for (const Vector& point : polygon) {
            middle += point;
        }
        middle = middle / static_cast<float>(polygon.size());
        Vector beyond;
        for (size_t i = 1; i + 1 < polygon.size(); i++) {
            beyond += (polygon[i] - polygon[0]).cross(polygon[i + 1] - polygon[0]);
        }
        if (beyond.dot(middle - view.location) < 0) {
            beyond = -beyond;
        }
        for (size_t i = 0; i < polygon.size(); i++) {
            Plane widest;
            float most = -std::numeric_limits<float>::max();
            for (const View& side : view.sides) {
                const Vector a = polygon[i] - side.location;
                const Vector b = polygon[(i + 1) % polygon.size()] - side.location;
                Vector normal = a.cross(b).normal();
                if (normal.dot(middle - side.location) < 0) {
                    normal = -normal;
                }
                const float reach = normal.dot(beyond);
                if (reach > most) {
                    most = reach;
                    widest = { normal.x, normal.y, normal.z, -normal.dot(side.location) };
                }
            }
            planes.push_back(widest);
        }
        return planes;
    }

    void SceneRenderer::occludeSides(View& view, const std::vector<ScreenSpan>* left, const std::vector<ScreenSpan>* right)
    {
        for (View& side : view.sides) {
            side.zoneMask = view.zoneMask;
            side.recursion = view.recursion;
            side.mirrored = view.mirrored;
            side.clipCount = view.clipCount;
            side.clipPlanes = view.clipPlanes;
            side.cullPlanes = view.cullPlanes;
        }
        // Both only read the level, and each has its own grid.
        view.sides[1].rightSide = true;
        if (!sideWorker) {
            sideWorker = std::make_unique<SideWorker>();
        }
        sideWorker->start([&] { occludeView(view.sides[1], right); });
        occludeView(view.sides[0], left);
        sideWorker->wait();
        view.visibility = mergeSides(view);
    }

    std::shared_ptr<SceneRenderer::ViewVisibility> SceneRenderer::freshVisibility() const
    {
        std::shared_ptr<ViewVisibility> visibility = std::make_shared<ViewVisibility>();
        visibility->mirrorSpans.resize(levelData.mirrors.size());
        return visibility;
    }

    void SceneRenderer::drawEye(ULevel* level, const std::vector<UObject*>& actors, const EyeView& eye, UObject* viewActor)
    {
        eyeView = &eye;
        device->flushCanvas();
        // The eye image smooths edges itself, so the scene is drawn straight into it.
        device->beginScene(frameWidth, frameHeight, 0, OcclusionQuality::Off);
        drawSceneRect(level, actors, eye.location, Rotator {}, std::atan(std::max(-eye.tanLeft, eye.tanRight)) * 360.0f / Pi, viewActor, 0, 0, frameWidth, frameHeight);
        device->endScene(frameWidth, frameHeight, false);
        device->useShader();
        device->flushCanvas();
        eyeView = nullptr;
    }

    // One list of what either eye sees, from near to far. The left eye's order stays. What only the right eye sees
    // comes after the last thing before it that both see.
    std::shared_ptr<SceneRenderer::ViewVisibility> SceneRenderer::mergeSides(View& view)
    {
        enum Kind : int32_t { KIND_Node, KIND_Leaf, KIND_Culled };
        struct Item {
            Kind kind;
            int32_t id;
            int32_t sequence;
        };
        std::shared_ptr<ViewVisibility> merged = freshVisibility();
        const UModel* model = levelData.model;
        if (!model || model->nodes.empty()) {
            return merged;
        }
        const std::array<const ViewVisibility*, 2> seen { view.sides[0].visibility.get(), view.sides[1].visibility.get() };
        for (const ViewVisibility* one : seen) {
            for (size_t i = 0; i < one->mirrorSpans.size(); i++) {
                merged->mirrorSpans[i].insert(merged->mirrorSpans[i].end(), one->mirrorSpans[i].begin(), one->mirrorSpans[i].end());
            }
            merged->backdropSpans.insert(merged->backdropSpans.end(), one->backdropSpans.begin(), one->backdropSpans.end());
        }

        // Which eyes skipped a node with all that is behind it.
        static std::vector<uint8_t> skipped;
        skipped.resize(std::max(skipped.size(), model->nodes.size()), 0);
        for (size_t i = 0; i < 2; i++) {
            for (const auto& [node, sequence] : seen[i]->culled) {
                skipped[static_cast<size_t>(node)] |= static_cast<uint8_t>(1u << i);
            }
        }
        if (parentModel != model || nodeParent.size() != model->nodes.size()) {
            parentModel = model;
            nodeParent.assign(model->nodes.size(), -1);
            for (size_t i = 0; i < model->nodes.size(); i++) {
                for (const int32_t child : { model->nodes[i].front, model->nodes[i].back }) {
                    if (child > 0 && static_cast<size_t>(child) < nodeParent.size()) {
                        nodeParent[static_cast<size_t>(child)] = static_cast<int32_t>(i);
                    }
                }
            }
        }
        const auto hiddenFrom = [&](int32_t node, size_t eye) {
            for (; node >= 0; node = nodeParent[static_cast<size_t>(node)]) {
                if (skipped[static_cast<size_t>(node)] & (1u << eye)) {
                    return true;
                }
            }
            return false;
        };

        static std::array<std::vector<Item>, 2> items;
        for (size_t i = 0; i < 2; i++) {
            const ViewVisibility& one = *seen[i];
            std::vector<Item>& list = items[i];
            list.clear();
            constexpr int32_t none = std::numeric_limits<int32_t>::max();
            for (size_t node = 0, leaf = 0, culled = 0;;) {
                const int32_t nodeAt = node < one.nodes.size() ? one.nodeSequence[node] : none;
                const int32_t leafAt = leaf < one.leaves.size() ? one.leaves[leaf].second : none;
                const int32_t culledAt = culled < one.culled.size() ? one.culled[culled].second : none;
                const int32_t next = std::min({ nodeAt, leafAt, culledAt });
                if (next == none) {
                    break;
                }
                if (next == nodeAt) {
                    list.push_back({ KIND_Node, one.nodes[node++], next });
                } else if (next == leafAt) {
                    list.push_back({ KIND_Leaf, one.leaves[leaf++].first, next });
                } else {
                    const int32_t id = one.culled[culled++].first;
                    if (hiddenFrom(id, 1 - i)) {
                        list.push_back({ KIND_Culled, id, next });
                    }
                }
            }
        }
        for (const ViewVisibility* one : seen) {
            for (const auto& [node, sequence] : one->culled) {
                skipped[static_cast<size_t>(node)] = 0;
            }
        }

        // Where the left eye's list has each thing.
        static std::array<std::vector<int32_t>, 3> places;
        const auto placeOf = [&](const Item& item) -> int32_t& { return places[static_cast<size_t>(item.kind)][static_cast<size_t>(item.id)]; };
        for (size_t kind = 0; kind < 3; kind++) {
            places[kind].resize(std::max(places[kind].size(), kind == KIND_Leaf ? model->leaves.size() : model->nodes.size()), -1);
        }
        for (size_t i = 0; i < items[0].size(); i++) {
            placeOf(items[0][i]) = static_cast<int32_t>(i);
        }
        static std::vector<std::pair<int32_t, size_t>> extra;
        extra.clear();
        int32_t last = -1;
        for (size_t i = 0; i < items[1].size(); i++) {
            const int32_t place = placeOf(items[1][i]);
            if (place >= 0) {
                last = place;
            } else {
                extra.emplace_back(last, i);
            }
        }
        for (const Item& item : items[0]) {
            placeOf(item) = -1;
        }
        std::stable_sort(extra.begin(), extra.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

        int32_t count = 0;
        const auto add = [&](const Item& item) {
            if (item.kind == KIND_Node) {
                merged->nodes.push_back(item.id);
                merged->nodeSequence.push_back(count);
            } else if (item.kind == KIND_Leaf) {
                merged->leaves.emplace_back(item.id, count);
            } else {
                merged->culled.emplace_back(item.id, count);
            }
            count++;
        };
        size_t nextExtra = 0;
        const auto addExtra = [&](int32_t place) {
            for (; nextExtra < extra.size() && extra[nextExtra].first == place; nextExtra++) {
                add(items[1][extra[nextExtra].second]);
            }
        };
        addExtra(-1);
        for (size_t i = 0; i < items[0].size(); i++) {
            add(items[0][i]);
            addExtra(static_cast<int32_t>(i));
        }
        merged->endSequence = count;
        return merged;
    }

    // For something drawn flat: how far its place in the right eye's picture is from that in the left one's.
    bool SceneRenderer::pixelPlace(const EyeView& eye, const Vector& place, float width, float height, float& x, float& y)
    {
        const Vector seen = transformVector(eye.axes, place - eye.location);
        if (seen.x <= 1.0f) {
            return false;
        }
        x = (seen.y / seen.x - eye.tanLeft) / (eye.tanRight - eye.tanLeft) * width;
        y = (eye.tanUp - seen.z / seen.x) / (eye.tanUp - eye.tanDown) * height;
        return true;
    }

    // Animated lights and textures already advanced for the first picture of the frame.
    void SceneRenderer::startPicture(int width, int height)
    {
        lightDelta = 0;
        frameWidth = std::max(width, 1);
        frameHeight = std::max(height, 1);
        viewAspect = static_cast<float>(frameWidth) / static_cast<float>(frameHeight);
        device->setViewport(0, 0, frameWidth, frameHeight);
        device->setDepthWrite(true);
        device->clear(true, true, 1.0f);
        device->beginCanvas(frameWidth, frameHeight);
    }

    void SceneRenderer::beginSecondEye(int width, int height)
    {
        secondEye = true;
        startPicture(width, height);
    }

    void SceneRenderer::beginSheet(int width, int height)
    {
        secondEye = false;
        device->setLayerAlpha(true);
        drawingSheet = true;
        startPicture(width, height);
    }

    void SceneRenderer::endSheet()
    {
        device->flushCanvas();
        device->setLayerAlpha(false);
        drawingSheet = false;
        device->setBlend(BlendMode::Opaque);
    }

    float SceneRenderer::meshDetail() const
    {
        const float detail = static_cast<float>(static_cast<double>(frameWidth) * 0.00109375 + 0.3);
        return eyeView ? detail * eyeMeshDetail : detail;
    }

    void SceneRenderer::drawEyeActor(UObject* actor, const EyeView& eye, bool mirrored)
    {
        eyeView = &eye;
        mirrorsMesh = mirrored;
        drawActorOverlay(actor, eye.location, Rotator {}, 90.0f, false);
        mirrorsMesh = false;
        eyeView = nullptr;
    }

    void SceneRenderer::drawEyeBeam(const Vector& from, const Vector& to, const Vector& color, const EyeView& eye)
    {
        const Vector along = to - from;
        const float length = along.size();
        if (length < 1.0f || frameWidth <= 0) {
            return;
        }
        // Never thinner than about a pixel to each side, so that it does not break up far away.
        const float pixel = (eye.tanRight - eye.tanLeft) / static_cast<float>(frameWidth);
        constexpr int steps = 24;
        Vector middle[steps + 1];
        Vector side[steps + 1];
        for (int i = 0; i <= steps; i++) {
            // Shorter pieces near the gun, where the width changes fastest.
            const float part = static_cast<float>(i) / static_cast<float>(steps);
            middle[i] = from + along * (part * part);
            const Vector toEye = eye.location - middle[i];
            const Vector across { along.y * toEye.z - along.z * toEye.y, along.z * toEye.x - along.x * toEye.z, along.x * toEye.y - along.y * toEye.x };
            const float size = across.size();
            const float half = std::max(0.08f, toEye.size() * pixel * 1.25f);
            side[i] = size > 0.001f ? across * (half / size) : Vector {};
        }
        std::vector<GlowPoint> triangles;
        triangles.reserve(steps * 12);
        auto add = [&](int i, float edge) {
            triangles.push_back({ middle[i] + side[i] * edge, edge == 0.0f ? color : Vector {} });
        };
        for (int i = 0; i < steps; i++) {
            for (const float edge : { -1.0f, 1.0f }) {
                add(i, 0);
                add(i, edge);
                add(i + 1, edge);
                add(i, 0);
                add(i + 1, edge);
                add(i + 1, 0);
            }
        }
        drawEyeGlow(triangles, eye);
    }

    void SceneRenderer::drawEyeGlow(const std::vector<GlowPoint>& triangles, const EyeView& eye, bool throughWalls)
    {
        if (triangles.empty() || frameWidth <= 0) {
            return;
        }
        device->flushCanvas();
        eyeView = &eye;
        const View view = makeView(eye.location, eye.axes, 90.0f, eyeNearPlane);
        eyeView = nullptr;
        std::vector<GLVertex> vertices(triangles.size());
        for (size_t i = 0; i < triangles.size(); i++) {
            const GlowPoint& point = triangles[i];
            vertices[i].x = point.place.x;
            vertices[i].y = point.place.y;
            vertices[i].z = point.place.z;
            vertices[i].r = point.color.x;
            vertices[i].g = point.color.y;
            vertices[i].b = point.color.z;
        }
        device->setViewport(0, 0, frameWidth, frameHeight);
        device->useShader();
        device->setViewProj(view.viewProj, view.viewProj2);
        device->setPan(0, 0);
        device->setScale(1, 1);
        device->setTint(1, 1, 1, 1);
        device->setClipPlanes(nullptr, 0);
        device->setCulling(false);
        device->setDepthTest(!throughWalls);
        device->setDepthFunc(DepthFunc::LessEqual);
        device->setFlags(0);
        device->setBlend(BlendMode::Translucent);
        device->draw(vertices, Primitive::Triangles);
        device->setBlend(BlendMode::Opaque);
        device->setDepthTest(false);
    }

    void SceneRenderer::tintEye(UTexture* texture, const EyeView& eye)
    {
        if (!texture || !texture->data) {
            return;
        }
        // The same directions get the same part of the texture in both eyes, so it seems far away.
        constexpr float reach = 1.4f;
        const float width = static_cast<float>(bitmap::USize(texture)) / (2.0f * reach);
        const float height = static_cast<float>(bitmap::VSize(texture)) / (2.0f * reach);
        device->flushCanvas();
        const EyeView& first = eye.eyes ? eye.eyes[0] : eye;
        const EyeView& second = eye.eyes ? eye.eyes[1] : eye;
        // Both pictures get the same tile, which reaches over what either of them shows.
        const float left = std::min(first.tanLeft, second.tanLeft);
        const float right = std::max(first.tanRight, second.tanRight);
        const float up = std::max(first.tanUp, second.tanUp);
        const float down = std::min(first.tanDown, second.tanDown);
        const float across = static_cast<float>(frameWidth) / (first.tanRight - first.tanLeft);
        const float along = static_cast<float>(frameHeight) / (first.tanUp - first.tanDown);
        device->shiftRightEye((first.tanLeft - second.tanLeft) * across, (second.tanUp - first.tanUp) * along);
        device->canvas().drawTile(texture, (left - first.tanLeft) * across, (first.tanUp - up) * along, (right - left) * across, (up - down) * along,
            (left + reach) * width, (reach - up) * height, (right - left) * width, (up - down) * height, {}, BlendStyle::Modulated, true);
        device->shiftRightEye(0, 0);
    }

    void SceneRenderer::tintEye(const Vector& strength)
    {
        // The canvas leaves out colours when it modulates.
        drawFullScreen(strength.x * 0.5f, strength.y * 0.5f, strength.z * 0.5f, 1.0f, BlendMode::Modulated);
    }

    void SceneRenderer::clearEyeDepth()
    {
        device->flushCanvas();
        device->setDepthWrite(true);
        device->clear(false, true, 1.0f);
    }

    // Damage and pickups colour the whole view: a share of it stays, and light is added.
    void SceneRenderer::drawScreenFlash(const Vector& scale, const Vector& fog)
    {
        const float cover = 1.0f - std::clamp(scale.x, 0.0f, 1.0f);
        const Vector light { std::clamp(fog.x, 0.0f, 1.0f), std::clamp(fog.y, 0.0f, 1.0f), std::clamp(fog.z, 0.0f, 1.0f) };
        if (cover > 0.001f || light.x > 0.001f || light.y > 0.001f || light.z > 0.001f) {
            drawFullScreen(light.x, light.y, light.z, cover, BlendMode::Highlight);
        }
    }

    void SceneRenderer::drawFullScreen(float red, float green, float blue, float alpha, BlendMode blend)
    {
        device->flushCanvas();
        device->setViewport(0, 0, frameWidth, frameHeight);
        device->useShader();
        device->setViewProj(orthoMatrix(static_cast<float>(frameWidth), static_cast<float>(frameHeight)));
        device->setPan(0, 0);
        device->setScale(1, 1);
        device->setTint(1, 1, 1, 1);
        device->setClipPlanes(nullptr, 0);
        device->setDepthTest(false);
        device->setCulling(false);
        device->setFlags(0);
        device->setBlend(blend);
        std::vector<GLVertex> corners(6);
        for (size_t i = 0; i < corners.size(); i++) {
            GLVertex& corner = corners[i];
            corner.x = i == 1 || i == 2 || i == 4 ? static_cast<float>(frameWidth) : 0.0f;
            corner.y = i == 2 || i == 4 || i == 5 ? static_cast<float>(frameHeight) : 0.0f;
            corner.r = red;
            corner.g = green;
            corner.b = blue;
            corner.a = alpha;
        }
        device->draw(corners, Primitive::Triangles);
        device->setBlend(BlendMode::Opaque);
    }
}
