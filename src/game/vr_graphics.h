#pragma once

#include <array>

// The "VR" graphics choice: settings that suit a headset, where the picture fills the view and
// two eyes have to be drawn for every frame.
namespace game::vrgraphics {
    // Choices of the VRResolution setting, as a share of the size the headset recommends.
    constexpr std::array<int, 6> ResolutionPercent = { 80, 90, 100, 110, 120, 130 };
    constexpr int StandardResolution = 2;
    constexpr int VrResolution = 4;

    int resolution();
    void setResolution(int choice);
    bool selected();
    void select();
    // Selects the VR settings the first time the game runs on a headset, unless the
    // player has already changed the graphics settings.
    void selectOnFirstRun();
}
