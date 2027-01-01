#ifdef _WIN32

#include "vr/vr_platform.h"
#include "vr/vr_session.h"
#include "vr/windows/d3d_bridge.h"

#include "game/sdl.h"
#include <winhttp.h>

#include <algorithm>
#include <cstring>
#include <string>

namespace vr {
    namespace {
        SDL_Window* gameWindow = nullptr;
        SDL_GLContext gameContext = nullptr;
        HDC deviceContext = nullptr;
        HGLRC glContext = nullptr;
        bool mirrorReady = false;
        bool useBridge = false;
    }

    std::unique_ptr<GlContext> GlContext::create(SDL_Window* window)
    {
        std::unique_ptr<GlContext> result(new GlContext());
        gameWindow = window;
        gameContext = SDL_GL_CreateContext(window);
        if (!gameContext) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: no OpenGL context: %s", SDL_GetError());
            return nullptr;
        }
        // The headset sets the pace. Waiting for the monitor as well would hold it up.
        SDL_GL_SetSwapInterval(0);
        deviceContext = wglGetCurrentDC();
        glContext = wglGetCurrentContext();
        return result;
    }

    GlContext::~GlContext()
    {
        if (gameContext) {
            SDL_GL_DeleteContext(gameContext);
        }
        gameContext = nullptr;
        gameWindow = nullptr;
        deviceContext = nullptr;
        glContext = nullptr;
    }
}

namespace vr::platform {
    void startAgain()
    {
        std::wstring line = GetCommandLineW();
        STARTUPINFOW start {};
        start.cb = sizeof(start);
        PROCESS_INFORMATION started {};
        if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &started)) {
            CloseHandle(started.hThread);
            CloseHandle(started.hProcess);
        } else {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: could not start again, error %lu", GetLastError());
        }
    }

    bool startLoader()
    {
        return true;
    }

    void stopLoader()
    {
        stopD3d();
        useBridge = false;
    }

    std::vector<const char*> requiredExtensions()
    {
        return { XR_KHR_OPENGL_ENABLE_EXTENSION_NAME };
    }

    void markGameThread(XrInstance, XrSession)
    {
    }

    void markHelperThread(XrInstance, XrSession, int)
    {
    }

    std::vector<const char*> optionalExtensions()
    {
        return { XR_KHR_D3D11_ENABLE_EXTENSION_NAME };
    }

    bool bridged()
    {
        return useBridge;
    }

    int64_t bridgeFormat()
    {
        return d3dFormat();
    }

    std::unique_ptr<Bridge> createBridge(XrSwapchain swapchain, GLsizei width, GLsizei height)
    {
        return d3dBridge(swapchain, width, height);
    }

    const void* instanceInfo()
    {
        return nullptr;
    }

    const void* graphicsBinding(XrInstance instance, XrSystemId system)
    {
        // For comparing the two ways: DEUSEXXR_OPENGL=1 hands over OpenGL pictures.
        if (!SDL_getenv("DEUSEXXR_OPENGL")) {
            if (const void* binding = d3dBinding(instance, system)) {
                useBridge = true;
                SDL_Log("DeusExXR_VR: pictures go to the headset through Direct3D");
                return binding;
            }
        }
        SDL_Log("DeusExXR_VR: pictures go to the headset through OpenGL");
        PFN_xrGetOpenGLGraphicsRequirementsKHR getRequirements = nullptr;
        if (!check(xrGetInstanceProcAddr(instance, "xrGetOpenGLGraphicsRequirementsKHR", reinterpret_cast<PFN_xrVoidFunction*>(&getRequirements)), "finding the graphics requirements")) {
            return nullptr;
        }
        auto requirements = make<XrGraphicsRequirementsOpenGLKHR>(XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_KHR);
        if (!check(getRequirements(instance, system, &requirements), "reading the graphics requirements")) {
            return nullptr;
        }
        keepContext();
        static auto binding = make<XrGraphicsBindingOpenGLWin32KHR>(XR_TYPE_GRAPHICS_BINDING_OPENGL_WIN32_KHR);
        binding.hDC = deviceContext;
        binding.hGLRC = glContext;
        return &binding;
    }

    bool srgbControl()
    {
        return true;
    }

    DirectSmoothing directSmoothing()
    {
        return {};
    }

    BothEyes bothEyes()
    {
        using Attach = void(APIENTRY*)(GLenum target, GLenum attachment, GLuint texture, GLint level, GLint firstLayer, GLsizei layers);
        static const auto attach = reinterpret_cast<Attach>(SDL_GL_GetProcAddress("glFramebufferTextureMultiviewOVR"));
        BothEyes result;
        if (hasGlExtension("GL_OVR_multiview2") && attach) {
            result.attach = [](GLenum attachment, GLuint texture, int) {
                attach(GL_FRAMEBUFFER, attachment, texture, 0, 0, 2);
            };
        }
        return result;
    }

    void discardDepth()
    {
    }

    void keepContext()
    {
        if (glContext && wglGetCurrentContext() != glContext) {
            wglMakeCurrent(deviceContext, glContext);
        }
    }

    void mirror(GLuint framebuffer, int width, int height)
    {
        int windowWidth = 0;
        int windowHeight = 0;
        SDL_GL_GetDrawableSize(gameWindow, &windowWidth, &windowHeight);
        if ((SDL_GetWindowFlags(gameWindow) & SDL_WINDOW_MINIMIZED) || windowWidth <= 0 || windowHeight <= 0) {
            return;
        }
        // Fills the window with the middle of the picture.
        const float scale = std::min(static_cast<float>(width) / static_cast<float>(windowWidth), static_cast<float>(height) / static_cast<float>(windowHeight));
        const int partWidth = static_cast<int>(static_cast<float>(windowWidth) * scale);
        const int partHeight = static_cast<int>(static_cast<float>(windowHeight) * scale);
        const int left = (width - partWidth) / 2;
        const int bottom = (height - partHeight) / 2;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glDisable(GL_SCISSOR_TEST);
        glBlitFramebuffer(left, bottom, left + partWidth, bottom + partHeight, 0, 0, windowWidth, windowHeight, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        mirrorReady = true;
    }

    void showMirror()
    {
        if (mirrorReady) {
            mirrorReady = false;
            SDL_GL_SwapWindow(gameWindow);
        }
    }

    std::string download(const char* address)
    {
        struct Closer {
            void operator()(void* handle) const { WinHttpCloseHandle(handle); }
        };
        using Handle = std::unique_ptr<void, Closer>;
        const std::wstring wide(address, address + std::strlen(address));
        URL_COMPONENTS parts {};
        parts.dwStructSize = sizeof(parts);
        parts.dwHostNameLength = static_cast<DWORD>(-1);
        parts.dwUrlPathLength = static_cast<DWORD>(-1);
        if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts)) {
            return {};
        }
        const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
        const Handle session(WinHttpOpen(L"DeusExXR", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0));
        const Handle connection(session ? WinHttpConnect(session.get(), host.c_str(), parts.nPort, 0) : nullptr);
        const Handle request(connection ? WinHttpOpenRequest(connection.get(), L"GET", parts.lpszUrlPath, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE) : nullptr);
        DWORD status = 0;
        DWORD size = sizeof(status);
        if (!request || !WinHttpSendRequest(request.get(), nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(request.get(), nullptr)
            || !WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr) || status != 200) {
            return {};
        }
        std::string text;
        char buffer[8192];
        DWORD count = 0;
        while (WinHttpReadData(request.get(), buffer, sizeof(buffer), &count) && count > 0) {
            text.append(buffer, count);
        }
        return text;
    }
}

#endif
