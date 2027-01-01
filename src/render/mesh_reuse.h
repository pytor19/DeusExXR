#pragma once

#include "engine/resources.h"

#include <cstdint>
#include <vector>

// What a model's finished triangles were built from, in values that are cheap to read again. While none of them
// changed, the triangles are reused before any lights or textures are looked up.
namespace dx {
    struct MeshReuse {
        int32_t frame = -16;
        bool plain = false;
        std::vector<UTexture*> skins;
        Vector lightPlace;
        Vector zoneLight;
        uint8_t style = 0;
        uint8_t glow = 0;
        uint8_t lightFlags = 0;
        bool unlit = false;
        float scaleGlow = 0;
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
