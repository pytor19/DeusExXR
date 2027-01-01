// PERF:screen-clip
#include "render/screen_clip.h"

#include "render/wall_depth.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace dx {
    namespace {
        float distance(const Plane& plane, const Vector& point)
        {
            return plane.x * point.x + plane.y * point.y + plane.z * point.z + plane.w;
        }
    }

    int32_t clipPolygon(const Plane* planes, int32_t planeCount, Vector*& points, Vector*& spare, int32_t count)
    {
        for (int32_t p = 0; p < planeCount && count >= 3; p++) {
            float inside[64];
            float lowest = std::numeric_limits<float>::max();
            float highest = std::numeric_limits<float>::lowest();
            for (int32_t i = 0; i < count; i++) {
                inside[i] = distance(planes[p], points[i]);
                lowest = std::min(lowest, inside[i]);
                highest = std::max(highest, inside[i]);
            }
            if (highest < 0) {
                return 0;
            }
            if (lowest >= 0) {
                continue;
            }
            int32_t produced = 0;
            for (int32_t i = 0; i < count; i++) {
                const int32_t next = i + 1 < count ? i + 1 : 0;
                const float da = inside[i];
                const float db = inside[next];
                if (da >= 0 && produced < 63) {
                    spare[produced++] = points[i];
                }
                if ((da >= 0) != (db >= 0) && produced < 63) {
                    spare[produced++] = points[i] + (points[next] - points[i]) * (da / (da - db));
                }
            }
            std::swap(points, spare);
            count = produced;
        }
        return count;
    }

    BoxPlace placeBox(const BoundingBox& box, const Plane* planes, int32_t planeCount, const GridView& view, BoxOutline& outline)
    {
        const Vector middle = (box.min + box.max) * 0.5f;
        const Vector half = (box.max - box.min) * 0.5f;
        const auto reach = [&half](float x, float y, float z) {
            return std::abs(x) * half.x + std::abs(y) * half.y + std::abs(z) * half.z;
        };
        for (int32_t p = 0; p < planeCount; p++) {
            if (distance(planes[p], middle) + reach(planes[p].x, planes[p].y, planes[p].z) < 0) {
                return BoxPlace::Outside;
            }
        }
        const Vector& ahead = view.axes.xAxis;
        const Vector& aside = view.axes.yAxis;
        const Vector& above = view.axes.zAxis;
        const Vector delta = middle - view.eye;
        const float forward = delta.dot(ahead);
        if (forward - reach(ahead.x, ahead.y, ahead.z) < view.nearPlane) {
            return BoxPlace::AroundEye;
        }
        const float right = delta.dot(aside);
        const float up = delta.dot(above);
        float low[2] = { std::numeric_limits<float>::max(), std::numeric_limits<float>::max() };
        float high[2] = { std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest() };
        for (int32_t c = 0; c < 8; c++) {
            const float x = (c & 1) ? half.x : -half.x;
            const float y = (c & 2) ? half.y : -half.y;
            const float z = (c & 4) ? half.z : -half.z;
            const float inverse = 1.0f / (forward + x * ahead.x + y * ahead.y + z * ahead.z);
            const float gridX = (right + x * aside.x + y * aside.y + z * aside.z) * inverse;
            const float gridY = (up + x * above.x + y * above.y + z * above.z) * inverse;
            low[0] = std::min(low[0], gridX);
            high[0] = std::max(high[0], gridX);
            low[1] = std::min(low[1], gridY);
            high[1] = std::max(high[1], gridY);
        }
        outline.left = view.halfWidth + low[0] * view.scaleX;
        outline.right = view.halfWidth + high[0] * view.scaleX;
        outline.top = view.halfHeight - high[1] * view.scaleY;
        outline.bottom = view.halfHeight - low[1] * view.scaleY;
        return BoxPlace::Ahead;
    }

    bool sameEye(const Vector& before, const Vector& now, const Vector& object, bool headset)
    {
        if (!headset) {
            return before.x == now.x && before.y == now.y && before.z == now.z;
        }
        // About one degree, seen from the object.
        constexpr float share = 0.02f;
        return (now - before).sizeSquared() <= (object - now).sizeSquared() * share * share;
    }

    bool sameDetail(float before, float now, bool headset)
    {
        return before == now || (headset && before > 0 && now > 0 && std::abs(now - before) <= before * 0.05f);
    }

    void SpanBuffer::occlude(const ScreenPoint* points, int32_t count, WallDepth* depth, const WallPlane* wall)
    {
        float top = points[0].y;
        float bottom = points[0].y;
        for (int32_t i = 1; i < count; i++) {
            top = std::min(top, points[i].y);
            bottom = std::max(bottom, points[i].y);
        }
        const int32_t first = std::max(static_cast<int32_t>(std::ceil(top - 0.5f)), 0);
        const int32_t last = std::min(static_cast<int32_t>(std::ceil(bottom - 0.5f)), static_cast<int32_t>(rows.size()));
        if (first >= last) {
            return;
        }
        // Each edge marks its rows once. Looking at every edge again for each row takes much longer.
        edges.assign(static_cast<size_t>(last - first), { std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest() });
        for (int32_t i = 0, j = count - 1; i < count; j = i++) {
            const ScreenPoint& lower = points[j].y <= points[i].y ? points[j] : points[i];
            const ScreenPoint& upper = points[j].y <= points[i].y ? points[i] : points[j];
            const int32_t from = std::max(static_cast<int32_t>(std::ceil(lower.y - 0.5f)), first);
            const int32_t to = std::min(static_cast<int32_t>(std::ceil(upper.y - 0.5f)), last);
            if (from >= to) {
                continue;
            }
            const float slope = (upper.x - lower.x) / (upper.y - lower.y);
            for (int32_t y = from; y < to; y++) {
                const float x = lower.x + (static_cast<float>(y) + 0.5f - lower.y) * slope;
                Edge& edge = edges[static_cast<size_t>(y - first)];
                edge.left = std::min(edge.left, x);
                edge.right = std::max(edge.right, x);
            }
        }
        for (int32_t y = first; y < last; y++) {
            const Edge& edge = edges[static_cast<size_t>(y - first)];
            if (edge.left > edge.right || rows[static_cast<size_t>(y)].empty()) {
                continue;
            }
            const int32_t x0 = std::max(static_cast<int32_t>(std::ceil(edge.left - 0.5f)), 0);
            const int32_t x1 = std::min(static_cast<int32_t>(std::ceil(edge.right - 0.5f)), columns);
            if (x0 < x1) {
                if (depth) {
                    for (const Interval& gap : rows[static_cast<size_t>(y)]) {
                        if (gap.x0 >= x1) {
                            break;
                        }
                        if (gap.x1 > x0) {
                            depth->cover(y, std::max(gap.x0, x0), std::min(gap.x1, x1), *wall);
                        }
                    }
                }
                cover(y, x0, x1);
            }
        }
    }
}
