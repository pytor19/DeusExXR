#pragma once

#include "vr/vr_platform.h"

namespace vr::platform {
    // Null when the graphics driver or the headset's software cannot do it.
    const void* d3dBinding(XrInstance instance, XrSystemId system);
    int64_t d3dFormat();
    std::unique_ptr<Bridge> d3dBridge(XrSwapchain swapchain, GLsizei width, GLsizei height);
    void stopD3d();
}
