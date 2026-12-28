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
#include <utility>
#include <vector>

#ifndef GL_FRAMEBUFFER_SRGB_EXT
#define GL_FRAMEBUFFER_SRGB_EXT 0x8DB9
#endif

namespace vr {
    namespace {
        constexpr int MaxEyeSamples = 4;
        // OpenXR promises at least 16 layers. The world and the scope each take one of them.
        constexpr size_t MaxPanels = 14;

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

        void setPose(EyePose& target, const XrPosef& pose)
        {
            const XrQuaternionf& q = pose.orientation;
            target.position = { pose.position.x, pose.position.y, pose.position.z };
            target.right = rotateByQuaternion(q.x, q.y, q.z, q.w, { 1, 0, 0 });
            target.up = rotateByQuaternion(q.x, q.y, q.z, q.w, { 0, 1, 0 });
            target.back = rotateByQuaternion(q.x, q.y, q.z, q.w, { 0, 0, 1 });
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
        Eye sheet;
        GLuint sheetDepth = 0;
        bool sheetReady = false;
        Eye scope;
        GLuint scopeDepth = 0;
        bool scopeReady = false;
        GLuint maskProgram = 0;
        GLuint maskArray = 0;
        std::vector<Panel> panels;
        XrSpace headSpace = XR_NULL_HANDLE;
        GLuint pictureFramebuffer = 0;
        GLuint pictureColour = 0;
        GLuint pictureDepth = 0;
        GLint pictureReturn = 0;
        XrActionSet actions = XR_NULL_HANDLE;
        XrAction aimAction = XR_NULL_HANDLE;
        XrAction stickAction = XR_NULL_HANDLE;
        XrAction triggerAction = XR_NULL_HANDLE;
        XrAction gripAction = XR_NULL_HANDLE;
        std::array<std::pair<XrAction, uint32_t>, 5> buttonActions {};
        std::array<XrPath, 2> handPaths {};
        std::array<XrSpace, 2> aimSpaces {};
        std::array<uint32_t, 2> pulled {};
        int64_t format = 0;
        PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC textureMultisample = nullptr;
        std::array<XrView, 2> views {};
        GLuint depth = 0;
        GLsizei width = 0;
        GLsizei height = 0;
        GLsizei recommendedWidth = 0;
        GLsizei recommendedHeight = 0;
        GLsizei largestWidth = 0;
        GLsizei largestHeight = 0;
        int samples = MaxEyeSamples;
        float scale = 1;
        PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC storageMultisample = nullptr;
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
        bool createActions();
        bool createEyes();
        bool createEyeImages();
        bool createImages(Eye& target, GLsizei imageWidth, GLsizei imageHeight, GLuint depthBuffer, int smoothing);
        bool acquire(Eye& target);
        bool release(Eye& target);
        void destroyImages(Eye& target);
        void createMask();
        void drawMask();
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
        if (!check(xrCreateReferenceSpace(session, &spaceInfo, &space), "xrCreateReferenceSpace")) {
            return false;
        }
        spaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
        return check(xrCreateReferenceSpace(session, &spaceInfo, &headSpace), "xrCreateReferenceSpace");
    }

