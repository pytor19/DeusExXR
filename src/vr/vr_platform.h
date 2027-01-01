#pragma once

// What the headset session needs from the system it runs on. The Quest version is in android/, the PC version in windows/.

#ifdef _WIN32
#include <windows.h>
#include <unknwn.h>

#include <glad/gl.h>

#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_OPENGL
#define XR_USE_GRAPHICS_API_D3D11
#include <d3d11.h>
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

#include <memory>
#include <string>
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

    // Lets one drawing pass fill the pictures of both eyes, which are the two layers of an array texture.
    struct BothEyes {
        // Attaches both layers. With more than one sample, edges are smoothed on the way into the texture, or the
        // texture itself has the samples.
        void (*attach)(GLenum attachment, GLuint texture, int samples) = nullptr;
        // Whether that works in the headset's own pictures. Otherwise the session copies each eye's layer.
        bool direct = false;
    };

    // Where the headset does not take OpenGL pictures directly, the game draws into this texture instead.
    class Bridge {
    public:
        Bridge() = default;
        virtual ~Bridge() = default;
        Bridge(const Bridge&) = delete;
        Bridge& operator=(const Bridge&) = delete;

        // The number of headset pictures behind it.
        virtual size_t count() const = 0;
        // OpenGL may draw into the texture from here on.
        virtual bool take() = 0;
        // Copies the texture into a headset picture.
        virtual void give(uint32_t image) = 0;

        GLuint texture = 0;
    };

    // Prepares the OpenXR loader. Comes before every other call.
    bool startLoader();
    void stopLoader();
    std::vector<const char*> requiredExtensions();
    // Asked for only where the headset's software has them.
    std::vector<const char*> optionalExtensions();
    // Goes into XrInstanceCreateInfo::next.
    const void* instanceInfo();
    // Tells the headset that this thread runs the game and draws it. Call it on that thread.
    void markGameThread(XrInstance instance, XrSession session);
    // Tells the headset that this thread helps with the drawing, so that it may run on a fast core.
    void markHelperThread(XrInstance instance, XrSession session, int thread);
    // Asks for the graphics requirements, and returns what goes into XrSessionCreateInfo::next.
    const void* graphicsBinding(XrInstance instance, XrSystemId system);
    // Whether this session needs a bridge for each of its swapchains.
    bool bridged();
    int64_t bridgeFormat();
    std::unique_ptr<Bridge> createBridge(XrSwapchain swapchain, GLsizei width, GLsizei height);
    // Whether colours can be stored in an sRGB image without converting them.
    bool srgbControl();
    DirectSmoothing directSmoothing();
    // Without a function in it, each eye is drawn by itself.
    BothEyes bothEyes();
    // The contents of the bound depth buffer are not needed any more.
    void discardDepth();
    // Some PC runtimes leave another GL context active after a call.
    void keepContext();
    // Shows the left eye in the window on the computer's screen.
    void mirror(GLuint framebuffer, int width, int height);
    void showMirror();
    // The text at this address, or an empty one if it cannot be read. Waits for it, so not for the game's own thread.
    std::string download(const char* address);
#ifdef _WIN32
    // Starts this program again, with the same arguments.
    void startAgain();
#endif
}
