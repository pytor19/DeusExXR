#include "engine/ladder_hooks.h"
#include "game/vr_play.h"
#ifdef _WIN32
#include "vr/windows/game_setup.h"
#include "vr/windows/steamvr.h"
#endif

#include <glad/gl.h>

namespace game {
    namespace {
        class Display final : public VrDisplay {
        public:
            explicit Display(SDL_Window* target)
                : target_(target)
            {
            }

            SDL_Window* window() const override
            {
                return target_;
            }

            // The session goes first.
            std::unique_ptr<vr::GlContext> context;
            std::unique_ptr<vr::Session> session;

        private:
            SDL_Window* target_;
        };

        SDL_Window* createWindow(int width, int height, SDL_WindowFlags flags)
        {
            if (pcVr) {
                // The PC runtimes need a newer version than the game itself.
                SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
                return SDL_CreateWindow("DeusExXR", width, height, flags);
            }
            SDL_PropertiesID properties = SDL_CreateProperties();
            SDL_SetStringProperty(properties, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Deus Ex");
            SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, width);
            SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, height);
            SDL_SetBooleanProperty(properties, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN, true);
            SDL_SetBooleanProperty(properties, SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN, true);
            SDL_Window* window = SDL_CreateWindowWithProperties(properties);
            SDL_DestroyProperties(properties);
            return window;
        }
    }

    bool VrOptions::parse(int argc, char** argv, int& i)
    {
        const std::string_view arg = argv[i];
        if (arg == "--vr") {
            on = true;
        } else if (arg == "--no-vr") {
            on = false;
        } else if (arg == "--steamvr" && i + 1 < argc) {
            steamVr = argv[++i];
        } else {
            return false;
        }
        return true;
    }

    void VrDisplay::beforeStart(const VrOptions& options)
    {
        if (options.on) {
            // The headset session must keep answering while Android has the app paused.
            SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "0");
            // On a PC, the game's window need not be in front while somebody plays in the headset.
            SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        }
    }

#ifdef _WIN32
    std::optional<int> VrDisplay::prepare(const VrOptions& options, std::string& gameDir)
    {
        vr::windows::startLog();
        if (!options.steamVr.empty()) {
            return vr::windows::registerWithSteamVr(options.steamVr == "add") ? 0 : 1;
        }
        gameDir = vr::windows::locateGame(gameDir).string();
        if (gameDir.empty()) {
            return 1;
        }
        if (const std::string problem = vr::windows::prepareScripts(); !problem.empty()) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", problem.c_str());
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "DeusExXR", problem.c_str(), nullptr);
            return 1;
        }
        return std::nullopt;
    }
#else
    std::optional<int> VrDisplay::prepare(const VrOptions&, std::string&)
    {
        return std::nullopt;
    }
#endif

    std::unique_ptr<VrDisplay> VrDisplay::open(int width, int height, SDL_WindowFlags flags)
    {
        SDL_Window* window = createWindow(width, height, flags);
        if (!window) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: no window: %s", SDL_GetError());
            return nullptr;
        }
        auto display = std::make_unique<Display>(window);
        display->context = vr::GlContext::create(window);
        if (pcVr && display->context && !gladLoadGL(reinterpret_cast<GLADloadfunc>(SDL_GL_GetProcAddress))) {
            display->context.reset();
        }
        display->session = display->context ? vr::Session::create() : nullptr;
        if (!display->session) {
            if (pcVr) {
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "DeusExXR", "No headset was found. Connect it, start SteamVR or your headset's own software, and try again.", window);
            }
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: the headset view could not start");
            return nullptr;
        }
        return display;
    }

    std::unique_ptr<VrGame> VrGame::create(VrDisplay& display, const VrHost& host)
    {
        dx::ladderHooks().handAims = true;
        // Rain in mods destroys hundreds of objects a second. Neither changes what the game does.
        dx::objects::cacheClassExports = true;
#ifdef __ANDROID__
        dx::World::liveRuntimeScrub = true;
#endif
        return std::make_unique<VrPlay>(static_cast<Display&>(display).session.get(), host);
    }

    bool VrGame::testCommand(VrGame* running, const VrHost& host, const std::string& verb, const std::string& rest)
    {
        if (running) {
            return static_cast<VrPlay*>(running)->runTestCommand(verb, rest);
        }
        return VrPlay(nullptr, host).runTestCommand(verb, rest);
    }
}