    bool Session::Impl::createActions()
    {
        auto setInfo = make<XrActionSetCreateInfo>(XR_TYPE_ACTION_SET_CREATE_INFO);
        SDL_strlcpy(setInfo.actionSetName, "game", sizeof(setInfo.actionSetName));
        SDL_strlcpy(setInfo.localizedActionSetName, "Deus Ex", sizeof(setInfo.localizedActionSetName));
        if (!check(xrCreateActionSet(instance, &setInfo, &actions), "xrCreateActionSet")) {
            return false;
        }
        auto path = [this](const char* text) {
            XrPath result = XR_NULL_PATH;
            check(xrStringToPath(instance, text, &result), text);
            return result;
        };
        handPaths = { path("/user/hand/left"), path("/user/hand/right") };
        auto create = [this](XrActionType type, const char* name, const char* label, XrAction& action) {
            auto info = make<XrActionCreateInfo>(XR_TYPE_ACTION_CREATE_INFO);
            info.actionType = type;
            info.countSubactionPaths = 2;
            info.subactionPaths = handPaths.data();
            SDL_strlcpy(info.actionName, name, sizeof(info.actionName));
            SDL_strlcpy(info.localizedActionName, label, sizeof(info.localizedActionName));
            return check(xrCreateAction(actions, &info, &action), "xrCreateAction");
        };
        buttonActions[0].second = BUTTON_Stick;
        buttonActions[1].second = BUTTON_Lower;
        buttonActions[2].second = BUTTON_Upper;
        buttonActions[3].second = BUTTON_ThumbRest;
        buttonActions[4].second = BUTTON_Menu;
        if (!create(XR_ACTION_TYPE_POSE_INPUT, "aim", "Point", aimAction)
            || !create(XR_ACTION_TYPE_VECTOR2F_INPUT, "stick", "Thumbstick", stickAction)
            || !create(XR_ACTION_TYPE_FLOAT_INPUT, "trigger", "Trigger", triggerAction)
            || !create(XR_ACTION_TYPE_FLOAT_INPUT, "grip", "Grip", gripAction)
            || !create(XR_ACTION_TYPE_BOOLEAN_INPUT, "stick_click", "Thumbstick click", buttonActions[0].first)
            || !create(XR_ACTION_TYPE_BOOLEAN_INPUT, "lower_button", "Lower button", buttonActions[1].first)
            || !create(XR_ACTION_TYPE_BOOLEAN_INPUT, "upper_button", "Upper button", buttonActions[2].first)
            || !create(XR_ACTION_TYPE_BOOLEAN_INPUT, "thumb_rest", "Thumb rest", buttonActions[3].first)
            || !create(XR_ACTION_TYPE_BOOLEAN_INPUT, "menu_button", "Menu", buttonActions[4].first)) {
            return false;
        }
        const std::vector<XrActionSuggestedBinding> bindings {
            { aimAction, path("/user/hand/left/input/aim/pose") },
            { aimAction, path("/user/hand/right/input/aim/pose") },
            { stickAction, path("/user/hand/left/input/thumbstick") },
            { stickAction, path("/user/hand/right/input/thumbstick") },
            { triggerAction, path("/user/hand/left/input/trigger/value") },
            { triggerAction, path("/user/hand/right/input/trigger/value") },
            { gripAction, path("/user/hand/left/input/squeeze/value") },
            { gripAction, path("/user/hand/right/input/squeeze/value") },
            { buttonActions[0].first, path("/user/hand/left/input/thumbstick/click") },
            { buttonActions[0].first, path("/user/hand/right/input/thumbstick/click") },
            { buttonActions[1].first, path("/user/hand/left/input/x/click") },
            { buttonActions[1].first, path("/user/hand/right/input/a/click") },
            { buttonActions[2].first, path("/user/hand/left/input/y/click") },
            { buttonActions[2].first, path("/user/hand/right/input/b/click") },
            { buttonActions[3].first, path("/user/hand/left/input/thumbrest/touch") },
            { buttonActions[3].first, path("/user/hand/right/input/thumbrest/touch") },
            { buttonActions[4].first, path("/user/hand/left/input/menu/click") },
        };
        auto suggested = make<XrInteractionProfileSuggestedBinding>(XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING);
        suggested.interactionProfile = path("/interaction_profiles/oculus/touch_controller");
        suggested.countSuggestedBindings = static_cast<uint32_t>(bindings.size());
        suggested.suggestedBindings = bindings.data();
        if (!check(xrSuggestInteractionProfileBindings(instance, &suggested), "suggesting the controls")) {
            return false;
        }
        for (size_t i = 0; i < 2; i++) {
            auto spaceInfo = make<XrActionSpaceCreateInfo>(XR_TYPE_ACTION_SPACE_CREATE_INFO);
            spaceInfo.action = aimAction;
            spaceInfo.subactionPath = handPaths[i];
            spaceInfo.poseInActionSpace.orientation.w = 1.0f;
            if (!check(xrCreateActionSpace(session, &spaceInfo, &aimSpaces[i]), "xrCreateActionSpace")) {
                return false;
            }
        }
        auto attach = make<XrSessionActionSetsAttachInfo>(XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO);
        attach.countActionSets = 1;
        attach.actionSets = &actions;
        return check(xrAttachSessionActionSets(session, &attach), "xrAttachSessionActionSets");
    }

