#pragma once

namespace dx {
    struct LadderHooks {
        // The view direction follows the player's hand, as in VR. Its angle then only decides between up and down.
        bool handAims = false;
    };

    inline LadderHooks& ladderHooks()
    {
        static LadderHooks hooks;
        return hooks;
    }
}
