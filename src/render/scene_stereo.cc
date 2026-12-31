// Draws both eyes of a headset in one pass. The scene is gathered once, for a view from the middle of the head, and
// the graphics card draws every triangle into both pictures. What each eye can see is still worked out for that eye.

#include "render/gl_math.h"
#include "render/scene_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace dx {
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
            occludeView(side, &side == &view.sides[0] ? left : right);
        }
        view.spanWidth = view.sides[0].spanWidth;
        view.spanHeight = view.sides[0].spanHeight;
        view.visibility = mergeSides(view);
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
        static thread_local std::vector<uint8_t> skipped;
        skipped.resize(std::max(skipped.size(), model->nodes.size()), 0);
        for (size_t i = 0; i < 2; i++) {
            for (const auto& [node, sequence] : seen[i]->culled) {
                skipped[static_cast<size_t>(node)] |= static_cast<uint8_t>(1u << i);
            }
        }
        const auto hiddenFrom = [&](int32_t node, size_t eye) {
            for (; node >= 0; node = levelData.nodeParent[static_cast<size_t>(node)]) {
                if (skipped[static_cast<size_t>(node)] & (1u << eye)) {
                    return true;
                }
            }
            return false;
        };

        static thread_local std::array<std::vector<Item>, 2> items;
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
        static thread_local std::array<std::vector<int32_t>, 3> places;
        const auto placeOf = [&](const Item& item) -> int32_t& { return places[static_cast<size_t>(item.kind)][static_cast<size_t>(item.id)]; };
        for (size_t kind = 0; kind < 3; kind++) {
            places[kind].resize(std::max(places[kind].size(), kind == KIND_Leaf ? model->leaves.size() : model->nodes.size()), -1);
        }
        for (size_t i = 0; i < items[0].size(); i++) {
            placeOf(items[0][i]) = static_cast<int32_t>(i);
        }
        static thread_local std::vector<int32_t> partner;
        static thread_local std::vector<std::pair<int32_t, size_t>> extra;
        partner.assign(items[0].size(), -1);
        extra.clear();
        int32_t last = -1;
        for (size_t i = 0; i < items[1].size(); i++) {
            const int32_t place = placeOf(items[1][i]);
            if (place >= 0) {
                partner[static_cast<size_t>(place)] = items[1][i].sequence;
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
        std::array<std::vector<int32_t>, 2> after;
        for (size_t i = 0; i < 2; i++) {
            after[i].assign(static_cast<size_t>(seen[i]->endSequence) + 1, 0);
        }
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
        const auto note = [&](size_t eye, int32_t sequence) {
            after[eye][static_cast<size_t>(sequence) + 1] = count;
        };
        size_t nextExtra = 0;
        const auto addExtra = [&](int32_t place) {
            for (; nextExtra < extra.size() && extra[nextExtra].first == place; nextExtra++) {
                const Item& item = items[1][extra[nextExtra].second];
                add(item);
                note(1, item.sequence);
            }
        };
        addExtra(-1);
        for (size_t i = 0; i < items[0].size(); i++) {
            add(items[0][i]);
            note(0, items[0][i].sequence);
            if (partner[i] >= 0) {
                note(1, partner[i]);
            }
            addExtra(static_cast<int32_t>(i));
        }
        merged->endSequence = count;
        // For a moment in one eye's order: the moment in the shared order when all of it has come.
        for (size_t i = 0; i < 2; i++) {
            for (size_t at = 1; at < after[i].size(); at++) {
                after[i][at] = std::max(after[i][at], after[i][at - 1]);
            }
            view.sides[i].mergedOrder = std::move(after[i]);
        }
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
}