    bool Session::Impl::createEyes()
    {
        uint32_t count = 0;
        std::array<XrViewConfigurationView, 2> config;
        config.fill(make<XrViewConfigurationView>(XR_TYPE_VIEW_CONFIGURATION_VIEW));
        if (!check(xrEnumerateViewConfigurationViews(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &count, config.data()), "reading the eye size") || count != 2) {
            return false;
        }
        recommendedWidth = static_cast<GLsizei>(config[0].recommendedImageRectWidth);
        recommendedHeight = static_cast<GLsizei>(config[0].recommendedImageRectHeight);
        largestWidth = static_cast<GLsizei>(config[0].maxImageRectWidth);
        largestHeight = static_cast<GLsizei>(config[0].maxImageRectHeight);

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

        format = wanted;
        textureMultisample = reinterpret_cast<PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC>(eglGetProcAddress("glFramebufferTexture2DMultisampleEXT"));
        storageMultisample = reinterpret_cast<PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC>(eglGetProcAddress("glRenderbufferStorageMultisampleEXT"));
        if (!hasGlExtension("GL_EXT_multisampled_render_to_texture") || !textureMultisample) {
            storageMultisample = nullptr;
        }
        if (!createEyeImages()) {
            return false;
        }
        glGenRenderbuffers(1, &sheetDepth);
        glBindRenderbuffer(GL_RENDERBUFFER, sheetDepth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, SheetWidth, SheetHeight);
        if (!createImages(sheet, SheetWidth, SheetHeight, sheetDepth, 1)) {
            return false;
        }
        const int smoothing = storageMultisample ? MaxEyeSamples : 1;
        glGenRenderbuffers(1, &scopeDepth);
        glBindRenderbuffer(GL_RENDERBUFFER, scopeDepth);
        if (smoothing > 1) {
            storageMultisample(GL_RENDERBUFFER, smoothing, GL_DEPTH24_STENCIL8, ScopeSize, ScopeSize);
        } else {
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, ScopeSize, ScopeSize);
        }
        if (!createImages(scope, ScopeSize, ScopeSize, scopeDepth, smoothing)) {
            return false;
        }
        createMask();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        SDL_Log("DeusExXR_VR: ready, srgbControl=%d", srgbControl ? 1 : 0);
        return true;
    }

