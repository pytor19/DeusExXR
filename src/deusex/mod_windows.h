#pragma once

#include "core/object.h"

#include <string>

namespace dx::additions {
    // Lets DXController build on the main window and the console of the mod that is played, instead of replacing them.
    // Call it before DXController loads. False when the mod's main window is too different for that.
    bool buildOnMod();
    // What DXController gets when it asks for this member of the game's own main window or console. Null for no change.
    UObject* fromMod(Name asking, Name package, const std::string& group, Name object, Name type);
}
