#pragma once

#include <SDL.h>

// OpenDE uses SDL 2. These names keep the headset files apart from the version of SDL.
using SDL_Gamepad = SDL_GameController;

namespace game {
    constexpr int PadAxes = SDL_CONTROLLER_AXIS_MAX;
    constexpr int PadButtons = SDL_CONTROLLER_BUTTON_MAX;
}