    bool Session::Impl::createEyeImages()
    {
        // Whole blocks of 16 pixels suit the graphics chip's tiles.
        auto sized = [this](GLsizei recommended, GLsizei largest) {
            const GLsizei wanted = static_cast<GLsizei>(std::lround(static_cast<float>(recommended) * scale / 16.0f)) * 16;
            return std::min(wanted, largest);
        };
        width = sized(recommendedWidth, largestWidth);
        height = sized(recommendedHeight, largestHeight);
        const int smoothing = storageMultisample ? samples : 1;
        glGenRenderbuffers(1, &depth);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        if (smoothing > 1) {
            storageMultisample(GL_RENDERBUFFER, smoothing, GL_DEPTH24_STENCIL8, width, height);
        } else {
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
        }
        for (Eye& eye : eyes) {
            if (!createImages(eye, width, height, depth, smoothing)) {
                return false;
            }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        SDL_Log("DeusExXR_VR: %dx%d per eye, smoothing=%d", width, height, smoothing);
        return true;
    }

    void Session::setEyeQuality(int samples, float scale)
    {
        Impl& s = *impl;
        samples = std::clamp(samples, 1, MaxEyeSamples);
        if (samples == s.samples && scale == s.scale) {
            return;
        }
        const int oldSamples = std::exchange(s.samples, samples);
        const float oldScale = std::exchange(s.scale, scale);
        auto rebuild = [&s] {
            for (Impl::Eye& eye : s.eyes) {
                s.destroyImages(eye);
            }
            glDeleteRenderbuffers(1, &s.depth);
            s.depth = 0;
            return s.createEyeImages();
        };
        if (!rebuild()) {
            s.samples = oldSamples;
            s.scale = oldScale;
            rebuild();
        }
    }

    bool Session::Impl::createImages(Eye& target, GLsizei imageWidth, GLsizei imageHeight, GLuint depthBuffer, int smoothing)
    {
        auto info = make<XrSwapchainCreateInfo>(XR_TYPE_SWAPCHAIN_CREATE_INFO);
        info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        info.format = format;
        info.sampleCount = 1;
        info.width = static_cast<uint32_t>(imageWidth);
        info.height = static_cast<uint32_t>(imageHeight);
        info.faceCount = 1;
        info.arraySize = 1;
        info.mipCount = 1;
        uint32_t count = 0;
        if (!check(xrCreateSwapchain(session, &info, &target.swapchain), "xrCreateSwapchain")
            || !check(xrEnumerateSwapchainImages(target.swapchain, 0, &count, nullptr), "listing images")) {
            return false;
        }
        std::vector<XrSwapchainImageOpenGLESKHR> images(count, make<XrSwapchainImageOpenGLESKHR>(XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR));
        if (!check(xrEnumerateSwapchainImages(target.swapchain, count, &count, reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())), "listing images")) {
            return false;
        }
        target.framebuffers.resize(images.size());
        glGenFramebuffers(static_cast<GLsizei>(images.size()), target.framebuffers.data());
        for (size_t i = 0; i < images.size(); i++) {
            glBindTexture(GL_TEXTURE_2D, images[i].image);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindTexture(GL_TEXTURE_2D, 0);
            glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffers[i]);
            if (smoothing > 1) {
                textureMultisample(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, images[i].image, 0, smoothing);
            } else {
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, images[i].image, 0);
            }
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depthBuffer);
            const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
            if (status != GL_FRAMEBUFFER_COMPLETE) {
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: image %d cannot be drawn to (0x%x)", static_cast<int>(i), status);
                return false;
            }
        }
        return true;
    }

    bool Session::Impl::acquire(Eye& target)
    {
        uint32_t image = 0;
        if (!check(xrAcquireSwapchainImage(target.swapchain, nullptr, &image), "xrAcquireSwapchainImage")) {
            return false;
        }
        target.acquired = true;
        auto wait = make<XrSwapchainImageWaitInfo>(XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO);
        wait.timeout = XR_INFINITE_DURATION;
        if (!check(xrWaitSwapchainImage(target.swapchain, &wait), "xrWaitSwapchainImage")) {
            return false;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffers[image]);
        if (srgbControl) {
            glDisable(GL_FRAMEBUFFER_SRGB_EXT);
        }
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        return true;
    }

    bool Session::Impl::release(Eye& target)
    {
        if (!target.acquired) {
            return false;
        }
        target.acquired = false;
        const GLenum unused[] = { GL_DEPTH_STENCIL_ATTACHMENT };
        glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, unused);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return check(xrReleaseSwapchainImage(target.swapchain, nullptr), "xrReleaseSwapchainImage");
    }

    void Session::Impl::destroyImages(Eye& target)
    {
        if (!target.framebuffers.empty()) {
            glDeleteFramebuffers(static_cast<GLsizei>(target.framebuffers.size()), target.framebuffers.data());
        }
        if (target.swapchain != XR_NULL_HANDLE) {
            xrDestroySwapchain(target.swapchain);
        }
        target = {};
    }

    void Session::Impl::createMask()
    {
        const char* corners = R"(#version 300 es
out vec2 place;
void main()
{
    place = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    gl_Position = vec4(place, 0.0, 1.0);
})";
        // Multiplies the colour already there, and replaces its opacity: a dark rim around the glass,
        // and nothing outside it.
        const char* round = R"(#version 300 es
