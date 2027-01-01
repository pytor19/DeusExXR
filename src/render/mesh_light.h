#pragma once

#include "engine/resources.h"
#include "render/lighting.h"

#include <cstdint>
#include <vector>

// The light on each corner of a model, kept from one frame to the next. In a headset it is worked out afresh a
// fixed number of times a second instead of in every frame, and at once when something about the light changes.
namespace dx {
    struct KeptLight {
        double time = -1;
        std::vector<Vector> lit;
        std::vector<uint8_t> done;
        std::vector<UObject*> lights;
        std::vector<Vector> colors;
        Vector ambient;
        float scaleGlow = 0;
        bool unlit = false;
    };

    struct LightSeen {
        int32_t frame = 0;
        PreparedLight prepared;
        Vector color;
        uint8_t flags = 0;
        float reach = 0;
    };

    struct LightChange {
        Vector place;
        float reachSquared = 0;
    };
}
