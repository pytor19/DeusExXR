#pragma once

namespace dx {
    struct LadderHooks {
        // The view direction follows the player's hand, as in VR. Its angle then says nothing about climbing, because
        // right in front of a ladder everything that a hand can point at is below the eyes.
        bool handAims = false;
        // What VR makes of the hand and the head instead.
        bool leadsDown = false;
    };

    inline LadderHooks& ladderHooks()
    {
        static LadderHooks hooks;
        return hooks;
    }
}
