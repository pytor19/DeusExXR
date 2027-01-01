#pragma once

// PERF:skip-empty-ticks

#include "core/object.h"

// Savings in the game's update loop that leave what the game does unchanged. Settings are under
// [DeusExXR.Speed] in DeusEx.ini.
namespace dx::ticksavings {
    // The script function that an object's update would call, or nullptr when that function has no statements:
    // calling it would only set up and tear down the call. SkipEmptyTicks=0 always returns the function.
    UFunction* tickOf(UObject* object, Name name);
}
