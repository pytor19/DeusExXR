#include "game/gamepad.h"

#include "engine/gamepad_input.h"
#include "engine/input.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace game {
    namespace {
        struct Button {
            SDL_GameControllerButton button;
            uint8_t key;
        };

        constexpr std::array Buttons {
            Button { SDL_CONTROLLER_BUTTON_A, dx::IK_Joy1 },
            Button { SDL_CONTROLLER_BUTTON_B, dx::IK_Joy2 },
            Button { SDL_CONTROLLER_BUTTON_X, dx::IK_Joy3 },
            Button { SDL_CONTROLLER_BUTTON_Y, dx::IK_Joy4 },
            Button { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, dx::IK_Joy5 },
            Button { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, dx::IK_Joy6 },
            Button { SDL_CONTROLLER_BUTTON_BACK, dx::IK_Joy7 },
            Button { SDL_CONTROLLER_BUTTON_START, dx::IK_Joy8 },
            Button { SDL_CONTROLLER_BUTTON_LEFTSTICK, dx::IK_Joy9 },
            Button { SDL_CONTROLLER_BUTTON_RIGHTSTICK, dx::IK_Joy10 },
            Button { SDL_CONTROLLER_BUTTON_PADDLE1, dx::IK_Joy11 },
            Button { SDL_CONTROLLER_BUTTON_PADDLE2, dx::IK_Joy12 },
            Button { SDL_CONTROLLER_BUTTON_PADDLE3, dx::IK_Joy13 },
            Button { SDL_CONTROLLER_BUTTON_PADDLE4, dx::IK_Joy14 },
            Button { SDL_CONTROLLER_BUTTON_MISC1, dx::IK_Joy15 },
            Button { SDL_CONTROLLER_BUTTON_TOUCHPAD, dx::IK_Joy16 },
            Button { SDL_CONTROLLER_BUTTON_DPAD_UP, dx::IK_JoyPovUp },
            Button { SDL_CONTROLLER_BUTTON_DPAD_DOWN, dx::IK_JoyPovDown },
            Button { SDL_CONTROLLER_BUTTON_DPAD_LEFT, dx::IK_JoyPovLeft },
            Button { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, dx::IK_JoyPovRight },
        };

        constexpr int Full = 32767;

        // The name that DXController shows its button pictures for.
        const char* kindOf(SDL_GameController* device)
        {
            static constexpr std::pair<SDL_GameControllerType, const char*> kinds[] = {
                { SDL_CONTROLLER_TYPE_XBOXONE, "XboxOne" },
                { SDL_CONTROLLER_TYPE_XBOX360, "Xbox360" },
                { SDL_CONTROLLER_TYPE_PS4, "PS4" },
                { SDL_CONTROLLER_TYPE_PS5, "PS5" },
                { SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO, "SwitchPro" },
            };
            if (!device) {
                return "None";
            }
            for (const auto& [type, name] : kinds) {
                if (SDL_GameControllerGetType(device) == type) {
                    return name;
                }
            }
            return "Unknown";
        }
    }

    Gamepad::~Gamepad()
    {
        if (device) {
            SDL_GameControllerClose(device);
        }
    }

    void Gamepad::open(SDL_GameController* opened)
    {
        release();
        if (device) {
            SDL_GameControllerClose(device);
        }
        device = opened;
        dx::console::setGamepadInfo(kindOf(device));
    }

    void Gamepad::openFirst()
    {
        for (int i = 0; !device && i < SDL_NumJoysticks(); i++) {
            // The Quest's own controllers report as game controllers as well.
            constexpr Uint16 meta = 0x2833;
            if (SDL_IsGameController(i) && SDL_JoystickGetDeviceVendor(i) != meta) {
                open(SDL_GameControllerOpen(i));
                SDL_Log("game controller: %s", device ? SDL_GameControllerName(device) : SDL_GetError());
            }
        }
    }

    void Gamepad::handleEvent(const SDL_Event& event)
    {
        const SDL_JoystickID current = device ? SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(device)) : -1;
        if (event.type == SDL_CONTROLLERDEVICEADDED) {
            openFirst();
        } else if (event.type == SDL_CONTROLLERDEVICEREMOVED && device && event.cdevice.which == current) {
            open(nullptr);
            openFirst();
        }
    }

    void Gamepad::button(size_t index, bool down)
    {
        const uint8_t key = Buttons[index].key;
        if (!taken(key, down)) {
            onKey(key, down);
        }
    }

    // The middle of a stick is told once, so that nothing keeps moving.
    void Gamepad::axis(size_t index, uint8_t key, float value)
    {
        if (value != 0.0f || axes[index] != 0.0f) {
            onAxis(key, value);
            axes[index] = value;
        }
    }

    void Gamepad::release()
    {
        for (size_t i = 0; i < Buttons.size(); i++) {
            if (held >> i & 1u) {
                button(i, false);
            }
        }
        held = 0;
        steerMenu(0, false, 0, 0);
        constexpr std::array<uint8_t, 6> keys { dx::IK_JoyX, dx::IK_JoyY, dx::IK_JoyU, dx::IK_JoyV, dx::IK_JoyZ, dx::IK_JoyR };
        for (size_t i = 0; i < keys.size(); i++) {
            axis(i, keys[i], 0.0f);
        }
        dx::console::setGamepadRawMags(0, 0);
    }

    // The left stick works like the directional pad in menus, and both repeat while they are held.
    void Gamepad::steerMenu(float delta, bool inMenu, float x, float y)
    {
        constexpr float pushed = 500.0f;
        uint8_t stick = dx::IK_None;
        uint8_t pad = dx::IK_None;
        if (inMenu) {
            for (size_t i = Buttons.size() - 4; i < Buttons.size(); i++) {
                if (held >> i & 1u) {
                    pad = Buttons[i].key;
                    break;
                }
            }
            if (pad == dx::IK_None && std::hypot(x, y) > pushed) {
                if (std::fabs(y) >= std::fabs(x)) {
                    stick = y > 0 ? dx::IK_JoyPovUp : dx::IK_JoyPovDown;
                } else {
                    stick = x > 0 ? dx::IK_JoyPovRight : dx::IK_JoyPovLeft;
                }
            }
        }
        if (stick != stickKey) {
            if (stickKey != dx::IK_None) {
                onKey(stickKey, false);
            }
            if (stick != dx::IK_None) {
                onKey(stick, true);
            }
            stickKey = stick;
        }
        const uint8_t active = pad != dx::IK_None ? pad : stick;
        if (active != repeatKey) {
            constexpr float first = 0.40f;
            repeatKey = active;
            repeatIn = first;
            return;
        }
        repeatIn -= delta;
        if (active != dx::IK_None && repeatIn <= 0.0f) {
            constexpr float next = 0.09f;
            repeatIn = next;
            onRepeat(active);
        }
    }

    bool Gamepad::poll(float delta, bool inMenu)
    {
        if (!device) {
            return false;
        }
        uint32_t now = 0;
        for (size_t i = 0; i < Buttons.size(); i++) {
            now |= SDL_GameControllerGetButton(device, Buttons[i].button) ? 1u << i : 0u;
        }
        const uint32_t before = std::exchange(held, now);
        for (size_t i = 0; i < Buttons.size(); i++) {
            if ((before ^ now) >> i & 1u) {
                button(i, now >> i & 1u);
            }
        }

        auto read = [this](SDL_GameControllerAxis which) {
            return std::clamp(static_cast<int>(SDL_GameControllerGetAxis(device, which)), -Full, Full);
        };
        const int leftX = read(SDL_CONTROLLER_AXIS_LEFTX);
        const int leftY = -read(SDL_CONTROLLER_AXIS_LEFTY);
        const int rightX = read(SDL_CONTROLLER_AXIS_RIGHTX);
        const int rightY = -read(SDL_CONTROLLER_AXIS_RIGHTY);
        auto pushed = [](int x, int y) {
            return std::hypot(static_cast<float>(x), static_cast<float>(y)) / static_cast<float>(Full);
        };
        dx::console::setGamepadRawMags(pushed(leftX, leftY), pushed(rightX, rightY));

        const dx::console::GamepadSettings& settings = dx::console::gamepadSettings();
        float walkX = 0;
        float walkY = 0;
        float lookX = 0;
        float lookY = 0;
        dx::console::shapeStick(leftX, leftY, settings.leftDeadzone, settings.leftCurve, 1.0f, walkX, walkY);
        dx::console::shapeStick(rightX, settings.invertLookY ? -rightY : rightY, settings.rightDeadzone, settings.rightCurve, settings.rightScale, lookX, lookY);
        const float leftTrigger = dx::console::shapeTrigger(read(SDL_CONTROLLER_AXIS_TRIGGERLEFT), settings.triggerThreshold);
        const float rightTrigger = dx::console::shapeTrigger(read(SDL_CONTROLLER_AXIS_TRIGGERRIGHT), settings.triggerThreshold);
        axis(0, dx::IK_JoyX, walkX);
        axis(1, dx::IK_JoyY, walkY);
        axis(2, dx::IK_JoyU, lookX);
        axis(3, dx::IK_JoyV, lookY);
        axis(4, dx::IK_JoyZ, leftTrigger);
        axis(5, dx::IK_JoyR, rightTrigger);
        steerMenu(delta, inMenu, walkX, walkY);
        return now != 0 || std::any_of(axes.begin(), axes.end(), [](float value) { return value != 0.0f; });
    }
}
