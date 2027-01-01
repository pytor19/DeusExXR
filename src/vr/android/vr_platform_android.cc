#ifdef __ANDROID__

#include "vr/vr_platform.h"
#include "vr/vr_session.h"

#include "game/sdl.h"

#include <unistd.h>

namespace vr {
    namespace {
        EGLDisplay eglScreen = EGL_NO_DISPLAY;
        EGLConfig eglChosen = nullptr;
        EGLContext eglGame = EGL_NO_CONTEXT;
        EGLSurface eglDummy = EGL_NO_SURFACE;

        JavaVM* javaVm = nullptr;
        jobject activity = nullptr;
        PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC textureMultisample = nullptr;
        PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC storageMultisample = nullptr;
    }

    std::unique_ptr<GlContext> GlContext::create(SDL_Window*)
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
}

namespace vr::platform {
    bool startLoader()
    {
        JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        jobject local = static_cast<jobject>(SDL_AndroidGetActivity());
        if (!env || !local || env->GetJavaVM(&javaVm) != JNI_OK) {
            return false;
        }
        activity = env->NewGlobalRef(local);
        env->DeleteLocalRef(local);

        PFN_xrInitializeLoaderKHR initializeLoader = nullptr;
        if (!check(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", reinterpret_cast<PFN_xrVoidFunction*>(&initializeLoader)), "finding the loader")) {
            return false;
        }
        auto loaderInfo = make<XrLoaderInitInfoAndroidKHR>(XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR);
        loaderInfo.applicationVM = javaVm;
        loaderInfo.applicationContext = activity;
        return check(initializeLoader(reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR*>(&loaderInfo)), "xrInitializeLoaderKHR");
    }

    void stopLoader()
    {
        if (activity) {
            if (JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv())) {
                env->DeleteGlobalRef(activity);
            }
            activity = nullptr;
        }
    }

    std::vector<const char*> requiredExtensions()
    {
        return { XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME, XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME };
    }

    const void* instanceInfo()
    {
        static auto info = make<XrInstanceCreateInfoAndroidKHR>(XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR);
        info.applicationVM = javaVm;
        info.applicationActivity = activity;
        return &info;
    }

    const void* graphicsBinding(XrInstance instance, XrSystemId system)
    {
        PFN_xrGetOpenGLESGraphicsRequirementsKHR getRequirements = nullptr;
        if (!check(xrGetInstanceProcAddr(instance, "xrGetOpenGLESGraphicsRequirementsKHR", reinterpret_cast<PFN_xrVoidFunction*>(&getRequirements)), "finding the graphics requirements")) {
            return nullptr;
        }
        auto requirements = make<XrGraphicsRequirementsOpenGLESKHR>(XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR);
        if (!check(getRequirements(instance, system, &requirements), "reading the graphics requirements")) {
            return nullptr;
        }
        static auto binding = make<XrGraphicsBindingOpenGLESAndroidKHR>(XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR);
        binding.display = eglScreen;
        binding.config = eglChosen;
        binding.context = eglGame;
        return &binding;
    }

    void markGameThread(XrInstance instance, XrSession session)
    {
        PFN_xrSetAndroidApplicationThreadKHR mark = nullptr;
        if (XR_FAILED(xrGetInstanceProcAddr(instance, "xrSetAndroidApplicationThreadKHR", reinterpret_cast<PFN_xrVoidFunction*>(&mark))) || !mark) {
            return;
        }
        const uint32_t self = static_cast<uint32_t>(gettid());
        check(mark(session, XR_ANDROID_THREAD_TYPE_APPLICATION_MAIN_KHR, self), "marking the game's thread");
        check(mark(session, XR_ANDROID_THREAD_TYPE_RENDERER_MAIN_KHR, self), "marking the drawing thread");
    }

    // PERF:fast-helpers
    void markHelperThread(XrInstance instance, XrSession session, int thread)
    {
        PFN_xrSetAndroidApplicationThreadKHR mark = nullptr;
        if (XR_FAILED(xrGetInstanceProcAddr(instance, "xrSetAndroidApplicationThreadKHR", reinterpret_cast<PFN_xrVoidFunction*>(&mark))) || !mark) {
            return;
        }
        check(mark(session, XR_ANDROID_THREAD_TYPE_RENDERER_WORKER_KHR, static_cast<uint32_t>(thread)), "marking a helper thread");
    }

