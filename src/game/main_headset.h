#pragma once

#include "game/rumble.h"

namespace dx {
    class World;
}

namespace game {
    void dropHeld(dx::World* world, bool softly);
    void attachRumble(RumbleEngine& rumble);
}
