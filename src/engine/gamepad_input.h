#pragma once

#include <cstdint>
#include <optional>
#include <string>

// What the game's console needs to know about game controllers.
namespace dx::console {
    enum class StickCurveType : uint8_t {
        Linear = 0,
        Power = 1,
        Expo = 2,
        Sigmoid = 3,
    };

    struct StickCurve {
        StickCurveType type = StickCurveType::Linear;
        float power = 2.0f;
        float expo = 0.6f;
        float sigSteepness = 6.0f;
        float sigMidpoint = 0.6f;
        float sigStrength = 0.6f;
    };

    struct GamepadSettings {
        int leftDeadzone = 3500;
        int rightDeadzone = 3500;
        int triggerThreshold = 30;
        StickCurve leftCurve { StickCurveType::Power, 2.0f, 0.60f, 6.0f, 0.60f, 0.60f };
        StickCurve rightCurve { StickCurveType::Sigmoid, 2.0f, 0.60f, 8.0f, 0.70f, 0.90f };
        float rightScale = 0.4f;
        bool invertLookY = false;
    };

    // Uses DXController's console and menus when that package is there. Call it right after the game's own packages are loaded.
    void startDxController();
    void reloadGamepadSettings();
    const GamepadSettings& gamepadSettings();
    void shapeStick(int rawX, int rawY, int deadzone, const StickCurve& curve, float scale, float& outX, float& outY);
    float shapeTrigger(int raw, int threshold255);
    void setGamepadRawMags(float leftMag, float rightMag);
    void setGamepadInfo(const std::string& info);
    // The commands that DXController's settings page uses. Returns nothing for any other command.
    std::optional<std::string> gamepadCommand(const std::string& word, const std::string& rest);
    // What a button or stick does while the player has not chosen anything else. Null for other keys.
    const char* gamepadBinding(uint8_t key);
}
