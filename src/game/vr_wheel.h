#pragma once

// Frames the current choice on the two wheels: the item in the hand, and the augmentation that the trigger switches.
namespace game::vrwheel {
    void prepare();
    // The augmentation's place on its wheel, or -1 for none.
    void select(int augmentation);
}