precision highp float;
in vec2 place;
out vec4 value;
void main()
{
    float radius = length(place);
    float glass = 1.0 - smoothstep(0.925, 0.94, radius);
    value = vec4(vec3(glass), 1.0 - smoothstep(0.985, 0.998, radius));
})";
        maskProgram = glCreateProgram();
        for (const auto& [kind, text] : { std::pair { GL_VERTEX_SHADER, corners }, std::pair { GL_FRAGMENT_SHADER, round } }) {
            const GLuint shader = glCreateShader(static_cast<GLenum>(kind));
            glShaderSource(shader, 1, &text, nullptr);
            glCompileShader(shader);
            glAttachShader(maskProgram, shader);
            glDeleteShader(shader);
        }
        glLinkProgram(maskProgram);
        GLint linked = GL_FALSE;
        glGetProgramiv(maskProgram, GL_LINK_STATUS, &linked);
        if (!linked) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: the scope mask does not compile");
        }
        glGenVertexArrays(1, &maskArray);
    }

    // The renderer keeps track of its own GL state, so everything changed here is put back.
    void Session::Impl::drawMask()
    {
        GLint program = 0;
        GLint array = 0;
        GLint source = 0;
        GLint target = 0;
        GLint sourceAlpha = 0;
        GLint targetAlpha = 0;
        GLboolean depthWrite = GL_TRUE;
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &array);
        glGetIntegerv(GL_BLEND_SRC_RGB, &source);
        glGetIntegerv(GL_BLEND_DST_RGB, &target);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &sourceAlpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &targetAlpha);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
        std::array<std::pair<GLenum, GLboolean>, 5> switches { { { GL_BLEND, GL_TRUE }, { GL_DEPTH_TEST, GL_TRUE }, { GL_CULL_FACE, GL_TRUE }, { GL_SCISSOR_TEST, GL_TRUE }, { GL_STENCIL_TEST, GL_TRUE } } };
        for (auto& [name, on] : switches) {
            on = glIsEnabled(name);
            glDisable(name);
        }
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ONE, GL_ZERO);
        glDepthMask(GL_FALSE);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glViewport(0, 0, ScopeSize, ScopeSize);
        glUseProgram(maskProgram);
        glBindVertexArray(maskArray);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(static_cast<GLuint>(array));
        glUseProgram(static_cast<GLuint>(program));
        glDepthMask(depthWrite);
        glBlendFuncSeparate(static_cast<GLenum>(source), static_cast<GLenum>(target), static_cast<GLenum>(sourceAlpha), static_cast<GLenum>(targetAlpha));
        for (const auto& [name, on] : switches) {
            if (on) {
                glEnable(name);
            } else {
                glDisable(name);
            }
        }
    }

    void Session::Impl::destroy()
    {
        for (Eye& eye : eyes) {
            destroyImages(eye);
        }
        destroyImages(sheet);
        destroyImages(scope);
        glDeleteRenderbuffers(1, &scopeDepth);
        glDeleteProgram(maskProgram);
        glDeleteVertexArrays(1, &maskArray);
        glDeleteRenderbuffers(1, &depth);
        glDeleteRenderbuffers(1, &sheetDepth);
        glDeleteRenderbuffers(1, &pictureDepth);
        glDeleteRenderbuffers(1, &pictureColour);
        glDeleteFramebuffers(1, &pictureFramebuffer);
        for (XrSpace aimSpace : aimSpaces) {
            if (aimSpace != XR_NULL_HANDLE) {
                xrDestroySpace(aimSpace);
            }
        }
        if (actions != XR_NULL_HANDLE) {
            xrDestroyActionSet(actions);
        }
        if (headSpace != XR_NULL_HANDLE) {
            xrDestroySpace(headSpace);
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
        if (!result->impl->createInstance() || !result->impl->createSession() || !result->impl->createActions() || !result->impl->createEyes()) {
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

    bool Session::focused() const
    {
        return impl->state == XR_SESSION_STATE_FOCUSED;
    }

    bool Session::beginFrame()
    {
        Impl& s = *impl;
        s.layerReady = false;
        s.sheetReady = false;
        s.scopeReady = false;
        s.panels.clear();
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
        s.layerReady = false;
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
            EyePose& eye = eyes[i];
            setPose(eye, s.views[i].pose);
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
        if (!s.acquire(s.eyes[index])) {
            s.layerReady = false;
            return false;
        }
        return true;
    }

    void Session::endEye(size_t index)
    {
        if (!impl->release(impl->eyes[index])) {
            impl->layerReady = false;
        }
    }

    void Session::readHands(std::array<HandState, 2>& hands)
    {
        Impl& s = *impl;
        hands = {};
        if (!s.framePending) {
            return;
        }
        const XrActiveActionSet active { s.actions, XR_NULL_PATH };
        auto sync = make<XrActionsSyncInfo>(XR_TYPE_ACTIONS_SYNC_INFO);
        sync.countActiveActionSets = 1;
        sync.activeActionSets = &active;
        // Without focus, for example while the headset's own menu is open, nothing is held.
        if (xrSyncActions(s.session, &sync) != XR_SUCCESS) {
            s.pulled = {};
            return;
        }
        for (size_t i = 0; i < 2; i++) {
            HandState& hand = hands[i];
            auto get = make<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);
            get.subactionPath = s.handPaths[i];

            get.action = s.stickAction;
            auto stick = make<XrActionStateVector2f>(XR_TYPE_ACTION_STATE_VECTOR2F);
            if (XR_SUCCEEDED(xrGetActionStateVector2f(s.session, &get, &stick)) && stick.isActive) {
                hand.stickX = stick.currentState.x;
                hand.stickY = stick.currentState.y;
            }
            // A pull counts from 55% and ends below 40%, so it cannot flicker in between.
            auto pull = [&](XrAction action, uint32_t button) {
                get.action = action;
                auto value = make<XrActionStateFloat>(XR_TYPE_ACTION_STATE_FLOAT);
                const bool known = XR_SUCCEEDED(xrGetActionStateFloat(s.session, &get, &value)) && value.isActive;
                const float limit = (s.pulled[i] & button) ? 0.4f : 0.55f;
                if (known && value.currentState > limit) {
                    s.pulled[i] |= button;
                } else {
                    s.pulled[i] &= ~button;
                }
            };
            pull(s.triggerAction, BUTTON_Trigger);
            pull(s.gripAction, BUTTON_Grip);
            hand.buttons = s.pulled[i];
            for (const auto& [action, button] : s.buttonActions) {
                get.action = action;
                auto value = make<XrActionStateBoolean>(XR_TYPE_ACTION_STATE_BOOLEAN);
                if (XR_SUCCEEDED(xrGetActionStateBoolean(s.session, &get, &value)) && value.isActive && value.currentState) {
                    hand.buttons |= button;
                }
            }
            auto place = make<XrSpaceLocation>(XR_TYPE_SPACE_LOCATION);
            constexpr XrSpaceLocationFlags needed = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
            if (XR_SUCCEEDED(xrLocateSpace(s.aimSpaces[i], s.space, s.frame.predictedDisplayTime, &place)) && (place.locationFlags & needed) == needed) {
                setPose(hand.aim, place.pose);
                hand.tracked = true;
            }
        }
    }

    bool Session::beginSheet()
    {
        if (!impl->framePending || !impl->acquire(impl->sheet)) {
            impl->release(impl->sheet);
            return false;
        }
        return true;
    }

    void Session::endSheet()
    {
        impl->sheetReady = impl->release(impl->sheet);
    }

    bool Session::beginScope()
    {
        if (!impl->framePending || !impl->acquire(impl->scope)) {
            impl->release(impl->scope);
            return false;
        }
        return true;
    }

    void Session::roundScope()
    {
        impl->drawMask();
    }

    void Session::endScope()
    {
        impl->scopeReady = impl->release(impl->scope);
    }

    void Session::showPanel(const Panel& panel)
    {
        if (impl->panels.size() < MaxPanels && panel.sheetWidth > 0 && panel.sheetHeight > 0) {
            impl->panels.push_back(panel);
        }
    }

    bool Session::beginPicture(int pictureWidth, int pictureHeight)
    {
        Impl& s = *impl;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &s.pictureReturn);
        if (!s.pictureFramebuffer) {
            glGenFramebuffers(1, &s.pictureFramebuffer);
            glGenRenderbuffers(1, &s.pictureColour);
            glGenRenderbuffers(1, &s.pictureDepth);
        }
        glBindRenderbuffer(GL_RENDERBUFFER, s.pictureColour);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, pictureWidth, pictureHeight);
        glBindRenderbuffer(GL_RENDERBUFFER, s.pictureDepth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, pictureWidth, pictureHeight);
        glBindFramebuffer(GL_FRAMEBUFFER, s.pictureFramebuffer);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, s.pictureColour);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, s.pictureDepth);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            endPicture();
            return false;
        }
        return true;
    }

    void Session::endPicture()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(impl->pictureReturn));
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
        std::vector<const XrCompositionLayerBaseHeader*> layers;
        if (s.layerReady) {
            layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer));
        }
        std::vector<XrCompositionLayerQuad> quads;
        quads.reserve(s.panels.size() + 1);
        if (s.scopeReady) {
            constexpr float distance = 2.0f;
            auto quad = make<XrCompositionLayerQuad>(XR_TYPE_COMPOSITION_LAYER_QUAD);
            quad.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
            quad.space = s.headSpace;
            quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
            quad.subImage.swapchain = s.scope.swapchain;
            quad.subImage.imageRect.extent = { ScopeSize, ScopeSize };
            quad.pose.orientation = { 0, 0, 0, 1 };
            quad.pose.position = { 0, 0, -distance };
            quad.size = { 2 * ScopeTangent * distance, 2 * ScopeTangent * distance };
            quads.push_back(quad);
            layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quads.back()));
        }
        for (const Panel& panel : s.panels) {
            if (!s.sheetReady) {
                break;
            }
            auto quad = make<XrCompositionLayerQuad>(XR_TYPE_COMPOSITION_LAYER_QUAD);
            quad.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
            quad.space = panel.followsHead ? s.headSpace : s.space;
            quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
            quad.subImage.swapchain = s.sheet.swapchain;
            // OpenGL counts rows from the bottom.
            quad.subImage.imageRect.offset = { panel.sheetX, SheetHeight - panel.sheetY - panel.sheetHeight };
            quad.subImage.imageRect.extent = { panel.sheetWidth, panel.sheetHeight };
            quad.pose.orientation = { 0, std::sin(panel.yaw * 0.5f), 0, std::cos(panel.yaw * 0.5f) };
            quad.pose.position = { panel.position.x, panel.position.y, panel.position.z };
            quad.size = { panel.width, panel.height };
            quads.push_back(quad);
            layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quads.back()));
        }
        auto info = make<XrFrameEndInfo>(XR_TYPE_FRAME_END_INFO);
        info.displayTime = s.frame.predictedDisplayTime;
        info.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        info.layerCount = static_cast<uint32_t>(layers.size());
        info.layers = layers.empty() ? nullptr : layers.data();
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
