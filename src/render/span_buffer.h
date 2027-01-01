#pragma once

#include <cstdint>
#include <vector>

namespace dx {
    struct ScreenSpan {
        int32_t y = 0;
        int32_t x0 = 0;
        int32_t x1 = 0;
    };

    struct ScreenPoint {
        float x = 0;
        float y = 0;
    };

    class WallDepth;
    struct WallPlane;

    class SpanBuffer {
    public:
        void reset(int32_t width, int32_t height);
        void reset(int32_t width, int32_t height, const std::vector<ScreenSpan>& open);
        bool full() const;
        bool rectVisible(int32_t x0, int32_t y0, int32_t x1, int32_t y1) const;
        bool polygonVisible(const ScreenPoint* points, int32_t count, std::vector<ScreenSpan>* visible) const;
        // PERF:wall-depth
        void occlude(const ScreenPoint* points, int32_t count, WallDepth* depth = nullptr, const WallPlane* wall = nullptr);

    private:
        struct Interval {
            int32_t x0 = 0;
            int32_t x1 = 0;
        };

        void cover(int32_t y, int32_t x0, int32_t x1);

        std::vector<std::vector<Interval>> rows;
        int32_t columns = 0;
        struct Edge {
            float left;
            float right;
        };

        std::vector<Edge> edges;
        int32_t openRows = 0;
    };
}
