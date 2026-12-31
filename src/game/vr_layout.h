#pragma once

namespace dx {
    class UClass;
    class UObject;
}

// The settings page that shows what every button does, for the headset's own controllers and for a game controller.
namespace game::vrlayout {
    // Its one row chooses what is shown. The row remembers this setting, 0 or 1.
    constexpr const char* ShownKey = "VRControlsShown";
    enum Device { Motion = 0, Gamepad = 1 };

    // Takes a page like the game's own with one row in it, and gives it room for the picture.
    void prepare(dx::UClass* page);
    // Shows any page of the settings.
    void openPage(dx::UClass* page);
    void open(dx::UClass* page, Device shown);
    // Once a frame. While the page is open, it changes to the controller that the player picks up.
    void follow(Device used, bool pressed);
}
