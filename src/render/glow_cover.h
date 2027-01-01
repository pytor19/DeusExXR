#pragma once

#include "core/math.h"

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace dx {
    class UObject;
    class UTexture;
    class World;

    // The game only stops a lamp's glow at the trunk of a tree. In VR it also matters which leaves are in front of it.
    class GlowCover {
    public:
        // How much of a lamp can be seen past the trees, from 0 to 1.
        float seen(const World& world, const void* level, const Vector& eye, const Vector& lamp);

    private:
        struct Mask {
            uint32_t width = 0;
            uint32_t height = 0;
            std::vector<bool> solid;
        };
        struct Leaf {
            Vector corner;
            Vector side[2];
            float u[3] = {};
            float v[3] = {};
            const Mask* mask = nullptr;
        };
        struct Tree {
            Vector middle;
            float radius = 0;
            std::vector<Leaf> leaves;
        };

        void collect(const World& world);
        void addTree(UObject* actor);
        const Mask* maskOf(const UTexture* texture);
        static bool hides(const Tree& tree, const Vector& eye, const Vector& way);

        const void* collectedLevel = nullptr;
        float collectedTime = 0;
        std::vector<Tree> trees;
        std::unordered_map<const UTexture*, std::unique_ptr<Mask>> masks;
    };
}
