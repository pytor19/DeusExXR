#pragma once

#include "game/sdl.h"

#include <array>
#include <cstdint>
#include <functional>

namespace game {
    // Passes a game controller on to the game: buttons as keys, sticks and triggers as axes.
    class Gamepad {
    public:
        std::function<void(uint8_t key, bool pressed)> onKey;
        std::function<void(uint8_t key, float value)> onAxis;
        // A direction that is held down in a menu.
        std::function<void(uint8_t key)> onRepeat;
        // True for a button that does something else. The game does not get it then.
        std::function<bool(uint8_t key, bool pressed)> taken;

        ~Gamepad();
        void openFirst();
        void handleEvent(const SDL_Event& event);
        // Returns whether the player uses it.
        bool poll(float delta, bool inMenu);

        SDL_GameController* device = nullptr;

    private:
        void open(SDL_GameController* opened);
        void release();
        void button(size_t index, bool down);
        void axis(size_t index, uint8_t key, float value);
        void steerMenu(float delta, bool inMenu, float x, float y);

        uint32_t held = 0;
        std::array<float, 6> axes {};
        uint8_t stickKey = 0;
        uint8_t repeatKey = 0;
        float repeatIn = 0;
    };
}
