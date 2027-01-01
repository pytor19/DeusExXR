// PERF:eye-walls
// Which walls an eye of a headset can see. This is OpenDE's SceneRenderer::occludeView with a coarser grid, a span
// buffer for each eye and the depth of the walls kept for the model check. scene_renderer.cc hands views of a
// headset over in one line and keeps OpenDE's own function for the flat picture.
#include "render/scene_renderer.h"

#include "engine/bsp.h"
#include "render/screen_clip.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace dx {
    using namespace bsp;
    namespace {
        // As in scene_renderer.cc.
        constexpr float sceneNearPlane = 4.0f;
        constexpr uint32_t PF_Translucent = 0x00000004;
        constexpr uint32_t PF_Modulated = 0x00000040;
        constexpr uint32_t PF_Mirrored = 0x08000000;
        constexpr int32_t MaxFrameRecursion = 4;
    }

    void SceneRenderer::occludeEye(View& view, const std::vector<ScreenSpan>* open, const std::vector<ScreenSpan>* openRight)
    {
        if (!view.sides.empty()) {
            occludeSides(view, open, openRight);
            return;
        }
        SpanBuffer& sideSpans = view.rightSide ? rightSpans : spans;
        std::vector<ScreenSpan>& sideScratch = view.rightSide ? rightScratchSpans : scratchSpans;
        std::shared_ptr<ViewVisibility> visibility = freshVisibility();
        view.visibility = visibility;
        UModel* model = levelData.model;
        if (!model || model->nodes.empty()) {
            return;
        }
#ifdef __ANDROID__
        constexpr int step = 4; // headset pictures have so many lines that a coarser grid finds the same
#else
        constexpr int step = 1;
#endif
        const int gridWidth = std::max(viewportWidth / step, 1);
        const int gridHeight = std::max(viewportHeight / step, 1);
        if (open) {
            sideSpans.reset(gridWidth, gridHeight, *open);
        } else {
            sideSpans.reset(gridWidth, gridHeight);
        }
        const Vector& eye = view.location;
        const Coords& axes = view.axes;
        float halfWidth = static_cast<float>(gridWidth) * 0.5f;
        float halfHeight = static_cast<float>(gridHeight) * 0.5f;
        float scaleX = halfWidth / view.tanHalfWidth;
        float scaleY = halfHeight / view.tanHalfHeight;
        float guardWidth = view.tanHalfWidth * 1.02f;
        float guardHeight = view.tanHalfHeight * 1.02f;
        std::array<Plane, 13> planes;
        int32_t planeCount = 0;
        auto addPlane = [&](const Vector& normal, const Vector& point) {
            planes[static_cast<size_t>(planeCount++)] = { normal.x, normal.y, normal.z, -normal.dot(point) };
        };
        addPlane(axes.xAxis, eye + axes.xAxis * sceneNearPlane);
        addPlane(axes.xAxis * guardWidth - axes.yAxis, eye);
        addPlane(axes.xAxis * guardWidth + axes.yAxis, eye);
        addPlane(axes.xAxis * guardHeight - axes.zAxis, eye);
        addPlane(axes.xAxis * guardHeight + axes.zAxis, eye);
        for (int32_t i = 0; i < view.clipCount; i++) {
            planes[static_cast<size_t>(planeCount++)] = view.clipPlanes[static_cast<size_t>(i)];
        }
        auto project = [&](const Vector& point) {
            Vector delta = point - eye;
            float forward = delta.dot(axes.xAxis);
            return ScreenPoint { halfWidth + delta.dot(axes.yAxis) / forward * scaleX, halfHeight - delta.dot(axes.zAxis) / forward * scaleY };
        };
        const GridView grid { eye, axes, halfWidth, halfHeight, scaleX, scaleY, sceneNearPlane };
        WallDepth* depth = eyeView && view.recursion == 0 && !open ? &wallDepth[view.rightSide ? 1 : 0] : nullptr;
        if (depth) {
            depth->reset(grid, gridWidth, gridHeight, step);
        }
        std::vector<WallPlane> pendingWalls;
        auto boxVisible = [&](const BoundingBox& box) {
            BoxOutline outline;
            const BoxPlace place = placeBox(box, planes.data(), planeCount, grid, outline);
            if (place != BoxPlace::Ahead) {
                return place == BoxPlace::AroundEye && sideSpans.rectVisible(0, 0, gridWidth, gridHeight);
            }
            auto& [left, right, top, bottom] = outline;
            left = std::clamp(left, -1.0f, static_cast<float>(gridWidth) + 1.0f);
            right = std::clamp(right, -1.0f, static_cast<float>(gridWidth) + 1.0f);
            top = std::clamp(top, -1.0f, static_cast<float>(gridHeight) + 1.0f);
            bottom = std::clamp(bottom, -1.0f, static_cast<float>(gridHeight) + 1.0f);
            return sideSpans.rectVisible(static_cast<int32_t>(std::floor(left)) - 1, static_cast<int32_t>(std::floor(top)) - 1, static_cast<int32_t>(std::ceil(right)) + 1, static_cast<int32_t>(std::ceil(bottom)) + 1);
        };
        bool mirrorsActive = view.recursion < MaxFrameRecursion - 1;
        const std::vector<BspNode>& nodes = model->nodes;
        int32_t sequence = 0;
        Vector clipA[64];
        Vector clipB[64];
        ScreenPoint screen[64];
        std::vector<ScreenPoint> pendingPoints;
        std::vector<int32_t> pendingCounts;
        auto processPolygon = [&](int32_t index) {
            const BspNode& node = nodes[static_cast<size_t>(index)];
            if (node.numVertices < 3 || node.surf < 0 || static_cast<size_t>(node.surf) >= levelData.surfFlags.size()) {
                return;
            }
            uint32_t flags = levelData.surfFlags[static_cast<size_t>(node.surf)];
            float side = node.plane.x * eye.x + node.plane.y * eye.y + node.plane.z * eye.z - node.plane.w;
            bool twoSided = (flags & (PF_TwoSided | PF_Portal)) != 0;
            if (side < -1.0f && !twoSided) {
                return;
            }
            bool drawn = false;
            for (int32_t e = levelData.nodeEmitStart[static_cast<size_t>(index)]; e < levelData.nodeEmitStart[static_cast<size_t>(index) + 1]; e++) {
                if (view.zoneMask & (1ull << (levelData.batches[static_cast<size_t>(levelData.nodeEmits[static_cast<size_t>(e)].batch)].zone & 63))) {
                    drawn = true;
                    break;
                }
            }
            if (!drawn) {
                return;
            }
            Vector* input = clipA;
            Vector* output = clipB;
            int32_t count = std::min<int32_t>(node.numVertices, 32);
            for (int32_t i = 0; i < count; i++) {
                input[i] = model->points[static_cast<size_t>(model->verts[static_cast<size_t>(node.vertPool + i)].vertex)];
            }
            count = clipPolygon(planes.data(), planeCount, input, output, count);
            if (count < 3) {
                return;
            }
            for (int32_t i = 0; i < count; i++) {
                screen[i] = project(input[i]);
            }
            int32_t mirror = mirrorsActive && (flags & PF_Mirrored) ? levelData.nodeMirror[static_cast<size_t>(index)] : -1;
            bool backdrop = (flags & PF_FakeBackdrop) && levelData.hasBackdrop;
            sideScratch.clear();
            if (!sideSpans.polygonVisible(screen, count, (mirror >= 0 || backdrop) ? &sideScratch : nullptr)) {
                return;
            }
            visibility->nodes.push_back(index);
            visibility->nodeSequence.push_back(sequence++);
            if (mirror >= 0) {
                std::vector<ScreenSpan>& target = visibility->mirrorSpans[static_cast<size_t>(mirror)];
                target.insert(target.end(), sideScratch.begin(), sideScratch.end());
            } else if (backdrop) {
                visibility->backdropSpans.insert(visibility->backdropSpans.end(), sideScratch.begin(), sideScratch.end());
            }
            bool occluder = mirror >= 0 || backdrop || !(flags & (PF_Masked | PF_Translucent | PF_Modulated | PF_Invisible | PF_Portal));
            if (occluder && (side > 0 || twoSided)) {
                pendingCounts.push_back(count);
                pendingWalls.push_back(mirror >= 0 || backdrop ? WallPlane {} : wallPlane(node.plane, grid));
                pendingPoints.insert(pendingPoints.end(), screen, screen + count);
            }
        };
        auto visitLeaf = [&](int32_t leaf) {
            if (leaf >= 0 && static_cast<size_t>(leaf) < model->leaves.size()) {
                visibility->leaves.emplace_back(leaf, sequence);
            }
            sequence++;
        };
        std::vector<std::pair<int32_t, int32_t>> stack;
        stack.emplace_back(0, 0);
        while (!stack.empty() && !sideSpans.full()) {
            auto [index, stage] = stack.back();
            stack.pop_back();
            const BspNode& node = nodes[static_cast<size_t>(index)];
            bool front = node.plane.x * eye.x + node.plane.y * eye.y + node.plane.z * eye.z - node.plane.w > 0;
            if (stage == 0) {
                bool zoneHidden = view.zoneMask != ~0ull && node.zoneMask && !(node.zoneMask & view.zoneMask);
                if (zoneHidden || (node.renderBound >= 0 && static_cast<size_t>(node.renderBound) < model->nodeBounds.size() && model->nodeBounds[static_cast<size_t>(node.renderBound)].valid && !boxVisible(model->nodeBounds[static_cast<size_t>(node.renderBound)]))) {
                    visibility->culled.emplace_back(index, sequence++);
                    continue;
                }
                stack.emplace_back(index, 1);
                int32_t nearChild = front ? node.front : node.back;
                if (nearChild > 0) {
                    stack.emplace_back(nearChild, 0);
                } else {
                    visitLeaf(node.leaf[front ? 1 : 0]);
                }
                continue;
            }
            pendingPoints.clear();
            pendingCounts.clear();
            pendingWalls.clear();
            for (int32_t plane = index; plane >= 0 && static_cast<size_t>(plane) < nodes.size();) {
                processPolygon(plane);
                int32_t next = nodes[static_cast<size_t>(plane)].iPlane;
                if (next == plane) {
                    break;
                }
                plane = next;
            }
            size_t offset = 0;
            for (size_t wall = 0; wall < pendingCounts.size(); wall++) {
                const int32_t count = pendingCounts[wall];
                sideSpans.occlude(pendingPoints.data() + offset, count, depth, &pendingWalls[wall]);
                offset += static_cast<size_t>(count);
            }
            int32_t farChild = front ? node.back : node.front;
            if (farChild > 0) {
                stack.emplace_back(farChild, 0);
            } else {
                visitLeaf(node.leaf[front ? 0 : 1]);
            }
        }
        visibility->endSequence = sequence;
    }
}
