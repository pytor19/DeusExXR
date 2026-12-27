#ifdef __ANDROID__

#include "vr/vr_session.h"

#include <SDL3/SDL.h>
#include <jni.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>

#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#ifndef GL_FRAMEBUFFER_SRGB_EXT
#define GL_FRAMEBUFFER_SRGB_EXT 0x8DB9
#endif

namespace vr {
    namespace {
        constexpr GLsizei EyeSamples = 4;

        template <typename T>
        T make(XrStructureType type)
        {
            T value {};
            value.type = type;
            return value;
        }

        bool check(XrResult result, const char* what)
        {
            if (XR_SUCCEEDED(result)) {
                return true;
            }
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: %s failed (%d)", what, static_cast<int>(result));
            return false;
        }

        bool hasGlExtension(const char* name)
        {
            GLint count = 0;
            glGetIntegerv(GL_NUM_EXTENSIONS, &count);
            for (GLint i = 0; i < count; i++) {
                const char* extension = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
                if (extension && std::strcmp(extension, name) == 0) {
                    return true;
                }
            }
            return false;
        }

        EGLDisplay eglScreen = EGL_NO_DISPLAY;
        EGLConfig eglChosen = nullptr;
        EGLContext eglGame = EGL_NO_CONTEXT;
        EGLSurface eglDummy = EGL_NO_SURFACE;
    }

    std::unique_ptr<GlContext> GlContext::create()
    {
        std::unique_ptr<GlContext> result(new GlContext());
        eglScreen = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (!eglInitialize(eglScreen, nullptr, nullptr)) {
            return nullptr;
        }
        const EGLint configAttributes[] = {
            EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
            EGL_NONE
        };
        EGLint count = 0;
        if (!eglChooseConfig(eglScreen, configAttributes, &eglChosen, 1, &count) || count < 1) {
            return nullptr;
        }
        const EGLint contextAttributes[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
        eglGame = eglCreateContext(eglScreen, eglChosen, EGL_NO_CONTEXT, contextAttributes);
        const EGLint surfaceAttributes[] = { EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE };
        eglDummy = eglCreatePbufferSurface(eglScreen, eglChosen, surfaceAttributes);
        if (eglGame == EGL_NO_CONTEXT || eglDummy == EGL_NO_SURFACE || !eglMakeCurrent(eglScreen, eglDummy, eglDummy, eglGame)) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: no OpenGL ES context (0x%x)", static_cast<unsigned>(eglGetError()));
            return nullptr;
        }
        return result;
    }

