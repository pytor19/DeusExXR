#pragma once

#include "core/object.h"

#include <cstdint>
#include <deque>
#include <utility>

namespace dx {
    // Objects stay in the table for good. A mod with rain makes hundreds of drops a second, so the contents of
    // effects and fragments that are long gone are given back. All of a class then share the contents of the first one,
    // so that anything that still looks at one finds a destroyed actor.
    class SpentEffects {
    public:
        void add(UObject* actor);
        // Once per tick.
        void release();

    private:
        uint32_t ticks = 0;
        std::deque<std::pair<uint32_t, UObject*>> waiting;
    };
}
