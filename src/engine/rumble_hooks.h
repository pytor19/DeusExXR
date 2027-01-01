#pragma once

#include <functional>
#include <string_view>

namespace dx {
    class UObject;

    struct RumbleHooks {
        std::function<void(UObject* player, float impactSpeedZ)> onPlayerLanded;
        std::function<void(std::string_view soundName, float distance, float radius, bool fromPlayerOrOwned)> onHearSound;
        // Takes over the shake of the view when something heavy walks nearby. The strength goes up to 1.
        std::function<void(float strength)> onHeavyStep;
    };

    inline RumbleHooks& rumbleHooks()
    {
        static RumbleHooks hooks;
        return hooks;
    }
}
