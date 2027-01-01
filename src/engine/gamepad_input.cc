#include "engine/gamepad_input.h"

#include "core/config.h"
#include "core/objects.h"
#include "engine/input.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace dx::console {
    namespace {
        struct Gamepad {
            GamepadSettings settings;
            // How far the sticks are pushed, for the picture on the settings page.
            float left = 0;
            float right = 0;
            std::string kind = "None";
        };

        Gamepad& current()
        {
            static Gamepad instance;
            return instance;
        }

        std::string firstToken(const std::string& text, std::string& rest)
        {
            const size_t end = text.find(' ');
            rest = end == std::string::npos ? std::string() : text.substr(end + 1);
            return text.substr(0, end);
        }

        struct JoyDefault {
            uint8_t code;
            const char* command;
        };

        StickCurveType parseCurveType(const std::string& token, StickCurveType fallback)
        {
            if (iequals(token, "Linear")) {
                return StickCurveType::Linear;
            }
            if (iequals(token, "Power")) {
                return StickCurveType::Power;
            }
            if (iequals(token, "Expo")) {
                return StickCurveType::Expo;
            }
            if (iequals(token, "Sigmoid")) {
                return StickCurveType::Sigmoid;
            }
            return fallback;
        }

        float shapeNormalized(float u, int dz, const StickCurve& curve, float scale)
        {
            float clampedU = std::clamp(u, 0.0f, 1.0f);
            int clampedDz = std::clamp(dz, 0, 32766);
            float cdz = static_cast<float>(clampedDz) / 32767.0f;
            if (clampedU <= cdz) {
                return 0.0f;
            }
            float r = (clampedU - cdz) / (1.0f - cdz);
            float shaped = r;
            switch (curve.type) {
            case StickCurveType::Power:
                shaped = std::pow(r, curve.power);
                break;
            case StickCurveType::Expo: {
                float e = curve.expo;
                shaped = (1.0f - e) * r + e * r * r * r;
                break;
            }
            case StickCurveType::Sigmoid: {
                float k = curve.sigSteepness;
                float c = curve.sigMidpoint;
                float w = curve.sigStrength;
                float lo = 1.0f / (1.0f + std::exp(k * c));
                float hi = 1.0f / (1.0f + std::exp(-k * (1.0f - c)));
                float s = (1.0f / (1.0f + std::exp(-k * (r - c))) - lo) / (hi - lo);
                shaped = (1.0f - w) * r + w * s;
                break;
            }
            case StickCurveType::Linear:
            default:
                shaped = r;
                break;
            }
            return shaped * scale;
        }
    }

    void startDxController()
    {
        if (!objects::loadPackage(Name("DXController"))) {
            return;
        }
        config::system().set("Engine.Engine", "Console", "DXController.ControllerConsole");
        config::system().set("Engine.Engine", "Root", "DXController.ControllerRootWindow");
        constexpr const char* settingsSection = "DXController.ControllerSettings";
        const bool corrupted =
            config::system().get(settingsSection, "StickCurveLeft").value_or("").empty() ||
            config::system().get(settingsSection, "StickCurveRight").value_or("").empty() ||
            std::atof(config::system().get(settingsSection, "StickScaleRight").value_or("0").c_str()) <= 0.05 ||
            std::atof(config::system().get(settingsSection, "StickCurvePowerLeft").value_or("0").c_str()) <= 0.05;
        auto seedSystem = [corrupted](const char* section, const char* key, const char* value) {
            auto current = config::system().get(section, key);
            if (!current.has_value() || current->empty() || (corrupted && iequals(section, settingsSection))) {
                config::system().set(section, key, value);
            }
        };
        seedSystem("DXController.ControllerSettings", "StickDeadzoneLeft", "3500");
        seedSystem("DXController.ControllerSettings", "StickDeadzoneRight", "3500");
        seedSystem("DXController.ControllerSettings", "TriggerThreshold", "30");
        seedSystem("DXController.ControllerSettings", "MouseActivityPx", "4");
        seedSystem("DXController.ControllerSettings", "PadActiveGraceMs", "500");
        seedSystem("DXController.ControllerSettings", "StickCurveLeft", "Power");
        seedSystem("DXController.ControllerSettings", "StickCurveRight", "Sigmoid");
        seedSystem("DXController.ControllerSettings", "StickCurvePowerLeft", "2.000000");
        seedSystem("DXController.ControllerSettings", "StickCurvePowerRight", "2.000000");
        seedSystem("DXController.ControllerSettings", "StickCurveExpoLeft", "0.600000");
        seedSystem("DXController.ControllerSettings", "StickCurveExpoRight", "0.600000");
        seedSystem("DXController.ControllerSettings", "StickCurveSigmoidSteepnessLeft", "6.000000");
        seedSystem("DXController.ControllerSettings", "StickCurveSigmoidSteepnessRight", "8.000000");
        seedSystem("DXController.ControllerSettings", "StickCurveSigmoidMidpointLeft", "0.600000");
        seedSystem("DXController.ControllerSettings", "StickCurveSigmoidMidpointRight", "0.700000");
        seedSystem("DXController.ControllerSettings", "StickCurveSigmoidStrengthLeft", "0.600000");
        seedSystem("DXController.ControllerSettings", "StickCurveSigmoidStrengthRight", "0.900000");
        seedSystem("DXController.ControllerSettings", "StickScaleRight", "0.400000");
        seedSystem("DXController.ControllerSettings", "InvertLookY", "False");
        seedSystem("DXController.AutoSaveManager", "bEnabled", "False");
        seedSystem("DXController.AutoSaveManager", "IntervalSeconds", "300");
        seedSystem("DXController.AutoSaveManager", "MaxSaves", "3");
        if (corrupted) {
            config::system().save();
        }
    }

    void reloadGamepadSettings()
    {
        GamepadSettings& gs = current().settings;
        const Ini& ini = config::system();
        constexpr const char* section = "DXController.ControllerSettings";
        auto readInt = [&ini](const char* settingName, int fallback) {
            if (auto val = ini.get(section, settingName)) {
                return std::atoi(val->c_str());
            }
            return fallback;
        };
        auto readFloat = [&ini](const char* settingName, float fallback) {
            if (auto val = ini.get(section, settingName)) {
                return static_cast<float>(std::atof(val->c_str()));
            }
            return fallback;
        };
        auto readBool = [&ini](const char* settingName, bool fallback) {
            if (auto val = ini.get(section, settingName)) {
                return iequals(*val, "True") || iequals(*val, "Verdadeiro") || *val == "1";
            }
            return fallback;
        };
        auto clampCurve = [](StickCurve& curve) {
            curve.power = std::clamp(curve.power, 0.1f, 10.0f);
            curve.expo = std::clamp(curve.expo, 0.0f, 1.0f);
            curve.sigSteepness = std::clamp(curve.sigSteepness, 1.0f, 12.0f);
            curve.sigMidpoint = std::clamp(curve.sigMidpoint, 0.15f, 0.85f);
            curve.sigStrength = std::clamp(curve.sigStrength, 0.0f, 1.0f);
        };
        gs.leftDeadzone = std::clamp(readInt("StickDeadzoneLeft", gs.leftDeadzone), 0, 32766);
        gs.rightDeadzone = std::clamp(readInt("StickDeadzoneRight", gs.rightDeadzone), 0, 32766);
        gs.triggerThreshold = std::clamp(readInt("TriggerThreshold", gs.triggerThreshold), 0, 255);
        if (auto val = ini.get(section, "StickCurveLeft")) {
            gs.leftCurve.type = parseCurveType(*val, gs.leftCurve.type);
        }
        if (auto val = ini.get(section, "StickCurveRight")) {
            gs.rightCurve.type = parseCurveType(*val, gs.rightCurve.type);
        }
        gs.leftCurve.power = readFloat("StickCurvePowerLeft", gs.leftCurve.power);
        gs.rightCurve.power = readFloat("StickCurvePowerRight", gs.rightCurve.power);
        gs.leftCurve.expo = readFloat("StickCurveExpoLeft", gs.leftCurve.expo);
        gs.rightCurve.expo = readFloat("StickCurveExpoRight", gs.rightCurve.expo);
        gs.leftCurve.sigSteepness = readFloat("StickCurveSigmoidSteepnessLeft", gs.leftCurve.sigSteepness);
        gs.rightCurve.sigSteepness = readFloat("StickCurveSigmoidSteepnessRight", gs.rightCurve.sigSteepness);
        gs.leftCurve.sigMidpoint = readFloat("StickCurveSigmoidMidpointLeft", gs.leftCurve.sigMidpoint);
        gs.rightCurve.sigMidpoint = readFloat("StickCurveSigmoidMidpointRight", gs.rightCurve.sigMidpoint);
        gs.leftCurve.sigStrength = readFloat("StickCurveSigmoidStrengthLeft", gs.leftCurve.sigStrength);
        gs.rightCurve.sigStrength = readFloat("StickCurveSigmoidStrengthRight", gs.rightCurve.sigStrength);
        clampCurve(gs.leftCurve);
        clampCurve(gs.rightCurve);
        gs.rightScale = std::clamp(readFloat("StickScaleRight", gs.rightScale), 0.1f, 1.0f);
        gs.invertLookY = readBool("InvertLookY", gs.invertLookY);
        if (UClass* cs = objects::findClass("DXController.ControllerSettings")) {
            config::applyClassDefaults(cs);
        }
    }

    const GamepadSettings& gamepadSettings()
    {
        return current().settings;
    }

    void shapeStick(int rawX, int rawY, int deadzone, const StickCurve& curve, float scale, float& outX, float& outY)
    {
        float fx = static_cast<float>(std::clamp(rawX, -32767, 32767));
        float fy = static_cast<float>(std::clamp(rawY, -32767, 32767));
        float mag = std::sqrt(fx * fx + fy * fy);
        float u = std::min(1.0f, mag / 32767.0f);
        float outNorm = shapeNormalized(u, deadzone, curve, scale);
        if (outNorm == 0.0f || mag <= 0.0f) {
            outX = 0.0f;
            outY = 0.0f;
            return;
        }
        float factor = (outNorm * 1000.0f) / mag;
        outX = std::clamp(fx * factor, -1000.0f, 1000.0f);
        outY = std::clamp(fy * factor, -1000.0f, 1000.0f);
    }

    float shapeTrigger(int raw, int threshold255)
    {
        int clampedRaw = std::clamp(raw, 0, 32767);
        int clampedThresh = std::clamp(threshold255, 0, 255);
        int t = (clampedThresh * 32767) / 255;
        if (clampedRaw <= t || t >= 32767) {
            return 0.0f;
        }
        return std::min(1000.0f, static_cast<float>(clampedRaw - t) * 1000.0f / static_cast<float>(32767 - t));
    }

    void setGamepadRawMags(float leftMag, float rightMag)
    {
        current().left = std::clamp(leftMag, 0.0f, 1.0f);
        current().right = std::clamp(rightMag, 0.0f, 1.0f);
    }

    void setGamepadInfo(const std::string& info)
    {
        current().kind = info;
    }

    std::optional<std::string> gamepadCommand(const std::string& word, const std::string& rest)
    {
        if (iequals(word, "GamepadReload")) {
            reloadGamepadSettings();
            return "Gamepad: settings reloaded";
        }
        if (iequals(word, "GamepadGetRawMag")) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "L=%.4f R=%.4f", static_cast<double>(current().left), static_cast<double>(current().right));
            return buf;
        }
        if (iequals(word, "GamepadGetInfo")) {
            return current().kind;
        }
        if (iequals(word, "GamepadSampleCurve")) {
            std::string countStr;
            std::string side = firstToken(rest, countStr);
            int n = std::clamp(std::atoi(countStr.c_str()), 2, 256);
            const GamepadSettings& gs = current().settings;
            bool isRight = iequals(side, "Right");
            const StickCurve& curve = isRight ? gs.rightCurve : gs.leftCurve;
            int dz = isRight ? gs.rightDeadzone : gs.leftDeadzone;
            float scale = isRight ? gs.rightScale : 1.0f;
            std::string out;
            for (int i = 0; i < n; i++) {
                float u = static_cast<float>(i) / static_cast<float>(n - 1);
                float val = std::clamp(shapeNormalized(u, dz, curve, scale), 0.0f, 1.0f);
                char num[32];
                std::snprintf(num, sizeof(num), "%.4f", static_cast<double>(val));
                if (i > 0) {
                    out += ',';
                }
                out += num;
            }
            return out;
        }
        return std::nullopt;
    }

    const char* gamepadBinding(uint8_t key)
    {
        static constexpr JoyDefault joyDefaults[] = {
            { IK_Joy1, "Jump" },
            { IK_Joy2, "ReloadWeapon" },
            { IK_Joy3, "ParseRightClick" },
            { IK_Joy4, "SwitchAmmo" },
            { IK_Joy5, "LeanLeft" },
            { IK_Joy6, "LeanRight" },
            { IK_Joy7, "TogglePlayerMenuWindow" },
            { IK_Joy8, "ShowMainMenu" },
            { IK_Joy9, "" },
            { IK_Joy10, "" },
            { IK_Joy11, "" },
            { IK_Joy12, "" },
            { IK_Joy13, "" },
            { IK_Joy14, "" },
            { IK_Joy15, "" },
            { IK_Joy16, "" },
            { IK_JoyPovUp, "ActivateBelt 1" },
            { IK_JoyPovLeft, "ActivateBelt 2" },
            { IK_JoyPovRight, "ActivateBelt 3" },
            { IK_JoyPovDown, "ActivateBelt 4" },
            { IK_JoyX, "Axis aStrafe" },
            { IK_JoyY, "Axis aBaseY" },
            { IK_JoyU, "Axis aTurn" },
            { IK_JoyV, "Axis aLookUp" },
            { IK_JoyZ, "" },
            { IK_JoyR, "" },
        };
        for (const JoyDefault& entry : joyDefaults) {
            if (entry.code == key) {
                return entry.command;
            }
        }
        return nullptr;
    }
}
