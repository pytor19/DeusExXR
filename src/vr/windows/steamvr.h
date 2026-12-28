#pragma once

namespace vr::windows {
    // Adds DeusExXR to the SteamVR library, or takes it out. It uses SteamVR's own interface, and SteamVR need not be running.
    bool registerWithSteamVr(bool add);
}
