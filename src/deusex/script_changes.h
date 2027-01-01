#pragma once

#include "core/object.h"

#include <span>

namespace dx::additions {
    struct Function {
        const char* owner;
        const char* name;
        const char* parameters;
        NativeFunction native;
        bool command = false;
    };

    // The functions that DXController calls and the game does not have.
    std::span<const Function> newFunctions();
    void registerChanges();
    // Makes the game's own functions follow a game controller. Does nothing when DeusEx.u is already changed for DXController.
    void applyChanges();
}
