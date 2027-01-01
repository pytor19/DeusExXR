#pragma once

#include "extension/internal.h"
#include "extension/windows.h"

// Called from window.cc; see window_headset.cc.
namespace dx::extension {
    float largeInterfaceScale();
    bool pointerNeeded(URootWindow* rootWindow);
    bool cursorLeftOut(URootWindow* rootWindow);
    bool letsClicksThrough(UWindow* window);
    bool aimMarkLeftOut(UWindow* window);
    bool hidesCentreMarks(UWindow* window);
    float cutsceneShift(UWindow* window);
    void raiseDialogue(URootWindow* rootWindow);
}
