#pragma once

// What the headset session needs from the system it runs on. The Quest version is in android/, the PC version in windows/.

#ifdef _WIN32
#include <windows.h>
#include <unknwn.h>

#include <glad/gl.h>

#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_OPENGL
#else
#include <jni.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>

#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#endif
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <vector>

#ifndef XR_API_VERSION_1_0
#define XR_API_VERSION_1_0 XR_MAKE_VERSION(1, 0, XR_VERSION_PATCH(XR_CURRENT_API_VERSION))
#endif

namespace vr {
    template <typename T>
    T make(XrStructureType type)
    {
        T value {};
        value.type = type;
        return value;
    }

    bool check(XrResult result, const char* what);
    bool hasGlExtension(const char* name);
}

namespace vr::platform {
#ifdef _WIN32
    using SwapchainImage = XrSwapchainImageOpenGLKHR;
    constexpr XrStructureType SwapchainImageType = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR;
#else
    using SwapchainImage = XrSwapchainImageOpenGLESKHR;
    constexpr XrStructureType SwapchainImageType = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR;
#endif

    // Smooths edges while drawing straight into a headset image. Without it, the session draws into
    // a smooth picture of its own and copies that.
    struct DirectSmoothing {
        void (*storage)(int samples, GLenum format, GLsizei width, GLsizei height) = nullptr;
        void (*attach)(GLuint texture, int samples) = nullptr;
    };

    // Prepares the OpenXR loader. Comes before every other call.
    bool startLoader();
    void stopLoader();
    std::vector<const char*> requiredExtensions();
    // Goes into XrInstanceCreateInfo::next.
    const void* instanceInfo();
    // Asks for the graphics requirements, and returns what goes into XrSessionCreateInfo::next.
    const void* graphicsBinding(XrInstance instance, XrSystemId system);
    // Whether colours can be stored in an sRGB image without converting them.
    bool srgbControl();
    DirectSmoothing directSmoothing();
    // The contents of the bound depth buffer are not needed any more.
    void discardDepth();
    // Some PC runtimes leave another GL context active after a call.
    void keepContext();
    // Shows the left eye in the window on the computer's screen.
    void mirror(GLuint framebuffer, int width, int height);
    void showMirror();
}
