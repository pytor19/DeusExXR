#pragma once

#include <array>

// The "VR" graphics choice: settings that suit a headset, where the picture fills the view and
// two eyes have to be drawn for every frame.
namespace game::vrgraphics {
    // Choices of the VRResolution setting, as a share of the size the headset recommends.
    constexpr std::array<int, 6> ResolutionPercent = { 80, 90, 100, 110, 120, 130 };
    constexpr int StandardResolution = 2;
#ifdef __ANDROID__
    constexpr int VrResolution = 4;
#else
    // Players choose their resolution in the PC headset software, so the game follows that.
    constexpr int VrResolution = StandardResolution;
#endif

    // Settings that the VR page changes.
    constexpr const char* EnhancementsKey = "VRVisualEnhancements";
    constexpr const char* TrackerKey = "VRCompletionTracker";
    constexpr const char* LeftHandedKey = "VRLeftHanded";
    constexpr const char* EyeScopeKey = "VRScopeAtEye";
    constexpr const char* TwoHandedKey = "VRTwoHanded";

    // Choices of the VRFoveation setting are off, low, medium and high.
    constexpr int StandardFoveation = 1;
    // Hertz, for the VRRefreshRate setting.
    constexpr std::array<int, 4> RefreshRates = { 72, 80, 90, 120 };

    int resolution();
    int foveation();
    int refreshRate();
    // One drawing pass for both eyes. There is no row for it in the menu.
    bool bothEyes();
    void setResolution(int choice);
    // Looks for VR that the original game does not have, such as the laser's beam.
    bool enhancements();
    void setEnhancements(bool on);
    bool tracker();
    void setTracker(bool on);
    bool leftHanded();
    // Raising a weapon to the eye looks through its scope.
    bool eyeScope();
    // The free hand can steady a gun.
    bool twoHanded();
    bool selected();
    void select();
    // Selects the VR settings the first time the game runs on a headset, unless the
    // player has already changed the graphics settings.
    void selectOnFirstRun();
}
