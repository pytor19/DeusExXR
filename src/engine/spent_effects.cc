#include "engine/spent_effects.h"

#include "core/name.h"
#include "core/vm.h"

#include <unordered_map>

namespace dx {
    constexpr uint32_t SpentTicks = 720;

    void SpentEffects::add(UObject* actor)
    {
        static const Name effects("Effects");
        static const Name fragments("Fragment");
        if (actor->isA(effects) || actor->isA(fragments)) {
            waiting.emplace_back(ticks, actor);
        }
    }

    void SpentEffects::release()
    {
        static std::unordered_map<const UClass*, uint8_t*> shared;
        ticks++;
        while (!waiting.empty() && ticks - waiting.front().first > SpentTicks) {
            UObject* actor = waiting.front().second;
            waiting.pop_front();
            uint8_t*& contents = shared[actor->cls];
            if (!contents) {
                contents = actor->data;
            } else if (actor->data != contents) {
                actor->cls->destroyValue(actor->data);
                delete[] actor->data;
                actor->data = contents;
            }
            actor->stateFrame.reset();
        }
    }
}