    std::vector<const char*> optionalExtensions()
    {
        return { XR_FB_FOVEATION_EXTENSION_NAME, XR_FB_FOVEATION_CONFIGURATION_EXTENSION_NAME, XR_FB_SWAPCHAIN_UPDATE_STATE_EXTENSION_NAME,
            XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME, XR_KHR_ANDROID_THREAD_SETTINGS_EXTENSION_NAME };
    }

    bool bridged()
    {
        return false;
    }

    int64_t bridgeFormat()
    {
        return 0;
    }

    std::unique_ptr<Bridge> createBridge(XrSwapchain, GLsizei, GLsizei)
    {
        return nullptr;
    }

    bool srgbControl()
    {
        return hasGlExtension("GL_EXT_sRGB_write_control");
    }

    DirectSmoothing directSmoothing()
    {
        textureMultisample = reinterpret_cast<PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC>(eglGetProcAddress("glFramebufferTexture2DMultisampleEXT"));
        storageMultisample = reinterpret_cast<PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC>(eglGetProcAddress("glRenderbufferStorageMultisampleEXT"));
        if (!hasGlExtension("GL_EXT_multisampled_render_to_texture") || !textureMultisample || !storageMultisample) {
            return {};
        }
        DirectSmoothing result;
        result.storage = [](int samples, GLenum format, GLsizei width, GLsizei height) {
            storageMultisample(GL_RENDERBUFFER, samples, format, width, height);
        };
        result.attach = [](GLuint texture, int samples) {
            textureMultisample(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0, samples);
        };
        return result;
    }

    BothEyes bothEyes()
    {
        static const auto plain = reinterpret_cast<PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC>(eglGetProcAddress("glFramebufferTextureMultiviewOVR"));
        static const auto smooth = reinterpret_cast<PFNGLFRAMEBUFFERTEXTUREMULTISAMPLEMULTIVIEWOVRPROC>(eglGetProcAddress("glFramebufferTextureMultisampleMultiviewOVR"));
        BothEyes result;
        if (!hasGlExtension("GL_OVR_multiview2") || !hasGlExtension("GL_OVR_multiview_multisampled_render_to_texture") || !plain || !smooth) {
            return result;
        }
        result.direct = true;
        result.attach = [](GLenum attachment, GLuint texture, int samples) {
            if (samples > 1) {
                smooth(GL_FRAMEBUFFER, attachment, texture, 0, samples, 0, 2);
            } else {
                plain(GL_FRAMEBUFFER, attachment, texture, 0, 0, 2);
            }
        };
        return result;
    }

    void discardDepth()
    {
        const GLenum unused[] = { GL_DEPTH_STENCIL_ATTACHMENT };
        glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, unused);
    }

    // When Android brings the app back from a pause, SDL swaps the context of its own window in or leaves none.
    // Everything drawn after that would be lost, and the headset would keep showing the last pictures.
    void keepContext()
    {
        if (eglGame == EGL_NO_CONTEXT || eglGetCurrentContext() == eglGame) {
            return;
        }
        const bool kept = eglMakeCurrent(eglScreen, eglDummy, eglDummy, eglGame) == EGL_TRUE;
        SDL_Log("DeusExXR_VR: the drawing context was taken away, %s", kept ? "taken back" : "and could not be taken back");
    }

    void mirror(GLuint, int, int)
    {
    }

    void showMirror()
    {
    }

    std::string download(const char* address)
    {
        JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
        std::string text;
        if (!env || !activity) {
            return text;
        }
        jclass cls = env->GetObjectClass(activity);
        if (jmethodID method = env->GetStaticMethodID(cls, "download", "(Ljava/lang/String;)Ljava/lang/String;")) {
            jstring from = env->NewStringUTF(address);
            if (jstring result = static_cast<jstring>(env->CallStaticObjectMethod(cls, method, from))) {
                const char* raw = env->GetStringUTFChars(result, nullptr);
                text = raw ? raw : "";
                env->ReleaseStringUTFChars(result, raw);
                env->DeleteLocalRef(result);
            }
            env->DeleteLocalRef(from);
        }
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(activity);
        return text;
    }
}

#endif