    GlContext::~GlContext()
    {
        if (eglScreen == EGL_NO_DISPLAY) {
            return;
        }
        eglMakeCurrent(eglScreen, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (eglDummy != EGL_NO_SURFACE) {
            eglDestroySurface(eglScreen, eglDummy);
        }
        if (eglGame != EGL_NO_CONTEXT) {
            eglDestroyContext(eglScreen, eglGame);
        }
        eglDummy = EGL_NO_SURFACE;
        eglGame = EGL_NO_CONTEXT;
    }

    struct Session::Impl {
        struct Eye {
            XrSwapchain swapchain = XR_NULL_HANDLE;
            std::vector<GLuint> framebuffers;
            bool acquired = false;
        };

        XrInstance instance = XR_NULL_HANDLE;
        XrSystemId system = XR_NULL_SYSTEM_ID;
        XrSession session = XR_NULL_HANDLE;
        XrSpace space = XR_NULL_HANDLE;
        XrSessionState state = XR_SESSION_STATE_UNKNOWN;
        jobject activity = nullptr;
        std::array<Eye, 2> eyes;
        std::array<XrView, 2> views {};
        GLuint depth = 0;
        GLsizei width = 0;
        GLsizei height = 0;
        bool active = false;
        bool srgbControl = false;
        bool performanceSettings = false;
        bool framePending = false;
        bool layerReady = false;
        bool recenter = true;
        XrTime recenterTime = 0;
        XrTime previousDisplayTime = 0;
        float delta = 0;
        int missed = 0;
        XrFrameState frame = make<XrFrameState>(XR_TYPE_FRAME_STATE);

        bool createInstance();
        bool createSession();
        bool createEyes();
        void destroy();
    };

    bool Session::Impl::createInstance()
    {
        JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        jobject local = static_cast<jobject>(SDL_GetAndroidActivity());
        JavaVM* vm = nullptr;
        if (!env || !local || env->GetJavaVM(&vm) != JNI_OK) {
            return false;
        }
        activity = env->NewGlobalRef(local);
        env->DeleteLocalRef(local);

        PFN_xrInitializeLoaderKHR initializeLoader = nullptr;
        if (!check(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", reinterpret_cast<PFN_xrVoidFunction*>(&initializeLoader)), "finding the loader")) {
            return false;
        }
        auto loaderInfo = make<XrLoaderInitInfoAndroidKHR>(XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR);
        loaderInfo.applicationVM = vm;
        loaderInfo.applicationContext = activity;
        if (!check(initializeLoader(reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR*>(&loaderInfo)), "xrInitializeLoaderKHR")) {
            return false;
        }

        uint32_t count = 0;
        if (!check(xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr), "listing extensions")) {
            return false;
        }
        std::vector<XrExtensionProperties> available(count, make<XrExtensionProperties>(XR_TYPE_EXTENSION_PROPERTIES));
        if (!check(xrEnumerateInstanceExtensionProperties(nullptr, count, &count, available.data()), "listing extensions")) {
            return false;
        }
        std::vector<const char*> extensions { XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME, XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME };
        performanceSettings = std::any_of(available.begin(), available.end(), [](const XrExtensionProperties& e) {
            return std::strcmp(e.extensionName, XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME) == 0;
        });
        if (performanceSettings) {
            extensions.push_back(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);
        }

        auto androidInfo = make<XrInstanceCreateInfoAndroidKHR>(XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR);
        androidInfo.applicationVM = vm;
        androidInfo.applicationActivity = activity;
        auto info = make<XrInstanceCreateInfo>(XR_TYPE_INSTANCE_CREATE_INFO);
        info.next = &androidInfo;
        SDL_strlcpy(info.applicationInfo.applicationName, "DeusExXR", sizeof(info.applicationInfo.applicationName));
        SDL_strlcpy(info.applicationInfo.engineName, "OpenDE", sizeof(info.applicationInfo.engineName));
        info.applicationInfo.applicationVersion = 1;
        info.applicationInfo.engineVersion = 1;
        info.applicationInfo.apiVersion = XR_API_VERSION_1_0;
        info.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        info.enabledExtensionNames = extensions.data();
        if (!check(xrCreateInstance(&info, &instance), "xrCreateInstance")) {
            return false;
        }
        auto systemInfo = make<XrSystemGetInfo>(XR_TYPE_SYSTEM_GET_INFO);
        systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        return check(xrGetSystem(instance, &systemInfo, &system), "xrGetSystem");
    }

    bool Session::Impl::createSession()
    {
        // The runtime refuses a session until the app has asked for its graphics requirements.
        PFN_xrGetOpenGLESGraphicsRequirementsKHR getRequirements = nullptr;
        if (!check(xrGetInstanceProcAddr(instance, "xrGetOpenGLESGraphicsRequirementsKHR", reinterpret_cast<PFN_xrVoidFunction*>(&getRequirements)), "finding the graphics requirements")) {
            return false;
        }
        auto requirements = make<XrGraphicsRequirementsOpenGLESKHR>(XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR);
        if (!check(getRequirements(instance, system, &requirements), "reading the graphics requirements")) {
            return false;
        }
        auto binding = make<XrGraphicsBindingOpenGLESAndroidKHR>(XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR);
        binding.display = eglScreen;
        binding.config = eglChosen;
        binding.context = eglGame;
        auto info = make<XrSessionCreateInfo>(XR_TYPE_SESSION_CREATE_INFO);
        info.next = &binding;
        info.systemId = system;
        if (!check(xrCreateSession(instance, &info, &session), "xrCreateSession")) {
            return false;
        }
        auto spaceInfo = make<XrReferenceSpaceCreateInfo>(XR_TYPE_REFERENCE_SPACE_CREATE_INFO);
        spaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
        spaceInfo.poseInReferenceSpace.orientation.w = 1.0f;
        return check(xrCreateReferenceSpace(session, &spaceInfo, &space), "xrCreateReferenceSpace");
    }

    bool Session::Impl::createEyes()
    {
        uint32_t count = 0;
        std::array<XrViewConfigurationView, 2> config;
        config.fill(make<XrViewConfigurationView>(XR_TYPE_VIEW_CONFIGURATION_VIEW));
        if (!check(xrEnumerateViewConfigurationViews(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &count, config.data()), "reading the eye size") || count != 2) {
            return false;
        }
        width = static_cast<GLsizei>(config[0].recommendedImageRectWidth);
        height = static_cast<GLsizei>(config[0].recommendedImageRectHeight);

        // The game's shaders already write display-ready colours. Storing them unchanged
        // in an sRGB image lets the headset read them correctly.
        srgbControl = hasGlExtension("GL_EXT_sRGB_write_control");
        const int64_t wanted = srgbControl ? GL_SRGB8_ALPHA8 : GL_RGBA8;
        if (!check(xrEnumerateSwapchainFormats(session, 0, &count, nullptr), "listing image formats")) {
            return false;
        }
        std::vector<int64_t> formats(count);
        if (!check(xrEnumerateSwapchainFormats(session, count, &count, formats.data()), "listing image formats")) {
            return false;
        }
        if (std::find(formats.begin(), formats.end(), wanted) == formats.end()) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: image format 0x%x is not offered", static_cast<unsigned>(wanted));
            return false;
        }

        auto textureMultisample = reinterpret_cast<PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC>(eglGetProcAddress("glFramebufferTexture2DMultisampleEXT"));
        auto storageMultisample = reinterpret_cast<PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC>(eglGetProcAddress("glRenderbufferStorageMultisampleEXT"));
        const bool smooth = hasGlExtension("GL_EXT_multisampled_render_to_texture") && textureMultisample && storageMultisample;

        glGenRenderbuffers(1, &depth);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        if (smooth) {
            storageMultisample(GL_RENDERBUFFER, EyeSamples, GL_DEPTH24_STENCIL8, width, height);
        } else {
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
        }

        for (Eye& eye : eyes) {
            auto info = make<XrSwapchainCreateInfo>(XR_TYPE_SWAPCHAIN_CREATE_INFO);
            info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
            info.format = wanted;
            info.sampleCount = 1;
            info.width = static_cast<uint32_t>(width);
            info.height = static_cast<uint32_t>(height);
            info.faceCount = 1;
            info.arraySize = 1;
            info.mipCount = 1;
            if (!check(xrCreateSwapchain(session, &info, &eye.swapchain), "xrCreateSwapchain")
                || !check(xrEnumerateSwapchainImages(eye.swapchain, 0, &count, nullptr), "listing eye images")) {
                return false;
            }
            std::vector<XrSwapchainImageOpenGLESKHR> images(count, make<XrSwapchainImageOpenGLESKHR>(XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR));
            if (!check(xrEnumerateSwapchainImages(eye.swapchain, count, &count, reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())), "listing eye images")) {
                return false;
            }
            eye.framebuffers.resize(images.size());
            glGenFramebuffers(static_cast<GLsizei>(images.size()), eye.framebuffers.data());
            for (size_t i = 0; i < images.size(); i++) {
                glBindTexture(GL_TEXTURE_2D, images[i].image);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glBindTexture(GL_TEXTURE_2D, 0);
                glBindFramebuffer(GL_FRAMEBUFFER, eye.framebuffers[i]);
                if (smooth) {
                    textureMultisample(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, images[i].image, 0, EyeSamples);
                } else {
                    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, images[i].image, 0);
                }
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
                const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
                if (status != GL_FRAMEBUFFER_COMPLETE) {
                    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: eye image %d cannot be drawn to (0x%x)", static_cast<int>(i), status);
                    return false;
                }
            }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        SDL_Log("DeusExXR_VR: ready, %dx%d per eye, smoothing=%d, srgbControl=%d", width, height, smooth ? EyeSamples : 1, srgbControl ? 1 : 0);
        return true;
    }

    void Session::Impl::destroy()
    {
        for (Eye& eye : eyes) {
            if (!eye.framebuffers.empty()) {
                glDeleteFramebuffers(static_cast<GLsizei>(eye.framebuffers.size()), eye.framebuffers.data());
            }
            if (eye.swapchain != XR_NULL_HANDLE) {
                xrDestroySwapchain(eye.swapchain);
            }
        }
        if (depth) {
            glDeleteRenderbuffers(1, &depth);
        }
        if (space != XR_NULL_HANDLE) {
            xrDestroySpace(space);
        }
        if (session != XR_NULL_HANDLE) {
            xrDestroySession(session);
        }
        if (instance != XR_NULL_HANDLE) {
            xrDestroyInstance(instance);
        }
        if (activity) {
            if (JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv())) {
                env->DeleteGlobalRef(activity);
            }
        }
    }

    Session::Session()
        : impl(std::make_unique<Impl>())
    {
    }

    Session::~Session()
    {
        impl->destroy();
    }

    std::unique_ptr<Session> Session::create()
    {
        std::unique_ptr<Session> result(new Session());
        if (!result->impl->createInstance() || !result->impl->createSession() || !result->impl->createEyes()) {
            return nullptr;
        }
        return result;
    }

    bool Session::poll()
    {
        Impl& s = *impl;
        while (true) {
            auto event = make<XrEventDataBuffer>(XR_TYPE_EVENT_DATA_BUFFER);
            if (xrPollEvent(s.instance, &event) != XR_SUCCESS) {
                return true;
            }
            if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
                return false;
            }
            if (event.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
                XrEventDataReferenceSpaceChangePending change;
                std::memcpy(&change, &event, sizeof(change));
                if (change.referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL) {
                    s.recenter = true;
                    s.recenterTime = change.changeTime;
                }
            } else if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                XrEventDataSessionStateChanged change;
                std::memcpy(&change, &event, sizeof(change));
                s.state = change.state;
                SDL_Log("DeusExXR_VR: session state %d", static_cast<int>(s.state));
                if (s.state == XR_SESSION_STATE_READY) {
                    auto begin = make<XrSessionBeginInfo>(XR_TYPE_SESSION_BEGIN_INFO);
                    begin.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                    s.active = check(xrBeginSession(s.session, &begin), "xrBeginSession");
                    s.previousDisplayTime = 0;
                    if (s.active && s.performanceSettings) {
                        PFN_xrPerfSettingsSetPerformanceLevelEXT setLevel = nullptr;
                        if (XR_SUCCEEDED(xrGetInstanceProcAddr(s.instance, "xrPerfSettingsSetPerformanceLevelEXT", reinterpret_cast<PFN_xrVoidFunction*>(&setLevel)))) {
                            setLevel(s.session, XR_PERF_SETTINGS_DOMAIN_CPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT);
                            setLevel(s.session, XR_PERF_SETTINGS_DOMAIN_GPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT);
                        }
                    }
                } else if (s.state == XR_SESSION_STATE_STOPPING) {
                    s.active = false;
                    check(xrEndSession(s.session), "xrEndSession");
                } else if (s.state == XR_SESSION_STATE_EXITING || s.state == XR_SESSION_STATE_LOSS_PENDING) {
                    s.active = false;
                    return false;
                }
            }
        }
    }

    bool Session::running() const
    {
        return impl->active;
    }

    bool Session::beginFrame()
    {
        Impl& s = *impl;
        s.layerReady = false;
        s.frame = make<XrFrameState>(XR_TYPE_FRAME_STATE);
        if (!check(xrWaitFrame(s.session, nullptr, &s.frame), "xrWaitFrame") || !check(xrBeginFrame(s.session, nullptr), "xrBeginFrame")) {
            return false;
        }
        s.framePending = true;
        // Just after waking, the headset can report no period for a frame.
        const XrDuration period = s.frame.predictedDisplayPeriod > 0 ? s.frame.predictedDisplayPeriod : XrDuration { 13888889 };
        const XrDuration elapsed = s.previousDisplayTime ? s.frame.predictedDisplayTime - s.previousDisplayTime : period;
        s.previousDisplayTime = s.frame.predictedDisplayTime;
        if (elapsed > period + period / 2) {
            s.missed += static_cast<int>((elapsed + period / 2) / period) - 1;
        }
        s.delta = std::clamp(static_cast<float>(static_cast<double>(elapsed) * 1e-9), 0.0f, 0.25f);
        return true;
    }

    float Session::frameDelta() const
    {
        return impl->delta;
    }

    bool Session::locateEyes(std::array<EyePose, 2>& eyes)
    {
        Impl& s = *impl;
        if (!s.framePending || !s.frame.shouldRender) {
            return false;
        }
        auto info = make<XrViewLocateInfo>(XR_TYPE_VIEW_LOCATE_INFO);
        info.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        info.displayTime = s.frame.predictedDisplayTime;
        info.space = s.space;
        auto state = make<XrViewState>(XR_TYPE_VIEW_STATE);
        s.views.fill(make<XrView>(XR_TYPE_VIEW));
        uint32_t count = 0;
        constexpr XrViewStateFlags needed = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
        if (!check(xrLocateViews(s.session, &info, &state, 2, &count, s.views.data()), "xrLocateViews") || count != 2 || (state.viewStateFlags & needed) != needed) {
            return false;
        }
        for (size_t i = 0; i < 2; i++) {
            const XrPosef& pose = s.views[i].pose;
            const XrQuaternionf& q = pose.orientation;
            EyePose& eye = eyes[i];
            eye.position = { pose.position.x, pose.position.y, pose.position.z };
            eye.right = rotateByQuaternion(q.x, q.y, q.z, q.w, { 1, 0, 0 });
            eye.up = rotateByQuaternion(q.x, q.y, q.z, q.w, { 0, 1, 0 });
            eye.back = rotateByQuaternion(q.x, q.y, q.z, q.w, { 0, 0, 1 });
            eye.tanLeft = std::tan(s.views[i].fov.angleLeft);
            eye.tanRight = std::tan(s.views[i].fov.angleRight);
            eye.tanUp = std::tan(s.views[i].fov.angleUp);
            eye.tanDown = std::tan(s.views[i].fov.angleDown);
        }
        s.layerReady = true;
        return true;
    }

    bool Session::beginEye(size_t index)
    {
        Impl& s = *impl;
        Impl::Eye& eye = s.eyes[index];
        uint32_t image = 0;
        if (!check(xrAcquireSwapchainImage(eye.swapchain, nullptr, &image), "xrAcquireSwapchainImage")) {
            s.layerReady = false;
            return false;
        }
        eye.acquired = true;
        auto wait = make<XrSwapchainImageWaitInfo>(XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO);
        wait.timeout = XR_INFINITE_DURATION;
        if (!check(xrWaitSwapchainImage(eye.swapchain, &wait), "xrWaitSwapchainImage")) {
            s.layerReady = false;
            return false;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, eye.framebuffers[image]);
        if (s.srgbControl) {
            glDisable(GL_FRAMEBUFFER_SRGB_EXT);
        }
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        return true;
    }

    void Session::endEye(size_t index)
    {
        Impl::Eye& eye = impl->eyes[index];
        if (!eye.acquired) {
            return;
        }
        eye.acquired = false;
        const GLenum unused[] = { GL_DEPTH_STENCIL_ATTACHMENT };
        glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, unused);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (!check(xrReleaseSwapchainImage(eye.swapchain, nullptr), "xrReleaseSwapchainImage")) {
            impl->layerReady = false;
        }
    }

    void Session::endFrame()
    {
        Impl& s = *impl;
        if (!s.framePending) {
            return;
        }
        s.framePending = false;
        std::array<XrCompositionLayerProjectionView, 2> projected;
        projected.fill(make<XrCompositionLayerProjectionView>(XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW));
        for (size_t i = 0; i < 2; i++) {
            projected[i].pose = s.views[i].pose;
            projected[i].fov = s.views[i].fov;
            projected[i].subImage.swapchain = s.eyes[i].swapchain;
            projected[i].subImage.imageRect.extent = { s.width, s.height };
        }
        auto layer = make<XrCompositionLayerProjection>(XR_TYPE_COMPOSITION_LAYER_PROJECTION);
        layer.space = s.space;
        layer.viewCount = 2;
        layer.views = projected.data();
        const XrCompositionLayerBaseHeader* layers[] = { reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer) };
        auto info = make<XrFrameEndInfo>(XR_TYPE_FRAME_END_INFO);
        info.displayTime = s.frame.predictedDisplayTime;
        info.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        info.layerCount = s.layerReady ? 1 : 0;
        info.layers = s.layerReady ? layers : nullptr;
        check(xrEndFrame(s.session, &info), "xrEndFrame");
    }

    bool Session::takeRecenter()
    {
        Impl& s = *impl;
        if (!s.recenter || s.frame.predictedDisplayTime < s.recenterTime) {
            return false;
        }
        s.recenter = false;
        return true;
    }

    int Session::width() const
    {
        return impl->width;
    }

    int Session::height() const
    {
        return impl->height;
    }

    float Session::refreshRate() const
    {
        const XrDuration period = impl->frame.predictedDisplayPeriod;
        return period > 0 ? static_cast<float>(1e9 / static_cast<double>(period)) : 0.0f;
    }

    int Session::takeMissedFrames()
    {
        const int result = impl->missed;
        impl->missed = 0;
        return result;
    }
}

#endif
