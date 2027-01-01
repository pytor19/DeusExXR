#pragma once

#include "core/math.h"

#include <functional>

namespace dx {
    class UClass;
    class UObject;

    struct SpawnHooks {
        // Called before a script creates an actor. May move it. Returning false leaves it out.
        std::function<bool(UObject* spawner, UClass* cls, Vector& location, Rotator& rotation)> place;
    };

    inline SpawnHooks& spawnHooks()
    {
        static SpawnHooks hooks;
        return hooks;
    }
}
