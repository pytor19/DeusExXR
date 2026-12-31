#include "game/vr_graphics.h"

#include "core/config.h"

#include <algorithm>
#include <cstdlib>
#include <string>

namespace game::vrgraphics {
    namespace {
        struct Setting {
            const char* key;
            int value;
            bool isSwitch;
        };

        // Multisampling 2x, anisotropic filtering 4x. Ambient occlusion and FXAA are flat-screen
        // effects that the headset view doesn't draw.
        constexpr Setting Settings[] = {
            { "Multisampling", 1, false },
            { "Anisotropy", 2, false },
            { "UseTrilinear", 1, true },
            { "FXAA", 0, true },
            { "SmoothLightmaps", 0, true },
            { "AmbientOcclusion", 0, false },
            { "DetailDistance", 1, false },
            { EnhancementsKey, 1, true },
        };

        std::string videoSection()
        {
            return dx::config::system().get("Engine.Engine", "ViewportManager").value_or("WinDrv.WindowsClient");
        }

        std::string renderSection()
        {
            return dx::config::system().get("Engine.Engine", "GameRenderDevice").value_or("OpenGLDrv.OpenGLRenderDevice");
        }

        int read(const char* key, int fallback)
        {
            const std::string text = dx::config::system().get(videoSection(), key).value_or(std::to_string(fallback));
            if (text == "True" || text == "true" || text == "Verdadeiro" || text == "verdadeiro") {
                return 1;
            }
            return std::atoi(text.c_str());
        }
    }

    int resolution()
    {
        return std::clamp(read("VRResolution", StandardResolution), 0, static_cast<int>(ResolutionPercent.size()) - 1);
    }

    void setResolution(int choice)
    {
        dx::config::system().set(videoSection(), "VRResolution", std::to_string(choice));
    }

    int foveation()
    {
        return std::clamp(read("VRFoveation", StandardFoveation), 0, 3);
    }

    int refreshRate()
    {
        return RefreshRates[static_cast<size_t>(std::clamp(read("VRRefreshRate", 0), 0, static_cast<int>(RefreshRates.size()) - 1))];
    }

    bool bothEyes()
    {
#ifdef __ANDROID__
        return read("VRBothEyes", 1) != 0;
#else
        return read("VRBothEyes", 0) != 0;
#endif
    }

    bool enhancements()
    {
        return read(EnhancementsKey, 0) != 0;
    }

    void setEnhancements(bool on)
    {
        dx::config::system().set(videoSection(), EnhancementsKey, on ? "True" : "False");
    }

    bool tracker()
    {
        return read(TrackerKey, 0) != 0;
    }

    void setTracker(bool on)
    {
        dx::config::system().set(videoSection(), TrackerKey, on ? "True" : "False");
    }

    bool leftHanded()
    {
        return read(LeftHandedKey, 0) != 0;
    }

    bool eyeScope()
    {
        return read(EyeScopeKey, 1) != 0;
    }

    bool twoHanded()
    {
        return read(TwoHandedKey, 1) != 0;
    }

    bool selected()
    {
        return resolution() == VrResolution
            && std::all_of(std::begin(Settings), std::end(Settings), [](const Setting& setting) { return read(setting.key, 0) == setting.value; });
    }

    void select()
    {
        dx::Ini& ini = dx::config::system();
        for (const Setting& setting : Settings) {
            ini.set(videoSection(), setting.key, setting.isSwitch ? (setting.value ? "True" : "False") : std::to_string(setting.value));
        }
        ini.set(renderSection(), "UseTrilinear", "True");
        ini.set(renderSection(), "DetailTextures", "True");
        setResolution(VrResolution);
    }

    void selectOnFirstRun()
    {
        dx::Ini& ini = dx::config::system();
        const char* marker = "VRGraphicsOffered";
        if (ini.get(videoSection(), marker)) {
            // The VR settings may have been selected before this one was added to them.
            if (!ini.get(videoSection(), EnhancementsKey)) {
                setEnhancements(true);
                if (!selected()) {
                    setEnhancements(false);
                }
                ini.save();
            }
            return;
        }
        const bool untouched = std::all_of(std::begin(Settings), std::end(Settings), [](const Setting& setting) {
            return std::string(setting.key) == "DetailDistance" || read(setting.key, 0) == 0;
        });
        if (untouched) {
            select();
        } else {
            setEnhancements(false);
        }
        ini.set(videoSection(), marker, "True");
        ini.save();
    }
}
