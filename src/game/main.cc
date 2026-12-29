#include "audio/audio.h"
#include "core/config.h"
#include "core/objects.h"
#include "core/prof_clock.h"
#include "core/url.h"
#include "core/vm.h"
#include "deusex/deusex.h"
#include "engine/actor.h"
#include "engine/actor_selection.h"
#include "engine/canvas_hooks.h"
#include "engine/console.h"
#include "engine/input.h"
#include "engine/props_deusex.h"
#include "engine/props_extension.h"
#include "engine/resources.h"
#include "engine/rumble_hooks.h"
#include "engine/savegame.h"
#include "engine/ladder_hooks.h"
#include "engine/spawn_hooks.h"
#include "engine/world.h"
#include "extension/extension.h"
#include "game/gyro_aim.h"
#include "game/perf_overlay.h"
#include "game/rumble.h"
#include "game/touch_overlay.h"
#include "game/vr_completion.h"
#include "game/vr_effects.h"
#include "game/vr_graphics.h"
#include "game/vr_gun.h"
#include "game/vr_tracker.h"
#include "game/vr_update.h"
#ifdef OPENDEX_HAS_DXLAUNCHER
#include "launcher/opende_launcher.h"
#endif
#include "render/lighting.h"
#include "render/scene_renderer.h"
#ifdef OPENDEX_HAS_VR
#include "vr/vr_session.h"
#ifdef _WIN32
#include "vr/windows/game_setup.h"
#include "vr/windows/steamvr.h"
#endif
#endif

#ifdef OPENDE_PGO_GEN
#include <cerrno>
extern "C" int __llvm_profile_write_file(void);
extern "C" void __llvm_profile_set_filename(const char* Name);
#endif

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <glad/gl.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#endif
#ifdef __ANDROID__
#include <jni.h>
#include <sys/stat.h>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {
#ifdef __EMSCRIPTEN__
    constexpr bool browser = true;
#else
    constexpr bool browser = false;
#endif

    // On a PC, the window next to the headset view only shows what the player sees.
#if defined(OPENDEX_HAS_VR) && defined(_WIN32)
    constexpr bool pcVr = true;
#else
    constexpr bool pcVr = false;
#endif

    uint8_t translateKey(SDL_Keycode key)
    {
        if (key >= SDLK_A && key <= SDLK_Z) {
            return static_cast<uint8_t>(dx::IK_A + (key - SDLK_A));
        }
        if (key >= SDLK_0 && key <= SDLK_9) {
            return static_cast<uint8_t>(dx::IK_0 + (key - SDLK_0));
        }
        if (key >= SDLK_F1 && key <= SDLK_F12) {
            return static_cast<uint8_t>(dx::IK_F1 + (key - SDLK_F1));
        }
        if (key >= SDLK_KP_1 && key <= SDLK_KP_9) {
            return static_cast<uint8_t>(dx::IK_NumPad0 + 1 + (key - SDLK_KP_1));
        }
        switch (key) {
        case SDLK_KP_0:
            return dx::IK_NumPad0;
        case SDLK_BACKSPACE:
            return dx::IK_Backspace;
        case SDLK_TAB:
            return dx::IK_Tab;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
        case SDLK_SELECT:
            return dx::IK_Enter;
        case SDLK_LSHIFT:
        case SDLK_RSHIFT:
            return dx::IK_Shift;
        case SDLK_LCTRL:
        case SDLK_RCTRL:
            return dx::IK_Ctrl;
        case SDLK_LALT:
        case SDLK_RALT:
            return dx::IK_Alt;
        case SDLK_PAUSE:
            return dx::IK_Pause;
        case SDLK_CAPSLOCK:
            return dx::IK_CapsLock;
        case SDLK_ESCAPE:
        case SDLK_AC_BACK:
            return dx::IK_Escape;
        case SDLK_SPACE:
            return dx::IK_Space;
        case SDLK_PAGEUP:
            return dx::IK_PageUp;
        case SDLK_PAGEDOWN:
            return dx::IK_PageDown;
        case SDLK_END:
            return dx::IK_End;
        case SDLK_HOME:
            return dx::IK_Home;
        case SDLK_LEFT:
            return dx::IK_Left;
        case SDLK_UP:
            return dx::IK_Up;
        case SDLK_RIGHT:
            return dx::IK_Right;
        case SDLK_DOWN:
            return dx::IK_Down;
        case SDLK_INSERT:
            return dx::IK_Insert;
        case SDLK_DELETE:
            return dx::IK_Delete;
        case SDLK_KP_MULTIPLY:
            return dx::IK_GreyStar;
        case SDLK_KP_PLUS:
            return dx::IK_GreyPlus;
        case SDLK_KP_MINUS:
            return dx::IK_GreyMinus;
        case SDLK_KP_PERIOD:
            return dx::IK_NumPadPeriod;
        case SDLK_KP_DIVIDE:
            return dx::IK_GreySlash;
        case SDLK_NUMLOCKCLEAR:
            return dx::IK_NumLock;
        case SDLK_SCROLLLOCK:
            return dx::IK_ScrollLock;
        case SDLK_SEMICOLON:
            return dx::IK_Semicolon;
        case SDLK_EQUALS:
            return dx::IK_Equals;
        case SDLK_COMMA:
            return dx::IK_Comma;
        case SDLK_MINUS:
            return dx::IK_Minus;
        case SDLK_PERIOD:
            return dx::IK_Period;
        case SDLK_SLASH:
            return dx::IK_Slash;
        case SDLK_GRAVE:
            return dx::IK_Tilde;
        case SDLK_LEFTBRACKET:
            return dx::IK_LeftBracket;
        case SDLK_BACKSLASH:
            return dx::IK_Backslash;
        case SDLK_RIGHTBRACKET:
            return dx::IK_RightBracket;
        case SDLK_APOSTROPHE:
            return dx::IK_SingleQuote;
        default:
            return dx::IK_None;
        }
    }

    uint8_t translateButton(uint8_t button)
    {
        switch (button) {
        case SDL_BUTTON_LEFT:
            return dx::IK_LeftMouse;
        case SDL_BUTTON_RIGHT:
            return dx::IK_RightMouse;
        case SDL_BUTTON_MIDDLE:
            return dx::IK_MiddleMouse;
        default:
            return dx::IK_None;
        }
    }

    struct Options {
        std::string map;
        std::string screenshot;
        std::string ini;
        std::string userIni;
        std::string mod;
        std::string gameDir;
        std::string launcherFonts;
        int frames = -1;
        int width = 1280;
        int height = 720;
        bool sizeGiven = false;
        bool noLauncher = false;
        std::string steamVr;
        bool vr = pcVr;
        std::vector<std::string> commands;
        std::vector<std::pair<int, std::string>> actions;
    };

    Options parseOptions(int argc, char** argv)
    {
        Options options;
        for (int i = 1; i < argc; i++) {
            std::string arg = argv[i];
            if (arg == "--screenshot" && i + 1 < argc) {
                options.screenshot = argv[++i];
            } else if (arg == "--frames" && i + 1 < argc) {
                options.frames = std::atoi(argv[++i]);
            } else if (arg == "--width" && i + 1 < argc) {
                options.width = std::atoi(argv[++i]);
                options.sizeGiven = true;
            } else if (arg == "--height" && i + 1 < argc) {
                options.height = std::atoi(argv[++i]);
                options.sizeGiven = true;
            } else if (arg == "--ini" && i + 1 < argc) {
                options.ini = argv[++i];
            } else if (arg == "--userini" && i + 1 < argc) {
                options.userIni = argv[++i];
            } else if (arg == "--mod" && i + 1 < argc) {
                options.mod = argv[++i];
            } else if (arg == "--game" && i + 1 < argc) {
                options.gameDir = argv[++i];
            } else if (arg == "--launcher-fonts" && i + 1 < argc) {
                options.launcherFonts = argv[++i];
            } else if (arg == "--no-launcher") {
                options.noLauncher = true;
            } else if (arg == "--vr") {
                options.vr = true;
            } else if (arg == "--steamvr" && i + 1 < argc) {
                options.steamVr = argv[++i];
            } else if (arg == "--no-vr") {
                options.vr = false;
            } else if (arg == "--exec" && i + 1 < argc) {
                options.commands.push_back(argv[++i]);
            } else if (arg == "--at" && i + 1 < argc) {
                std::string spec = argv[++i];
                size_t colon = spec.find(':');
                if (colon != std::string::npos) {
                    options.actions.emplace_back(std::atoi(spec.substr(0, colon).c_str()), spec.substr(colon + 1));
                }
            } else {
                options.map = arg;
            }
        }
        return options;
    }

#ifdef __ANDROID__
    void callOpenDEActivityVoidMethod(const char* methodName)
    {
        JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
        if (!env || !activity) {
            return;
        }
        jclass cls = env->GetObjectClass(activity);
        if (cls) {
            jmethodID mid = env->GetStaticMethodID(cls, methodName, "()V");
            if (mid) {
                env->CallStaticVoidMethod(cls, mid);
            }
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
            }
            env->DeleteLocalRef(cls);
        }
        env->DeleteLocalRef(activity);
    }
#endif

    void saveBmp(const std::string& path, const std::vector<uint8_t>& rgba, int width, int height)
    {
        std::vector<uint8_t> pixels = rgba;
        SDL_Surface* surface = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_ABGR8888, pixels.data(), width * 4);
        SDL_SaveBMP(surface, path.c_str());
        SDL_DestroySurface(surface);
    }

    class Game {
    public:
        Game(SDL_Window* target, const Options& settings)
            : window(target)
            , options(settings)
        {
        }

        ~Game()
        {
            audioWorker.wait();
            rumble.shutdown();
            gyroAim.shutdown();
            closeController();
        }

        std::string videoSection()
        {
            return dx::config::system().get("Engine.Engine", "ViewportManager").value_or("WinDrv.WindowsClient");
        }

        int videoSetting(const char* key, int fallback)
        {
            std::optional<std::string> value = dx::config::system().get(videoSection(), key);
            if (!value) {
                return fallback;
            }
            if (*value == "True" || *value == "true" || *value == "Verdadeiro" || *value == "verdadeiro") {
                return 1;
            }
            if (*value == "False" || *value == "false" || *value == "Falso" || *value == "falso") {
                return 0;
            }
            return std::atoi(value->c_str());
        }

        void saveVideoMode(bool fullscreen, int width, int height)
        {
            dx::Ini& ini = dx::config::system();
            std::string section = videoSection();
            ini.set(section, fullscreen ? "FullscreenViewportX" : "WindowedViewportX", std::to_string(width));
            ini.set(section, fullscreen ? "FullscreenViewportY" : "WindowedViewportY", std::to_string(height));
            ini.set(section, "StartupFullscreen", fullscreen ? "True" : "False");
            ini.save();
        }

        void applyVideoMode(bool fullscreen, int width, int height)
        {
            if (fullscreen && browser) {
                SDL_SetWindowFullscreenMode(window, nullptr);
                SDL_SetWindowFullscreen(window, true);
            } else if (fullscreen) {
                SDL_DisplayID display = SDL_GetDisplayForWindow(window);
                if (!display) {
                    display = SDL_GetPrimaryDisplay();
                }
                SDL_DisplayMode mode {};
                if (SDL_GetClosestFullscreenDisplayMode(display, width, height, 0.0f, true, &mode)) {
                    SDL_SetWindowFullscreenMode(window, &mode);
                } else {
                    SDL_SetWindowFullscreenMode(window, nullptr);
                }
                SDL_SetWindowFullscreen(window, true);
            } else {
                SDL_SetWindowFullscreen(window, false);
                SDL_SetWindowSize(window, width, height);
            }
        }

        std::string availableResolutions()
        {
            SDL_DisplayID display = SDL_GetDisplayForWindow(window);
            if (!display) {
                display = SDL_GetPrimaryDisplay();
            }
            std::vector<std::pair<int, int>> sizes;
            int modeCount = 0;
            if (SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(display, &modeCount)) {
                for (int i = 0; i < modeCount; i++) {
                    if (modes[i] && modes[i]->w >= 800 && modes[i]->h >= 600) {
                        sizes.emplace_back(modes[i]->w, modes[i]->h);
                    }
                }
                SDL_free(modes);
            }
            std::pair<int, int> current;
            SDL_GetWindowSize(window, &current.first, &current.second);
            sizes.push_back(current);
            std::sort(sizes.begin(), sizes.end());
            sizes.erase(std::unique(sizes.begin(), sizes.end()), sizes.end());
            while (sizes.size() > 16) {
                sizes.erase(sizes.front() == current ? sizes.begin() + 1 : sizes.begin());
            }
            std::string text;
            for (const auto& [width, height] : sizes) {
                if (!text.empty()) {
                    text += " ";
                }
                text += std::to_string(width) + "x" + std::to_string(height);
            }
            return text;
        }

        float displayFov(float fov, int width, int height)
        {
            int index = std::clamp(videoSetting("FieldOfViewIndex", 3), 0, 12);
            float wanted = 60.0f + 5.0f * static_cast<float>(index);
            float adjusted = fov + (wanted - 75.0f) * std::clamp((fov - 25.0f) / 50.0f, 0.0f, 1.0f);
            float aspect = static_cast<float>(width) / static_cast<float>(height) * 0.75f;
            return std::atan(std::tan(adjusted * dx::Pi / 360.0f) * aspect) * 360.0f / dx::Pi;
        }

        void loadPackageClasses(const std::string& package)
        {
            dx::Linker* linker = dx::objects::loadPackage(dx::Name(package));
            if (!linker) {
                return;
            }
            const dx::Package& file = linker->file();
            for (size_t i = 0; i < file.exports().size(); i++) {
                if (file.exports()[i].classRef == 0) {
                    dx::objects::ensureLoaded(linker->object(static_cast<int32_t>(i + 1)));
                }
            }
            dx::objects::flushLoads();
        }

        dx::UClass* extraGameplayScreen = nullptr;
        dx::UClass* extraGraphicsScreen = nullptr;
        dx::UClass* vrOptionsScreen = nullptr;
        dx::UClass* languageChoiceClass = nullptr;
        bool hasDxControllerMenu = false;

        void setStringProp(dx::UObject* obj, const char* propName, std::string_view utf8, int index = 0)
        {
            if (uint8_t* addr = obj ? obj->propertyAddress(dx::Name(propName), index) : nullptr) {
                *reinterpret_cast<std::string*>(addr) = dx::deusex::utf8ToCp1252(utf8);
            }
        }

        void syncExtraMenusLocalization()
        {
            const bool pt = dx::iequals(dx::config::language(), "ptb");
            if (extraGameplayScreen && extraGameplayScreen->defaultObject) {
                setStringProp(extraGameplayScreen->defaultObject, "Title", pt ? "Opções Extras de Jogo" : "Extra Gameplay Options");
            }
            if (extraGraphicsScreen && extraGraphicsScreen->defaultObject) {
                setStringProp(extraGraphicsScreen->defaultObject, "Title", pt ? "Opções Extras de Vídeo" : "Extra Graphics Options");
            }
            if (vrOptionsScreen) {
                setStringProp(vrOptionsScreen->defaultObject, "Title", pt ? "Opções de VR" : "VR Options");
            }
            if (dx::UClass* uiWindow = dx::objects::findClass("DeusEx.MenuUIWindow")) {
                if (dx::UObject* uiDef = uiWindow->defaultObject) {
                    for (dx::UClass* extraScreen : { extraGameplayScreen, extraGraphicsScreen, vrOptionsScreen }) {
                        if (!extraScreen || !extraScreen->defaultObject) {
                            continue;
                        }
                        for (const char* propName : { "btnLabelOK", "btnLabelCancel", "btnLabelPrevious", "btnLabelResetToDefaults" }) {
                            uint8_t* dst = extraScreen->defaultObject->propertyAddress(dx::Name(propName));
                            uint8_t* src = uiDef->propertyAddress(dx::Name(propName));
                            if (dst && src) {
                                *reinterpret_cast<std::string*>(dst) = *reinterpret_cast<const std::string*>(src);
                            }
                        }
                    }
                }
            }

            struct ChoiceTextSpec {
                const char* classPath;
                const char* actionEn;
                const char* actionPt;
                const char* helpEn;
                const char* helpPt;
                std::vector<const char*> enumEn;
                std::vector<const char*> enumPt;
            };
            static const std::vector<ChoiceTextSpec> specs = {
                { "DeusEx.MenuChoice_Language", "|&Language", "I|&dioma",
                  "Game text, subtitles, menus, and controller interface language. Changes apply immediately.",
                  "Idioma dos textos, legendas, menus e interface do controle. A alteração é aplicada na hora.",
                  { "English", "Português (BR)" }, { "English", "Português (BR)" } },
                { "DeusEx.MenuChoice_PlayerSpeed", "Player Sp|&eed", "Velocidade do |&Jogador",
                  "Player movement speed in percent of normal speed.",
                  "Velocidade de movimento do jogador em porcentagem da velocidade normal.",
                  {}, {} },
                { "DeusEx.MenuChoice_TouchOverlaysEnabled", "|&Touch Overlays", "|&Overlays Touch",
                  "Shows configurable on-screen touch controls when you tap the screen, and hides them immediately when using a controller or keyboard. On + Haptics adds a subtle vibration click on touch buttons.",
                  "Exibe controles virtuais na tela ao tocar e os oculta na hora ao usar controle ou teclado. Lig. + Tátil adiciona vibração sutil nos botões.",
                  { "Off", "On", "On + Haptics" }, { "Desl.", "Lig.", "Lig. + Tátil" } },
                { "DeusEx.MenuChoice_TouchOverlayOpacity", "Touch |&Opacity", "O|&pacidade do Touch",
                  "Transparency of the on-screen touch controls during gameplay.",
                  "Transparência dos controles virtuais na tela durante o jogo.",
                  { "25%", "40%", "55%", "75%", "95%" }, { "25%", "40%", "55%", "75%", "95%" } },
                { "DeusEx.MenuChoice_TouchOverlayScale", "|&Touch Button Size", "|&Tamanho do Touch",
                  "Global size multiplier applied to all on-screen touch buttons.",
                  "Multiplicador global de tamanho aplicado aos botões touch na tela.",
                  { "75%", "100%", "125%", "150%" }, { "75%", "100%", "125%", "150%" } },
                { "DeusEx.MenuChoice_TouchLookSensitivity", "Touch |&Look Speed", "|&Sensib. Câmera Touch",
                  "Camera rotation speed when dragging the right side of the screen.",
                  "Velocidade de rotação da câmera ao arrastar o dedo na tela.",
                  { "0.5x", "0.75x", "1.0x", "1.5x", "2.0x" }, { "0.5x", "0.75x", "1.0x", "1.5x", "2.0x" } },
                { "DeusEx.MenuChoice_TouchLayout", "Customize Touch |&Layout", "Editar |&Layout Touch",
                  "Opens the visual Touch Layout Editor to move, resize, show, or hide each on-screen control.",
                  "Abre o Editor de Layout Touch para mover, redimensionar, mostrar ou ocultar cada botão.",
                  { "Open Editor", "Open Editor" }, { "Abrir Editor", "Abrir Editor" } },
                { "DeusEx.MenuChoice_TouchCompassAction", "Compass |&Tap Action", "Toque na |&Bússola",
                  "Chooses which screen opens when tapping the HUD compass.",
                  "Define qual tela abre ao tocar na bússola do HUD.",
                  { "Goals / Notes", "Images" }, { "Objetivos / Notas", "Imagens" } },
                { "DeusEx.MenuChoice_TouchSmartContext", "|&Smart Touch Controls", "Touch |&Inteligente",
                  "Automatically shows or hides context-specific touch buttons (Scope, Laser, Reload, Drop/Throw) and highlights Use on interactive targets.",
                  "Exibe ou oculta automaticamente botões conforme o contexto (Mira, Laser, Recarregar, Soltar/Jogar) e destaca Usar em alvos interativos.",
                  { "Off", "On" }, { "Desl.", "Lig." } },
                { "DeusEx.MenuChoice_TouchHaptics", "Touch Button |&Haptics", "Toque Tátil |&Touch",
                  "Adds a subtle vibration click when pressing on-screen touch buttons.",
                  "Adiciona uma vibração sutil ao pressionar os botões touch na tela.",
                  { "Off", "On" }, { "Desl.", "Lig." } },
                { "DeusEx.MenuChoice_RumbleStrength", "|&Vibration / Rumble", "|&Vibração (Rumble)",
                  "Tactile vibration intensity for weapons, explosions, damage, impacts, and tools.",
                  "Intensidade da vibração tátil para armas, explosões, dano, quedas e ferramentas.",
                  { "Off", "Low (40%)", "Medium (75%)", "High (100%)" }, { "Desl.", "Suave (40%)", "Médio (75%)", "Forte (100%)" } },
                { "DeusEx.MenuChoice_RumbleTarget", "Rumble |&Output", "|&Saída da Vibração",
                  "Chooses where vibration plays. Auto uses controller rumble when available and falls back to the device vibrator.",
                  "Escolhe onde a vibração toca. Auto usa o controle quando disponível e o vibrador do aparelho como alternativa.",
                  { "Auto", "Gamepad Only", "Device Only", "Both" }, { "Auto", "Só Controle", "Só Aparelho", "Ambos" } },
                { "DeusEx.MenuChoice_GyroAimMode", "|&Gyroscope Aim", "Mira |&Giroscópio",
                  "Enables camera aiming with the device or controller gyroscope. Aim / Scope activates gyro while scoping or firing.",
                  "Ativa a mira por movimento usando o giroscópio do aparelho ou controle. Ao Mirar ativa só com mira ou disparo.",
                  { "Off", "Always On", "Aim / Scope" }, { "Desl.", "Sempre Lig.", "Ao Mirar" } },
                { "DeusEx.MenuChoice_GyroSensitivity", "Gyro |&Sensitivity", "|&Sensib. Giroscópio",
                  "Camera rotation speed from gyroscope motion.",
                  "Velocidade de rotação da câmera pelo giroscópio.",
                  { "0.5x", "0.75x", "1.0x", "1.5x", "2.0x", "3.0x" }, { "0.5x", "0.75x", "1.0x", "1.5x", "2.0x", "3.0x" } },
                { "DeusEx.MenuChoice_GyroAxisMode", "Gyro |&Yaw Axis", "|&Eixo Horiz. Gyro",
                  "Chooses horizontal turning motion. Auto uses gravity so turning works smoothly regardless of how tilted you hold the device.",
                  "Escolhe o movimento horizontal. Auto usa gravidade para girar naturalmente independente da inclinação do aparelho.",
                  { "Auto (Gravity)", "Yaw (Turn)", "Roll (Steer)" }, { "Auto (Gravid.)", "Girar (Yaw)", "Volante (Roll)" } },
                { "DeusEx.MenuChoice_GyroInvertY", "|&Invert Gyro Y", "|&Inverter Y Gyro",
                  "Inverts vertical pitch direction for gyroscope aiming.",
                  "Inverte o eixo vertical da mira por giroscópio.",
                  { "Off", "On" }, { "Desl.", "Lig." } },
                { "DeusEx.MenuChoice_FieldOfView", "Field of |&View", "Campo de |&Visão",
                  "Horizontal field of view on a 4:3 screen. Wider screens show more at the sides.",
                  "Campo de visão horizontal em tela 4:3. Telas mais largas mostram mais nas laterais.",
                  {}, {} },
                { "DeusEx.MenuChoice_Anisotropy", "|&Anisotropic Filtering", "Filtragem |&Anisotrópica",
                  "Sharpens textures seen at a steep angle, such as floors in the distance.",
                  "Deixa texturas vistas em ângulos inclinados mais nítidas, como pisos à distância.",
                  { "Off", "2x", "4x", "8x", "16x" }, { "Desl.", "2x", "4x", "8x", "16x" } },
                { "DeusEx.MenuChoice_Trilinear", "|&Trilinear Filtering", "Filtragem |&Trilinear",
                  "Blends between texture detail levels to remove visible bands on floors and walls.",
                  "Suaviza a transição entre níveis de detalhe para remover faixas visíveis em pisos e paredes.",
                  { "Off", "On" }, { "Desl.", "Lig." } },
                { "DeusEx.MenuChoice_Multisampling", "Multi|&sample AA", "Anti-Aliasing |&MSAA",
                  "Smooths the edges of world geometry. Higher values cost more performance.",
                  "Suaviza as bordas da geometria do cenário. Valores mais altos reduzem o desempenho.",
                  { "Off", "2x", "4x", "8x" }, { "Desl.", "2x", "4x", "8x" } },
                { "DeusEx.MenuChoice_FXAA", "|&FXAA", "|&FXAA",
                  "Fast edge smoothing of the 3D view that also covers masked textures such as fences.",
                  "Suavização rápida de bordas na visão 3D que também cobre texturas vazadas, como grades.",
                  { "Off", "On" }, { "Desl.", "Lig." } },
                { "DeusEx.MenuChoice_SmoothLighting", "Smooth |&Lighting", "Iluminação |&Suave",
                  "Filters lightmaps with a bicubic filter to soften blocky shadow edges.",
                  "Aplica filtro bicúbico nos mapas de luz para suavizar bordas quadradas de sombras.",
                  { "Off", "On" }, { "Desl.", "Lig." } },
                { "DeusEx.MenuChoice_DetailDistance", "|&Detail Distance", "Distância de |&Detalhe",
                  "How far away detail textures stay visible. Normal matches the original game.",
                  "Até que distância as texturas de detalhe ficam visíveis. Normal corresponde ao jogo original.",
                  { "Normal", "Far", "Very Far" }, { "Normal", "Longe", "Muito Longe" } },
                { "DeusEx.MenuChoice_VSync", "|&Vertical Sync", "Sincronização |&Vertical",
                  "Waits for the display refresh. Adaptive skips the wait when a frame is late.",
                  "Aguarda a atualização da tela. Adaptativo evita a espera quando um quadro atrasa.",
                  { "Off", "On", "Adaptive" }, { "Desl.", "Lig.", "Adaptativo" } },
                { "DeusEx.MenuChoice_VREnhancements", "VR Visual |&Enhancements", "|&Melhorias Visuais em VR",
                  "Adds things that the original game did not show, such as the laser's beam, gun modifications and the shimmer of a cloak.",
                  "Adiciona o que o jogo original não mostrava, como o feixe do laser, acessórios nas armas e a camuflagem.",
                  { "Off", "On" }, { "Desl.", "Lig." } },
                { "DeusEx.MenuChoice_VRTracker", "Completion |&Tracker", "|&Rastreador",
                  "Lists what is left to find in this mission beside the Goals screen, can point the way to it, and shows whether a body has anything on it.",
                  "Lista o que falta encontrar nesta missão ao lado da tela de Objetivos, pode apontar o caminho e mostra se um corpo tem algo.",
                  { "Off", "On" }, { "Desl.", "Lig." } },
                { "DeusEx.MenuChoice_VRResolution", "Headset |&Resolution", "|&Resolução do Visor",
                  "Size of each eye's picture compared with what the headset recommends. Higher is sharper and costs more performance.",
                  "Tamanho da imagem de cada olho em relação ao recomendado pelo visor. Valores maiores são mais nítidos e reduzem o desempenho.",
                  { "80%", "90%", "100%", "110%", "120%", "130%" }, { "80%", "90%", "100%", "110%", "120%", "130%" } },
                { "DeusEx.MenuChoice_FrameRateLimit", "Frame Rate L|&imit", "L|&imite de Quadros",
                  "Caps the frame rate to save power and reduce heat.",
                  "Limita a taxa de quadros para economizar bateria e reduzir o aquecimento.",
                  { "Off", "30", "60", "75", "120", "144", "165", "240" }, { "Desl.", "30", "60", "75", "120", "144", "165", "240" } },
                { "DeusEx.MenuChoice_LimitTextureAnimation", "Limit Texture A|&nimation", "Limitar Anim. |&Textura",
                  "Keeps water and fire textures at 60 updates per second. Off matches the original game.",
                  "Mantém texturas de água e fogo a 60 atualizações por segundo. Desligado segue o original.",
                  { "Off", "On" }, { "Desl.", "Lig." } },
                { "DeusEx.MenuChoice_AmbientOcclusion", "Ambient |&Occlusion", "Oclusão de |&Ambiente",
                  "Adds soft contact shadows under characters and objects. Higher levels are smoother and cost more performance. Off matches the original game.",
                  "Adiciona sombras suaves de contato sob personagens e objetos. Níveis maiores reduzem o desempenho.",
                  { "Off", "Low", "Medium", "High" }, { "Desl.", "Baixo", "Médio", "Alto" } },
                { "DeusEx.MenuChoice_UIScale", "|&UI Scale", "Escala da |&Interface",
                  "Size of menus and the HUD. Auto keeps the whole interface on screen. Larger scales can push long conversations and some menus off the screen.",
                  "Tamanho dos menus e do HUD. Auto mantém toda a interface na tela.",
                  { "Auto", "1x", "2x", "3x", "4x" }, { "Auto", "1x", "2x", "3x", "4x" } },
                { "DeusEx.MenuChoice_PerformanceHUD", "Performance |&HUD", "HUD de |&Desempenho",
                  "Shows an on-screen FPS counter, frame time graph, and real-time CPU/GPU render stats.",
                  "Exibe contador de FPS, gráfico de frame time e estatísticas de CPU/GPU em tempo real na tela.",
                  { "Off", "Compact", "Full Debug" }, { "Desl.", "Compacto", "Debug Completo" } },
            };

            for (const ChoiceTextSpec& spec : specs) {
                dx::UClass* cls = dx::objects::findClass(spec.classPath);
                if (!cls || !cls->defaultObject) {
                    continue;
                }
                dx::UObject* def = cls->defaultObject;
                setStringProp(def, "actionText", pt ? spec.actionPt : spec.actionEn);
                setStringProp(def, "helpText", pt ? spec.helpPt : spec.helpEn);
                const auto& enums = pt ? spec.enumPt : spec.enumEn;
                for (size_t i = 0; i < enums.size(); i++) {
                    setStringProp(def, "enumText", enums[i], static_cast<int>(i));
                }
            }
            if (dx::UClass* choiceBase = dx::objects::findClass("DeusEx.MenuUIChoice"); choiceBase && choiceBase->defaultObject) {
                setStringProp(choiceBase->defaultObject, "FalseTrue", "False", 0);
                setStringProp(choiceBase->defaultObject, "FalseTrue", "True", 1);
            }
        }

        dx::UClass* createExtraOptionsScreen(const char* name, const char* title)
        {
            dx::UClass* screen = dx::objects::createSubclass(dx::objects::findClass("DeusEx.MenuScreenOptions"), dx::Name(name));
            dx::UObject* defaults = screen->defaultObject;
            *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("Title"))) = title;
            for (int i = 0; i < screen->findProperty(dx::Name("choices"))->arrayDim; i++) {
                *reinterpret_cast<dx::UObject**>(defaults->propertyAddress(dx::Name("choices"), i)) = nullptr;
            }
            return screen;
        }

        dx::UClass* addChoice(dx::UClass* screen, int index, const char* parentPath, const char* name, const char* action, const char* help, const char* key, const std::vector<const char*>& values, int fallback, const std::string& seed)
        {
            dx::UClass* choice = dx::objects::createSubclass(dx::objects::findClass(parentPath), dx::Name(name));
            dx::UObject* defaults = choice->defaultObject;
            *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("actionText"))) = action;
            *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("helpText"))) = help;
            *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("configSetting"))) = key[0] ? (std::string("ini:Engine.Engine.ViewportManager ") + key) : std::string();
            *reinterpret_cast<int32_t*>(defaults->propertyAddress(dx::Name("defaultValue"))) = fallback;
            *reinterpret_cast<int32_t*>(defaults->propertyAddress(dx::Name("defaultInfoWidth"))) = 88;
            *reinterpret_cast<int32_t*>(defaults->propertyAddress(dx::Name("defaultInfoPosX"))) = 270;
            for (size_t i = 0; i < 40; i++) {
                *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("enumText"), static_cast<int32_t>(i))) = i < values.size() ? values[i] : "";
            }
            *reinterpret_cast<dx::UObject**>(screen->defaultObject->propertyAddress(dx::Name("choices"), index)) = choice;
            if (key[0] && !dx::config::system().get(videoSection(), key)) {
                dx::config::system().set(videoSection(), key, seed);
            }
            return choice;
        }

        void addEnumChoice(dx::UClass* screen, int index, const char* name, const char* action, const char* help, const char* key, const std::vector<const char*>& values, int fallback)
        {
            addChoice(screen, index, "DeusEx.MenuUIChoiceEnum", name, action, help, key, values, fallback, std::to_string(fallback));
        }

        void addSwitchChoice(dx::UClass* screen, int index, const char* name, const char* action, const char* help, const char* key, bool fallback)
        {
            addChoice(screen, index, "DeusEx.MenuChoice_DetailTextures", name, action, help, key, { "Off", "On" }, fallback ? 1 : 0, fallback ? "True" : "False");
        }

        void applyLiveLanguageChange(std::string_view newLanguage)
        {
            dx::config::setLanguage(newLanguage);
            dx::deusex::reloadWorldLocalization(world.get());
            syncExtraMenusLocalization();
            dx::UObject* settings = dx::objects::findClass("DeusEx.MenuSettings")->defaultObject;
            if (hasDxControllerMenu) {
                dx::deusex::refreshControllerSettingsMenu(settings, extraGameplayScreen, extraGraphicsScreen);
            } else if (settings) {
                const bool pt = dx::iequals(dx::config::language(), "ptb");
                setStringProp(settings, "ButtonNames", pt ? "Jogabilidade Extra" : "Extra Gameplay", 3);
                setStringProp(settings, "ButtonNames", pt ? "Gráficos Extras" : "Extra Graphics", 5);
            }
            dx::deusex::refreshOpenMenus();
        }

        void addExtraOptions()
        {
            hasDxControllerMenu = dx::objects::findClass("DXController.ControllerConsole") != nullptr;
            dx::UClass* gameplay = createExtraOptionsScreen("MenuScreenExtraGameplayOptions", "Extra Gameplay Options");
            dx::UClass* screen = createExtraOptionsScreen("MenuScreenExtraGraphicsOptions", "Extra Graphics Options");
            extraGameplayScreen = gameplay;
            extraGraphicsScreen = screen;
            std::string trilinearStr = dx::config::system().get("OpenGLDrv.OpenGLRenderDevice", "UseTrilinear").value_or("False");
            bool trilinear = trilinearStr == "True" || trilinearStr == "true" || trilinearStr == "Verdadeiro" || trilinearStr == "verdadeiro";
            // In a headset, Restore Defaults returns to the VR preset.
            addEnumChoice(screen, 0, "MenuChoice_Anisotropy", "|&Anisotropic Filtering", "Sharpens textures seen at a steep angle, such as floors in the distance.", "Anisotropy", { "Off", "2x", "4x", "8x", "16x" }, options.vr ? 2 : 0);
            addSwitchChoice(screen, 1, "MenuChoice_Trilinear", "|&Trilinear Filtering", "Blends between texture detail levels to remove visible bands on floors and walls.", "UseTrilinear", options.vr || trilinear);
            addEnumChoice(screen, 2, "MenuChoice_Multisampling", "Multi|&sample AA", "Smooths the edges of world geometry. Higher values cost more performance.", "Multisampling", { "Off", "2x", "4x", "8x" }, options.vr ? 1 : 0);
            addSwitchChoice(screen, 3, "MenuChoice_FXAA", "|&FXAA", "Fast edge smoothing of the 3D view that also covers masked textures such as fences.", "FXAA", false);
            addSwitchChoice(screen, 4, "MenuChoice_SmoothLighting", "Smooth |&Lighting", "Filters lightmaps with a bicubic filter to soften blocky shadow edges.", "SmoothLightmaps", false);
            addEnumChoice(screen, 5, "MenuChoice_DetailDistance", "|&Detail Distance", "How far away detail textures stay visible. Normal matches the original game.", "DetailDistance", { "Normal", "Far", "Very Far" }, options.vr ? 1 : 0);
            int next = 6;
            if (!browser) {
                // The headset sets the pace itself.
                if (!options.vr) {
                    addEnumChoice(screen, next++, "MenuChoice_VSync", "|&Vertical Sync", "Waits for the display refresh. Adaptive skips the wait when a frame is late.", "VSync", { "Off", "On", "Adaptive" }, 1);
                }
                addEnumChoice(screen, next++, "MenuChoice_FrameRateLimit", "Frame Rate L|&imit", "Caps the frame rate to save power and reduce heat.", "FrameRateLimit", { "Off", "30", "60", "75", "120", "144", "165", "240" }, 0);
            }
            addSwitchChoice(screen, next, "MenuChoice_LimitTextureAnimation", "Limit Texture A|&nimation", "Keeps water and fire textures at 60 updates per second. Off matches the original game.", "LimitTextureAnimation", true);
            addEnumChoice(screen, next + 1, "MenuChoice_AmbientOcclusion", "Ambient |&Occlusion", "Adds soft contact shadows under characters and objects. Higher levels are smoother and cost more performance. Off matches the original game.", "AmbientOcclusion", { "Off", "Low", "Medium", "High" }, 0);
            addEnumChoice(screen, next + 2, "MenuChoice_UIScale", "|&UI Scale", "Size of menus and the HUD. Auto keeps the whole interface on screen. Larger scales can push long conversations and some menus off the screen.", "UIScale", { "Auto", "1x", "1.25x", "1.5x", "1.75x", "2x", "2.25x", "2.5x", "2.75x", "3x", "3.5x", "4x" }, 0);
            addEnumChoice(screen, next + 3, "MenuChoice_PerformanceHUD", "Performance |&HUD", "Shows an on-screen FPS counter, frame time graph, and real-time CPU/GPU render stats.", "PerformanceHUD", { "Off", "Compact", "Full Debug" }, 0);
            dx::UObject* graphicsDefaults = screen->defaultObject;
            int gap = *reinterpret_cast<int32_t*>(graphicsDefaults->propertyAddress(dx::Name("choiceVerticalGap")));
            int sliderRow = *reinterpret_cast<int32_t*>(graphicsDefaults->propertyAddress(dx::Name("choiceStartY"))) + 8 * gap;
            int32_t& clientHeight = *reinterpret_cast<int32_t*>(graphicsDefaults->propertyAddress(dx::Name("ClientHeight")));
            int extraRows = next - 5;
            dx::deusex::spliceMenuBackground(graphicsDefaults, clientHeight, *reinterpret_cast<int32_t*>(graphicsDefaults->propertyAddress(dx::Name("textureRows"))) * 256);
            dx::deusex::spliceMenuBackground(graphicsDefaults, sliderRow, sliderRow + gap);
            dx::deusex::spliceMenuBackground(graphicsDefaults, sliderRow, sliderRow - gap);
            for (int i = 0; i < extraRows; i++) {
                dx::deusex::spliceMenuBackground(graphicsDefaults, sliderRow + gap, sliderRow);
            }
            clientHeight += extraRows * gap;
            *reinterpret_cast<int32_t*>(graphicsDefaults->propertyAddress(dx::Name("helpPosY"))) += extraRows * gap;

            languageChoiceClass = addChoice(
                gameplay, 0, "DeusEx.MenuUIChoiceEnum", "MenuChoice_Language", "|&Language",
                "Game text, subtitles, menus, and controller interface language. Changes apply immediately.",
                "", { "English", "Português (BR)" }, 0, "0");
            if (languageChoiceClass && languageChoiceClass->defaultObject) {
                *reinterpret_cast<int32_t*>(languageChoiceClass->defaultObject->propertyAddress(dx::Name("defaultInfoWidth"))) = 140;
            }
            dx::deusex::configureLanguageChoice(languageChoiceClass, [this](std::string_view lang) {
                applyLiveLanguageChange(lang);
            });
            addPlayerSpeedChoice(gameplay, 1);
#ifdef __ANDROID__
            constexpr bool defaultTouchOverlays = true;
#else
            constexpr bool defaultTouchOverlays = false;
#endif
            dx::UClass* touchEnabledChoice = addChoice(
                gameplay, 2, "DeusEx.MenuUIChoiceEnum", "MenuChoice_TouchOverlaysEnabled", "|&Touch Overlays",
                "Shows configurable on-screen touch controls when you tap the screen, and hides them immediately when using a controller or keyboard. On + Haptics adds a subtle vibration click on touch buttons.",
                "TouchOverlaysEnabled", { "Off", "On", "On + Haptics" }, defaultTouchOverlays ? 1 : 0, defaultTouchOverlays ? "1" : "0");
            if (touchEnabledChoice && touchEnabledChoice->defaultObject) {
                *reinterpret_cast<int32_t*>(touchEnabledChoice->defaultObject->propertyAddress(dx::Name("defaultInfoWidth"))) = 140;
            }
            addEnumChoice(gameplay, 3, "MenuChoice_TouchOverlayOpacity", "Touch |&Opacity",
                "Transparency of the on-screen touch controls during gameplay.",
                "TouchOverlayOpacity", { "25%", "40%", "55%", "75%", "95%" }, 2);
            addEnumChoice(gameplay, 4, "MenuChoice_TouchOverlayScale", "|&Touch Button Size",
                "Global size multiplier applied to all on-screen touch buttons.",
                "TouchOverlayScale", { "75%", "100%", "125%", "150%" }, 1);
            addEnumChoice(gameplay, 5, "MenuChoice_TouchLookSensitivity", "Touch |&Look Speed",
                "Camera rotation speed when dragging the right side of the screen.",
                "TouchLookSensitivity", { "0.5x", "0.75x", "1.0x", "1.5x", "2.0x" }, 2);
            touchEditorChoiceClass = addChoice(
                gameplay, 6, "DeusEx.MenuUIChoiceEnum", "MenuChoice_TouchLayout", "Customize Touch |&Layout",
                "Opens the visual Touch Layout Editor to move, resize, show, or hide each on-screen control.",
                "", { "Open Editor", "Open Editor" }, 0, "0");
            if (touchEditorChoiceClass && touchEditorChoiceClass->defaultObject) {
                *reinterpret_cast<int32_t*>(touchEditorChoiceClass->defaultObject->propertyAddress(dx::Name("defaultInfoWidth"))) = 140;
            }
            dx::deusex::configureTouchEditorChoice(touchEditorChoiceClass, [this]() {
                touchOverlay.openEditor();
            });
            dx::UClass* compassTouchChoice = addChoice(
                gameplay, 7, "DeusEx.MenuUIChoiceEnum", "MenuChoice_TouchCompassAction", "Compass |&Tap Action",
                "Chooses which screen opens when tapping the HUD compass.",
                "TouchCompassAction", { "Goals / Notes", "Images" }, 0, "0");
            if (compassTouchChoice && compassTouchChoice->defaultObject) {
                *reinterpret_cast<int32_t*>(compassTouchChoice->defaultObject->propertyAddress(dx::Name("defaultInfoWidth"))) = 140;
            }
            addEnumChoice(gameplay, 8, "MenuChoice_TouchSmartContext", "|&Smart Touch Controls",
                "Automatically shows or hides context-specific touch buttons (Scope, Laser, Reload, Drop/Throw) and highlights Use on interactive targets.",
                "TouchSmartContext", { "Off", "On" }, 1);
            addFixVanillaBugsChoice(gameplay, 9);
            dx::UClass* gyroModeChoice = addChoice(
                gameplay, 10, "DeusEx.MenuUIChoiceEnum", "MenuChoice_GyroAimMode", "|&Gyroscope Aim",
                "Enables camera aiming with the device or controller gyroscope. Aim / Scope activates gyro while scoping or firing.",
                "GyroAimMode", { "Off", "Always On", "Aim / Scope" }, 0, "0");
            if (gyroModeChoice && gyroModeChoice->defaultObject) {
                *reinterpret_cast<int32_t*>(gyroModeChoice->defaultObject->propertyAddress(dx::Name("defaultInfoWidth"))) = 140;
            }
            addEnumChoice(gameplay, 11, "MenuChoice_GyroSensitivity", "Gyro |&Sensitivity",
                "Camera rotation speed from gyroscope motion.",
                "GyroSensitivity", { "0.5x", "0.75x", "1.0x", "1.5x", "2.0x", "3.0x" }, 2);
            dx::UClass* gyroAxisChoice = addChoice(
                gameplay, 12, "DeusEx.MenuUIChoiceEnum", "MenuChoice_GyroAxisMode", "Gyro |&Yaw Axis",
                "Chooses horizontal turning motion. Auto uses gravity so turning works smoothly regardless of how tilted you hold the device.",
                "GyroAxisMode", { "Auto (Gravity)", "Yaw (Turn)", "Roll (Steer)" }, 0, "0");
            if (gyroAxisChoice && gyroAxisChoice->defaultObject) {
                *reinterpret_cast<int32_t*>(gyroAxisChoice->defaultObject->propertyAddress(dx::Name("defaultInfoWidth"))) = 140;
            }

            dx::UObject* gameplayDefaults = gameplay->defaultObject;
            int gameplayGap = *reinterpret_cast<int32_t*>(gameplayDefaults->propertyAddress(dx::Name("choiceVerticalGap")));
            int gameplaySliderRow = *reinterpret_cast<int32_t*>(gameplayDefaults->propertyAddress(dx::Name("choiceStartY"))) + 8 * gameplayGap;
            int32_t& gameplayClientHeight = *reinterpret_cast<int32_t*>(gameplayDefaults->propertyAddress(dx::Name("ClientHeight")));
            constexpr int gameplayExtraRows = 4;
            dx::deusex::spliceMenuBackground(gameplayDefaults, gameplayClientHeight, *reinterpret_cast<int32_t*>(gameplayDefaults->propertyAddress(dx::Name("textureRows"))) * 256);
            dx::deusex::spliceMenuBackground(gameplayDefaults, gameplaySliderRow, gameplaySliderRow + gameplayGap);
            dx::deusex::spliceMenuBackground(gameplayDefaults, gameplaySliderRow, gameplaySliderRow - gameplayGap);
            for (int i = 0; i < gameplayExtraRows; i++) {
                dx::deusex::spliceMenuBackground(gameplayDefaults, gameplaySliderRow + gameplayGap, gameplaySliderRow);
            }
            gameplayClientHeight += gameplayExtraRows * gameplayGap;
            *reinterpret_cast<int32_t*>(gameplayDefaults->propertyAddress(dx::Name("helpPosY"))) += gameplayExtraRows * gameplayGap;

            // Add Vibration / Rumble options directly to Settings -> Controls (plenty of spare slots & height).
            if (dx::UClass* controlsScreen = dx::objects::findClass("DeusEx.MenuScreenControls"); controlsScreen && controlsScreen->defaultObject) {
                dx::UObject* ctrlDef = controlsScreen->defaultObject;
                dx::UProperty* choicesProp = controlsScreen->findProperty(dx::Name("choices"));
                int firstFree = -1;
                if (choicesProp) {
                    for (int i = 0; i < choicesProp->arrayDim; ++i) {
                        if (*reinterpret_cast<dx::UObject**>(ctrlDef->propertyAddress(dx::Name("choices"), i)) == nullptr) {
                            firstFree = i;
                            break;
                        }
                    }
                }
                if (firstFree >= 0 && choicesProp && firstFree + 2 < choicesProp->arrayDim) {
                    dx::UClass* rumbleStrengthChoice = addChoice(
                        controlsScreen, firstFree, "DeusEx.MenuUIChoiceEnum", "MenuChoice_RumbleStrength", "|&Vibration / Rumble",
                        "Tactile vibration intensity for weapons, explosions, damage, impacts, and tools.",
                        "RumbleStrength", { "Off", "Low (40%)", "Medium (75%)", "High (100%)" }, 2, "2");
                    if (rumbleStrengthChoice && rumbleStrengthChoice->defaultObject) {
                        *reinterpret_cast<int32_t*>(rumbleStrengthChoice->defaultObject->propertyAddress(dx::Name("defaultInfoWidth"))) = 140;
                    }
                    dx::UClass* rumbleTargetChoice = addChoice(
                        controlsScreen, firstFree + 1, "DeusEx.MenuUIChoiceEnum", "MenuChoice_RumbleTarget", "Rumble |&Output",
                        "Chooses where vibration plays. Auto uses controller rumble when available and falls back to the device vibrator.",
                        "RumbleTarget", { "Auto", "Gamepad Only", "Device Only", "Both" }, 0, "0");
                    if (rumbleTargetChoice && rumbleTargetChoice->defaultObject) {
                        *reinterpret_cast<int32_t*>(rumbleTargetChoice->defaultObject->propertyAddress(dx::Name("defaultInfoWidth"))) = 140;
                    }
                    addEnumChoice(controlsScreen, firstFree + 2, "MenuChoice_GyroInvertY", "|&Invert Gyro Y",
                        "Inverts vertical pitch direction for gyroscope aiming.",
                        "GyroInvertY", { "Off", "On" }, 0);
                    int ctrlGap = *reinterpret_cast<int32_t*>(ctrlDef->propertyAddress(dx::Name("choiceVerticalGap")));
                    int ctrlStartY = *reinterpret_cast<int32_t*>(ctrlDef->propertyAddress(dx::Name("choiceStartY")));
                    int32_t& ctrlClientHeight = *reinterpret_cast<int32_t*>(ctrlDef->propertyAddress(dx::Name("ClientHeight")));
                    int spliceY = ctrlStartY + std::max(1, firstFree - 1) * ctrlGap;
                    for (int i = 0; i < 3; ++i) {
                        dx::deusex::spliceMenuBackground(ctrlDef, spliceY + ctrlGap, spliceY);
                    }
                    ctrlClientHeight += 3 * ctrlGap;
                    *reinterpret_cast<int32_t*>(ctrlDef->propertyAddress(dx::Name("helpPosY"))) += 3 * ctrlGap;
                }
            }

            vrOptionsScreen = options.vr ? addVrOptions() : nullptr;
            if (options.vr) {
                game::vrcompletion::watchAwards();
            }
            syncExtraMenusLocalization();
            if (hasDxControllerMenu) {
                dx::UObject* settings = dx::objects::findClass("DeusEx.MenuSettings")->defaultObject;
                dx::deusex::configureControllerSettingsMenu(settings, gameplay, screen, vrOptionsScreen);
            } else {
                const bool pt = dx::iequals(dx::config::language(), "ptb");
                dx::UClass* settingsClass = dx::objects::findClass("DeusEx.MenuSettings");
                std::vector<dx::UClass*> menus;
                for (dx::UObject* object : dx::objects::all()) {
                    dx::UClass* cls = dx::cast<dx::UClass>(object);
                    if (cls && cls->defaultObject && cls->isChildOf(settingsClass)) {
                        menus.push_back(cls);
                    }
                }
                for (dx::UClass* menu : menus) {
                    dx::deusex::insertMenuButton(menu->defaultObject, 3, dx::deusex::utf8ToCp1252(pt ? "Jogabilidade Extra" : "Extra Gameplay"), gameplay);
                    dx::deusex::insertMenuButton(menu->defaultObject, 5, dx::deusex::utf8ToCp1252(pt ? "Gráficos Extras" : "Extra Graphics"), screen);
                    if (vrOptionsScreen) {
                        dx::deusex::insertMenuButton(menu->defaultObject, 1, "VR", vrOptionsScreen);
                    }
                }
            }
        }

        dx::UClass* addVrOptions()
        {
            dx::UClass* page = createExtraOptionsScreen("MenuScreenVROptions", "VR Options");
            addSwitchChoice(page, 0, "MenuChoice_VREnhancements", "VR Visual |&Enhancements", "Adds things that the original game did not show, such as the laser's beam, gun modifications and the shimmer of a cloak.", game::vrgraphics::EnhancementsKey, true);
            addSwitchChoice(page, 1, "MenuChoice_VRTracker", "Completion |&Tracker", "Lists what is left to find in this mission beside the Goals screen, can point the way to it, and shows whether a body has anything on it.", game::vrgraphics::TrackerKey, false);
            addEnumChoice(page, 2, "MenuChoice_VRResolution", "Headset |&Resolution", "Size of each eye's picture compared with what the headset recommends. Higher is sharper and costs more performance.", "VRResolution", { "80%", "90%", "100%", "110%", "120%", "130%" }, game::vrgraphics::VrResolution);
            // The background is made for nine rows.
            dx::UObject* defaults = page->defaultObject;
            const int gap = *reinterpret_cast<int32_t*>(defaults->propertyAddress(dx::Name("choiceVerticalGap")));
            const int end = *reinterpret_cast<int32_t*>(defaults->propertyAddress(dx::Name("choiceStartY"))) + 3 * gap - 4;
            int32_t& height = *reinterpret_cast<int32_t*>(defaults->propertyAddress(dx::Name("ClientHeight")));
            dx::deusex::spliceMenuBackground(defaults, height, *reinterpret_cast<int32_t*>(defaults->propertyAddress(dx::Name("textureRows"))) * 256);
            dx::deusex::spliceMenuBackground(defaults, end, end + 6 * gap);
            height -= 6 * gap;
            *reinterpret_cast<int32_t*>(defaults->propertyAddress(dx::Name("helpPosY"))) -= 6 * gap;
            return page;
        }

        void addPlayerSpeedChoice(dx::UClass* screen, int index)
        {
            dx::UClass* choice = dx::objects::createSubclass(dx::objects::findClass("DeusEx.MenuUIChoiceSlider"), dx::Name("MenuChoice_PlayerSpeed"));
            *reinterpret_cast<dx::UObject**>(screen->defaultObject->propertyAddress(dx::Name("choices"), index)) = choice;
            dx::UObject* defaults = choice->defaultObject;
            *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("actionText"))) = "Player Sp|&eed";
            *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("helpText"))) = "Player movement speed in percent of normal speed.";
            *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("configSetting"))) = "ini:Engine.Engine.GameEngine PlayerSpeed";
            *reinterpret_cast<int32_t*>(defaults->propertyAddress(dx::Name("numTicks"))) = 16;
            *reinterpret_cast<float*>(defaults->propertyAddress(dx::Name("startValue"))) = 50.0f;
            *reinterpret_cast<float*>(defaults->propertyAddress(dx::Name("endValue"))) = 200.0f;
            *reinterpret_cast<float*>(defaults->propertyAddress(dx::Name("defaultValue"))) = 100.0f;
            std::string section = dx::config::system().get("Engine.Engine", "GameEngine").value_or("DeusEx.DeusExGameEngine");
            if (!dx::config::system().get(section, "PlayerSpeed")) {
                dx::config::system().set(section, "PlayerSpeed", "100");
            }
        }

        void addFixVanillaBugsChoice(dx::UClass* screen, int index)
        {
            dx::UClass* choice = dx::objects::createSubclass(dx::objects::findClass("DeusEx.MenuChoice_DetailTextures"), dx::Name("MenuChoice_FixVanillaBugs"));
            *reinterpret_cast<dx::UObject**>(screen->defaultObject->propertyAddress(dx::Name("choices"), index)) = choice;
            dx::UObject* defaults = choice->defaultObject;
            *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("actionText"))) = "Fix |&Vanilla Bugs";
            *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("helpText"))) = "Fixes bugs of the original game, such as stunned or gassed enemies attacking as soon as they are hit. Off matches the original game.";
            *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("configSetting"))) = "ini:Engine.Engine.GameEngine FixVanillaBugs";
            *reinterpret_cast<int32_t*>(defaults->propertyAddress(dx::Name("defaultValue"))) = 1;
            std::string section = dx::config::system().get("Engine.Engine", "GameEngine").value_or("DeusEx.DeusExGameEngine");
            if (!dx::config::system().get(section, "FixVanillaBugs")) {
                dx::config::system().set(section, "FixVanillaBugs", "True");
            }
        }

        void applyPlayerSpeed()
        {
            std::string section = dx::config::system().get("Engine.Engine", "GameEngine").value_or("DeusEx.DeusExGameEngine");
            float speed = static_cast<float>(std::atof(dx::config::system().get(section, "PlayerSpeed").value_or("100").c_str())) / 100.0f;
            if (speed == appliedPlayerSpeed) {
                return;
            }
            appliedPlayerSpeed = speed;
            dx::UClass* playerPawn = dx::objects::findClass("Engine.PlayerPawn");
            for (dx::UObject* object : dx::objects::all()) {
                dx::UClass* cls = dx::cast<dx::UClass>(object);
                if (!cls || !cls->defaultObject || !cls->isChildOf(playerPawn)) {
                    continue;
                }
                float* ground = reinterpret_cast<float*>(cls->defaultObject->propertyAddress(dx::Name("GroundSpeed")));
                float* water = reinterpret_cast<float*>(cls->defaultObject->propertyAddress(dx::Name("WaterSpeed")));
                const std::pair<float, float>& base = basePlayerSpeeds.try_emplace(cls, *ground, *water).first->second;
                *ground = base.first * speed;
                *water = base.second * speed;
            }
        }

        void applyRenderOptions()
        {
            dx::RenderOptions render;
            render.anisotropy = static_cast<float>(1 << std::clamp(videoSetting("Anisotropy", 0), 0, 4));
            render.trilinear = videoSetting("UseTrilinear", 0) != 0;
            int multisample = std::clamp(videoSetting("Multisampling", 0), 0, 3);
            render.multisample = multisample > 0 ? 1 << multisample : 0;
            render.fxaa = videoSetting("FXAA", 0) != 0;
            render.smoothLightmaps = videoSetting("SmoothLightmaps", 0) != 0;
            const float detailDistances[] = { 380.0f, 1024.0f, 2048.0f };
            render.detailDistance = detailDistances[std::clamp(videoSetting("DetailDistance", 0), 0, 2)];
#ifdef __ANDROID__
            render.textureRate = videoSetting("LimitTextureAnimation", 1) != 0 ? 12.0f : 0.0f;
#else
            render.textureRate = videoSetting("LimitTextureAnimation", 1) != 0 ? 60.0f : 0.0f;
#endif
            render.ambientOcclusion = static_cast<dx::OcclusionQuality>(std::clamp(videoSetting("AmbientOcclusion", 0), 0, 3));
            if (options.vr) {
                dx::extension::setLargeInterface(true);
#ifdef OPENDEX_HAS_VR
                vrEnhanced = game::vrgraphics::enhancements();
                vrTracker = game::vrgraphics::tracker();
#endif
                // The eye images have their own edge smoothing, and these screen effects cost too much twice.
#ifdef OPENDEX_HAS_VR
                if (vrSession) {
                    const int percent = game::vrgraphics::ResolutionPercent[static_cast<size_t>(game::vrgraphics::resolution())];
                    vrSession->setEyeQuality(1 << multisample, static_cast<float>(percent) / 100.0f);
                }
#endif
                render.multisample = 0;
                render.fxaa = false;
                render.ambientOcclusion = dx::OcclusionQuality::Off;
            }
            renderer->setOptions(render);
            constexpr float kUIScaleValues[] = { 0.0f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f, 2.25f, 2.5f, 2.75f, 3.0f, 3.5f, 4.0f };
            dx::extension::setUIScale(kUIScaleValues[std::clamp(videoSetting("UIScale", 0), 0, 11)]);
            perfOverlay.setMode(static_cast<game::PerfOverlayMode>(std::clamp(videoSetting("PerformanceHUD", 0), 0, 2)));
            applyTouchOptions();
            applyGyroOptions();
            applyRumbleOptions();
            constexpr int kFrameLimits[] = { 0, 30, 60, 75, 120, 144, 165, 240 };
            appliedFrameRateLimit = kFrameLimits[std::clamp(videoSetting("FrameRateLimit", 0), 0, 7)];
            if (browser || options.vr || options.frames >= 0) {
                return;
            }
            if (appliedVSync == -1) {
                SDL_DisplayID display = SDL_GetDisplayForWindow(window);
                if (!display) {
                    display = SDL_GetPrimaryDisplay();
                }
                if (const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(display)) {
                    if (mode->refresh_rate >= 30.0f && mode->refresh_rate <= 240.0f) {
                        displayRefreshRate = static_cast<int>(std::lround(mode->refresh_rate));
                    }
                }
            }
            int vsync = std::clamp(videoSetting("VSync", 1), 0, 2);
            if (vsync != appliedVSync) {
                appliedVSync = vsync;
                if (vsync != 2 || !SDL_GL_SetSwapInterval(-1)) {
                    SDL_GL_SetSwapInterval(std::min(vsync, 1));
                }
            }
        }

        void limitFrameRate()
        {
            if (browser || options.vr || options.frames >= 0 || benchFrames > 0) {
                frameDeadline = 0;
                return;
            }
            int limit = appliedFrameRateLimit;
            if (limit == 0 && appliedVSync == 0 && guiMode) {
                limit = displayRefreshRate;
            }
            if (limit <= 0) {
                frameDeadline = 0;
                return;
            }
            const uint64_t frequency = SDL_GetPerformanceFrequency();
            const uint64_t frameTicks = frequency / static_cast<uint64_t>(limit);
            const uint64_t now = SDL_GetPerformanceCounter();
            if (frameDeadline == 0) {
                frameDeadline = now;
                return;
            }
            const uint64_t deadline = frameDeadline + frameTicks;
            if (now >= deadline) {
                frameDeadline = now;
                return;
            }
            const uint64_t remainUs = ((deadline - now) * 1000000ULL) / frequency;
            if (remainUs > 0) {
                std::this_thread::sleep_for(std::chrono::microseconds(static_cast<int64_t>(remainUs)));
            }
            frameDeadline = deadline;
        }

        void addFieldOfViewChoice()
        {
            dx::UClass* screen = dx::objects::findClass("DeusEx.MenuScreenDisplay");
            dx::UClass* choice = dx::objects::createSubclass(dx::objects::findClass("DeusEx.MenuUIChoiceEnum"), dx::Name("MenuChoice_FieldOfView"));
            *reinterpret_cast<dx::UObject**>(screen->defaultObject->propertyAddress(dx::Name("choices"), 2)) = choice;
            dx::UObject* defaults = choice->defaultObject;
            *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("actionText"))) = "Field of |&View";
            *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("helpText"))) = "Horizontal field of view on a 4:3 screen. Wider screens show more at the sides.";
            *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("configSetting"))) = "ini:Engine.Engine.ViewportManager FieldOfViewIndex";
            *reinterpret_cast<int32_t*>(defaults->propertyAddress(dx::Name("defaultValue"))) = 3;
            *reinterpret_cast<int32_t*>(defaults->propertyAddress(dx::Name("defaultInfoWidth"))) = 98;
            for (int i = 0; i <= 12; i++) {
                *reinterpret_cast<std::string*>(defaults->propertyAddress(dx::Name("enumText"), i)) = std::to_string(60 + 5 * i);
            }
            if (!dx::config::system().get(videoSection(), "FieldOfViewIndex")) {
                dx::config::system().set(videoSection(), "FieldOfViewIndex", "3");
            }
        }

#ifdef OPENDEX_HAS_VR
        void setVrSession(vr::Session* session)
        {
            vrSession = session;
            dx::ladderHooks().handAims = session != nullptr;
        }
#endif

        bool start()
        {
            std::filesystem::path root = !options.gameDir.empty()
                ? std::filesystem::path(options.gameDir)
                : dx::config::findGameRoot(DEUSEX_GAME_DATA);
            if (!options.mod.empty()) {
                std::filesystem::path mod = (root / "..").lexically_normal() / "mods" / options.mod;
                if (!std::filesystem::is_directory(mod)) {
                    std::fprintf(stderr, "mod %s not found in %s\n", options.mod.c_str(), mod.parent_path().string().c_str());
                    return false;
                }
                dx::config::useMod(mod);
            }
            dx::engine::initialize(root.string(), options.ini, options.userIni);
            if (options.vr) {
                game::vrgraphics::selectOnFirstRun();
                vrAutosaveOnFirstRun();
                game::vrupdate::start();
            }
            dx::audio::initialize();
            dx::audio::setLightRandom(dx::lightRandomBase);
            renderer = std::make_unique<dx::SceneRenderer>();
            renderer->iteratorHook = [this](dx::UObject* actor, const std::function<void(dx::UObject*)>& emit) {
                return world && dx::deusex::renderIterate(*world, actor, emit);
            };
            dx::console::openMapHook = [this](const std::string& url, int32_t travelType) {
                pendingMap = url;
                pendingTravelType = travelType;
            };
            dx::console::quitHook = [this]() {
                running = false;
            };
            dx::console::currentResHook = [this]() {
                int width = 0;
                int height = 0;
                SDL_GetWindowSize(window, &width, &height);
                return std::to_string(width) + "x" + std::to_string(height);
            };
            dx::console::resolutionsHook = [this]() {
                return availableResolutions();
            };
            dx::console::setResHook = [this](int width, int height) {
                bool fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
                applyVideoMode(fullscreen, width, height);
                saveVideoMode(fullscreen, width, height);
            };
            dx::console::toggleFullscreenHook = [this]() {
                bool fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) == 0;
                int width = videoSetting(fullscreen ? "FullscreenViewportX" : "WindowedViewportX", 640);
                int height = videoSetting(fullscreen ? "FullscreenViewportY" : "WindowedViewportY", 480);
                applyVideoMode(fullscreen, width, height);
                saveVideoMode(fullscreen, width, height);
            };
            dx::console::screenshotHook = [this]() {
                std::filesystem::path directory = dx::config::system().path.parent_path() / "Screenshots";
                std::filesystem::create_directories(directory);
                int index = 0;
                std::filesystem::path file;
                do {
                    char name[32];
                    std::snprintf(name, sizeof(name), "Shot%04d.bmp", index++);
                    file = directory / name;
                } while (std::filesystem::exists(file));
                pendingShot = file.string();
            };
            dx::console::applyAudioSettings();
            if (options.frames < 0 && !options.sizeGiven && !(pcVr && options.vr)) {
                bool fullscreen = videoSetting("StartupFullscreen", 0) != 0;
                applyVideoMode(fullscreen, videoSetting(fullscreen ? "FullscreenViewportX" : "WindowedViewportX", options.width), videoSetting(fullscreen ? "FullscreenViewportY" : "WindowedViewportY", options.height));
            }
            dx::CanvasHooks& hooks = dx::canvasHooks();
            hooks.target = &renderer->canvas();
            hooks.drawActor = [this](dx::UObject* actor, bool) {
                // Keep first-person viewmodels at a natural FOV so wide or narrow
                // world FOV settings never shrink the weapon or clip it into the camera.
#ifdef OPENDEX_HAS_VR
                if (vrEye) {
                    drawVrHeldActor(actor, *vrEye);
                    return;
                }
#endif
                float vmFov = std::clamp(viewFov, 85.0f, 95.0f);
                renderer->drawActorOverlay(actor, viewLocation, viewRotation, vmFov, true);
            };
            hooks.clipboardCopy = [](const std::string& text) {
                SDL_SetClipboardText(text.c_str());
            };
            hooks.clipboardPaste = []() {
                char* text = SDL_GetClipboardText();
                std::string result = text ? text : "";
                SDL_free(text);
                return result;
            };
            hooks.snapshot = [this](int width, int height) {
                return captureScene(width, height);
            };
            dx::extension::setFrameCanvas(&renderer->canvas());
            dx::extension::setProjector([this](const dx::Vector& location, float& pixelX, float& pixelY) {
                return project(location, pixelX, pixelY);
            });
            dx::extension::setActorDrawer([this](dx::Canvas2D&, const dx::extension::ActorDrawRequest& request) {
                if (request.actor) {
                    renderer->drawActorOverlay(request.actor, viewLocation, viewRotation, viewFov, request.clearZ);
                }
            });
            dx::extension::setViewportDrawer([this](dx::Canvas2D&, const dx::extension::ViewportRequest& request) {
                if (!world || !world->level) {
                    return;
                }
                dx::UObject* hidden = request.showActor ? nullptr : request.originActor;
                int x = static_cast<int>(std::lround(request.x));
                int y = static_cast<int>(std::lround(request.y));
                int width = static_cast<int>(std::lround(request.width));
                int height = static_cast<int>(std::lround(request.height));
                renderer->drawSceneRect(world->level, world->actors, request.location, request.rotation, request.fov, hidden, x, y, width, height);
            });
            loadPackageClasses("DeusEx");
            std::string rootClass = dx::config::system().get("Engine.Engine", "Root").value_or("DeusEx.DeusExRootWindow");
            loadPackageClasses(rootClass.substr(0, rootClass.find('.')));
            dx::deusex::registerUiTextTranslator();
            addFieldOfViewChoice();
            addExtraOptions();
            gyroAim.initialize();
            rumble.initialize();
            dx::rumbleHooks().onPlayerLanded = [this](dx::UObject* player, float impactSpeedZ) {
                bool speedAug = false;
                if (player && !player->destroyed && player->data && dx::offsets_deusexplayer.AugmentationSystem != 0 &&
                    player->cls && player->cls->isChildOf(dx::objects::findClass("DeusEx.DeusExPlayer"))) {
                    dx::UObject* augMgr = dx::deusexplayer::AugmentationSystem(player);
                    if (augMgr && !augMgr->destroyed && augMgr->cls) {
                        static const dx::Name nameFirstAug("FirstAug");
                        static const dx::Name nameNext("next");
                        static const dx::Name nameIsActive("bIsActive");
                        dx::UProperty* firstProp = augMgr->cls->findProperty(nameFirstAug);
                        dx::UObject* aug = (firstProp && firstProp->type == dx::PropType::Object)
                            ? *reinterpret_cast<dx::UObject* const*>(augMgr->data + firstProp->offset)
                            : nullptr;
                        for (int guard = 0; aug && !aug->destroyed && aug->cls && guard < 24; ++guard) {
                            if (aug->cls->name == dx::Name("AugSpeed")) {
                                dx::UProperty* pAct = aug->cls->findProperty(nameIsActive);
                                if (pAct && pAct->type == dx::PropType::Bool && *reinterpret_cast<const uint32_t*>(aug->data + pAct->offset) != 0) {
                                    speedAug = true;
                                }
                                break;
                            }
                            dx::UProperty* nextProp = aug->cls->findProperty(nameNext);
                            aug = (nextProp && nextProp->type == dx::PropType::Object)
                                ? *reinterpret_cast<dx::UObject* const*>(aug->data + nextProp->offset)
                                : nullptr;
                        }
                    }
                }
                rumble.playLanding(impactSpeedZ, speedAug);
            };
#ifdef OPENDEX_HAS_VR
            // Shaking the view makes people sick in a headset. The controllers thump instead.
            if (options.vr) {
                dx::rumbleHooks().onHeavyStep = [this](float strength) {
                    rumble.playHeavyStep(strength);
                };
                rumble.setHeadsetOutput([this](float left, float right, float seconds) {
                    if (!vrSession || !vrSession->focused()) {
                        return;
                    }
                    constexpr float least = 0.01f;
                    if (left > least) {
                        vrSession->vibrate(0, left, seconds);
                    }
                    if (right > least) {
                        vrSession->vibrate(1, right, seconds);
                    }
                    if (vrTestLevel) {
                        SDL_Log("DeusExXR_VR: vibrates left %.2f right %.2f for %.0f ms", static_cast<double>(left), static_cast<double>(right), static_cast<double>(seconds) * 1e3);
                    }
                });
            }
#endif
            dx::rumbleHooks().onHearSound = [this](std::string_view soundName, float distance, float radius, bool fromPlayerOrOwned) {
                rumble.onHearSound(soundName, distance, radius, fromPlayerOrOwned);
#ifdef OPENDEX_HAS_VR
                if (fromPlayerOrOwned && world) {
                    vrHearItem(soundName);
                }
#endif
            };
#ifdef OPENDEX_HAS_VR
            if (options.vr) {
                dx::spawnHooks().place = [this](dx::UObject* spawner, dx::UClass* cls, dx::Vector& location, dx::Rotator& rotation) {
                    return vrPlaceSpawn(spawner, cls, location, rotation);
                };
            }
#endif
            initControllers();
            touchOverlay.load(videoSection());
            applyTouchOptions();
            applyGyroOptions();
            applyRumbleOptions();
            std::string map = options.map;
            std::filesystem::path mapFile = map;
            if (mapFile.has_parent_path() && std::filesystem::is_regular_file(mapFile)) {
                map = mapFile.stem().string();
                dx::objects::loadPackageFile(dx::Name(map), mapFile, false);
            }
            if (map.empty()) {
                auto local = dx::config::system().get("URL", "LocalMap");
                map = local ? *local : "DX.dx";
            }
            return openMap(map);
        }

        bool project(const dx::Vector& location, float& pixelX, float& pixelY)
        {
#ifdef OPENDEX_HAS_VR
            if (vrSession) {
                return projectVr(location, pixelX, pixelY);
            }
#endif
            dx::Coords axes = dx::rotationAxes(viewRotation);
            dx::Vector delta = location - viewLocation;
            float forward = delta.dot(axes.xAxis);
            if (forward <= 1.0f) {
                return false;
            }
            float right = delta.dot(axes.yAxis);
            float up = delta.dot(axes.zAxis);
            float halfWidth = static_cast<float>(frameWidth) * 0.5f;
            float halfHeight = static_cast<float>(frameHeight) * 0.5f;
            float scale = halfWidth / std::tan(viewFov * dx::Pi / 360.0f);
            pixelX = halfWidth + right / forward * scale;
            pixelY = halfHeight - up / forward * scale;
            return true;
        }

        bool openMap(const std::string& url, bool carryItems = false)
        {
            rumble.stopAll();
            rumble.resetPlayerTracking();
            std::vector<dx::TravelActor> travel;
            std::vector<std::pair<std::string, std::string>> travelInfo;
            if (carryItems && world) {
                travel = world->collectTravel();
                dx::UObject* player = world->player();
                if (player) {
                    dx::UObject* replication = dx::pawn::PlayerReplicationInfo(player);
                    std::string key = replication ? dx::playerreplicationinfo::PlayerName(replication) : std::string("Player");
                    travelInfo.emplace_back(key, world->travelString(player));
                }
            }
            std::string target = url;
            if (world && !target.empty() && target[0] == '?') {
                target = world->url.substr(0, world->url.find('?')) + target;
            }
            int32_t loadIndex = 0;
            bool loading = dx::savegame::loadRequested(target, loadIndex);
            if (loading) {
                std::string map;
                if (!dx::savegame::prepareLoad(loadIndex, map)) {
                    std::fprintf(stderr, "cannot load saved game %d\n", loadIndex);
                    dx::World::releaseTravel(travel);
                    return false;
                }
                target = map + "?loadgame=" + std::to_string(loadIndex);
            } else if (world) {
                dx::savegame::storeDepartingLevel(*world, target);
            }
            if (loading || world) {
                dx::savegame::selectLevel(target);
            }
            dx::extension::reset();
            renderer->flushLevel();
            std::vector<std::pair<std::string, std::string>> previousTravelInfo;
            if (world && world->level) {
                previousTravelInfo = world->level->travelInfo;
            }
            if (world && world->level) {
                dx::objects::unloadPackage(world->level->outermost()->name);
            }
            world.reset();
            canvasObject = nullptr;
            world = std::make_unique<dx::World>();
#ifdef __ANDROID__
            // The previous frame's audio work joins after swap; this worker is idle during tick.
            world->runScrubPair = [this](std::function<void()> background, std::function<void()> foreground) {
                audioWorker.run(std::move(background));
                foreground();
                audioWorker.wait();
            };
#endif
            world->incomingTravel = std::move(travel);
            if (!loading) {
                bool restart = target.find("?restart") != std::string::npos || target.find("?RESTART") != std::string::npos;
                if (restart) {
                    travelInfo = previousTravelInfo;
                }
                world->arrivalTravelInfo = std::move(travelInfo);
                world->replaceTravelInfo = true;
            }
            world->inputHook = [this](dx::UObject* player, float delta) {
                dx::console::readInput(player, delta);
#ifdef OPENDEX_HAS_VR
                applyVrMovement(player, delta);
#endif
            };
#ifdef OPENDEX_HAS_VR
            vrLastPlayer = nullptr;
#endif
            if (!world->loadMap(target)) {
                return false;
            }
            // Guard against invalid MenuThemeName / HUDThemeName in User.ini (e.g. HUD-only theme "Amber"
            // assigned as menu theme), which otherwise leaves currentMenuTheme == None and renders all menus black.
            if (dx::UObject* p = world->player(); p && !p->destroyed && p->cls && p->data
                && dx::offsets_deusexplayer.ThemeManager != 0
                && p->cls->isChildOf(dx::objects::findClass("DeusEx.DeusExPlayer"))) {
                dx::UObject* tm = dx::deusexplayer::ThemeManager(p);
                if (tm && !tm->destroyed && tm->cls && tm->data) {
                    bool healed = false;
                    if (dx::UProperty* cp = tm->cls->findProperty(dx::Name("currentMenuTheme")); cp && cp->type == dx::PropType::Object) {
                        dx::UObject* curMenu = *reinterpret_cast<dx::UObject* const*>(tm->data + cp->offset);
                        if (!curMenu) {
                            dx::vm::Call(tm, dx::Name("SetMenuThemeByName")).s("Default").run();
                            curMenu = *reinterpret_cast<dx::UObject* const*>(tm->data + cp->offset);
                            if (!curMenu) {
                                dx::vm::Call firstCall(tm, dx::Name("GetFirstTheme"));
                                firstCall.i(0).run();
                                dx::UObject* firstMenu = firstCall.returnValue() ? *reinterpret_cast<dx::UObject**>(firstCall.returnValue()) : nullptr;
                                if (firstMenu) {
                                    dx::vm::Call(tm, dx::Name("SetCurrentMenuColorTheme")).obj(firstMenu).run();
                                }
                            }
                            if (dx::offsets_deusexplayer.MenuThemeName != 0) {
                                dx::deusexplayer::MenuThemeName(p) = "Default";
                            }
                            dx::config::user().set("DeusEx.DeusExPlayer", "MenuThemeName", "Default");
                            healed = true;
                        }
                    }
                    if (dx::UProperty* cp = tm->cls->findProperty(dx::Name("currentHUDTheme")); cp && cp->type == dx::PropType::Object) {
                        dx::UObject* curHud = *reinterpret_cast<dx::UObject* const*>(tm->data + cp->offset);
                        if (!curHud) {
                            dx::vm::Call(tm, dx::Name("SetHUDThemeByName")).s("Default").run();
                            curHud = *reinterpret_cast<dx::UObject* const*>(tm->data + cp->offset);
                            if (!curHud) {
                                dx::vm::Call firstCall(tm, dx::Name("GetFirstTheme"));
                                firstCall.i(1).run();
                                dx::UObject* firstHud = firstCall.returnValue() ? *reinterpret_cast<dx::UObject**>(firstCall.returnValue()) : nullptr;
                                if (firstHud) {
                                    dx::vm::Call(tm, dx::Name("SetCurrentHUDColorTheme")).obj(firstHud).run();
                                }
                            }
                            if (dx::offsets_deusexplayer.HUDThemeName != 0) {
                                dx::deusexplayer::HUDThemeName(p) = "Default";
                            }
                            dx::config::user().set("DeusEx.DeusExPlayer", "HUDThemeName", "Default");
                            healed = true;
                        }
                    }
                    if (healed) {
                        dx::config::user().save();
                        if (dx::UObject* root = dx::extension::rootWindow(); root && !root->destroyed) {
                            dx::vm::Call(root, dx::Name("ChangeStyle")).run();
                        }
                    }
                }
            }
            if (loading) {
                world->url = world->level->url;
            }
            dx::console::resetInput(world->player());
            return true;
        }

        dx::UObject* canvas(int width, int height)
        {
            if (!canvasObject) {
                canvasObject = dx::objects::newObject(dx::engineClasses().canvas, dx::objects::packageObject(dx::Name("Transient")), dx::Name("Canvas0"), 0);
                dx::canvas::Viewport(canvasObject) = world->viewport;
            }
            dx::vm::event(canvasObject, dx::Name("Reset"));
            dx::canvas::SizeX(canvasObject) = width;
            dx::canvas::SizeY(canvasObject) = height;
            dx::canvas::ClipX(canvasObject) = static_cast<float>(width);
            dx::canvas::ClipY(canvasObject) = static_cast<float>(height);
            return canvasObject;
        }

        dx::UObject* scriptConsole()
        {
            if (!world || !world->viewport || !world->player()) {
                return nullptr;
            }
            return dx::player::Console(world->viewport);
        }

        bool consoleKeyEvent(uint8_t key, uint8_t action, float delta)
        {
            dx::UObject* console = scriptConsole();
            if (!console) {
                return false;
            }
            dx::vm::Call call(console, dx::Name("KeyEvent"));
            if (!call.valid()) {
                return false;
            }
            call.byte(key).byte(action).f(delta).run();
            return call.returnValue() && *reinterpret_cast<uint32_t*>(call.returnValue());
        }

        void charEvent(char c)
        {
            dx::UObject* console = scriptConsole();
            if (console) {
                dx::vm::Call call(console, dx::Name("KeyType"));
                if (call.valid()) {
                    call.byte(static_cast<uint8_t>(c)).run();
                    if (call.returnValue() && *reinterpret_cast<uint32_t*>(call.returnValue())) {
                        return;
                    }
                }
            }
            dx::extension::charEvent(c);
        }

        void handleKey(uint8_t key, bool pressed)
        {
            if (key == dx::IK_None) {
                return;
            }
            uint8_t action = pressed ? dx::IST_Press : dx::IST_Release;
            if (consoleKeyEvent(key, action, 0)) {
                if (!pressed) {
                    dx::extension::keyEvent(key, action, 0);
                    dx::console::key(key, action, 0);
                }
                return;
            }
            if (dx::extension::keyEvent(key, action, 0)) {
                if (!pressed) {
                    dx::console::key(key, action, 0);
                }
                return;
            }
            dx::console::key(key, action, 0);
        }

        void handleAxis(uint8_t key, float delta)
        {
            if (consoleKeyEvent(key, dx::IST_Axis, delta)) {
                return;
            }
            if (dx::extension::keyEvent(key, dx::IST_Axis, delta)) {
                return;
            }
            dx::console::key(key, dx::IST_Axis, delta);
        }

        static constexpr std::array<std::pair<SDL_GamepadButton, uint8_t>, 20> kControllerButtons {{
            { SDL_GAMEPAD_BUTTON_SOUTH, dx::IK_Joy1 },
            { SDL_GAMEPAD_BUTTON_EAST, dx::IK_Joy2 },
            { SDL_GAMEPAD_BUTTON_WEST, dx::IK_Joy3 },
            { SDL_GAMEPAD_BUTTON_NORTH, dx::IK_Joy4 },
            { SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, dx::IK_Joy5 },
            { SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, dx::IK_Joy6 },
            { SDL_GAMEPAD_BUTTON_BACK, dx::IK_Joy7 },
            { SDL_GAMEPAD_BUTTON_START, dx::IK_Joy8 },
            { SDL_GAMEPAD_BUTTON_LEFT_STICK, dx::IK_Joy9 },
            { SDL_GAMEPAD_BUTTON_RIGHT_STICK, dx::IK_Joy10 },
            { SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1, dx::IK_Joy11 },
            { SDL_GAMEPAD_BUTTON_LEFT_PADDLE1, dx::IK_Joy12 },
            { SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2, dx::IK_Joy13 },
            { SDL_GAMEPAD_BUTTON_LEFT_PADDLE2, dx::IK_Joy14 },
            { SDL_GAMEPAD_BUTTON_MISC1, dx::IK_Joy15 },
            { SDL_GAMEPAD_BUTTON_TOUCHPAD, dx::IK_Joy16 },
            { SDL_GAMEPAD_BUTTON_DPAD_UP, dx::IK_JoyPovUp },
            { SDL_GAMEPAD_BUTTON_DPAD_DOWN, dx::IK_JoyPovDown },
            { SDL_GAMEPAD_BUTTON_DPAD_LEFT, dx::IK_JoyPovLeft },
            { SDL_GAMEPAD_BUTTON_DPAD_RIGHT, dx::IK_JoyPovRight },
        }};

        void updateGamepadInfo()
        {
            if (!controller) {
                dx::console::setGamepadInfo("None");
                return;
            }
            SDL_GamepadType padType = SDL_GetGamepadType(controller);
            if (padType == SDL_GAMEPAD_TYPE_XBOXONE) {
                dx::console::setGamepadInfo("XboxOne");
            } else if (padType == SDL_GAMEPAD_TYPE_XBOX360) {
                dx::console::setGamepadInfo("Xbox360");
            } else if (padType == SDL_GAMEPAD_TYPE_PS4) {
                dx::console::setGamepadInfo("PS4");
            } else if (padType == SDL_GAMEPAD_TYPE_PS5) {
                dx::console::setGamepadInfo("PS5");
            } else if (padType == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO) {
                dx::console::setGamepadInfo("SwitchPro");
            } else {
                dx::console::setGamepadInfo("Unknown");
            }
        }

        void closeController()
        {
            rumble.setController(nullptr);
            gyroAim.setController(nullptr);
            if (controller) {
                SDL_CloseGamepad(controller);
                controller = nullptr;
                controllerId = 0;
            }
        }

        void emitAxisWithZeroEdge(uint8_t key, float value, float& prevValue)
        {
            if (value != 0.0f || prevValue != 0.0f) {
                handleAxis(key, value);
                prevValue = value;
            }
        }

        void releaseGamepadInputs()
        {
            for (size_t i = 0; i < kControllerButtons.size(); i++) {
                uint32_t bit = 1u << static_cast<uint32_t>(i);
                if (prevControllerButtons & bit) {
                    handleKey(kControllerButtons[i].second, false);
                }
            }
            prevControllerButtons = 0;
            if (prevStickRepeatKey != dx::IK_None) {
                handleKey(prevStickRepeatKey, false);
                prevStickRepeatKey = dx::IK_None;
            }
            repeatKey = dx::IK_None;
            repeatTimer = 0.0f;
            emitAxisWithZeroEdge(dx::IK_JoyX, 0.0f, prevLeftStickX);
            emitAxisWithZeroEdge(dx::IK_JoyY, 0.0f, prevLeftStickY);
            emitAxisWithZeroEdge(dx::IK_JoyU, 0.0f, prevRightStickX);
            emitAxisWithZeroEdge(dx::IK_JoyV, 0.0f, prevRightStickY);
            emitAxisWithZeroEdge(dx::IK_JoyZ, 0.0f, prevLeftTrigger);
            emitAxisWithZeroEdge(dx::IK_JoyR, 0.0f, prevRightTrigger);
            dx::console::setGamepadRawMags(0.0f, 0.0f);
        }

        void openControllerById(SDL_JoystickID jid)
        {
            if (jid == 0 || (controller && jid == controllerId)) {
                return;
            }
            if (!SDL_IsGamepad(jid)) {
                return;
            }
            SDL_Gamepad* opened = SDL_OpenGamepad(jid);
            if (!opened) {
                return;
            }
            releaseGamepadInputs();
            closeController();
            controller = opened;
            controllerId = SDL_GetGamepadID(controller);
            updateGamepadInfo();
            gyroAim.setController(controller);
            rumble.setController(controller);
        }

        void initControllers()
        {
            int count = 0;
            if (SDL_JoystickID* gamepads = SDL_GetGamepads(&count)) {
                for (int i = 0; i < count; i++) {
                    openControllerById(gamepads[i]);
                    if (controller) {
                        break;
                    }
                }
                SDL_free(gamepads);
            }
            if (!controller) {
                updateGamepadInfo();
            }
        }

        game::TouchInputCallbacks touchCallbacks()
        {
            return {
                [this](uint8_t key, bool pressed) {
                    handleKey(key, pressed);
                },
                [](uint8_t key, float value) {
                    dx::console::key(key, dx::IST_Axis, value);
                },
                [](float dxVal, float dyVal) {
                    dx::console::key(dx::IK_MouseX, dx::IST_Axis, dxVal);
                    dx::console::key(dx::IK_MouseY, dx::IST_Axis, dyVal);
                },
                [this]() {
                    handleKey(dx::IK_RightMouse, true);
                    handleKey(dx::IK_RightMouse, false);
                },
                [this](float sx, float sy) -> game::TouchHudAction {
                    dx::extension::HudTouchHit hit = dx::extension::hitTestHudTouch(sx, sy, touchCompassOpensImages);
                    return { hit.key, hit.command };
                },
                [this](const char* command) {
                    if (command && command[0] && world && world->player()) {
                        dx::console::execute(world->player(), command);
                    }
                },
                [this](bool softDrop) {
                    dropHeld(softDrop);
                },
                [this]() {
                    rumble.playTouchButton();
                },
            };
        }

        // Throws the held item or carried object, or lets it fall.
        void dropHeld(bool softDrop)
        {
            if (!world || !world->player()) {
                return;
            }
            dx::UObject* player = world->player();
            dx::UObject* carried = (dx::offsets_pawn.carriedDecoration != 0)
                ? dx::pawn::carriedDecoration(player)
                : nullptr;
            if (carried && !carried->destroyed) {
                dx::console::execute(player, "DropItem");
                if (softDrop && !carried->destroyed && dx::offsets_actor.Velocity != 0) {
                    dx::UObject* stillCarried = dx::pawn::carriedDecoration(player);
                    if (!stillCarried) {
                        dx::actor::Velocity(carried) = dx::Vector { 0.0f, 0.0f, 0.0f };
                    }
                }
                return;
            }
            dx::console::execute(player, softDrop ? "DropItem None True" : "DropItem");
        }

        void applyTouchOptions()
        {
            static constexpr float opacities[] = { 0.25f, 0.40f, 0.55f, 0.75f, 0.95f };
            static constexpr float scales[] = { 0.75f, 1.00f, 1.25f, 1.50f };
            static constexpr float lookSens[] = { 0.50f, 0.75f, 1.00f, 1.50f, 2.00f };
#ifdef __ANDROID__
            constexpr int defaultEnabled = 1;
#else
            constexpr int defaultEnabled = 0;
#endif
            game::TouchOverlaySettings ts;
            bool nextEnabled = videoSetting("TouchOverlaysEnabled", defaultEnabled) != 0;
            if (!nextEnabled && touchOverlay.settings().enabled) {
                touchOverlay.releaseGameplayInputs(touchCallbacks());
            }
            ts.enabled = nextEnabled;
            ts.smartContext = videoSetting("TouchSmartContext", 1) != 0;
            ts.opacity = opacities[std::clamp(videoSetting("TouchOverlayOpacity", 2), 0, 4)];
            ts.scale = scales[std::clamp(videoSetting("TouchOverlayScale", 1), 0, 3)];
            ts.lookSensitivity = lookSens[std::clamp(videoSetting("TouchLookSensitivity", 2), 0, 4)];
            touchCompassOpensImages = videoSetting("TouchCompassAction", 0) == 1;
            touchOverlay.setSettings(ts);
        }

        void applyGyroOptions()
        {
            static constexpr float gyroSens[] = { 0.50f, 0.75f, 1.00f, 1.50f, 2.00f, 3.00f };
            game::GyroSettings gs;
            gs.mode = static_cast<game::GyroAimMode>(std::clamp(videoSetting("GyroAimMode", 0), 0, 2));
            gs.sensitivity = gyroSens[std::clamp(videoSetting("GyroSensitivity", 2), 0, 5)];
            gs.axis = static_cast<game::GyroAxisMode>(std::clamp(videoSetting("GyroAxisMode", 0), 0, 2));
            gs.invertY = videoSetting("GyroInvertY", 0) != 0;
            gyroAim.setSettings(gs);
        }

        void applyRumbleOptions()
        {
            game::RumbleSettings rs;
            rs.strength = static_cast<game::RumbleStrength>(std::clamp(videoSetting("RumbleStrength", 2), 0, 3));
            rs.target = static_cast<game::RumbleTarget>(std::clamp(videoSetting("RumbleTarget", 0), 0, 3));
            rs.touchButtonHaptics = videoSetting("TouchHapticsEnabled", 0) != 0 || videoSetting("TouchOverlaysEnabled", 1) == 2;
            rumble.setSettings(rs);
        }

        void pollGyro(bool gui)
        {
            if (gyroAim.settings().mode != game::GyroAimMode::Off && (++gyroRotationPollCounter % 30) == 0) {
                gyroAim.refreshDisplayRotation();
            }

            dx::UObject* player = (world && !inBackground) ? world->player() : nullptr;
            bool allow = false;
            if (player && !player->destroyed && dx::isPlayerPawn(player) && !gui && !dx::actor::bInterpolating(player)
                && dx::vm::stateName(player) != dx::Name("Interpolating")) {
                float defFov = dx::playerpawn::DefaultFOV(player);
                float curFov = dx::pawn::FovAngle(player);
                float desFov = dx::playerpawn::DesiredFOV(player);
                bool scoped = defFov > 1.0f && (curFov < defFov - 1.0f || desFov < defFov - 1.0f);
                bool aiming = scoped || prevLeftTrigger > 0.0f || touchOverlay.isFireHeld();
                allow = gyroAim.settings().mode == game::GyroAimMode::AlwaysOn || aiming;
            }

            game::GyroDelta gd = gyroAim.poll(allow);
            if (!allow || (gd.yawRad == 0.0f && gd.pitchRad == 0.0f)) {
                return;
            }

            constexpr float kBaseMouseUnitsPerRadian = 905.4f;
            float mouseSens = std::max(0.25f, dx::playerpawn::MouseSensitivity(player));
            float normScale = (3.0f / mouseSens) * kBaseMouseUnitsPerRadian;
            float pitchSign = dx::playerpawn::bInvertMouse(player) ? -1.0f : 1.0f;
            dx::console::key(dx::IK_MouseX, dx::IST_Axis, gd.yawRad * normScale);
            dx::console::key(dx::IK_MouseY, dx::IST_Axis, gd.pitchRad * normScale * pitchSign);
        }

        void resetTouchControls()
        {
            if (hasMenuFinger) {
                dx::extension::mouseButton(dx::IK_LeftMouse, false);
                hasMenuFinger = false;
            }
            touchOverlay.releaseGameplayInputs(touchCallbacks());
        }

        void handleTouchEvent(const SDL_Event& event)
        {
            int drawWidth = 0;
            int drawHeight = 0;
            SDL_GetWindowSizeInPixels(window, &drawWidth, &drawHeight);
            if (drawWidth <= 0 || drawHeight <= 0) {
                return;
            }
            lastInputWasGamepad = false;
            dx::extension::setTouchInputActive(true);
            if (touchOverlay.isEditorOpen()) {
                touchOverlay.handleTouchEvent(event, drawWidth, drawHeight, touchCallbacks());
                return;
            }
            SDL_FingerID fid = event.tfinger.fingerID;
            if (dx::extension::wantsMouse() || dx::extension::isModalOpen()) {
                dx::extension::setTouchInputActive(true);
                if (event.type == SDL_EVENT_FINGER_DOWN) {
                    touchOverlay.markTouchActive();
                }
                float kx = 0.0f;
                float ky = 0.0f;
                float kw = 0.0f;
                float kh = 0.0f;
                if (dx::extension::keypadScreenRect(kx, ky, kw, kh) &&
                    touchOverlay.handleKeypadExitTouch(event, drawWidth, drawHeight, kx, ky, kw, kh, []() { dx::extension::closeKeypad(); })) {
                    return;
                }
                float px = event.tfinger.x * static_cast<float>(drawWidth);
                float py = event.tfinger.y * static_cast<float>(drawHeight);
                if (event.type == SDL_EVENT_FINGER_DOWN) {
                    if (hasMenuFinger && fid != menuFinger) {
                        dx::extension::mouseButton(dx::IK_LeftMouse, false);
                    }
                    hasMenuFinger = true;
                    menuFinger = fid;
                    dx::extension::mouseMove(px, py);
                    dx::extension::mouseButton(dx::IK_LeftMouse, true);
#ifdef __ANDROID__
                    if (dx::extension::isEditFocused()) {
                        SDL_StartTextInput(window);
                        textInputRequested = true;
                    }
#endif
                } else if (event.type == SDL_EVENT_FINGER_MOTION && hasMenuFinger && fid == menuFinger) {
                    dx::extension::mouseMove(px, py);
                } else if (event.type == SDL_EVENT_FINGER_UP && hasMenuFinger && fid == menuFinger) {
                    dx::extension::mouseMove(px, py);
                    dx::extension::mouseButton(dx::IK_LeftMouse, false);
                    hasMenuFinger = false;
                }
                return;
            }

            touchOverlay.handleTouchEvent(event, drawWidth, drawHeight, touchCallbacks());
        }

#ifdef OPENDEX_HAS_VR
        dx::UObject* vrPlayer() const
        {
            dx::UObject* player = world ? world->player() : nullptr;
            const bool usable = player && !player->destroyed && player->cls && player->data && dx::isPlayerPawn(player);
            return usable && player->cls->isChildOf(dx::objects::findClass("DeusEx.DeusExPlayer")) ? player : nullptr;
        }

        // False while the game moves the camera itself: title sequence, cutscenes and security cameras.
        bool vrOwnsView(dx::UObject* player) const
        {
            return player && !dx::pawn::bBehindView(player) && !dx::playerpawn::ViewTarget(player)
                && dx::vm::stateName(player) != dx::Name("Interpolating") && dx::vm::stateName(player) != dx::Name("Paralyzed");
        }


        bool vrPlaying(dx::UObject* player) const
        {
            if (!vrOwnsView(player) || !world || world->paused || dx::extension::isPointerNeeded()
                || dx::deusexplayer::ConPlay(player) || dx::pawn::Health(player) <= 0) {
                return false;
            }
            const dx::Name state = dx::vm::stateName(player);
            return state != dx::Name("Conversation") && state != dx::Name("Dying");
        }

        int32_t vrViewYaw(dx::UObject* player) const
        {
            return vrOwnsView(player) ? static_cast<int32_t>(std::lround(vrBodyYaw)) & 65535 : viewRotation.yaw;
        }

        bool vrPressed(size_t hand, uint32_t button) const
        {
            return (vrHeld[hand] & button) && !(vrWasHeld[hand] & button);
        }

        void vrTapKey(uint8_t key)
        {
            handleKey(key, true);
            handleKey(key, false);
        }

        void vrCommand(const char* command)
        {
            dx::console::execute(world ? world->player() : nullptr, command);
        }

        // Presses or releases a mouse button, on the open window if there is one.
        void vrMouse(uint8_t key, bool& held, bool wanted, bool gui)
        {
            if (held == wanted) {
                return;
            }
            held = wanted;
            if (gui) {
                dx::extension::mouseButton(key, wanted);
            } else {
                handleKey(key, wanted);
            }
        }

        void vrPlaceMenu()
        {
            vrMenuYaw = std::atan2(vrHead.back.x, vrHead.back.z);
            vrMenuPosition = vrHead.position + dx::Vector { -std::sin(vrMenuYaw), 0, -std::cos(vrMenuYaw) } * VrPanelDistance;
            vrMenuIsAnswers = dx::extension::isChoosingAnswer();
            if (vrMenuIsAnswers) {
                // Answers appear where the spoken lines were.
                vrMenuPosition.y -= VrHudDrop;
            }
        }

        // The aim belongs to the character. The hand finds a target, and the character then
        // aims from its own eyes at that target, so shots land where the hand points.
        void vrAim(dx::UObject* player)
        {
            const vr::EyePose& pointer = vrHands[1].tracked ? vrHands[1].aim : vrHead;
            const dx::Vector eyes = dx::actor::Location(player) + dx::Vector { 0, 0, dx::pawn::EyeHeight(player) };
            const vr::EyeCamera ray = vr::composeEye(vrBodyLocation(player), vrViewYaw(player), vrAnchor, pointer);
            if (vrScopeView(player)) {
                // The step from hand to eye changes with the distance to whatever is hit, which jumps around
                // when magnified. The direction of the hand alone is steady.
                const dx::Rotator wanted = dx::vectorRotation(ray.axes.xAxis);
                dx::Rotator& aim = dx::pawn::ViewRotation(player);
                aim.yaw = (aim.yaw + vr::steadyAim(aim.yaw, wanted.yaw, vrSession->frameDelta())) & 65535;
                aim.pitch = (aim.pitch + vr::steadyAim(aim.pitch, wanted.pitch, vrSession->frameDelta())) & 65535;
                vrAimYaw = aim.yaw;
                vrAimed = true;
                return;
            }
            dx::Vector target = ray.location + ray.axes.xAxis * 8192.0f;
            dx::CheckResult hit;
            if (world->lineCheck(hit, ray.location, target, {}, player, dx::TRACE_AllColliding | dx::TRACE_OnlyProjActor)) {
                target = hit.location;
            }
            const dx::Vector direction = target - eyes;
            if (direction.sizeSquared() > 1.0f) {
                dx::pawn::ViewRotation(player) = dx::vectorRotation(direction);
                vrAimYaw = dx::pawn::ViewRotation(player).yaw;
                vrAimed = true;
            }
        }

        // Whether the player can get at a place: from the character's eyes, the own head or the right hand.
        static bool vrInReach(const dx::Vector& place, const dx::Vector& eyes, const dx::Vector& head, const dx::Vector& hand)
        {
            const float nearest = std::min({ (place - eyes).sizeSquared(), (place - head).sizeSquared(), (place - hand).sizeSquared() });
            return nearest < VrItemReach * VrItemReach;
        }

        // The game highlights what is in line with the character's eyes and close to them. A player who bends towards an
        // item sees the crosshair on it from somewhere else, so items and bodies under the crosshair are looked up again.
        // Items also count when the crosshair just misses them and there is nothing else to use.
        dx::UObject* vrItemAt(dx::UObject* player, const dx::Vector& shown, const dx::Vector& head, const dx::Vector& hand, bool nothingElse) const
        {
            const dx::Vector eyes = dx::actor::Location(player) + dx::Vector { 0, 0, dx::pawn::EyeHeight(player) };
            dx::CheckResult wall;
            // Nobody reaches through a wall by leaning into it.
            if (world->lineCheck(wall, eyes, head, {}, player, dx::TRACE_World)) {
                return nullptr;
            }
            dx::UClass* item = dx::objects::findClass("Engine.Inventory");
            dx::UClass* body = dx::objects::findClass("DeusEx.DeusExCarcass");
            auto first = [&](const dx::Vector& from, float margin) -> dx::UObject* {
                dx::UObject* best = nullptr;
                for (const dx::CheckResult& hit : world->multiLineCheck(from, shown, { margin, margin, margin }, player, dx::TRACE_Others)) {
                    dx::UObject* actor = hit.actor;
                    if (!actor || actor->destroyed || dx::actor::bHidden(actor) || dx::actor::Owner(actor)
                        || !((item && actor->isA(item)) || (margin == 0 && body && actor->isA(body))) || !vrInReach(dx::actor::Location(actor), eyes, head, hand)) {
                        continue;
                    }
                    // The smaller one of two, as in the game, so that nothing hides under something else.
                    if (!best || dx::actor::CollisionRadius(actor) < dx::actor::CollisionRadius(best)) {
                        best = actor;
                    }
                }
                return best && !world->lineCheck(wall, head, dx::actor::Location(best), {}, player, dx::TRACE_World) ? best : nullptr;
            };
            constexpr float miss = 2.5f;
            dx::UObject* found = first(head, 0);
            if (!found) {
                found = first(hand, 0);
            }
            return found || !nothingElse ? found : first(head, miss);
        }

        // The game's scope window while it is open, for a weapon's scope or binoculars.
        dx::UObject* vrScopeView(dx::UObject* player) const
        {
            dx::UObject** view = vrField<dx::UObject*>(dx::extension::rootWindow(), "scopeView");
            const uint32_t* open = view ? vrField<uint32_t>(*view, "bViewVisible") : nullptr;
            return open && *open && vrPlaying(player) ? *view : nullptr;
        }

        // Right stick up throws what is held, down lets it fall. Losing a weapon in a fight is costly, so it takes
        // a full, straight push of half a second. Turning, firing or using a wheel calls it off until the stick
        // has been back in the middle.
        void vrDropOrThrow(dx::UObject* player, int push, float delta)
        {
            const vr::HandState& right = vrHands[1];
            const bool firing = (vrHeld[1] & vr::BUTTON_Trigger) != 0;
            if (vrWheelHand >= 0 || firing || std::fabs(right.stickX) > 0.4f) {
                vrPushDone = true;
            } else if (std::hypot(right.stickX, right.stickY) < 0.3f) {
                vrPushDone = false;
            }
            if (push == 0 || push != vrPushWay) {
                vrPushWay = push;
                vrPushTime = 0;
            }
            if (push == 0 || vrPushDone) {
                return;
            }
            vrPushTime += delta;
            if (vrPushTime < 0.5f) {
                return;
            }
            vrPushDone = true;
            dx::UObject* object = dx::pawn::carriedDecoration(player);
            if (!object) {
                object = dx::deusexplayer::inHand(player);
            }
            if (!object || object->destroyed || !object->cls) {
                return;
            }
            const std::string name = object->cls->name.str();
            dropHeld(push < 0);
            const bool gone = dx::pawn::carriedDecoration(player) != object && dx::deusexplayer::inHand(player) != object;
            SDL_Log("DeusExXR_VR: %s %s, let go %d, speed %.0f", push < 0 ? "drop" : "throw", name.c_str(), gone ? 1 : 0,
                object->destroyed ? 0.0 : static_cast<double>(std::sqrt(dx::actor::Velocity(object).sizeSquared())));
        }

        void vrToggleScope(dx::UObject* player)
        {
            dx::UObject* held = dx::deusexplayer::inHand(player);
            dx::UClass* binoculars = dx::objects::findClass("DeusEx.Binoculars");
            if (held && !held->destroyed && held->cls && binoculars && held->cls->isChildOf(binoculars)) {
                dx::vm::Call(held, dx::Name("Activate")).run();
            } else {
                vrCommand("ToggleScope");
            }
        }

        // Keeps track of how far leaning has moved the character. The game undoes a lean along the way the
        // character faces by then, so the movement has to be added up instead of worked out afterwards.
        void vrTrackLean(dx::UObject* player)
        {
            const float lean = dx::deusexplayer::curLeanDist(player);
            vrLeanShift = vrLeanShift + vrLeanSide * (lean - vrLeanLast);
            vrLeanLast = lean;
        }

        // Leaning or tilting the head sideways makes the character lean, so that it can really look and
        // shoot around a corner. The game decides whether there is room.
        void vrLean(dx::UObject* player, float delta, bool playing)
        {
            vrTrackLean(player);
            const float lean = vrLeanLast;
            if (lean == 0) {
                vrLeanShift = vrLeanShift * std::exp(-delta / 0.15f);
            }
            // The game also makes a leaning character shorter. A head does not sink like that, so the view stays up.
            float rise = 0;
            if (lean == 0) {
                vrLeanEyes = dx::pawn::EyeHeight(player);
            } else if (!vrCrouch) {
                rise = std::clamp(vrLeanEyes - dx::pawn::EyeHeight(player) + std::fabs(lean) / 3.0f, 0.0f, 12.0f);
            }
            vrLeanRise += (rise - vrLeanRise) * (1.0f - std::exp(-delta / 0.05f));
            vrLeanSide = dx::rotationAxes({ 0, dx::actor::Rotation(player).yaw, 0 }).yAxis;
            const dx::Vector neck = vr::neckOf(vrHead);
            if (vrLeanStart || vrMove.x != 0 || vrMove.y != 0) {
                vrLeanRest = neck;
                vrLeanStart = false;
            }
            dx::UObject** carried = vrField<dx::UObject*>(player, "CarriedDecoration");
            if (!playing || vrMove.x != 0 || vrMove.y != 0 || (carried && *carried)) {
                return;
            }
            const vr::EyeCamera moved = vr::composeEye({}, vrViewYaw(player), { vrLeanRest, vrAnchor.yaw }, { .position = neck });
            const float sideways = moved.location.dot(vrLeanSide);
            const float target = vr::leanTarget(sideways, vr::headTilt(vrHead));
            if (target == 0) {
                return;
            }
            // Head movement already shows in the headset. Only what the character moves beyond that is new.
            const float share = lean * sideways > 0 ? std::fmin(1.0f, std::fabs(sideways / lean)) : 0.0f;
            vrLeanShare += (share - vrLeanShare) * (1.0f - std::exp(-delta / 0.1f));
            const float axis = std::clamp((target - lean) / (80.0f * delta), -1.0f, 1.0f);
            // Zero would let go of the lean.
            dx::playerpawn::aExtra0(player) = std::fabs(axis) < 0.0001f ? 0.0001f : axis;
        }

        void vrReload(dx::UObject* player)
        {
            dx::UObject* held = dx::deusexplayer::inHand(player);
            dx::UClass* gunClass = dx::objects::findClass("DeusEx.DeusExWeapon");
            if (held && !held->destroyed && held->cls && gunClass && held->cls->isChildOf(gunClass) && !dx::deusexweapon::bHandToHand(held)
                && dx::weapon::ReloadCount(held) > 0 && dx::deusexweapon::ClipCount(held) > 0) {
                vrCommand("ReloadWeapon");
            }
        }

        struct VrHold {
            bool pending = false;
            float time = 0;
        };

        enum class VrPress { None, Tap, Hold };

        // A tap is known when the button comes up, a hold once it has lasted.
        VrPress vrTapOrHold(VrHold& hold, size_t hand, uint32_t button, float delta, float seconds = 0.25f)
        {
            if (vrPressed(hand, button)) {
                hold = { true, 0 };
            }
            if (!hold.pending) {
                return VrPress::None;
            }
            hold.time += delta;
            if (!(vrHeld[hand] & button)) {
                hold.pending = false;
                return VrPress::Tap;
            }
            if (hold.time > seconds) {
                hold.pending = false;
                return VrPress::Hold;
            }
            return VrPress::None;
        }

        template <typename T>
        static T* vrField(dx::UObject* object, const char* name)
        {
            dx::UProperty* property = object && !object->destroyed && object->cls && object->data ? object->cls->findProperty(dx::Name(name)) : nullptr;
            return property ? reinterpret_cast<T*>(object->data + property->offset) : nullptr;
        }

        // Turns on the autosave of OpenDE's gamepad support, once. Whoever turns it off in the menu keeps it off.
        static void vrAutosaveOnFirstRun()
        {
            constexpr const char* section = "DXController.AutoSaveManager";
            constexpr const char* marker = "VROffered";
            dx::Ini& ini = dx::config::system();
            dx::UClass* autosave = dx::objects::findClass(section);
            if (!autosave || !autosave->defaultObject || ini.get(section, marker)) {
                return;
            }
            ini.set(section, "bEnabled", "True");
            ini.set(section, marker, "True");
            ini.save();
            dx::config::applyObjectConfig(autosave->defaultObject);
        }

        // Shows a line in the game's own message log.
        void vrTell(dx::UObject* player, const char* text)
        {
            SDL_Log("DeusExXR_VR: told: %s", text);
            dx::vm::Call message(player, dx::Name("ClientMessage"));
            if (message.valid()) {
                message.s(text).run();
            }
        }

        static bool vrHasQuickSave()
        {
            std::error_code ignored;
            return std::filesystem::is_regular_file(dx::savegame::slotDirectory(dx::savegame::QuickSaveIndex) / "SaveInfo.dxs", ignored);
        }

        // The game refuses to save during a radio message and does not say so.
        void vrQuickSave(dx::UObject* player)
        {
            const int32_t before = dx::deusexplayer::saveCount(player);
            const uint64_t start = SDL_GetTicks();
            vrCommand("QuickSave");
            if (dx::deusexplayer::saveCount(player) == before) {
                vrTell(player, "Cannot save right now. Try again in a moment.");
                return;
            }
            // A save replaces the old files, so none are left when it fails.
            vrTell(player, vrHasQuickSave() ? "Quick save done." : "The game could not be saved. Is the headset full?");
            SDL_Log("DeusExXR_VR: quick save took %d ms", static_cast<int>(SDL_GetTicks() - start));
        }

        // The game asks before it loads.
        void vrQuickLoad(dx::UObject* player)
        {
            if (vrHasQuickSave()) {
                vrCommand("QuickLoad");
            } else {
                vrTell(player, "There is no quick save yet.");
            }
        }

        // The item and augmentation wheels come with OpenDE's gamepad support.
        dx::UObject* vrRadial() const
        {
            dx::UObject** radial = vrField<dx::UObject*>(dx::extension::rootWindow(), "radial");
            return radial && *radial && !(*radial)->destroyed ? *radial : nullptr;
        }

        // Right grip: a tap reloads, holding it opens the item wheel.
        // Left grip: opens the augmentation wheel for as long as it is held.
        // Left trigger: switches the selected augmentation.
        void vrWheels(dx::UObject* player, float delta)
        {
            const VrPress items = vrTapOrHold(vrGripHold, 1, vr::BUTTON_Grip, delta);
            if (vrWheelHand >= 0) {
                vrTurnWheel();
                return;
            }
            if (items == VrPress::Tap) {
                vrReload(player);
            } else if (items == VrPress::Hold) {
                vrOpenWheel(1);
            }
            if (vrPressed(0, vr::BUTTON_Trigger)) {
                vrCommand(("ActivateAugmentation " + std::to_string(vrAugSlot)).c_str());
            }
            if (vrPressed(0, vr::BUTTON_Grip) && vrWheelHand < 0) {
                vrOpenWheel(0);
            }
        }

        void vrOpenWheel(int hand)
        {
            dx::UObject* radial = vrRadial();
            if (!radial) {
                return;
            }
            constexpr int32_t itemWheel = 1;
            constexpr int32_t augWheel = 2;
            dx::vm::Call(radial, dx::Name("Open")).i(hand == 1 ? itemWheel : augWheel).run();
            vrWheelHand = hand;
            vrWheelAim = vrSteadyAims[static_cast<size_t>(hand)];
            SDL_Log("DeusExXR_VR: %s wheel opened", hand == 1 ? "item" : "augmentation");
        }

        // The hand that opened the wheel tilts towards an entry, or the right stick points at it.
        void vrTurnWheel()
        {
            dx::UObject* radial = vrRadial();
            const auto hand = static_cast<size_t>(vrWheelHand);
            const uint32_t* open = vrField<uint32_t>(radial, "bOpen");
            if (!open || !*open) {
                vrWheelHand = -1;
                return;
            }
            const vr::HandState& state = vrHands[hand];
            dx::Vector push { vrHands[1].stickX, vrHands[1].stickY, 0 };
            if (push.size2D() < 0.5f) {
                push = {};
                if (state.tracked) {
                    // Sideways and up relative to the way the hand pointed when the wheel opened, without its roll.
                    const dx::Vector from = -vrWheelAim.back;
                    const dx::Vector to = -vrSteadyAims[hand].back;
                    const dx::Vector angle {
                        std::remainder(std::atan2(to.x, -to.z) - std::atan2(from.x, -from.z), 2 * dx::Pi),
                        std::asin(std::clamp(to.y, -1.0f, 1.0f)) - std::asin(std::clamp(from.y, -1.0f, 1.0f)), 0
                    };
                    if (angle.size2D() > VrWheelTilt) {
                        push = angle * (1.0f / angle.size2D());
                    }
                }
            }
            dx::vm::Call(radial, dx::Name("UpdateStick")).f(push.x * 1000.0f).f(push.y * 1000.0f).run();
            if (vrHeld[hand] & vr::BUTTON_Grip) {
                return;
            }
            vrWheelHand = -1;
            const int32_t* slot = vrField<int32_t>(radial, "highlightedSlot");
            const int32_t chosen = slot ? *slot : -1;
            SDL_Log("DeusExXR_VR: wheel closed on %d", chosen);
            if (hand == 1) {
                dx::vm::Call(radial, dx::Name("Close")).b(chosen >= 0).run();
                return;
            }
            // Picking an augmentation only selects it for the left trigger. The wheel itself would switch it.
            dx::UObject** augs = vrField<dx::UObject*>(radial, "augSlots");
            dx::UObject* aug = augs && chosen >= 0 && chosen < 10 ? augs[chosen] : nullptr;
            dx::vm::Call(radial, dx::Name("Close")).b(false).run();
            if (aug && !aug->destroyed) {
                vrAugSlot = chosen;
            }
        }

        // A menu, a conversation or a cutscene ends any choice in progress.
        void vrDropWheel()
        {
            vrGripHold = {};
            vrStashHold = {};
            vrAmmoPending = false;
            vrPushDone = true;
            if (vrWheelHand >= 0) {
                vrWheelHand = -1;
                if (dx::UObject* radial = vrRadial()) {
                    dx::vm::Call(radial, dx::Name("Close")).b(false).run();
                }
            }
        }

        bool vrLocateEyes(std::array<vr::EyePose, 2>& eyes) const
        {
            if (!vrSession->locateEyes(eyes)) {
                return false;
            }
            if (vrTestLevel) {
                // As if worn by someone who looks straight ahead.
                const dx::Vector right { std::cos(vrAnchor.yaw), 0, -std::sin(vrAnchor.yaw) };
                for (size_t i = 0; i < 2; i++) {
                    eyes[i].position = vrAnchor.position + right * (i == 0 ? -0.032f : 0.032f);
                    eyes[i].right = right;
                    eyes[i].up = { 0, 1, 0 };
                    eyes[i].back = { std::sin(vrAnchor.yaw), 0, std::cos(vrAnchor.yaw) };
                }
            }
            if (vrTestSide != 0 || vrTestTilt != 0) {
                const dx::Vector side { std::cos(vrAnchor.yaw), 0, -std::sin(vrAnchor.yaw) };
                const float c = std::cos(vrTestTilt);
                const float s = std::sin(vrTestTilt);
                for (vr::EyePose& eye : eyes) {
                    eye.position = eye.position + side * vrTestSide;
                    const dx::Vector right = eye.right;
                    eye.right = right * c - eye.up * s;
                    eye.up = eye.up * c + right * s;
                }
            }
            if (vrTestTurn != 0) {
                const dx::Vector middle = (eyes[0].position + eyes[1].position) * 0.5f;
                const float c = std::cos(vrTestTurn);
                const float s = std::sin(vrTestTurn);
                auto turn = [&](const dx::Vector& v) {
                    return dx::Vector { c * v.x + s * v.z, v.y, -s * v.x + c * v.z };
                };
                for (vr::EyePose& eye : eyes) {
                    eye.position = middle + turn(eye.position - middle);
                    eye.right = turn(eye.right);
                    eye.up = turn(eye.up);
                    eye.back = turn(eye.back);
                }
            }
            return true;
        }

        // The game stands still while the player uses the headset's menu or another window, and goes on afterwards.
        void vrCheckFocus()
        {
            const bool focused = vrSession->focused();
            vrHadFocus = vrHadFocus || focused;
            const bool away = vrTestAway || (vrHadFocus && !focused);
            if (away == vrAway) {
                return;
            }
            vrAway = away;
            vrLookReady = false;
            vrLookTime = 0;
            SDL_Log("DeusExXR_VR: game %s", vrAway ? "paused, something else has the controllers" : "goes on");
            if (vrAway) {
                rumble.stopAll();
                dx::audio::suspend();
            } else if (!inBackground) {
                dx::audio::resume();
            }
        }

        // The game lets the aim of a drunk player wander in a circle, faster the more there is to sleep off. Here the hand
        // sets the aim, so the hand wanders, with all that it holds. The view stays with the head, or it would be sickening.
        void vrSwayHand(dx::UObject* player, float delta)
        {
            vrSteadyAims = { vrHands[0].aim, vrHands[1].aim };
            const float left = std::max(dx::deusexplayer::drugEffectTimer(player), 0.0f);
            const float wanted = std::min(left / 3.0f, 1.0f);
            vrSwayPart += std::clamp(wanted - vrSwayPart, -delta, delta);
            if (vrSwayPart <= 0) {
                vrSwayTurn = 0;
                return;
            }
            vrSwayTurn = std::fmod(vrSwayTurn + std::clamp(left / 10.0f, 0.5f, 3.0f) * delta, 2.0f * dx::Pi);
            // The game's 1024 of 65536 parts of a turn. A scope magnifies the sway, so it is less there.
            const float reach = vrSwayPart * dx::Pi / 32.0f * (vrScopeView(player) ? 0.35f : 1.0f);
            const float yaw = -std::cos(vrSwayTurn) * reach;
            const float pitch = std::sin(vrSwayTurn) * reach;
            vr::EyePose& aim = vrHands[1].aim;
            const dx::Vector right = aim.right * std::cos(yaw) + aim.back * std::sin(yaw);
            const dx::Vector back = aim.back * std::cos(yaw) - aim.right * std::sin(yaw);
            aim.right = right;
            aim.back = back * std::cos(pitch) - aim.up * std::sin(pitch);
            aim.up = aim.up * std::cos(pitch) + back * std::sin(pitch);
        }

        // Lets go of everything. The press that brings the player back must end before it can do anything here.
        void vrLetGo()
        {
            vrLoadHold = {};
            vrSaveHold = {};
            vrDropWheel();
            vrMouse(dx::IK_LeftMouse, vrFireHeld, false, vrGui);
            vrMouse(dx::IK_RightMouse, vrUseHeld, false, vrGui);
            vrHeld = {};
            vrWasHeld = {};
            vrIgnored.fill(~0u);
            vrMove = {};
            vrAimed = false;
        }

        // An open window keeps the controllers, and the headset's own menu offers no way back to the game.
        // The head is all the game still sees, so looking up at the sign for a moment brings the player back.
        void vrLookToReturn(float delta)
        {
            const float up = std::asin(std::clamp(-vrHead.back.y, -1.0f, 1.0f)) + vrTestLookUp;
            if (up < VrSignHeight - 0.17f) {
                // Someone who leans back must look down first, or the game would never stay paused.
                vrLookReady = true;
                vrLookTime = 0;
                return;
            }
            if (!vrLookReady) {
                return;
            }
            vrLookTime += delta;
            if (vrLookTime < VrLookSeconds) {
                return;
            }
            vrLookReady = false;
            vrLookTime = 0;
            vrTestAway = false;
            vrTestLookUp = 0;
            SDL_Log("DeusExXR_VR: looked up to return");
#ifdef __ANDROID__
            callOpenDEActivityVoidMethod("returnToGame");
#endif
        }

        // The sign above the player that says how to get back.
        void drawVrReturnSign()
        {
            constexpr int width = 440;
            constexpr int height = 120;
            renderer->beginSheet(vr::Session::SheetWidth, vr::Session::SheetHeight);
            dx::Canvas2D& canvas = renderer->canvas();
            canvas.drawRect(0, 0, width, height, { 0, 0, 0, 0.8f }, dx::BlendStyle::Normal);
            auto* font = dx::cast<dx::UFont>(dx::objects::loadObject("DeusExUI.FontMenuExtraLarge", dx::objects::findClass("Engine.Font")));
            const auto line = [&](const char* text, float y) {
                dx::drawText(canvas, font, text, (static_cast<float>(width) - dx::textWidth(font, text, 1)) / 2, y, { 1, 1, 1, 1 }, dx::BlendStyle::Normal, 1);
            };
            line("Game paused", 18);
            line("Look up here to return", 50);
            const float done = std::min(vrLookTime / VrLookSeconds, 1.0f);
            canvas.drawRect(40, 92, width - 80, 8, { 0.25f, 0.25f, 0.25f, 1 }, dx::BlendStyle::Normal);
            canvas.drawRect(40, 92, (width - 80) * done, 8, { 0.35f, 0.75f, 1, 1 }, dx::BlendStyle::Normal);
            renderer->endSheet();
            saveVrShot(".hud.bmp");
            vrSession->endSheet();

            // It turns with the player but keeps its height, so looking up finds it from anywhere.
            vr::Panel panel;
            panel.sheetWidth = width;
            panel.sheetHeight = height;
            panel.width = 1.1f;
            panel.height = panel.width * height / width;
            panel.followsHead = false;
            panel.yaw = std::atan2(vrHead.back.x, vrHead.back.z);
            const float level = VrPanelDistance * std::cos(VrSignHeight);
            panel.position = vrHead.position + dx::Vector { -std::sin(panel.yaw) * level, VrPanelDistance * std::sin(VrSignHeight), -std::cos(panel.yaw) * level };
            vrSession->showPanel(panel);
        }

        void pollVrInput(float delta)
        {
            lastInputWasGamepad = true;
            dx::extension::setTouchInputActive(false);
            std::array<vr::EyePose, 2> eyes;
            if (vrLocateEyes(eyes)) {
                vrHead = eyes[0];
                vrHead.position = (eyes[0].position + eyes[1].position) * 0.5f;
                if (vrSession->takeRecenter() || vrStartFacing) {
                    vrAnchor.recenter(vrHead.position, vrHead.back);
                    vrStartFacing = false;
                    vrMenuPlaced = false;
                    vrShot = {};
                    vrLeanStart = true;
                    SDL_Log("DeusExXR_VR: recentred");
                }
            }
            vrSession->readHands(vrHands);
            applyVrTestInput();
            if (vrAway) {
                vrLetGo();
                if (!pcVr) {
                    vrLookToReturn(delta);
                }
                return;
            }

            dx::UObject* player = vrPlayer();
            if (player != vrLastPlayer) {
                vrLastPlayer = player;
                vrBodyYaw = player ? static_cast<float>(dx::pawn::ViewRotation(player).yaw) : 0.0f;
                vrCrouch = false;
                vrWalk = false;
                vrStartFacing = true;
                vrAimed = false;
                vrLeanShift = {};
                vrLeanLast = player ? dx::deusexplayer::curLeanDist(player) : 0.0f;
                vrLeanShare = 0;
                vrLeanRise = 0;
            }
            // Teleporters and scripts turn the character. The view then turns by the same amount.
            if (player && vrAimed) {
                const auto turned = static_cast<int16_t>(dx::pawn::ViewRotation(player).yaw - vrAimYaw);
                if (std::abs(static_cast<int>(turned)) > 4096) {
                    vrBodyYaw += static_cast<float>(turned);
                }
            }
            vrAimed = false;

            // The player's own head does the moving.
            if (player) {
                dx::playerpawn::Bob(player) = 0;
            }

            const bool gui = dx::extension::isPointerNeeded();
            const std::array<uint32_t, 2> raw { vrHands[0].buttons, vrHands[1].buttons };
            if (gui != vrGui) {
                // A press that opened or closed a window must end before it can do anything else.
                vrMouse(dx::IK_LeftMouse, vrFireHeld, false, vrGui);
                vrMouse(dx::IK_RightMouse, vrUseHeld, false, vrGui);
                vrIgnored = raw;
                vrGui = gui;
                vrMenuPlaced = false;
            }
            for (size_t i = 0; i < 2; i++) {
                vrIgnored[i] &= raw[i];
                vrWasHeld[i] = vrHeld[i];
                vrHeld[i] = raw[i] & ~vrIgnored[i];
            }
            vrMove = {};
            const bool playing = !gui && vrPlaying(player);
            if (gui) {
                vrFollowTextField();
                vrMenuInput(delta);
            } else if (playing) {
                vrSwayHand(player, delta);
                vrPlayInput(player, delta);
            } else {
                vrSceneInput(player);
            }
            if (!gui) {
                vrTextField = nullptr;
            }
            if (!playing) {
                vrLoadHold = {};
                vrSaveHold = {};
                vrDropWheel();
                vrMouse(dx::IK_RightMouse, vrUseHeld, gui && (vrHeld[1] & vr::BUTTON_Grip), gui);
            }
        }

        // The on-screen keyboard comes with OpenDE's gamepad support. A headset does not show Android's own.
        static dx::UObject* vrKeyboard()
        {
            dx::UObject** keyboard = vrField<dx::UObject*>(dx::extension::rootWindow(), "keyboard");
            return keyboard && *keyboard && !(*keyboard)->destroyed ? *keyboard : nullptr;
        }

        static bool vrTyping()
        {
            const uint32_t* open = vrField<uint32_t>(vrKeyboard(), "bOpen");
            return open && *open;
        }

        // The keyboard has capitals only. This gives it small letters too, with "^" as the shift key.
        void vrSetCapitals(dx::UObject* keyboard, bool capitals)
        {
            static constexpr std::array<const char*, 4> large = { "1234567890", "QWERTYUIOP", "ASDFGHJKL#", "ZXCVBNM,'^" };
            static constexpr std::array<const char*, 4> small = { "1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._^" };
            std::string* rows = vrField<std::string>(keyboard, "kbRows");
            for (size_t i = 0; rows && i < large.size(); i++) {
                rows[i] = capitals ? large[i] : small[i];
            }
            vrCapitals = capitals;
        }

        void vrOpenKeyboard(dx::UObject* field)
        {
            dx::UObject* keyboard = vrKeyboard();
            if (!keyboard) {
                return;
            }
            const std::string* allowed = vrField<std::string>(field, "filterString");
            // Opening moves the cursor to the end. Typing should replace what the field has selected, such as a suggested name.
            const std::array<int32_t*, 3> places { vrField<int32_t>(field, "selectStart"), vrField<int32_t>(field, "selectEnd"), vrField<int32_t>(field, "insertPos") };
            std::array<int32_t, 3> kept {};
            for (size_t i = 0; i < places.size(); i++) {
                kept[i] = places[i] ? *places[i] : 0;
            }
            dx::vm::Call(keyboard, dx::Name("Open")).obj(field).obj(field).s("ENTER TEXT").s(allowed ? *allowed : std::string()).run();
            for (size_t i = 0; i < places.size(); i++) {
                if (places[i]) {
                    *places[i] = kept[i];
                }
            }
            // A solid background, since the screen behind it would show through and make the keys hard to read.
            if (uint8_t* style = vrField<uint8_t>(keyboard, "backgroundDrawStyle")) {
                constexpr uint8_t styleNormal = 1;
                *style = styleNormal;
            }
            // A new text starts with a capital.
            vrFirstLetter = std::abs(kept[1] - kept[0]) >= vrTextLength(field);
            vrSetCapitals(keyboard, vrFirstLetter);
            vrEraseWait = -1;
            SDL_Log("DeusExXR_VR: keyboard opened for %s", field->cls ? field->cls->name.str().c_str() : "?");
        }

        static int32_t vrTextLength(dx::UObject* field)
        {
            dx::vm::Call length(field, dx::Name("GetTextLength"));
            if (!length.valid()) {
                return 0;
            }
            length.run();
            return *reinterpret_cast<int32_t*>(length.returnValue());
        }

        void vrCloseKeyboard()
        {
            dx::vm::Call(dx::extension::rootWindow(), dx::Name("CloseGamepadKeyboard")).run();
            SDL_Log("DeusExXR_VR: keyboard closed");
        }

        // As on a phone, the keyboard opens when a text field gets the focus and closes when the field loses it.
        void vrFollowTextField()
        {
            dx::UObject* field = dx::extension::focusedEdit();
            if (field == vrTextField) {
                return;
            }
            vrTextField = field;
            if (vrTyping()) {
                vrCloseKeyboard();
            }
            if (field) {
                vrOpenKeyboard(field);
            }
        }

        // Point at a key and pull a trigger. The buttons do what the keyboard's own hints say: A picks, X erases, B closes.
        void vrType(float delta)
        {
            vrMouse(dx::IK_LeftMouse, vrFireHeld, false, true);
            dx::UObject* keyboard = vrKeyboard();
            float x = 0;
            float y = 0;
            float width = 0;
            float height = 0;
            int32_t* focusRow = vrField<int32_t>(keyboard, "focusRow");
            int32_t* focusCol = vrField<int32_t>(keyboard, "focusCol");
            if (!focusRow || !focusCol || !dx::extension::cursorInWindow(keyboard, x, y, width, height)) {
                return;
            }
            // The layout of OnScreenKeyboardWindow, which is centred in its window.
            constexpr float panelWidth = 332;
            constexpr float panelHeight = 252;
            constexpr float keysLeft = 18;
            constexpr float keysTop = 76;
            constexpr float columnStep = 30;
            constexpr float rowStep = 26;
            constexpr float wideKey = 130;
            constexpr int32_t lastRow = 4;
            x -= (width - panelWidth) / 2;
            y -= (height - panelHeight) / 2;
            const bool onPanel = x >= 0 && x < panelWidth && y >= 0 && y < panelHeight;
            const float keysX = x - keysLeft;
            const float keysY = y - keysTop;
            constexpr float keysWidth = panelWidth - 2 * keysLeft;
            int32_t row = -1;
            int32_t column = -1;
            // The gaps between the keys belong to the key before them, so that no pull is lost.
            if (keysX >= 0 && keysX < keysWidth && keysY >= 0 && keysY < rowStep * (lastRow + 1)) {
                row = static_cast<int32_t>(keysY / rowStep);
                if (row < lastRow) {
                    column = std::min(static_cast<int32_t>(keysX / columnStep), 9);
                } else if (keysX < wideKey) {
                    column = 0;
                } else if (keysX >= keysWidth - wideKey) {
                    column = 1;
                } else {
                    row = -1;
                }
            }
            *focusRow = row;
            *focusCol = column;

            const bool pull = vrPressed(vrPointerHand, vr::BUTTON_Trigger);
            const bool pick = pull || vrPressed(1, vr::BUTTON_Lower);
            const bool pickHeld = (vrHeld[vrPointerHand] & vr::BUTTON_Trigger) || (vrHeld[1] & vr::BUTTON_Lower);
            const bool close = vrPressed(1, vr::BUTTON_Upper) || vrPressed(0, vr::BUTTON_Upper) || vrPressed(0, vr::BUTTON_Menu)
                || vrPressed(0, vr::BUTTON_Grip) || (pull && !onPanel);
            if (close) {
                vrCloseKeyboard();
                return;
            }
            const bool onErase = row == lastRow && column == 1;
            if (vrPressed(0, vr::BUTTON_Lower) || (pick && onErase)) {
                dx::vm::Call(keyboard, dx::Name("DoBackspace")).run();
                vrEraseWait = 0.45f;
                return;
            }
            // Erases on while the button is held.
            if (vrEraseWait >= 0 && ((vrHeld[0] & vr::BUTTON_Lower) || (pickHeld && onErase))) {
                vrEraseWait -= delta;
                if (vrEraseWait < 0) {
                    dx::vm::Call(keyboard, dx::Name("DoBackspace")).run();
                    vrEraseWait = 0.08f;
                }
                return;
            }
            vrEraseWait = -1;
            if (!pick || row < 0) {
                return;
            }
            const std::string* rows = vrField<std::string>(keyboard, "kbRows");
            const char key = row < lastRow && rows ? rows[row][static_cast<size_t>(column)] : ' ';
            if (key == '^') {
                vrFirstLetter = false;
                vrSetCapitals(keyboard, !vrCapitals);
                return;
            }
            dx::vm::Call(keyboard, dx::Name("ActivateFocusedKey")).run();
            if (vrFirstLetter && std::isalpha(static_cast<unsigned char>(key))) {
                vrFirstLetter = false;
                vrSetCapitals(keyboard, false);
            }
        }

        void vrMenuInput(float delta)
        {
            if (!vrMenuPlaced || vrMenuIsAnswers != dx::extension::isChoosingAnswer()) {
                vrPlaceMenu();
                vrMenuPlaced = true;
            }
            // Either trigger picks, and the hand that pulled last does the pointing.
            for (size_t i = 0; i < 2; i++) {
                if (vrPressed(i, vr::BUTTON_Trigger)) {
                    vrPointerHand = i;
                }
            }
            const vr::HandState& hand = vrHands[vrPointerHand];
            const bool onTracker = vrPointAtTracker(vrPlayer(), hand);
            // The tracker shows a cursor of its own.
            dx::extension::setCursorHidden(onTracker);
            if (hand.tracked && !onTracker) {
                const vr::PanelHit hit = vr::pointAtPanel(hand.aim.position, -hand.aim.back, vrMenuPosition, vrMenuYaw,
                    vrMenuIsAnswers ? VrHudWidth : VrPanelWidth, vrMenuIsAnswers ? VrHudHeight : VrPanelHeight);
                if (hit.hit) {
                    dx::extension::mouseMove(hit.u * static_cast<float>(vr::Session::SheetWidth), hit.v * static_cast<float>(vr::Session::SheetHeight));
                }
            }
            if (vrTyping()) {
                vrType(delta);
                return;
            }
            vrMouse(dx::IK_LeftMouse, vrFireHeld, !onTracker && (vrHeld[vrPointerHand] & vr::BUTTON_Trigger) != 0, true);
            // A click on the field that already has the focus brings its keyboard back.
            if (vrTextField && vrPressed(vrPointerHand, vr::BUTTON_Trigger) && dx::extension::focusedEdit() == vrTextField) {
                float x = 0;
                float y = 0;
                float width = 0;
                float height = 0;
                if (dx::extension::cursorInWindow(vrTextField, x, y, width, height) && x >= 0 && y >= 0 && x < width && y < height) {
                    vrOpenKeyboard(vrTextField);
                }
            }
            const bool closing = vrPressed(0, vr::BUTTON_Menu) || vrPressed(0, vr::BUTTON_Lower) || vrPressed(0, vr::BUTTON_Upper)
                || vrPressed(0, vr::BUTTON_Grip) || vrPressed(1, vr::BUTTON_Upper);
            if (closing) {
                vrTapKey(dx::IK_Escape);
            }
            // The right stick scrolls lists.
            const float push = vrHands[1].stickY;
            vrScrollWait -= delta;
            if (std::fabs(push) < 0.5f) {
                vrScrollWait = 0;
            } else if (vrScrollWait <= 0) {
                vrScrollWait = 0.12f;
                const uint8_t wheel = push > 0 ? dx::IK_MouseWheelUp : dx::IK_MouseWheelDown;
                dx::extension::mouseButton(wheel, true);
                dx::extension::mouseButton(wheel, false);
            }
        }

        // Title sequence, cutscenes and conversations without choices.
        void vrSceneInput(dx::UObject* player)
        {
            if (vrPressed(0, vr::BUTTON_Menu) || vrPressed(0, vr::BUTTON_Lower)) {
                vrTapKey(dx::IK_Escape);
                return;
            }
            // The game's own prompts name B for cutscenes and A for conversations, so both work in both.
            const bool next = vrPressed(1, vr::BUTTON_Trigger) || vrPressed(0, vr::BUTTON_Trigger) || vrPressed(1, vr::BUTTON_Lower)
                || vrPressed(1, vr::BUTTON_Upper);
            if (!next) {
                vrMouse(dx::IK_LeftMouse, vrFireHeld, false, false);
                return;
            }
            // Answers may follow, so the same hand is ready to point at them.
            if (vrPressed(0, vr::BUTTON_Trigger) || vrPressed(1, vr::BUTTON_Trigger)) {
                vrPointerHand = vrPressed(1, vr::BUTTON_Trigger) ? 1 : 0;
            }
            // The intro and the endings can only be skipped as a whole.
            const bool talking = player && dx::deusexplayer::ConPlay(player) && dx::vm::stateName(player) != dx::Name("Paralyzed")
                && dx::vm::stateName(player) != dx::Name("Interpolating");
            const bool dead = player && dx::pawn::Health(player) <= 0;
            if (talking) {
                vrTapKey(dx::IK_Enter);
            } else if (dead) {
                vrMouse(dx::IK_LeftMouse, vrFireHeld, true, false);
            } else {
                vrTapKey(dx::IK_Escape);
            }
        }

        // The trigger also sets off the spy drone, which leaves the hands empty.
        static bool vrHandsEmpty(dx::UObject* player)
        {
            return !dx::deusexplayer::inHand(player) && !dx::deusexplayer::inHandPending(player) && !dx::pawn::Weapon(player)
                && !dx::pawn::carriedDecoration(player) && !dx::deusexplayer::bSpyDroneActive(player);
        }

        void vrPlayInput(dx::UObject* player, float delta)
        {
            vrMenuPlaced = false;
            const vr::HandState& left = vrHands[0];
            const vr::HandState& right = vrHands[1];
            vrMove = vr::shapeMoveStick(left.stickX, left.stickY);
            // The view and the hands turn together with the body.
            const int push = vr::verticalPush(right.stickX, right.stickY);
            if (vrWheelHand < 0 && push == 0) {
                vrBodyYaw += vr::smoothTurn(right.stickX, delta, VrTurnSpeed);
            }
            vrAim(player);

            vrWheels(player, delta);
            if (vrWheelHand >= 0) {
                // The game stands still, so nothing may pile up and happen when it goes on.
                vrMove = {};
                vrLoadHold = {};
                vrSaveHold = {};
                vrStashHold = {};
                vrAmmoPending = false;
                vrPushDone = true;
                vrPushTime = 0;
                vrMouse(dx::IK_LeftMouse, vrFireHeld, false, false);
                vrMouse(dx::IK_RightMouse, vrUseHeld, false, false);
                return;
            }
            // With empty hands the trigger is a second use button. A pull keeps its meaning until it ends, so
            // that picking up a gun does not fire it.
            if (vrPressed(1, vr::BUTTON_Trigger)) {
                vrTriggerUses = vrHandsEmpty(player);
                // A carried object is thrown, and the rest of the pull does nothing.
                vrTriggerThrows = dx::pawn::carriedDecoration(player) && !dx::deusexplayer::bSpyDroneActive(player);
                if (vrTriggerThrows) {
                    dropHeld(false);
                }
            }
            const bool pulled = (vrHeld[1] & vr::BUTTON_Trigger) != 0 && !vrTriggerThrows;
            vrMouse(dx::IK_LeftMouse, vrFireHeld, pulled && !vrTriggerUses, false);
            // Use acts on what is highlighted, or sets down what is carried. With nothing there, holding the button puts the
            // held item away, and a tap that just missed something does nothing. What a press means is settled when it starts.
            if (vrPressed(1, vr::BUTTON_Lower)) {
                dx::UObject** lit = vrField<dx::UObject*>(player, "FrobTarget");
                dx::UObject* item = dx::deusexplayer::inHand(player);
                dx::UClass* body = dx::objects::findClass("DeusEx.POVCorpse");
                dx::UObject* target = lit && *lit && !(*lit)->destroyed ? *lit : nullptr;
                dx::UObject* box = dx::pawn::carriedDecoration(player);
                dx::UObject* carried = box ? box : (body && item && item->isA(body) ? item : nullptr);
                // Another box cannot be used while carrying one.
                dx::UClass* decoration = dx::objects::findClass("Engine.Decoration");
                const uint32_t* pushable = vrField<uint32_t>(target, "bPushable");
                const bool another = target && decoration && target->isA(decoration) && pushable && *pushable;
                vrStashes = item && !target && !carried;
                vrSetsDown = carried && (!target || another);
                if (vrSetsDown) {
                    // Like the stick held down. The game's own use button would throw it.
                    const std::string name = carried->cls->name.str();
                    dropHeld(true);
                    SDL_Log("DeusExXR_VR: set down %s, let go %d, speed %.0f", name.c_str(), dx::pawn::carriedDecoration(player) != carried ? 1 : 0,
                        carried->destroyed || !carried->data ? 0.0 : static_cast<double>(std::sqrt(dx::actor::Velocity(carried).sizeSquared())));
                }
            }
            if (vrTapOrHold(vrStashHold, 1, vr::BUTTON_Lower, delta, 0.35f) == VrPress::Hold && vrStashes) {
                dx::vm::Call(player, dx::Name("PutInHand")).obj(nullptr).run();
            }
            vrMouse(dx::IK_RightMouse, vrUseHeld, ((vrHeld[1] & vr::BUTTON_Lower) != 0 && !vrStashes && !vrSetsDown) || (pulled && vrTriggerUses), false);
            if (vrPressed(1, vr::BUTTON_Upper)) {
                vrCommand("Jump");
            }
            vrDropOrThrow(player, push, delta);
            // Stick click: a tap changes ammunition, holding it switches the laser sight.
            if (vrPressed(1, vr::BUTTON_Stick)) {
                vrAmmoTime = 0;
                vrAmmoPending = true;
            }
            if (vrAmmoPending) {
                vrAmmoTime += delta;
                if (!(vrHeld[1] & vr::BUTTON_Stick)) {
                    vrAmmoPending = false;
                    vrCommand("SwitchAmmo");
                } else if (vrAmmoTime > 0.35f) {
                    vrAmmoPending = false;
                    vrCommand("ToggleLaser");
                }
            }
            if (vrPressed(0, vr::BUTTON_Stick)) {
                vrCrouch = !vrCrouch;
                dx::deusexplayer::bCrouchOn(player) = vrCrouch ? 1u : 0u;
                dx::deusexplayer::bWasCrouchOn(player) = vrCrouch ? 1u : 0u;
            }
            if (vrPressed(0, vr::BUTTON_ThumbRest)) {
                if (viewportTime - vrRestTime < 0.4) {
                    vrWalk = !vrWalk;
                    vrRestTime = -1;
                } else {
                    vrRestTime = viewportTime;
                }
            }
            if (vrPressed(1, vr::BUTTON_ThumbRest)) {
                if (viewportTime - vrScopeTime < 0.4) {
                    vrToggleScope(player);
                    vrScopeTime = -1;
                } else {
                    vrScopeTime = viewportTime;
                }
            }
            // X and Y: a tap opens a window, holding them loads and saves.
            const bool menu = vrPressed(0, vr::BUTTON_Menu);
            // SteamVR keeps the menu button for itself, so on a PC both buttons together do the same.
            constexpr uint32_t both = vr::BUTTON_Lower | vr::BUTTON_Upper;
            if (pcVr && (vrHeld[0] & both) == both && (vrPressed(0, vr::BUTTON_Lower) || vrPressed(0, vr::BUTTON_Upper))) {
                vrLoadHold = {};
                vrSaveHold = {};
                vrTapKey(dx::IK_Escape);
                return;
            }
            const VrPress lower = vrTapOrHold(vrLoadHold, 0, vr::BUTTON_Lower, delta, VrSaveSeconds);
            const VrPress upper = vrTapOrHold(vrSaveHold, 0, vr::BUTTON_Upper, delta, VrSaveSeconds);
            if (menu) {
                vrTapKey(dx::IK_Escape);
            } else if (lower == VrPress::Tap) {
                vrCommand("ShowInventoryWindow");
            } else if (upper == VrPress::Tap) {
                vrCommand("ShowGoalsWindow");
            } else if (lower == VrPress::Hold) {
                vrQuickLoad(player);
            } else if (upper == VrPress::Hold) {
                vrQuickSave(player);
            }
        }

        // Runs after the game has read its own keys, right before it moves the player.
        void applyVrMovement(dx::UObject* player, float delta)
        {
            if (!vrSession || delta <= 0 || player != vrPlayer()) {
                return;
            }
            const bool playing = vrPlaying(player);
            vrLean(player, delta, playing);
            if (playing && vrCrouch) {
                dx::pawn::bDuck(player) = 1;
                vrDuckSet = true;
            } else if (vrDuckSet) {
                dx::pawn::bDuck(player) = 0;
                vrDuckSet = false;
            }
            if (playing && vrWalk) {
                dx::pawn::bRun(player) = 1;
                vrWalkSet = true;
            } else if (vrWalkSet) {
                dx::pawn::bRun(player) = 0;
                vrWalkSet = false;
            }
            if (!playing || (vrMove.x == 0.0f && vrMove.y == 0.0f)) {
                return;
            }
            // The stick follows where the head looks. The game moves the character along its own heading.
            const dx::Vector look = vr::composeEye({}, vrViewYaw(player), vrAnchor, vrHead).axes.xAxis;
            const float level = look.size2D();
            const float lookYaw = level > 0.01f ? std::atan2(look.y, look.x) : dx::unrToRad(vrViewYaw(player));
            const float turn = lookYaw - dx::unrToRad(dx::actor::Rotation(player).yaw);
            constexpr float FullSpeed = 6000.0f;
            dx::playerpawn::aBaseY(player) += (vrMove.y * std::cos(turn) - vrMove.x * std::sin(turn)) * FullSpeed;
            dx::playerpawn::aStrafe(player) += (vrMove.y * std::sin(turn) + vrMove.x * std::cos(turn)) * FullSpeed;
        }

        // Stands in for the controllers in tests: "vrhand 1 x y z yaw pitch" in metres and degrees from
        // the recentred head, "vrstick 1 x y", "vrhold 1 mask" and "vrtest off".
        // "vrgive WeaponRifle" puts such an item in the player's hands, and "vrheld" writes its state and the lean to the log.
        // "vraug AugCloak" switches an augmentation on or off.
        // "vrlaser" gives the held gun a laser and switches it on.
        // "vrkit" lays one of everything on the floor, "vrkit x y z yaw" goes to that place first. "vropen tag" opens the doors
        // with that tag. Both are meant for the map 00_TrainingCombat.
        // "vrcarry" picks up the nearest object that can be carried, with empty hands.
        // "vrlook UNATCOTroop" points the right hand at the nearest such character or item.
        // "vrlean 0.2 15" moves the head right by that many metres and tilts it right by that many degrees.
        // "vrhead 60" turns the head left by that many degrees. "vrtalk PaulDenton" moves next to the nearest such character and starts a conversation.
        // "vrradio DL_StartGame" plays that radio message.
        bool vrTestCommand(const std::string& verb, const std::string& rest)
        {
            if (verb == "vrtalk") {
                dx::UObject* player = vrPlayer();
                dx::UObject* nearest = nullptr;
                for (dx::UObject* actor : world->actors) {
                    if (player && actor && !actor->destroyed && actor->data && dx::isPawn(actor) && (actor->cls->name == dx::Name(rest) || dx::iequals(dx::actor::BindName(actor), rest))
                        && (!nearest || (dx::actor::Location(actor) - dx::actor::Location(player)).sizeSquared() < (dx::actor::Location(nearest) - dx::actor::Location(player)).sizeSquared())) {
                        nearest = actor;
                    }
                }
                if (nearest) {
                    const dx::Vector facing = dx::rotationVector({ 0, dx::actor::Rotation(nearest).yaw, 0 });
                    world->farMoveActor(player, dx::actor::Location(nearest) + facing * 64.0f, false, false);
                    constexpr uint8_t frobbed = 1;
                    dx::vm::Call(player, dx::Name("StartConversation")).obj(nearest).byte(frobbed).run();
                }
                return nearest != nullptr;
            }
            if (verb == "vrtracker") {
                game::vrgraphics::setTracker(rest != "0");
                return true;
            }
            // "vrtracklog" writes the tracker's page to the log, and "vrgoto SkillAwardTrigger3" moves the player to that place.
            if (verb == "vrtracklog") {
                if (dx::UObject* hero = vrPlayer()) {
                    const game::vrtracker::Page page = vrCompletion.page(dx::actor::Location(hero), VrMetre);
                    std::string line = page.place + ", " + page.summary;
                    for (const game::vrtracker::Group& group : page.groups) {
                        line += ", " + group.name + " " + std::to_string(group.found) + "/" + std::to_string(group.total);
                    }
                    SDL_Log("DeusExXR_VR: tracker: %s; %s %s", line.c_str(), page.listed.c_str(), page.elsewhere.c_str());
                    for (const game::vrtracker::Entry& entry : page.entries) {
                        SDL_Log("DeusExXR_VR: entry: %s, %s %s%s", entry.name.c_str(), entry.worth.c_str(), entry.distance.c_str(), entry.tracked ? ", tracked" : "");
                    }
                    for (const game::vrtracker::Ray& ray : vrRays) {
                        const dx::Vector way = ray.end - dx::actor::Location(hero);
                        SDL_Log("DeusExXR_VR: ray %.0f m away, %.0f degrees left of ahead", static_cast<double>(way.size() / VrMetre), static_cast<double>((dx::unrToRad(vrViewYaw(hero)) - std::atan2(way.y, way.x)) * 180.0f / dx::Pi));
                    }
                }
                return true;
            }
            // "vrcheck" compares the level with the tracker's table, also without a headset.
            if (verb == "vrcheck") {
                if (dx::UObject* hero = vrPlayer()) {
                    vrCompletion.forget();
                    vrCompletion.update(*world, hero, VrMetre);
                    SDL_Log("DeusExXR_VR: check %s", vrCompletion.check().c_str());
                }
                return true;
            }
            // "vrnotice 0.0.9 .apk" looks for something newer than that version.
            if (verb == "vrnotice") {
                const size_t gap = rest.find(' ');
                game::vrupdate::start(rest.substr(0, gap), gap == std::string::npos ? std::string() : rest.substr(gap + 1));
                return true;
            }
            if (verb == "vrgoto") {
                dx::UObject* hero = vrPlayer();
                for (dx::UObject* actor : world->actors) {
                    if (hero && actor && !actor->destroyed && actor->data && actor->name == dx::Name(rest)) {
                        world->farMoveActor(hero, dx::actor::Location(actor), false, true);
                        dx::beginTouch(hero, actor);
                        return true;
                    }
                }
                return false;
            }
            // "vrtravel 01_NYC_UNATCOHQ" leaves for another level as the game's own exits do.
            if (verb == "vrtravel") {
                dx::UObject* hero = vrPlayer();
                dx::UObject** flags = hero ? vrField<dx::UObject*>(hero, "FlagBase") : nullptr;
                if (!flags || !*flags || !world->gameInfo) {
                    return false;
                }
                dx::vm::Call(*flags, dx::Name("SetBool")).n(dx::Name("PlayerTraveling")).b(true).b(true).i(0).run();
                dx::vm::Call(world->gameInfo, dx::Name("SendPlayer")).obj(hero).s(rest).run();
                return true;
            }
            // "vrtake WeaponCrowbar0", or "vrtake WeaponCrowbar" for any, picks it up from anywhere.
            if (verb == "vrtake") {
                dx::UObject* hero = vrPlayer();
                for (dx::UObject* actor : world->actors) {
                    if (hero && actor && !actor->destroyed && actor->data && !dx::actor::Owner(actor) && (actor->name == dx::Name(rest) || actor->cls->name == dx::Name(rest))) {
                        world->farMoveActor(hero, dx::actor::Location(actor), false, true);
                        if (dx::UObject** target = reinterpret_cast<dx::UObject**>(hero->propertyAddress(dx::Name("FrobTarget"), 0))) {
                            *target = actor;
                        }
                        dx::vm::Call(hero, dx::Name("HandleItemPickup")).obj(actor).run();
                        return true;
                    }
                }
                return false;
            }
            // "vrkill Terrorist" kills the nearest such character and puts the player next to the place.
            if (verb == "vrkill") {
                dx::UObject* hero = vrPlayer();
                dx::UObject* nearest = nullptr;
                for (dx::UObject* actor : world->actors) {
                    if (hero && actor && !actor->destroyed && actor->data && actor->cls->name == dx::Name(rest)
                        && (!nearest || (dx::actor::Location(actor) - dx::actor::Location(hero)).sizeSquared() < (dx::actor::Location(nearest) - dx::actor::Location(hero)).sizeSquared())) {
                        nearest = actor;
                    }
                }
                if (nearest) {
                    const dx::Vector place = dx::actor::Location(nearest);
                    const dx::Rotator facing { 0, dx::actor::Rotation(nearest).yaw, 0 };
                    dx::vm::Call(nearest, dx::Name("TakeDamage")).i(200).obj(hero).v(place + dx::Vector { 0, 0, 40 }).v({}).n(dx::Name("Shot")).run();
                    world->farMoveActor(hero, place + dx::rotationVector(facing) * 70.0f, false, false);
                }
                return nearest != nullptr;
            }
            // "vrtrackpress 100 60" presses the tracker's page there.
            if (verb == "vrtrackpress") {
                float x = 0;
                float y = 0;
                if (dx::UObject* hero = vrPlayer(); hero && std::sscanf(rest.c_str(), "%f %f", &x, &y) == 2) {
                    vrSidePointer = { true, x, y };
                    vrPressTracker(hero, x, y);
                }
                return true;
            }
            if (verb == "vrradio") {
                if (dx::UObject* player = vrPlayer()) {
                    dx::vm::Call(player, dx::Name("StartDataLinkTransmission")).s(rest).run();
                    return true;
                }
                return false;
            }
            if (verb == "vrgive") {
                dx::UObject* player = vrPlayer();
                dx::UClass* wanted = dx::objects::findClass("DeusEx." + rest);
                dx::UObject* item = player && wanted ? world->spawn(wanted, player, {}, dx::actor::Location(player), {}, nullptr, true) : nullptr;
                if (item) {
                    dx::vm::Call(item, dx::Name("GiveTo")).obj(player).run();
                    dx::UClass* gun = dx::objects::findClass("Engine.Weapon");
                    if (gun && item->cls->isChildOf(gun)) {
                        dx::vm::Call(item, dx::Name("GiveAmmo")).obj(player).run();
                    }
                    dx::vm::Call(player, dx::Name("PutInHand")).obj(item).run();
                }
                return item != nullptr;
            }
            if (verb == "vropen") {
                int opened = 0;
                for (dx::UObject* actor : world->actors) {
                    uint32_t* locked = actor && !actor->destroyed && actor->data ? vrField<uint32_t>(actor, "bLocked") : nullptr;
                    if (locked && dx::actor::Tag(actor) == dx::Name(rest)) {
                        *locked = 0;
                        dx::vm::Call(actor, dx::Name("DoOpen")).run();
                        opened++;
                    }
                }
                SDL_Log("DeusExXR_VR: opened %d doors named %s", opened, rest.c_str());
                return opened > 0;
            }
            if (verb == "vrkit") {
                if (dx::UObject* player = vrPlayer()) {
                    dx::Vector place;
                    int yaw = 0;
                    if (std::sscanf(rest.c_str(), "%f %f %f %d", &place.x, &place.y, &place.z, &yaw) == 4) {
                        if (!world->farMoveActor(player, place, false, false)) {
                            SDL_Log("DeusExXR_VR: no room to stand there");
                            return false;
                        }
                        dx::actor::Rotation(player) = { 0, yaw, 0 };
                        dx::pawn::ViewRotation(player) = { 0, yaw, 0 };
                    }
                    vrLayOutKit(player);
                    return true;
                }
                return false;
            }
            // "vrstep 0.5" is a heavy footstep nearby, at half strength.
            if (verb == "vrstep") {
                if (dx::UObject* player = vrPlayer()) {
                    dx::vm::Call(player, dx::Name("JoltView")).f(static_cast<float>(std::atof(rest.c_str()))).run();
                    return true;
                }
                return false;
            }
            if (verb == "vraug") {
                dx::UObject* player = vrPlayer();
                dx::UObject* system = player ? dx::deusexplayer::AugmentationSystem(player) : nullptr;
                dx::UClass* wanted = dx::objects::findClass("DeusEx." + rest);
                if (!system || !wanted) {
                    return false;
                }
                dx::vm::Call found(system, dx::Name("FindAugmentation"));
                found.obj(wanted).run();
                dx::UObject* aug = found.returnValue() ? *reinterpret_cast<dx::UObject**>(found.returnValue()) : nullptr;
                const uint32_t* active = vrField<uint32_t>(aug, "bIsActive");
                // Two augmentations share a place in the body, and only one of them was given.
                uint32_t* owned = vrField<uint32_t>(aug, "bHasIt");
                int32_t* strength = vrField<int32_t>(aug, "CurrentLevel");
                if (owned && strength && !*owned) {
                    *owned = 1;
                    *strength = 3;
                }
                if (active) {
                    dx::vm::Call(aug, dx::Name(*active ? "Deactivate" : "Activate")).run();
                    SDL_Log("DeusExXR_VR: %s active %d, cloaked %d", rest.c_str(), *active ? 1 : 0, vrCloaked(player) ? 1 : 0);
                }
                return active != nullptr;
            }
            // "vrmods 1" puts a silencer, laser and scope on the gun in the hand, "vrtool 1" sets a lockpick or multitool to
            // work, "vruse" uses the item in the hand, "vrwater 1" floods the room, and "vrdrug 20" is twenty seconds of drink.
            if (verb == "vrmods" || verb == "vrtool" || verb == "vruse" || verb == "vrwater" || verb == "vrdrug") {
                dx::UObject* player = vrPlayer();
                dx::UObject* item = player ? dx::deusexplayer::inHand(player) : nullptr;
                const bool on = rest != "0";
                if (!player) {
                    return false;
                }
                if (verb == "vrdrug") {
                    dx::deusexplayer::drugEffectTimer(player) = static_cast<float>(std::atof(rest.c_str()));
                } else if (verb == "vrwater") {
                    dx::UObject* zone = reinterpret_cast<const dx::PointRegion*>(dx::pawn::HeadRegion(player))->zone;
                    if (zone) {
                        dx::zoneinfo::bWaterZone(zone) = on ? 1 : 0;
                    }
                } else if (!item) {
                    return false;
                } else if (verb == "vrtool") {
                    dx::vm::Call(item, dx::Name(on ? "PlayUseAnim" : "StopUseAnim")).run();
                } else if (verb == "vruse") {
                    dx::vm::Call(item, dx::Name("Activate")).run();
                } else {
                    for (const char* name : { "bHasSilencer", "bHasLaser", "bHasScope" }) {
                        const uint32_t* can = vrField<uint32_t>(item, name[4] == 'S' ? (name[5] == 'i' ? "bCanHaveSilencer" : "bCanHaveScope") : "bCanHaveLaser");
                        uint32_t* has = vrField<uint32_t>(item, name);
                        if (can && *can && has) {
                            *has = on ? 1 : 0;
                        }
                    }
                }
                return true;
            }
            if (verb == "vrenhance") {
                game::vrgraphics::setEnhancements(rest != "0");
                return true;
            }
            // "vrhit Shot 90 10" is a hit from the right, and "vrhealth 40" sets the player's health.
            if (verb == "vrhit" || verb == "vrhealth") {
                dx::UObject* player = vrPlayer();
                if (!player) {
                    return false;
                }
                if (verb == "vrhealth") {
                    const int health = std::atoi(rest.c_str());
                    for (const char* part : { "HealthHead", "HealthTorso", "HealthLegLeft", "HealthLegRight", "HealthArmLeft", "HealthArmRight" }) {
                        if (int32_t* value = vrField<int32_t>(player, part)) {
                            *value = health;
                        }
                    }
                    dx::vm::Call(player, dx::Name("GenerateTotalHealth")).run();
                    return true;
                }
                char type[32] = "Shot";
                float degrees = 0;
                int damage = 10;
                std::sscanf(rest.c_str(), "%31s %f %d", type, &degrees, &damage);
                const int32_t yaw = dx::actor::Rotation(player).yaw + static_cast<int32_t>(degrees * 65536.0f / 360.0f);
                const dx::Vector place = dx::actor::Location(player) + dx::rotationVector({ 0, yaw & 65535, 0 }) * 18.0f;
                dx::vm::Call(player, dx::Name("TakeDamage")).i(damage).obj(nullptr).v(place).v({}).n(dx::Name(type)).run();
                return true;
            }
            if (verb == "vrlaser") {
                dx::UObject* player = vrPlayer();
                dx::UObject* item = player ? dx::deusexplayer::inHand(player) : nullptr;
                uint32_t* laser = vrField<uint32_t>(item, "bHasLaser");
                if (laser) {
                    *laser = 1;
                    dx::vm::Call(item, dx::Name("LaserOn")).run();
                }
                return laser != nullptr;
            }
            if (verb == "vrheld") {
                dx::UObject* player = vrPlayer();
                if (player) {
                    const dx::Vector side = dx::rotationAxes({ 0, vrViewYaw(player), 0 }).yAxis;
                    const dx::Vector& stand = dx::actor::Location(player);
                    SDL_Log("DeusExXR_VR: spread %.3f, marks seen %d, colour %.1f %.1f %.1f", static_cast<double>(vrSpread(player)), vrMarkSeen ? 1 : 0,
                        static_cast<double>(vrMarkColour.r), static_cast<double>(vrMarkColour.g), static_cast<double>(vrMarkColour.b));
                    dx::UObject** lit = vrField<dx::UObject*>(player, "FrobTarget");
                    SDL_Log("DeusExXR_VR: highlighted %s, hands empty %d", lit && *lit ? (*lit)->cls->name.str().c_str() : "nothing", vrHandsEmpty(player) ? 1 : 0);
                    SDL_Log("DeusExXR_VR: lean %.1f, character at %.1f sideways and %.1f high, view at %.1f sideways and %.1f high",
                        static_cast<double>(dx::deusexplayer::curLeanDist(player)), static_cast<double>(stand.dot(side)), static_cast<double>(stand.z),
                        static_cast<double>(vrHeadCamera.location.dot(side)), static_cast<double>(vrHeadCamera.location.z));
                }
                dx::UObject* item = player ? dx::deusexplayer::inHand(player) : nullptr;
                const uint32_t* scope = vrField<uint32_t>(item, "bHasScope");
                const uint32_t* zoomed = vrField<uint32_t>(item, "bZoomed");
                const int32_t* fired = vrField<int32_t>(item, "ClipCount");
                const uint32_t* ready = vrField<uint32_t>(item, "bReadyToFire");
                if (item) {
                    const dx::Rotator& aim = dx::pawn::ViewRotation(player);
                    SDL_Log("DeusExXR_VR: level time %.2f, aim %.1f sideways and %.1f up", static_cast<double>(world->timeSeconds),
                        static_cast<double>(static_cast<int16_t>(aim.yaw - vrViewYaw(player))) * 360.0 / 65536.0, static_cast<double>(static_cast<int16_t>(aim.pitch)) * 360.0 / 65536.0);
                    SDL_Log("DeusExXR_VR: %d shots gone from the magazine, ready %d, is the weapon %d, firing key %d, playing %d", fired ? *fired : -1, ready && *ready,
                        dx::pawn::Weapon(player) == item ? 1 : 0, vrFireHeld ? 1 : 0, vrPlaying(player) ? 1 : 0);
                    SDL_Log("DeusExXR_VR: holding %s in state %s, scope %d, zoomed %d, view %.1f", item->cls->name.str().c_str(), dx::vm::stateName(item).c_str(),
                        scope && *scope, zoomed && *zoomed, static_cast<double>(dx::pawn::FovAngle(player)));
                }
                return item != nullptr;
            }
            // "vraway 1" acts as if another window had the controllers, "vraway 35" as if the player then looked up 35 degrees.
            if (verb == "vraway") {
                const float degrees = static_cast<float>(std::atof(rest.c_str()));
                vrTestAway = degrees != 0;
                vrTestLookUp = degrees > 1 ? degrees * dx::Pi / 180.0f : 0;
                return true;
            }
            // "vrlevel 1" looks straight ahead however the headset lies on the table.
            if (verb == "vrlevel") {
                vrTestLevel = rest != "0";
                return true;
            }
            if (verb == "vrhead") {
                vrTestTurn = std::strtof(rest.c_str(), nullptr) * dx::Pi / 180.0f;
                return true;
            }
            if (verb == "vrcarry") {
                dx::UObject* player = vrPlayer();
                dx::UClass* kind = dx::objects::findClass("DeusEx.DeusExDecoration");
                dx::UObject* nearest = nullptr;
                for (dx::UObject* actor : world->actors) {
                    if (!player || !kind || !actor || actor->destroyed || !actor->data || !actor->cls->isChildOf(kind) || dx::actor::Mass(actor) > 40.0f) {
                        continue;
                    }
                    const uint32_t* pushable = vrField<uint32_t>(actor, "bPushable");
                    if (pushable && *pushable
                        && (!nearest || (dx::actor::Location(actor) - dx::actor::Location(player)).sizeSquared() < (dx::actor::Location(nearest) - dx::actor::Location(player)).sizeSquared())) {
                        nearest = actor;
                    }
                }
                dx::UObject** target = vrField<dx::UObject*>(player, "FrobTarget");
                if (nearest && target) {
                    *target = nearest;
                    dx::vm::Call(player, dx::Name("GrabDecoration")).run();
                    *target = nullptr;
                    SDL_Log("DeusExXR_VR: carrying %s: %d", nearest->cls->name.str().c_str(), dx::pawn::carriedDecoration(player) == nearest ? 1 : 0);
                }
                return nearest != nullptr;
            }
            if (verb == "vrlook") {
                dx::UObject* player = vrPlayer();
                dx::UObject* nearest = nullptr;
                for (dx::UObject* actor : world->actors) {
                    if (player && actor && !actor->destroyed && actor->data && actor->cls->name == dx::Name(rest)
                        && (!nearest || (dx::actor::Location(actor) - dx::actor::Location(player)).sizeSquared() < (dx::actor::Location(nearest) - dx::actor::Location(player)).sizeSquared())) {
                        nearest = actor;
                    }
                }
                if (nearest) {
                    const dx::Vector way = dx::actor::Location(nearest) + dx::Vector { 0, 0, dx::isPawn(nearest) ? 20.0f : 0.0f } - vrHeadCamera.location;
                    vrTest[1].used = true;
                    vrTest[1].placed = true;
                    vrTest[1].since = viewportTime;
                    vrTest[1].position = {};
                    vrTest[1].yaw = std::atan2(way.y, way.x) - dx::unrToRad(vrViewYaw(player));
                    vrTest[1].pitch = std::atan2(way.z, way.size2D());
                    SDL_Log("DeusExXR_VR: looking at %s, %.0f m away", rest.c_str(), static_cast<double>(way.size2D() / VrMetre));
                }
                return nearest != nullptr;
            }
            if (verb == "vrlean") {
                float tilt = 0;
                std::sscanf(rest.c_str(), "%f %f", &vrTestSide, &tilt);
                vrTestTilt = tilt * dx::Pi / 180.0f;
                return true;
            }
            if (verb == "vrtest") {
                vrTest = {};
                vrTestTurn = 0;
                vrTestLevel = false;
                vrTestAway = false;
                vrTestLookUp = 0;
                vrTestSide = 0;
                vrTestTilt = 0;
                return true;
            }
            unsigned hand = 0;
            float a = 0;
            float b = 0;
            float c = 0;
            float d = 0;
            float e = 0;
            const int count = std::sscanf(rest.c_str(), "%u %f %f %f %f %f", &hand, &a, &b, &c, &d, &e);
            if (count < 2 || hand > 1) {
                return false;
            }
            VrTestHand& test = vrTest[hand];
            test.used = true;
            test.since = viewportTime;
            if (verb == "vrhand" && count == 6) {
                test.placed = true;
                test.position = { a, b, c };
                test.yaw = d * dx::Pi / 180.0f;
                test.pitch = e * dx::Pi / 180.0f;
            } else if (verb == "vrstick" && count == 3) {
                test.stick = { a, b };
            } else if (verb == "vrhold") {
                test.buttons = static_cast<uint32_t>(a);
            } else {
                return false;
            }
            return true;
        }

        // For trying everything out: lays one of each weapon, ammunition and item on the floor around the
        // player, in that order, and gives all augmentations and full energy.
        void vrLayOutKit(dx::UObject* player)
        {
            static constexpr const char* kit[] = {
                "WeaponPistol", "WeaponStealthPistol", "WeaponAssaultGun", "WeaponAssaultShotgun", "WeaponSawedOffShotgun", "WeaponRifle",
                "WeaponMiniCrossbow", "WeaponPlasmaRifle", "WeaponFlamethrower", "WeaponGEPGun", "WeaponLAW", "WeaponHideAGun", "WeaponPepperGun",
                "WeaponProd", "WeaponBaton", "WeaponCrowbar", "WeaponCombatKnife", "WeaponSword", "WeaponNanoSword", "WeaponShuriken",
                "WeaponLAM", "WeaponGasGrenade", "WeaponEMPGrenade", "WeaponNanoVirusGrenade",
                "Ammo10mm", "Ammo10mm", "Ammo762mm", "Ammo762mm", "Ammo20mm", "AmmoShell", "AmmoSabot", "Ammo3006", "Ammo3006", "AmmoDart",
                "AmmoDartPoison", "AmmoDartFlare", "AmmoPlasma", "AmmoNapalm", "AmmoRocket", "AmmoRocketWP", "AmmoPepper", "AmmoBattery",
                "Lockpick", "Multitool", "MedKit", "BioelectricCell", "Binoculars", "TechGoggles", "Rebreather", "HazMatSuit", "BallisticArmor",
                "AdaptiveArmor", "FireExtinguisher", "Flare", "Candybar", "Sodacan", "SoyFood", "Cigarettes", "WineBottle", "WeaponModScope",
                "WeaponModLaser", "WeaponModSilencer", "WeaponModAccuracy", "WeaponModClip", "WeaponModRange", "WeaponModRecoil", "WeaponModReload",
            };
            const dx::Vector& stand = dx::actor::Location(player);
            std::vector<dx::Vector> places;
            for (int column = -14; column <= 14; column++) {
                for (int row = -14; row <= 14; row++) {
                    const dx::Vector place = stand + dx::Vector { static_cast<float>(column) * 34.0f, static_cast<float>(row) * 34.0f, 0 };
                    dx::CheckResult floor;
                    // In sight, and on the floor that the player stands on.
                    if ((place - stand).size2D() > 60.0f && world->fastLineCheck(place, stand)
                        && world->bspLineCheck(floor, place, place - dx::Vector { 0, 0, 200 }, {})
                        && std::fabs(floor.location.z - (stand.z - dx::actor::CollisionHeight(player))) < 24.0f) {
                        places.push_back(floor.location + dx::Vector { 0, 0, 16 });
                    }
                }
            }
            std::sort(places.begin(), places.end(), [&](const dx::Vector& a, const dx::Vector& b) { return (a - stand).size2D() < (b - stand).size2D(); });
            places.resize(std::min(places.size(), std::size(kit)));
            // Around the player, starting straight ahead.
            const float ahead = dx::unrToRad(dx::actor::Rotation(player).yaw);
            auto around = [&](const dx::Vector& place) {
                const float angle = std::remainder(std::atan2(place.y - stand.y, place.x - stand.x) - ahead, 2 * dx::Pi);
                return angle < -0.6f ? angle + 2 * dx::Pi : angle;
            };
            std::sort(places.begin(), places.end(), [&](const dx::Vector& a, const dx::Vector& b) { return around(a) < around(b); });
            int made = 0;
            for (size_t i = 0; i < places.size(); i++) {
                dx::UClass* wanted = dx::objects::findClass(std::string("DeusEx.") + kit[i]);
                if (wanted && world->spawn(wanted, nullptr, {}, places[i], {}, nullptr, true)) {
                    made++;
                } else {
                    SDL_Log("DeusExXR_VR: could not lay out %s", kit[i]);
                }
            }
            dx::playerpawn::bCheatsEnabled(player) = 1;
            dx::console::execute(player, "AllAugs");
            dx::console::execute(player, "AllEnergy");
            SDL_Log("DeusExXR_VR: laid out %d of %d things", made, static_cast<int>(std::size(kit)));
        }

        void applyVrTestInput()
        {
            for (size_t i = 0; i < 2; i++) {
                VrTestHand& test = vrTest[i];
                vr::HandState& hand = vrHands[i];
                // A real button press, or half a minute without test commands, gives the hand back to the player.
                if (test.used && ((hand.buttons & ~static_cast<uint32_t>(vr::BUTTON_ThumbRest)) || viewportTime - test.since > 30)) {
                    test = {};
                    SDL_Log("DeusExXR_VR: hand %d is real again", static_cast<int>(i));
                }
                if (!test.used) {
                    continue;
                }
                hand.buttons = test.buttons;
                hand.stickX = test.stick.x;
                hand.stickY = test.stick.y;
                hand.tracked = test.placed;
                const float yaw = vrAnchor.yaw - test.yaw;
                auto room = [](const dx::Vector& v, float angle) {
                    return dx::Vector { std::cos(angle) * v.x + std::sin(angle) * v.z, v.y, -std::sin(angle) * v.x + std::cos(angle) * v.z };
                };
                hand.aim.position = vrAnchor.position + room(test.position, vrAnchor.yaw);
                hand.aim.right = room({ 1, 0, 0 }, yaw);
                hand.aim.up = room({ 0, std::cos(test.pitch), std::sin(test.pitch) }, yaw);
                hand.aim.back = room({ 0, -std::sin(test.pitch), std::cos(test.pitch) }, yaw);
            }
        }
#endif

        void pollGamepad(float delta)
        {
            if (!controller) {
                return;
            }
            uint32_t buttonsNow = 0;
            bool padActivity = false;
            for (size_t i = 0; i < kControllerButtons.size(); i++) {
                bool nowDown = SDL_GetGamepadButton(controller, kControllerButtons[i].first);
                uint32_t bit = 1u << static_cast<uint32_t>(i);
                if (nowDown) {
                    buttonsNow |= bit;
                    padActivity = true;
                }
                bool wasDown = (prevControllerButtons & bit) != 0;
                if (nowDown != wasDown) {
                    if (touchOverlay.isEditorOpen()) {
                        touchOverlay.handleEditorControllerButton(kControllerButtons[i].first, nowDown);
                    } else {
                        handleKey(kControllerButtons[i].second, nowDown);
                    }
                }
            }
            prevControllerButtons = buttonsNow;
            if (touchOverlay.isEditorOpen()) {
                return;
            }

            auto clampX = [](Sint16 raw) {
                return std::clamp(static_cast<int>(raw), -32767, 32767);
            };
            auto negateY = [](Sint16 raw) {
                return std::clamp(-static_cast<int>(raw), -32767, 32767);
            };

            int lx = clampX(SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_LEFTX));
            int ly = negateY(SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_LEFTY));
            int rx = clampX(SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_RIGHTX));
            int ry = negateY(SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_RIGHTY));
            int trigL = std::clamp(static_cast<int>(SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)), 0, 32767);
            int trigR = std::clamp(static_cast<int>(SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)), 0, 32767);

            float rawLMag = std::min(1.0f, std::hypot(static_cast<float>(lx), static_cast<float>(ly)) / 32767.0f);
            float rawRMag = std::min(1.0f, std::hypot(static_cast<float>(rx), static_cast<float>(ry)) / 32767.0f);
            dx::console::setGamepadRawMags(rawLMag, rawRMag);

            const dx::console::GamepadSettings& gs = dx::console::gamepadSettings();
            float outLX = 0.0f;
            float outLY = 0.0f;
            dx::console::shapeStick(lx, ly, gs.leftDeadzone, gs.leftCurve, 1.0f, outLX, outLY);

            int ryForEmit = gs.invertLookY ? -ry : ry;
            float outRX = 0.0f;
            float outRY = 0.0f;
            dx::console::shapeStick(rx, ryForEmit, gs.rightDeadzone, gs.rightCurve, gs.rightScale, outRX, outRY);

            float outLT = dx::console::shapeTrigger(trigL, gs.triggerThreshold);
            float outRT = dx::console::shapeTrigger(trigR, gs.triggerThreshold);

            if (padActivity || outLX != 0.0f || outLY != 0.0f || outRX != 0.0f || outRY != 0.0f || outLT != 0.0f || outRT != 0.0f) {
                lastInputWasGamepad = true;
                touchOverlay.onPhysicalInput(touchCallbacks());
            }

            emitAxisWithZeroEdge(dx::IK_JoyX, outLX, prevLeftStickX);
            emitAxisWithZeroEdge(dx::IK_JoyY, outLY, prevLeftStickY);
            emitAxisWithZeroEdge(dx::IK_JoyU, outRX, prevRightStickX);
            emitAxisWithZeroEdge(dx::IK_JoyV, outRY, prevRightStickY);
            emitAxisWithZeroEdge(dx::IK_JoyZ, outLT, prevLeftTrigger);
            emitAxisWithZeroEdge(dx::IK_JoyR, outRT, prevRightTrigger);

            if (dx::extension::isModalOpen()) {
                uint8_t dpadDir = dx::IK_None;
                if (SDL_GetGamepadButton(controller, SDL_GAMEPAD_BUTTON_DPAD_UP)) {
                    dpadDir = dx::IK_JoyPovUp;
                } else if (SDL_GetGamepadButton(controller, SDL_GAMEPAD_BUTTON_DPAD_DOWN)) {
                    dpadDir = dx::IK_JoyPovDown;
                } else if (SDL_GetGamepadButton(controller, SDL_GAMEPAD_BUTTON_DPAD_LEFT)) {
                    dpadDir = dx::IK_JoyPovLeft;
                } else if (SDL_GetGamepadButton(controller, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) {
                    dpadDir = dx::IK_JoyPovRight;
                }
                uint8_t stickDir = dx::IK_None;
                if (dpadDir == dx::IK_None && (outLX * outLX + outLY * outLY) > (500.0f * 500.0f)) {
                    if (std::fabs(outLY) >= std::fabs(outLX)) {
                        stickDir = outLY > 0.0f ? dx::IK_JoyPovUp : dx::IK_JoyPovDown;
                    } else {
                        stickDir = outLX > 0.0f ? dx::IK_JoyPovRight : dx::IK_JoyPovLeft;
                    }
                }
                if (stickDir != prevStickRepeatKey) {
                    if (prevStickRepeatKey != dx::IK_None) {
                        handleKey(prevStickRepeatKey, false);
                    }
                    if (stickDir != dx::IK_None) {
                        handleKey(stickDir, true);
                    }
                    prevStickRepeatKey = stickDir;
                }
                uint8_t activeDir = dpadDir != dx::IK_None ? dpadDir : stickDir;
                if (activeDir != dx::IK_None) {
                    if (activeDir != repeatKey) {
                        repeatKey = activeDir;
                        repeatTimer = 0.40f;
                    } else {
                        repeatTimer -= delta;
                        if (repeatTimer <= 0.0f) {
                            repeatTimer = 0.09f;
                            if (!consoleKeyEvent(repeatKey, dx::IST_Hold, 0)) {
                                dx::extension::keyEvent(repeatKey, dx::IST_Hold, 0);
                            }
                        }
                    }
                } else {
                    repeatKey = dx::IK_None;
                    repeatTimer = 0.0f;
                }
            } else {
                if (prevStickRepeatKey != dx::IK_None) {
                    handleKey(prevStickRepeatKey, false);
                    prevStickRepeatKey = dx::IK_None;
                }
                repeatKey = dx::IK_None;
                repeatTimer = 0.0f;
            }
        }

        void processEvents()
        {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                // The controllers point at the menus. The computer's mouse would only pull the pointer away.
                if (pcVr && options.vr && event.type >= SDL_EVENT_MOUSE_MOTION && event.type <= SDL_EVENT_MOUSE_WHEEL) {
                    continue;
                }
                switch (event.type) {
                case SDL_EVENT_QUIT:
                    running = false;
                    break;
                case SDL_EVENT_WILL_ENTER_BACKGROUND:
                    inBackground = true;
                    rumble.stopAll();
                    gyroAim.setSuspended(true);
                    dx::audio::suspend();
                    dx::config::system().save();
                    dx::config::user().save();
                    break;
                case SDL_EVENT_DID_ENTER_FOREGROUND:
                    inBackground = false;
                    last = SDL_GetPerformanceCounter();
                    frameDeadline = 0;
                    gyroAim.setSuspended(false);
                    gyroAim.refreshDisplayRotation();
#ifdef OPENDEX_HAS_VR
                    if (vrAway) {
                        break;
                    }
#endif
                    dx::audio::resume();
                    break;
                case SDL_EVENT_WINDOW_RESIZED:
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                    gyroAim.refreshDisplayRotation();
                    break;
                case SDL_EVENT_DISPLAY_ORIENTATION:
                    gyroAim.refreshDisplayRotation();
                    break;
                case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
                    if (controller && event.gsensor.which == controllerId) {
                        gyroAim.handleControllerSensorEvent(event.gsensor);
                    }
                    break;
                case SDL_EVENT_GAMEPAD_ADDED:
                    if (!controller) {
                        openControllerById(event.gdevice.which);
                    }
                    break;
                case SDL_EVENT_GAMEPAD_REMOVED:
                    if (controller && event.gdevice.which == controllerId) {
                        releaseGamepadInputs();
                        closeController();
                        initControllers();
                    }
                    break;
                case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                    openControllerById(event.gbutton.which);
                    break;
                case SDL_EVENT_FINGER_DOWN:
                case SDL_EVENT_FINGER_MOTION:
                case SDL_EVENT_FINGER_UP:
                    handleTouchEvent(event);
                    break;
                case SDL_EVENT_KEY_DOWN:
                    if (touchOverlay.handleEditorPhysicalKey(event.key.key, true)) {
                        break;
                    }
                    if (event.key.key != SDLK_VOLUMEUP && event.key.key != SDLK_VOLUMEDOWN && event.key.key != SDLK_AC_BACK) {
                        touchOverlay.onPhysicalInput(touchCallbacks());
                    }
                    if (!event.key.repeat) {
                        handleKey(translateKey(event.key.key), true);
                    } else if (!consoleKeyEvent(translateKey(event.key.key), dx::IST_Hold, 0)) {
                        dx::extension::keyEvent(translateKey(event.key.key), dx::IST_Hold, 0);
                    }
                    break;
                case SDL_EVENT_KEY_UP:
                    if (touchOverlay.handleEditorPhysicalKey(event.key.key, false)) {
                        break;
                    }
                    handleKey(translateKey(event.key.key), false);
                    break;
                case SDL_EVENT_TEXT_INPUT:
                    if (touchOverlay.isEditorOpen()) {
                        break;
                    }
                    for (const char* c = event.text.text; *c; c++) {
                        charEvent(*c);
                    }
                    break;
                case SDL_EVENT_MOUSE_MOTION:
                    if (event.motion.which == SDL_TOUCH_MOUSEID || touchOverlay.isEditorOpen()) {
                        break;
                    }
                    touchOverlay.onPhysicalInput(touchCallbacks());
                    dx::extension::setTouchInputActive(false);
                    if (dx::extension::wantsMouse() || dx::extension::isModalOpen()) {
                        int width = 0;
                        int height = 0;
                        SDL_GetWindowSize(window, &width, &height);
                        int drawWidth = 0;
                        int drawHeight = 0;
                        SDL_GetWindowSizeInPixels(window, &drawWidth, &drawHeight);
                        float scaleX = width > 0 ? static_cast<float>(drawWidth) / static_cast<float>(width) : 1.0f;
                        float scaleY = height > 0 ? static_cast<float>(drawHeight) / static_cast<float>(height) : 1.0f;
                        dx::extension::mouseMove(event.motion.x * scaleX, event.motion.y * scaleY);
                    } else {
                        dx::console::key(dx::IK_MouseX, dx::IST_Axis, event.motion.xrel);
                        dx::console::key(dx::IK_MouseY, dx::IST_Axis, -event.motion.yrel);
                    }
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                case SDL_EVENT_MOUSE_BUTTON_UP: {
                    if (event.button.which == SDL_TOUCH_MOUSEID || touchOverlay.isEditorOpen()) {
                        break;
                    }
                    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                        touchOverlay.onPhysicalInput(touchCallbacks());
                    }
                    dx::extension::setTouchInputActive(false);
                    uint8_t key = translateButton(event.button.button);
                    bool pressed = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                    if ((dx::extension::wantsMouse() || dx::extension::isModalOpen()) && dx::extension::mouseButton(key, pressed)) {
                        break;
                    }
                    handleKey(key, pressed);
                    break;
                }
                case SDL_EVENT_MOUSE_WHEEL: {
                    if (event.wheel.which == SDL_TOUCH_MOUSEID || touchOverlay.isEditorOpen()) {
                        break;
                    }
                    touchOverlay.onPhysicalInput(touchCallbacks());
                    if (event.wheel.y != 0.0f) {
                        uint8_t key = event.wheel.y > 0.0f ? dx::IK_MouseWheelUp : dx::IK_MouseWheelDown;
                        dx::console::key(dx::IK_MouseW, dx::IST_Axis, event.wheel.y * 120.0f);
                        handleKey(key, true);
                        handleKey(key, false);
                    }
                    break;
                }
                default:
                    break;
                }
            }
        }

        void handleTravel()
        {
            if (!pendingMap.empty()) {
                std::string url = dx::travelUrl(world ? world->url : std::string(), pendingMap, pendingTravelType);
                pendingMap.clear();
                openMap(url);
                return;
            }
            if (world && world->travelPending) {
                std::string url = dx::travelUrl(world->url, world->travelUrl, world->travelType);
                bool items = world->travelItems;
                world->travelPending = false;
                openMap(url, items);
            }
        }

        void render(int width, int height)
        {
            profHudMs = 0.0f;
            frameWidth = width;
            frameHeight = height;
            dx::extension::setViewportSize(static_cast<float>(width), static_cast<float>(height));
            if (world) {
                renderer->setTime(world->timeSeconds);
            }
            renderer->setViewportTime(viewportTime);
            {
                DX_TRACE_SCOPE("DX_RenderBeginFrame");
                renderer->beginFrame(width, height);
            }
            viewLocation = {};
            viewRotation = {};
            viewFov = 90;
            bool hasView;
            {
                DX_TRACE_SCOPE("DX_RenderCalcView");
                hasView = world && world->calcView(viewLocation, viewRotation, viewFov);
            }
            if (hasView) {
                viewFov = displayFov(viewFov, width, height);
                dx::UObject* player = world->player();
                dx::UObject* viewActor = nullptr;
                if (player && !dx::pawn::bBehindView(player)) {
                    viewActor = dx::playerpawn::ViewTarget(player) ? dx::playerpawn::ViewTarget(player) : player;
                }
                renderer->drawScene(world->level, world->actors, viewLocation, viewRotation, viewFov, viewActor);
                DX_TRACE_SCOPE("DX_RenderScriptHUD");
                float tHud0 = dx::profNowMs();
                dx::UObject* canvasActor = canvas(width, height);
                if (player && !player->destroyed) {
                    static const dx::Name namePreRender("PreRender");
                    static const dx::Name nameRenderOverlays("RenderOverlays");
                    static const dx::Name namePostRenderFlash("PostRenderFlash");
                    static const dx::Name namePostRender("PostRender");
                    dx::vm::Call(player, namePreRender).obj(canvasActor).run();
                    if (viewActor) {
                        dx::vm::Call(viewActor, nameRenderOverlays).obj(canvasActor).run();
                    }
                    dx::vm::Call(player, namePostRenderFlash).obj(canvasActor).run();
                    if (player->data && player->hasClassBit(dx::CLS_PlayerPawn)) {
                        renderer->drawScreenFlash(dx::playerpawn::FlashScale(player), dx::playerpawn::FlashFog(player));
                    }
                    dx::vm::Call(player, namePostRender).obj(canvasActor).run();
                    dx::UObject* console = scriptConsole();
                    if (console) {
                        dx::console::FrameX(console) = static_cast<float>(width);
                        dx::console::FrameY(console) = static_cast<float>(height);
                        dx::vm::Call(console, namePostRender).obj(canvasActor).run();
                    }
                }
                profHudMs = dx::profNowMs() - tHud0;
            }
            float tOvl0 = dx::profNowMs();
            if (touchOverlay.isVisible() && world && world->player()) {
                DX_TRACE_SCOPE("DX_RenderTouchContext");
                game::TouchGameContext ctx {};
                dx::UObject* player = world->player();
                if (player && !player->destroyed && player->cls && player->data && dx::isPlayerPawn(player)) {
                    dx::UClass* clsDxPlayer = dx::objects::findClass("DeusEx.DeusExPlayer");
                    dx::UClass* clsDxWeapon = dx::objects::findClass("DeusEx.DeusExWeapon");
                    dx::UClass* clsDxMover = dx::objects::findClass("DeusEx.DeusExMover");
                    dx::UClass* clsScriptedPawn = dx::objects::findClass("DeusEx.ScriptedPawn");
                    dx::UClass* clsCarcass = dx::objects::findClass("DeusEx.DeusExCarcass");
                    dx::UClass* clsThrownProj = dx::objects::findClass("DeusEx.ThrownProjectile");
                    dx::UClass* clsDecoration = dx::objects::findClass("Engine.Decoration");
                    dx::UClass* clsInventory = dx::objects::findClass("Engine.Inventory");
                    dx::UClass* clsNanoKey = dx::objects::findClass("DeusEx.NanoKey");
                    dx::UClass* clsPovCorpse = dx::objects::findClass("DeusEx.POVCorpse");
                    dx::UClass* clsBinoculars = dx::objects::findClass("DeusEx.Binoculars");
                    dx::UClass* clsLockpick = dx::objects::findClass("DeusEx.Lockpick");
                    dx::UClass* clsNanoKeyRing = dx::objects::findClass("DeusEx.NanoKeyRing");
                    dx::UClass* clsMultitool = dx::objects::findClass("DeusEx.Multitool");
                    dx::UClass* clsHackable = dx::objects::findClass("DeusEx.HackableDevices");
                    dx::UClass* clsAugLight = dx::objects::findClass("DeusEx.AugLight");

                    const bool isDxPlayer = clsDxPlayer && player->cls->isChildOf(clsDxPlayer);
                    ctx.valid = true;

                    const uint8_t phys = (dx::offsets_actor.Physics != 0) ? dx::actor::Physics(player) : 0;
                    ctx.isSwimming = (phys == dx::PHYS_Swimming);

                    static const dx::Name nameOnLadder("bOnLadder");
                    if (dx::UProperty* pLadder = player->cls->findProperty(nameOnLadder); pLadder && pLadder->type == dx::PropType::Bool) {
                        ctx.onLadder = (*reinterpret_cast<const uint32_t*>(player->data + pLadder->offset) != 0);
                    }

                    ctx.isCrouching = (dx::offsets_playerpawn.bIsCrouching != 0 && dx::playerpawn::bIsCrouching(player) != 0)
                        || (dx::offsets_pawn.bDuck != 0 && dx::pawn::bDuck(player) != 0);
                    if (isDxPlayer) {
                        if (dx::offsets_deusexplayer.bForceDuck != 0 && dx::deusexplayer::bForceDuck(player) != 0) {
                            ctx.isCrouching = true;
                        }
                        if (dx::offsets_deusexplayer.bToggleCrouch != 0) {
                            ctx.gameToggleCrouch = (dx::deusexplayer::bToggleCrouch(player) != 0);
                        }
                        if (dx::offsets_deusexplayer.bCanLean != 0) {
                            ctx.canLean = (dx::deusexplayer::bCanLean(player) != 0);
                        }
                        if (dx::offsets_deusexplayer.bSpyDroneActive != 0) {
                            ctx.spyDroneActive = (dx::deusexplayer::bSpyDroneActive(player) != 0);
                        }
                    }

                    dx::UObject* carried = (dx::offsets_pawn.carriedDecoration != 0) ? dx::pawn::carriedDecoration(player) : nullptr;
                    if (carried && carried->destroyed) {
                        carried = nullptr;
                    }
                    dx::UObject* inHand = (isDxPlayer && dx::offsets_deusexplayer.inHand != 0)
                        ? dx::deusexplayer::inHand(player)
                        : nullptr;
                    if (!inHand && dx::offsets_pawn.Weapon != 0) {
                        inHand = dx::pawn::Weapon(player);
                    }
                    if (inHand && (inHand->destroyed || !inHand->cls || !inHand->data)) {
                        inHand = nullptr;
                    }

                    ctx.carryingCorpse = inHand && clsPovCorpse && inHand->cls->isChildOf(clsPovCorpse);
                    ctx.carryingObject = (carried != nullptr) || ctx.carryingCorpse;
                    ctx.hasItemInHand = (inHand != nullptr);

                    dx::UObject* frob = (isDxPlayer && dx::offsets_deusexplayer.FrobTarget != 0)
                        ? dx::deusexplayer::FrobTarget(player)
                        : nullptr;
                    if (frob && (frob->destroyed || !frob->cls || !frob->data)) {
                        frob = nullptr;
                    }
                    if (frob) {
                        if ((clsNanoKey && frob->cls->isChildOf(clsNanoKey)) || (clsInventory && frob->cls->isChildOf(clsInventory))) {
                            ctx.frobKind = game::TouchFrobKind::Pickup;
                        } else if (clsDxMover && frob->cls->isChildOf(clsDxMover)) {
                            const bool locked = (dx::offsets_deusexmover.bLocked != 0 && dx::deusexmover::bLocked(frob) != 0);
                            ctx.frobKind = locked ? game::TouchFrobKind::DoorLocked : game::TouchFrobKind::Door;
                        } else if (clsScriptedPawn && frob->cls->isChildOf(clsScriptedPawn)) {
                            ctx.frobKind = game::TouchFrobKind::Talk;
                        } else if (clsCarcass && frob->cls->isChildOf(clsCarcass)) {
                            ctx.frobKind = game::TouchFrobKind::Corpse;
                        } else if (clsThrownProj && frob->cls->isChildOf(clsThrownProj)) {
                            ctx.frobKind = game::TouchFrobKind::Disarm;
                        } else if (clsDecoration && frob->cls->isChildOf(clsDecoration) && dx::offsets_decoration.bPushable != 0 && dx::decoration::bPushable(frob) != 0) {
                            ctx.frobKind = game::TouchFrobKind::Grab;
                        } else {
                            ctx.frobKind = game::TouchFrobKind::Generic;
                        }
                    }

                    if (ctx.spyDroneActive) {
                        ctx.fireKind = game::TouchFireKind::DetonateDrone;
                    } else if (ctx.carryingObject) {
                        ctx.fireKind = game::TouchFireKind::None;
                    } else if (inHand && clsDxWeapon && inHand->cls->isChildOf(clsDxWeapon)) {
                        ctx.hasScope = (dx::offsets_deusexweapon.bHasScope != 0 && dx::deusexweapon::bHasScope(inHand) != 0);
                        ctx.isScoped = (dx::offsets_deusexweapon.bZoomed != 0 && dx::deusexweapon::bZoomed(inHand) != 0);
                        ctx.hasLaser = (dx::offsets_deusexweapon.bHasLaser != 0 && dx::deusexweapon::bHasLaser(inHand) != 0);
                        ctx.isLaserOn = (dx::offsets_deusexweapon.bLasing != 0 && dx::deusexweapon::bLasing(inHand) != 0);
                        const bool h2h = (dx::offsets_deusexweapon.bHandToHand != 0 && dx::deusexweapon::bHandToHand(inHand) != 0);
                        const int32_t reloadCnt = (dx::offsets_weapon.ReloadCount != 0) ? static_cast<int32_t>(dx::weapon::ReloadCount(inHand)) : 0;
                        const int32_t clipCnt = (dx::offsets_deusexweapon.ClipCount != 0) ? dx::deusexweapon::ClipCount(inHand) : 0;
                        const int32_t lowWater = (dx::offsets_deusexweapon.LowAmmoWaterMark != 0) ? dx::deusexweapon::LowAmmoWaterMark(inHand) : 0;
                        ctx.canReload = !h2h && reloadCnt > 0;
                        ctx.needsReload = ctx.canReload && clipCnt > 0;
                        ctx.lowOrEmptyClip = ctx.canReload && (clipCnt >= reloadCnt || (reloadCnt - clipCnt) <= std::max(1, lowWater));
                        ctx.hasMultiAmmo = (dx::offsets_deusexweapon.AmmoNames != 0 && dx::deusexweapon::AmmoNames(inHand, 1) != nullptr);

                        const bool nearWall = (dx::offsets_deusexweapon.bNearWall != 0 && dx::deusexweapon::bNearWall(inHand) != 0);
                        if (nearWall) {
                            ctx.fireKind = game::TouchFireKind::Plant;
                        } else if (h2h) {
                            const std::string& wName = inHand->cls->name.str();
                            const bool isThrown = (wName.find("Grenade") != std::string::npos ||
                                                   wName.find("LAM") != std::string::npos ||
                                                   wName.find("Shuriken") != std::string::npos);
                            ctx.fireKind = isThrown ? game::TouchFireKind::Throw : game::TouchFireKind::Melee;
                        } else {
                            ctx.fireKind = game::TouchFireKind::Fire;
                        }
                    } else if (inHand && clsBinoculars && inHand->cls->isChildOf(clsBinoculars)) {
                        const bool active = (dx::offsets_inventory.bActive != 0 && dx::inventory::bActive(inHand) != 0);
                        ctx.hasScope = true;
                        ctx.scopeIsBinoculars = true;
                        ctx.isScoped = active;
                        ctx.fireKind = active ? game::TouchFireKind::DeactivateItem : game::TouchFireKind::UseItem;
                    } else if (inHand) {
                        const bool activatable = (dx::offsets_inventory.bActivatable != 0 && dx::inventory::bActivatable(inHand) != 0);
                        const bool active = (dx::offsets_inventory.bActive != 0 && dx::inventory::bActive(inHand) != 0);
                        if (activatable) {
                            ctx.fireKind = active ? game::TouchFireKind::DeactivateItem : game::TouchFireKind::UseItem;
                        } else if (frob && clsDxMover && frob->cls->isChildOf(clsDxMover)
                            && ((clsLockpick && inHand->cls->isChildOf(clsLockpick)) || (clsNanoKeyRing && inHand->cls->isChildOf(clsNanoKeyRing)))) {
                            ctx.fireKind = game::TouchFireKind::Pick;
                        } else if (frob && clsHackable && frob->cls->isChildOf(clsHackable)
                            && clsMultitool && inHand->cls->isChildOf(clsMultitool)) {
                            ctx.fireKind = game::TouchFireKind::Hack;
                        } else {
                            ctx.fireKind = game::TouchFireKind::None;
                        }
                    }

                    // Scan player's AugmentationSystem once for both context indicators and Aug drawer
                    std::vector<game::TouchAugEntry> augs;
                    const bool collectDrawer = touchOverlay.isAugDrawerOpen();
                    static const dx::Name nameAugSystem("AugmentationSystem");
                    dx::UProperty* augSysProp = player->cls->findProperty(nameAugSystem);
                    dx::UObject* augMgr = (augSysProp && augSysProp->type == dx::PropType::Object)
                        ? *reinterpret_cast<dx::UObject* const*>(player->data + augSysProp->offset)
                        : nullptr;
                    if (augMgr && !augMgr->destroyed && augMgr->cls) {
                        static const dx::Name nameFirstAug("FirstAug");
                        static const dx::Name nameNext("next");
                        static const dx::Name nameHasIt("bHasIt");
                        static const dx::Name nameAlwaysActive("bAlwaysActive");
                        static const dx::Name nameIsActive("bIsActive");
                        static const dx::Name nameHotKeyNum("HotKeyNum");
                        static const dx::Name nameAugName("AugmentationName");
                        dx::UProperty* firstProp = augMgr->cls->findProperty(nameFirstAug);
                        dx::UObject* aug = (firstProp && firstProp->type == dx::PropType::Object)
                            ? *reinterpret_cast<dx::UObject* const*>(augMgr->data + firstProp->offset)
                            : nullptr;
                        for (int guard = 0; aug && !aug->destroyed && aug->cls && guard < 32; ++guard) {
                            auto readBool = [aug](dx::Name propName, bool fallback) {
                                dx::UProperty* p = aug->cls->findProperty(propName);
                                return (p && p->type == dx::PropType::Bool)
                                    ? (*reinterpret_cast<const uint32_t*>(aug->data + p->offset) != 0)
                                    : fallback;
                            };
                            bool hasIt = readBool(nameHasIt, false);
                            bool alwaysActive = readBool(nameAlwaysActive, false);
                            bool isActive = readBool(nameIsActive, false);
                            dx::UProperty* hkProp = aug->cls->findProperty(nameHotKeyNum);
                            int32_t hotKey = (hkProp && hkProp->type == dx::PropType::Int)
                                ? *reinterpret_cast<const int32_t*>(aug->data + hkProp->offset)
                                : 0;
                            if (hasIt && !alwaysActive && hotKey >= 1 && hotKey <= 12) {
                                ctx.hasAnyAug = true;
                                if (isActive) {
                                    ctx.anyAugActive = true;
                                }
                                if (clsAugLight && aug->cls->isChildOf(clsAugLight)) {
                                    ctx.hasLightAug = true;
                                    ctx.lightAugActive = isActive;
                                }
                                if (collectDrawer) {
                                    dx::UProperty* nProp = aug->cls->findProperty(nameAugName);
                                    std::string label;
                                    if (nProp && (nProp->type == dx::PropType::Str || nProp->type == dx::PropType::String)) {
                                        label = *reinterpret_cast<const std::string*>(aug->data + nProp->offset);
                                    }
                                    if (label.empty()) {
                                        label = aug->name.str();
                                    }
                                    if (label.size() > 10) {
                                        label.resize(10);
                                    }
                                    augs.push_back(game::TouchAugEntry {
                                        std::move(label),
                                        static_cast<uint8_t>(dx::IK_F1 + (hotKey - 1)),
                                        hotKey,
                                        isActive,
                                    });
                                }
                            }
                            dx::UProperty* nextProp = aug->cls->findProperty(nameNext);
                            aug = (nextProp && nextProp->type == dx::PropType::Object)
                                ? *reinterpret_cast<dx::UObject* const*>(aug->data + nextProp->offset)
                                : nullptr;
                        }
                        if (collectDrawer) {
                            std::sort(augs.begin(), augs.end(), [](const game::TouchAugEntry& a, const game::TouchAugEntry& b) {
                                return a.hotKeyNum < b.hotKeyNum;
                            });
                            touchOverlay.setAugEntries(std::move(augs));
                        }
                    } else if (collectDrawer) {
                        touchOverlay.setAugEntries({});
                    }
                }
                touchOverlay.setGameContext(ctx);
            } else {
                touchOverlay.setGameContext(game::TouchGameContext {});
            }
            {
                DX_TRACE_SCOPE("DX_RenderOverlay");
                float kx = 0.0f;
                float ky = 0.0f;
                float kw = 0.0f;
                float kh = 0.0f;
                bool keypadOpen = dx::extension::keypadScreenRect(kx, ky, kw, kh);
                touchOverlay.render(
                    renderer->canvas(),
                    dx::iequals(dx::config::language(), "ptb"),
                    dx::extension::wantsMouse() || dx::extension::isModalOpen(),
                    keypadOpen, kx, ky, kw, kh);
                perfOverlay.render(renderer->canvas(), width, height);
            }
            float tCf0 = dx::profNowMs();
            renderer->endFrame();
            float tOvl1 = dx::profNowMs();
            profOvlUiMs = tCf0 - tOvl0;
            profOvlCfMs = tOvl1 - tCf0;
            profOvlMs = tOvl1 - tOvl0;
        }

#ifdef OPENDEX_HAS_VR
        // World to HUD position, on the panel that hangs in front of the head.
        bool projectVr(const dx::Vector& location, float& pixelX, float& pixelY) const
        {
            const dx::Vector place = dx::transformVector(vrHeadCamera.axes, location - vrHeadCamera.location);
            if (place.x <= 1.0f) {
                return false;
            }
            pixelX = (0.5f + place.y / place.x * VrPanelDistance / VrHudWidth) * static_cast<float>(vr::Session::SheetWidth);
            pixelY = (0.5f - (place.z / place.x * VrPanelDistance + VrHudDrop) / VrHudHeight) * static_cast<float>(vr::Session::SheetHeight);
            return true;
        }

        // The game places a held item relative to its own aim. Here it moves to the hand instead.
        void drawVrHeldActor(dx::UObject* actor, const dx::EyeView& eye)
        {
            if (!actor || actor->destroyed || !actor->data) {
                return;
            }
            dx::UObject* player = vrPlayer();
            const dx::Vector location = dx::actor::Location(actor);
            const dx::Rotator rotation = dx::actor::Rotation(actor);
            const float size = dx::actor::DrawScale(actor);
            // Weapons and tools are drawn with a hand and follow the controller. Everything else, such as a
            // medkit or the gas mask, stays in the middle and low, in front of the chest.
            dx::UClass* pickup = dx::objects::findClass("DeusEx.DeusExPickup");
            dx::UClass* tool = dx::objects::findClass("DeusEx.SkilledTool");
            if (player && vrOwnsView(player) && pickup && tool && actor->cls->isChildOf(pickup) && !actor->cls->isChildOf(tool)) {
                if (vrScopeView(player)) {
                    return;
                }
                const dx::Vector& side = vrHeadCamera.axes.yAxis;
                const dx::Coords front = dx::rotationAxes({ 0, dx::vectorRotation({ side.y, -side.x, 0 }).yaw, 0 });
                const dx::Coords aim = dx::rotationAxes(dx::pawn::ViewRotation(player));
                const dx::Coords item = dx::rotationAxes(rotation);
                auto turn = [&](const dx::Vector& v) {
                    return dx::untransformVector(front, dx::transformVector(aim, v));
                };
                dx::actor::Location(actor) = vrHeadCamera.location + dx::untransformVector(front, VrBareItem);
                dx::actor::Rotation(actor) = dx::actorselect::rotatorFromAxes({ {}, turn(item.xAxis), turn(item.yAxis), turn(item.zAxis) });
                dx::actor::DrawScale(actor) = size * VrBareScale;
            } else if (player && vrHands[1].tracked && vrOwnsView(player)) {
                const vr::EyeCamera hand = vr::composeEye(vrBodyLocation(player), vrViewYaw(player), vrAnchor, vrHands[1].aim);
                const dx::Vector eyes = dx::actor::Location(player) + dx::Vector { 0, 0, dx::pawn::EyeHeight(player) };
                const dx::Coords aim = dx::rotationAxes(dx::pawn::ViewRotation(player));
                const dx::Coords item = dx::rotationAxes(rotation);
                auto turn = [&](const dx::Vector& v) {
                    return dx::untransformVector(hand.axes, dx::transformVector(aim, v));
                };
                const dx::Coords turned { {}, turn(item.xAxis), turn(item.yAxis), turn(item.zAxis) };
                const dx::Vector offset = dx::transformVector(aim, location - eyes) - vrGrip;
                dx::actor::Location(actor) = hand.location + dx::untransformVector(hand.axes, offset);
                dx::actor::Rotation(actor) = dx::actorselect::rotatorFromAxes(turned);
                vrFindLaserMount(actor);
                vrMeasureItem(actor);
                if (vrEnhanced) {
                    drawVrGunParts(actor, eye, vrCloaked(player));
                }
            }
            // A silencer hides the flash.
            dx::UObject* flash = nullptr;
            const uint32_t* silenced = vrEnhanced ? vrField<uint32_t>(actor, "bHasSilencer") : nullptr;
            if (silenced && *silenced) {
                std::swap(flash, dx::actor::MultiSkins(actor, 2));
            }
            if (player && vrEnhanced && vrCloaked(player)) {
                drawVrCloaked(actor, eye);
            } else {
                renderer->drawEyeActor(actor, eye);
            }
            if (flash) {
                dx::actor::MultiSkins(actor, 2) = flash;
            }
            dx::actor::Location(actor) = location;
            dx::actor::Rotation(actor) = rotation;
            dx::actor::DrawScale(actor) = size;
        }

        // Remembers where the muzzle and other places of the item in the hand are in the world.
        void vrMeasureItem(dx::UObject* item)
        {
            const auto* mesh = dx::cast<dx::UMesh>(dx::actor::Mesh(item));
            if (!mesh) {
                return;
            }
            std::vector<dx::Vector> pose;
            mesh->framePose(dx::actor::AnimSequence(item), dx::actor::AnimFrame(item), pose);
            const game::vrgun::GunPlaces places = game::vrgun::findPlaces(mesh, pose);
            const dx::Coords axes = dx::rotationAxes(dx::actor::Rotation(item));
            const dx::Vector origin = dx::actor::Location(item) + dx::actor::PrePivot(item);
            const float size = dx::actor::DrawScale(item);
            auto turn = [&](const dx::Vector& v) { return dx::untransformVector(axes, v); };
            vrItem.actor = item;
            vrItem.time = world->timeSeconds;
            vrItem.muzzle = origin + turn(places.muzzle) * size;
            vrItem.port = origin + turn(places.port) * size;
            vrItem.scope = origin + turn(places.scope) * size;
            vrItem.axes = { {}, turn(places.axes.xAxis), turn(places.axes.yAxis), turn(places.axes.zAxis) };
            vrItem.silencerScale = places.silencerScale * size;
            vrItem.scopeScale = places.scopeScale * size;
        }

        // The game changes nothing on a gun that has been modded. In VR the silencer, laser and scope can be seen.
        void drawVrGunParts(dx::UObject* gun, const dx::EyeView& eye, bool cloaked)
        {
            auto has = [&](const char* name) {
                const uint32_t* value = vrField<uint32_t>(gun, name);
                return value && *value;
            };
            if (vrItem.silencerScale > 0 && has("bHasSilencer")) {
                drawVrGunPart(gun, game::vrgun::silencerMesh(), vrItem.muzzle, vrItem.silencerScale, eye, cloaked);
            }
            if (vrItem.scopeScale > 0 && has("bHasScope")) {
                drawVrGunPart(gun, game::vrgun::scopeMesh(), vrItem.scope, vrItem.scopeScale, eye, cloaked);
            }
            if (has("bHasLaser") && vrFindLaserPlace(gun)) {
                const auto* mesh = dx::cast<dx::UMesh>(dx::actor::Mesh(gun));
                const float scale = mesh && mesh->name == dx::Name("SniperRifle") ? 1.6f : 1.0f;
                drawVrGunPart(gun, game::vrgun::laserMesh(), vrLaserMount, scale * dx::actor::DrawScale(gun), eye, cloaked);
            }
        }

        void drawVrGunPart(dx::UObject* gun, dx::UMesh* mesh, const dx::Vector& place, float scale, const dx::EyeView& eye, bool cloaked)
        {
            // Never part of the level, so it is not saved with the game.
            if (!vrGunPart) {
                vrGunPart = dx::objects::newObject(dx::objects::findClass("Engine.Effects"), dx::objects::packageObject(dx::Name("Transient")), dx::Name(), 0);
            }
            constexpr uint8_t drawnAsMesh = 2;
            constexpr uint8_t solid = 1;
            dx::actor::Level(vrGunPart) = dx::actor::Level(gun);
            dx::actor::XLevel(vrGunPart) = dx::actor::XLevel(gun);
            dx::region(vrGunPart) = dx::region(gun);
            dx::actor::DrawType(vrGunPart) = drawnAsMesh;
            dx::actor::Style(vrGunPart) = solid;
            dx::actor::Mesh(vrGunPart) = mesh;
            dx::actor::Location(vrGunPart) = place;
            dx::actor::Rotation(vrGunPart) = dx::actorselect::rotatorFromAxes(vrItem.axes);
            dx::actor::DrawScale(vrGunPart) = scale;
            dx::actor::ScaleGlow(vrGunPart) = dx::actor::ScaleGlow(gun);
            dx::actor::AmbientGlow(vrGunPart) = dx::actor::AmbientGlow(gun);
            if (cloaked) {
                drawVrCloaked(vrGunPart, eye);
            } else {
                renderer->drawEyeActor(vrGunPart, eye);
            }
        }

        // The game starts bullet trails and empty cases at the player's eyes, where a flat screen has the gun.
        // Bullets still hit the same place.
        bool vrPlaceSpawn(dx::UObject* spawner, dx::UClass* cls, dx::Vector& location, dx::Rotator& rotation)
        {
            dx::UObject* player = spawner && cls && vrSession && world ? vrPlayer() : nullptr;
            if (!player || !vrOwnsView(player)) {
                return true;
            }
            if (vrTest[1].used) {
                SDL_Log("DeusExXR_VR: %s makes %s", spawner->cls->name.str().c_str(), cls->name.str().c_str());
            }
            if (spawner == player) {
                // The player breathes out through the mouth, not the hand.
                if (vrEnhanced && cls->name == dx::Name("AirBubble")) {
                    location = vrMouth();
                }
                return true;
            }
            if (!spawner->data || !spawner->hasClassBit(dx::CLS_Actor) || dx::actor::Owner(spawner) != player) {
                return true;
            }
            const bool measured = vrItem.actor && vrItem.actor == dx::pawn::Weapon(player) && std::abs(world->timeSeconds - vrItem.time) < 0.25;
            if (!measured) {
                return true;
            }
            dx::UClass* casing = dx::objects::findClass("DeusEx.ShellCasing");
            dx::UClass* bigCasing = dx::objects::findClass("DeusEx.ShellCasing2");
            if ((casing && cls->isChildOf(casing)) || (bigCasing && cls->isChildOf(bigCasing))) {
                location = vrItem.port + vrItem.axes.yAxis * 1.5f;
            } else if (cls->name == dx::Name("MuzzleFlash")) {
                const uint32_t* silenced = vrField<uint32_t>(spawner, "bHasSilencer");
                if (vrEnhanced && silenced && *silenced) {
                    return false;
                }
                location = vrItem.muzzle + vrItem.axes.xAxis * 4.0f;
            } else if (cls->name == dx::Name("Tracer")) {
                const dx::Vector eyes = dx::actor::Location(player) + dx::Vector { 0, 0, dx::pawn::BaseEyeHeight(player) };
                const dx::Vector target = eyes + dx::rotationVector(rotation) * std::max((vrTarget - eyes).size(), 200.0f);
                const dx::Vector way = (target - vrItem.muzzle).normal();
                // It would burst on the player's own body.
                dx::Vector place = vrItem.muzzle + way * 4.0f;
                const float body = dx::actor::CollisionRadius(player) + 12.0f;
                for (int i = 0; i < 12; i++) {
                    const dx::Vector gap = place - dx::actor::Location(player);
                    if (gap.x * gap.x + gap.y * gap.y > body * body) {
                        break;
                    }
                    place += way * 6.0f;
                }
                location = place;
                rotation = dx::vectorRotation(way);
            } else {
                return true;
            }
            if (vrTest[1].used) {
                SDL_Log("DeusExXR_VR: %s at %.0f %.0f %.0f, muzzle %.0f %.0f %.0f, eyes %.0f %.0f %.0f", cls->name.c_str(),
                    static_cast<double>(location.x), static_cast<double>(location.y), static_cast<double>(location.z),
                    static_cast<double>(vrItem.muzzle.x), static_cast<double>(vrItem.muzzle.y), static_cast<double>(vrItem.muzzle.z),
                    static_cast<double>(vrHeadCamera.location.x), static_cast<double>(vrHeadCamera.location.y), static_cast<double>(vrHeadCamera.location.z));
            }
            return true;
        }

        static float vrChance()
        {
            return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
        }

        dx::Vector vrMouth() const
        {
            const dx::Coords& head = vrHeadCamera.axes;
            return vrHeadCamera.location + head.xAxis * (16.0f + vrChance() * 4.0f) - head.zAxis * 8.0f + head.yAxis * (vrChance() * 8.0f - 4.0f);
        }

        // Medkits and bioelectric cells only make a sound in the game.
        void vrHearItem(std::string_view sound)
        {
            const bool heals = sound.find("MedicalHiss") != std::string_view::npos;
            if (heals || sound.find("BioElectricHiss") != std::string_view::npos) {
                vrUsedAt = world->timeSeconds;
                vrUsedColour = heals ? dx::Vector { 0.12f, 0.36f, 0.85f } : dx::Vector { 0.75f, 0.52f, 0.10f };
            }
        }

        // A rebreather lets out a stream of bubbles with every breath.
        void vrBreathe(dx::UObject* player)
        {
            dx::UObject* zone = reinterpret_cast<const dx::PointRegion*>(dx::pawn::HeadRegion(player))->zone;
            dx::UClass* bubble = dx::objects::findClass("DeusEx.AirBubble");
            const double now = world->timeSeconds;
            if (!zone || !dx::zoneinfo::bWaterZone(zone) || !bubble || std::fmod(now, 2.8) > 1.0 || std::abs(now - vrBubbleAt) < 0.07 || !vrWearing(player, "DeusEx.Rebreather")) {
                return;
            }
            vrBubbleAt = now;
            // The valves are on both sides of the mask.
            const float side = vrChance() < 0.5f ? -5.0f : 5.0f;
            world->spawn(bubble, player, {}, vrMouth() + vrHeadCamera.axes.yAxis * side, {}, nullptr, false);
        }

        static bool vrWearing(dx::UObject* player, const char* name)
        {
            dx::UClass* wanted = dx::objects::findClass(name);
            if (!wanted) {
                return false;
            }
            dx::vm::Call wearing(player, dx::Name("UsingChargedPickup"));
            wearing.obj(wanted).run();
            return wearing.returnValue() && *reinterpret_cast<const uint32_t*>(wearing.returnValue()) != 0;
        }

        // The cloak augmentation or adaptive armour hides the player from people.
        static bool vrCloaked(dx::UObject* player)
        {
            dx::UClass* cloak = dx::objects::findClass("DeusEx.AugCloak");
            dx::UObject* system = dx::deusexplayer::AugmentationSystem(player);
            if (cloak && system && !system->destroyed) {
                dx::vm::Call level(system, dx::Name("GetAugLevelValue"));
                level.obj(cloak).run();
                if (level.returnValue() && *reinterpret_cast<const float*>(level.returnValue()) >= 0.0f) {
                    return true;
                }
            }
            return vrWearing(player, "DeusEx.AdaptiveArmor");
        }

        // The game gives the player's own cloak no look. Here the hand and what it holds get the moving static
        // of its cloaked enemies, but brighter, so that they can still be used.
        void drawVrCloaked(dx::UObject* actor, const dx::EyeView& eye, float brightness = VrCloakGlow)
        {
            // The game's numbers for a see-through surface and a see-through object.
            constexpr uint32_t translucentFlag = 4;
            constexpr uint8_t translucentStyle = 3;
            static const std::string staticName = "Effects.UserInterface.WhiteStatic";
            dx::UObject* shimmer = dx::objects::loadObject(staticName, dx::objects::findClass("Engine.Texture"));
            const auto* mesh = dx::cast<dx::UMesh>(dx::actor::Mesh(actor));
            if (!shimmer || !mesh) {
                renderer->drawEyeActor(actor, eye);
                return;
            }
            // Parts that glow, such as the muzzle flash, stay as they are.
            std::array<bool, 8> glows {};
            for (const dx::MeshTriangle& triangle : mesh->triangles()) {
                if (triangle.textureIndex >= 0 && triangle.textureIndex < 8 && (triangle.polyFlags & translucentFlag)) {
                    glows[static_cast<size_t>(triangle.textureIndex)] = true;
                }
            }
            std::array<dx::UObject*, 8> skins {};
            for (int i = 0; i < 8; i++) {
                dx::UObject*& skin = dx::actor::MultiSkins(actor, i);
                skins[static_cast<size_t>(i)] = skin;
                if (!glows[static_cast<size_t>(i)] && !(skin && skin->name == dx::Name("BlackMaskTex"))) {
                    skin = shimmer;
                }
            }
            dx::UObject* skin = dx::actor::Skin(actor);
            const uint8_t style = dx::actor::Style(actor);
            const float glow = dx::actor::ScaleGlow(actor);
            const uint32_t unlit = dx::actor::bUnlit(actor);
            dx::actor::Skin(actor) = shimmer;
            dx::actor::Style(actor) = translucentStyle;
            dx::actor::ScaleGlow(actor) = brightness;
            dx::actor::bUnlit(actor) = 1;
            renderer->drawEyeActor(actor, eye);
            for (int i = 0; i < 8; i++) {
                dx::actor::MultiSkins(actor, i) = skins[static_cast<size_t>(i)];
            }
            dx::actor::Skin(actor) = skin;
            dx::actor::Style(actor) = style;
            dx::actor::ScaleGlow(actor) = glow;
            dx::actor::bUnlit(actor) = unlit;
        }

        // Tech goggles, the vision augmentation and drink paint patterns over the flat screen. On the panel in front of
        // the player that would be a box, so they are kept off it and drawn over the whole view.
        void vrFindVision(dx::UObject* player)
        {
            vrVision = {};
            dx::UObject** hud = player ? vrField<dx::UObject*>(dx::extension::rootWindow(), "hud") : nullptr;
            dx::UObject** display = hud ? vrField<dx::UObject*>(*hud, "augDisplay") : nullptr;
            const uint32_t* active = display ? vrField<uint32_t>(*display, "bVisionActive") : nullptr;
            const int32_t* level = active ? vrField<int32_t>(*display, "visionLevel") : nullptr;
            const float* reach = active ? vrField<float>(*display, "visionLevelValue") : nullptr;
            if (active && *active && level && reach) {
                vrVision.on = true;
                vrVision.display = *display;
                vrVision.level = *level;
                vrVision.reach = *reach;
            }
            if (hud && *hud && dx::deusexplayer::drugEffectTimer(player) > 0) {
                vrVision.hud = *hud;
                vrVision.haze = dx::window::Background(*hud);
            }
        }

        void drawVrVision(dx::UObject* player, const dx::EyeView& eye)
        {
            dx::UClass* people = dx::objects::findClass("DeusEx.ScriptedPawn");
            dx::UClass* bodies = dx::objects::findClass("DeusEx.DeusExCarcass");
            dx::UClass* flesh = dx::objects::findClass("DeusEx.FleshFragment");
            if (vrVision.on && vrVision.level >= 1) {
                bool first = true;
                for (dx::UObject* actor : world->actors) {
                    if (!actor || actor->destroyed || !actor->data || dx::actor::bHidden(actor)
                        || !((people && actor->cls->isChildOf(people)) || (bodies && actor->cls->isChildOf(bodies)) || (flesh && actor->cls->isChildOf(flesh)))) {
                        continue;
                    }
                    // Warm bodies: near ones through walls, others when in sight.
                    const dx::Vector& place = dx::actor::Location(actor);
                    if ((place - dx::actor::Location(player)).size() > vrVision.reach && !world->fastLineCheck(place, vrHeadCamera.location)) {
                        continue;
                    }
                    if (first) {
                        renderer->clearEyeDepth();
                        first = false;
                    }
                    drawVrCloaked(actor, eye, 2.0f);
                }
            }
            if (vrVision.on) {
                // The game makes green four times as strong and drops the rest. That is right for a box on a screen, but
                // glaring all around the player, and hides detail.
                renderer->tintEye({ 0.45f, 1.7f, 0.45f });
                renderer->tintEye({ 1.0f, 1.45f, 1.0f });
            }
            renderer->tintEye(dx::cast<dx::UTexture>(vrVision.haze), eye);
        }

        // Where the beam leaves a held gun whose laser is on: a mount under the barrel. The crossbow's is on top,
        // because the fist is in front of the stock.
        bool vrFindLaserPlace(dx::UObject* gun)
        {
            struct Mount {
                const char* mesh;
                // Two corners of the model that the mount moves with, and its place from the middle between them.
                int32_t corners[2];
                dx::Vector offset;
            };
            static const std::array<Mount, 6> mounts { {
                { "Glock", { 42, 42 }, { -0.8f, 1.5f, -0.6f } },
                { "StealthPistol", { 142, 143 }, { 0.5f, 0, 0 } },
                { "AssaultGun", { 227, 227 }, { -0.2f, 0.4f, -0.3f } },
                { "SniperRifle", { 52, 128 }, { -1.0f, 0, -0.4f } },
                { "PlasmaRifle", { 55, 58 }, { 0, 0, -0.3f } },
                { "MiniCrossbow", { 118, 118 }, { -0.4f, -0.4f, 0.5f } },
            } };
            const auto* mesh = dx::cast<dx::UMesh>(dx::actor::Mesh(gun));
            const auto mount = std::find_if(mounts.begin(), mounts.end(), [&](const Mount& m) { return mesh && mesh->name == dx::Name(m.mesh); });
            if (mount == mounts.end() || mesh->frameVerts <= std::max(mount->corners[0], mount->corners[1])) {
                return false;
            }
            std::vector<dx::Vector> pose;
            mesh->framePose(dx::actor::AnimSequence(gun), dx::actor::AnimFrame(gun), pose);
            const dx::Vector place = (pose[static_cast<size_t>(mount->corners[0])] + pose[static_cast<size_t>(mount->corners[1])]) * 0.5f + mount->offset;
            const dx::Vector turned = dx::untransformVector(dx::rotationAxes(dx::actor::Rotation(gun)), place);
            vrLaserMount = dx::actor::Location(gun) + dx::actor::PrePivot(gun) + turned * dx::actor::DrawScale(gun);
            return true;
        }

        void vrFindLaserMount(dx::UObject* gun)
        {
            dx::UClass* gunClass = dx::objects::findClass("DeusEx.DeusExWeapon");
            if (vrEnhanced && gunClass && gun->cls->isChildOf(gunClass) && dx::deusexweapon::bLasing(gun) && vrFindLaserPlace(gun)) {
                vrLaserGun = gun;
            }
        }

        // The game shows only the laser's dot. In VR a faint beam leads to it from the gun.
        void drawVrBeam(const dx::EyeView& eye)
        {
            dx::UObject** emitter = vrField<dx::UObject*>(vrLaserGun, "Emitter");
            const uint32_t* lit = emitter ? vrField<uint32_t>(*emitter, "bIsOn") : nullptr;
            dx::UObject** dot = lit && *lit ? vrField<dx::UObject*>(*emitter, "spot") : nullptr;
            if (dot && *dot && !(*dot)->destroyed && (*dot)->data) {
                renderer->drawEyeBeam(vrLaserMount, dx::actor::Location(*dot), VrBeamColour, eye);
            }
        }

        static dx::UObject* vrAugmentation(dx::UObject* player, const char* name)
        {
            dx::UObject* system = player ? dx::deusexplayer::AugmentationSystem(player) : nullptr;
            dx::UClass* wanted = dx::objects::findClass(name);
            if (!system || system->destroyed || !wanted) {
                return nullptr;
            }
            dx::vm::Call found(system, dx::Name("FindAugmentation"));
            found.obj(wanted).run();
            return found.returnValue() ? *reinterpret_cast<dx::UObject**>(found.returnValue()) : nullptr;
        }

        static bool vrAugmentationOn(dx::UObject* player, const char* name)
        {
            const uint32_t* active = vrField<uint32_t>(vrAugmentation(player, name), "bIsActive");
            return active && *active;
        }

        // The game's damage display knows what hit the player, from where, and that some of it was absorbed.
        void vrFindShieldHits(dx::UObject* player)
        {
            dx::UObject** hud = vrField<dx::UObject*>(dx::extension::rootWindow(), "hud");
            dx::UObject** display = hud ? vrField<dx::UObject*>(*hud, "damageDisplay") : nullptr;
            float* absorbed = display ? vrField<float>(*display, "absorptionPercent") : nullptr;
            const dx::UProperty* icons = absorbed ? (*display)->cls->findProperty(dx::Name("iconInfo")) : nullptr;
            if (!icons || !icons->structType) {
                return;
            }
            const dx::UProperty* activeField = icons->structType->findProperty(dx::Name("bActive"));
            const dx::UProperty* timeField = icons->structType->findProperty(dx::Name("initTime"));
            const dx::UProperty* yawField = icons->structType->findProperty(dx::Name("hitDir"));
            const dx::UProperty* middleField = icons->structType->findProperty(dx::Name("bHitCenter"));
            if (!activeField || !timeField || !yawField || !middleField) {
                return;
            }
            const float strength = 0.5f + 0.5f * std::clamp(*absorbed, 0.0f, 1.0f);
            const double now = world->timeSeconds;
            bool showing = false;
            for (size_t i = 0; i < vrHitTimes.size(); i++) {
                const uint8_t* icon = (*display)->propertyAddress(dx::Name("iconInfo"), static_cast<int32_t>(i));
                if (!icon || !*reinterpret_cast<const uint32_t*>(icon + activeField->offset)) {
                    vrHitTimes[i] = -1;
                    continue;
                }
                showing = true;
                const float time = *reinterpret_cast<const float*>(icon + timeField->offset);
                if (time == vrHitTimes[i]) {
                    continue;
                }
                vrHitTimes[i] = time;
                // Electricity, fire and explosions, bullets, and the gas and radiation that a hazmat suit keeps out.
                // Burning hurts from everywhere, but the game shows those flames itself.
                const bool everywhere = *reinterpret_cast<const uint32_t*>(icon + middleField->offset) != 0;
                if (*absorbed <= 0.0f || i == 1 || (i == 2 && everywhere)) {
                    continue;
                }
                const bool fumes = i >= 3 && i <= 5;
                if (fumes) {
                    // A cloud hurts many times a second.
                    if (now - vrFumesAt > 0.6 || now < vrFumesAt) {
                        vrFumesAt = now;
                        vrShieldHits.push_back({ {}, { 0.20f, 0.55f, 0.14f }, now, strength });
                    }
                    continue;
                }
                dx::Vector from;
                if (!everywhere) {
                    const auto yaw = static_cast<int32_t>(*reinterpret_cast<const float*>(icon + yawField->offset));
                    from = dx::rotationVector({ 0, (dx::actor::Rotation(player).yaw + yaw) & 65535, 0 });
                }
                const dx::Vector color = i == 6 ? dx::Vector { 0.30f, 0.45f, 0.70f } : i == 0 ? dx::Vector { 0.15f, 0.55f, 0.70f } : dx::Vector { 0.70f, 0.38f, 0.12f };
                vrShieldHits.push_back({ from, color, now, strength });
            }
            // Turret bullets have no icon in the game. Without one its number is never shown, only kept.
            if (!showing && *absorbed > 0.0f) {
                *absorbed = 0.0f;
                vrShieldHits.push_back({ {}, { 0.30f, 0.45f, 0.70f }, now, strength });
            }
            std::erase_if(vrShieldHits, [&](const game::vreffects::ShieldHit& hit) {
                return now < hit.start || now - hit.start >= static_cast<double>(game::vreffects::ShieldSeconds);
            });
            constexpr size_t most = 4;
            if (vrShieldHits.size() > most) {
                vrShieldHits.erase(vrShieldHits.begin(), vrShieldHits.end() - static_cast<std::ptrdiff_t>(most));
            }
        }

        // What the active augmentations look like in this frame, the same for both eyes.
        void vrUpdateEffects(dx::UObject* player, bool playing)
        {
            vrHealGlow = 0;
            vrStreaks = 0;
            if (!vrEnhanced || !player) {
                vrShieldHits.clear();
                vrHealedAt = -10;
                return;
            }
            const double now = world->timeSeconds;
            if (vrHealedAt > now) {
                vrHealedAt = -10;
            }
            if (vrAugmentationOn(player, "DeusEx.AugHealing")) {
                vrHealedAt = now;
            }
            if (!playing) {
                return;
            }
            vrFindShieldHits(player);
            vrBreathe(player);
            vrHealGlow = std::clamp(1.0f - static_cast<float>(now - vrHealedAt) * 2.0f, 0.0f, 1.0f);
            vrVelocity = dx::actor::Velocity(player);
            const float speed = std::sqrt(vrVelocity.dot(vrVelocity));
            vrTravelled = std::fmod(vrTravelled + speed * std::min(vrSession->frameDelta(), 0.05f), 42000.0f);
            if (vrAugmentationOn(player, "DeusEx.AugSpeed")) {
                vrStreaks = std::clamp((speed - 180.0f) / 220.0f, 0.0f, 1.0f);
            }
        }

        void drawVrEffects(dx::UObject* player, const dx::EyeView& eye)
        {
            std::vector<dx::GlowPoint> glow;
            for (const game::vreffects::ShieldHit& hit : vrShieldHits) {
                game::vreffects::addShieldHit(glow, hit, eye.headLocation, world->timeSeconds);
            }
            if (vrHealGlow > 0.0f && vrHands[1].tracked) {
                const vr::EyeCamera hand = vr::composeEye(vrBodyLocation(player), vrViewYaw(player), vrAnchor, vrHands[1].aim);
                const float beat = 0.5f - 0.5f * std::cos(static_cast<float>(std::fmod(world->timeSeconds, 1.0)) * 2.0f * dx::Pi);
                game::vreffects::addHandGlow(glow, hand.location, eye.location, { 0.10f, 0.30f, 0.75f }, vrHealGlow * (0.25f + 0.75f * beat));
            }
            const auto since = static_cast<float>(world->timeSeconds - vrUsedAt);
            if (since >= 0.0f && since < 1.2f && vrHands[1].tracked) {
                const vr::EyeCamera hand = vr::composeEye(vrBodyLocation(player), vrViewYaw(player), vrAnchor, vrHands[1].aim);
                game::vreffects::addHandGlow(glow, hand.location, eye.location, vrUsedColour, since < 0.15f ? since / 0.15f : 1.0f - (since - 0.15f) / 1.05f);
            }
            dx::UObject* held = dx::deusexplayer::inHand(player);
            if (held && !held->destroyed && held == vrItem.actor && dx::vm::stateName(held) == dx::Name("UseIt")) {
                const bool pick = held->cls->name == dx::Name("Lockpick");
                if (pick || held->cls->name == dx::Name("Multitool")) {
                    game::vreffects::addSparks(glow, vrItem.muzzle, eye.location, pick ? dx::Vector { 0.75f, 0.45f, 0.12f } : dx::Vector { 0.15f, 0.55f, 0.75f }, world->timeSeconds);
                }
            }
            game::vreffects::addSpeedStreaks(glow, eye.headLocation, vrHeadCamera.axes.xAxis, vrVelocity, vrTravelled, vrStreaks);
            renderer->drawEyeGlow(glow, eye);
        }

        void vrFindRays(dx::UObject* player)
        {
            std::vector<game::vrtracker::Ray> rays;
            if (vrTracker && player) {
                const dx::Vector body = dx::actor::Location(player);
                vrCompletion.update(*world, player, VrMetre);
                rays = vrCompletion.rays(body, VrMetre);
                // What is this close needs no pointing out, and the light would cover the crosshair.
                std::erase_if(rays, [&](const game::vrtracker::Ray& ray) {
                    return (ray.end - body).size() <= VrRayNearest * VrMetre;
                });
                game::vrtracker::placeRays(rays, vrRays, body, VrMetre);
            }
            vrRays = std::move(rays);
        }

        void drawVrRays(const dx::EyeView& eye)
        {
            std::vector<dx::GlowPoint> glow;
            const float pixel = (eye.tanRight - eye.tanLeft) / static_cast<float>(vrSession->width());
            for (const game::vrtracker::Ray& ray : vrRays) {
                game::vrtracker::addRay(glow, ray, eye.location, eye.headLocation, pixel, VrMetre);
            }
            renderer->drawEyeGlow(glow, eye, true);
        }

        dx::UObject* vrGoalsScreen() const
        {
            dx::UObject* root = dx::extension::rootWindow();
            if (!vrTracker || !vrGui || !vrMenuPlaced || !root || root->destroyed) {
                return nullptr;
            }
            dx::vm::Call top(root, dx::Name("GetTopWindow"));
            if (!top.valid()) {
                return nullptr;
            }
            top.run();
            dx::UObject* shown = *reinterpret_cast<dx::UObject**>(top.returnValue());
            return shown && !shown->destroyed && shown->cls->name == dx::Name("PersonaScreenGoals") ? shown : nullptr;
        }

        vr::Panel vrSidePanel() const
        {
            vr::Panel panel;
            panel.side = true;
            panel.followsHead = false;
            panel.sheetWidth = vr::Session::SideWidth;
            panel.sheetHeight = vr::Session::SideHeight;
            // As large as the goals screen beside it.
            constexpr float scale = VrPanelWidth / static_cast<float>(vr::Session::SheetWidth);
            panel.width = scale * static_cast<float>(vr::Session::SideWidth);
            panel.height = scale * static_cast<float>(vr::Session::SideHeight);
            panel.yaw = vrMenuYaw - VrSideTurn;
            const dx::Vector along { std::cos(vrMenuYaw), 0, -std::sin(vrMenuYaw) };
            const dx::Vector turned { std::cos(panel.yaw), 0, -std::sin(panel.yaw) };
            panel.position = vrMenuPosition + along * VrSideEdge + turned * (panel.width / 2);
            return panel;
        }

        // Returns whether the hand points at the tracker, which then gets its trigger.
        bool vrPointAtTracker(dx::UObject* player, const vr::HandState& hand)
        {
            vrSidePointer.shown = false;
            if (!player || !hand.tracked || !vrGoalsScreen()) {
                return false;
            }
            const vr::Panel panel = vrSidePanel();
            const vr::PanelHit hit = vr::pointAtPanel(hand.aim.position, -hand.aim.back, panel.position, panel.yaw, panel.width, panel.height);
            if (!hit.hit) {
                return false;
            }
            vrSidePointer = { true, hit.u * static_cast<float>(game::vrtracker::PageWidth), hit.v * static_cast<float>(game::vrtracker::PageHeight) };
            if (vrPressed(vrPointerHand, vr::BUTTON_Trigger)) {
                vrPressTracker(player, vrSidePointer.x, vrSidePointer.y);
            }
            return true;
        }

        void vrPressTracker(dx::UObject* player, float x, float y)
        {
            const dx::Vector body = dx::actor::Location(player);
            if (vrCompletion.press(game::vrtracker::spotAt(vrCompletion.page(body, VrMetre), x, y), body)) {
                static const dx::Name nameSound("PlaySound");
                if (dx::UObject* click = dx::objects::loadObject("DeusExSounds.UserInterface.Menu_Press", dx::objects::findClass("Engine.Sound"))) {
                    dx::vm::Call(player, nameSound).obj(click).run();
                }
            }
        }

        // Beside the goals screen and turned towards the player, in the colours that the player chose for it.
        void drawVrTracker(dx::UObject* player)
        {
            if (!player || !vrGoalsScreen() || !vrSession->beginSide()) {
                return;
            }
            game::vrtracker::Colours colours;
            dx::UObject** manager = vrField<dx::UObject*>(player, "ThemeManager");
            dx::UObject* theme = nullptr;
            if (manager && *manager) {
                dx::vm::Call current(*manager, dx::Name("GetCurrentHUDColorTheme"));
                current.run();
                theme = *reinterpret_cast<dx::UObject**>(current.returnValue());
            }
            auto themed = [&](const char* name) -> dx::LinearColor {
                if (!theme) {
                    return {};
                }
                dx::vm::Call colour(theme, dx::Name("GetColorFromName"));
                colour.n(dx::Name(name)).run();
                const auto* c = reinterpret_cast<const dx::Color*>(colour.returnValue());
                return { static_cast<float>(c->r) / 255.0f, static_cast<float>(c->g) / 255.0f, static_cast<float>(c->b) / 255.0f, 1 };
            };
            colours.background = themed("HUDColor_Background");
            colours.border = themed("HUDColor_Borders");
            colours.title = themed("HUDColor_TitleText");
            colours.header = themed("HUDColor_HeaderText");
            colours.text = themed("HUDColor_NormalText");
            colours.face = themed("HUDColor_ButtonFace");
            colours.focus = themed("HUDColor_ButtonTextFocus");
            dx::vm::Call seeThrough(player, dx::Name("GetHUDBackgroundTranslucency"));
            if (seeThrough.valid()) {
                seeThrough.run();
                colours.seeThrough = *reinterpret_cast<const uint32_t*>(seeThrough.returnValue()) != 0;
            }
            renderer->beginSheet(vr::Session::SideWidth, vr::Session::SideHeight);
            game::vrtracker::drawPage(renderer->canvas(), vrCompletion.page(dx::actor::Location(player), VrMetre), colours, vrSidePointer);
            renderer->endSheet();
            saveVrShot(".side.bmp");
            vrSession->endSide();

            vrSession->showPanel(vrSidePanel());
        }

        // Regeneration turns the whole view blue every second. The light on the hand says the same.
        dx::Vector vrFlashFog(dx::UObject* player) const
        {
            dx::Vector fog = dx::playerpawn::FlashFog(player);
            if (vrEnhanced && world->timeSeconds - vrHealedAt < 3.0) {
                dx::UObject* zone = reinterpret_cast<const dx::PointRegion*>(dx::pawn::HeadRegion(player))->zone;
                const float usual = dx::playerpawn::ConstantGlowFog(player).z + (zone ? dx::zoneinfo::ViewFog(zone).z : 0.0f);
                fog.z = std::min(fog.z, usual);
            }
            return fog;
        }

        // Zero is a perfect aim. It shrinks while standing still.
        float vrSpread(dx::UObject* player) const
        {
            dx::UObject* held = dx::deusexplayer::inHand(player);
            dx::UClass* gunClass = dx::objects::findClass("DeusEx.DeusExWeapon");
            if (held && !held->destroyed && held->cls && gunClass && held->cls->isChildOf(gunClass) && !dx::deusexweapon::bHandToHand(held)) {
                return std::clamp(dx::deusexweapon::currentAccuracy(held), 0.0f, 1.0f);
            }
            return 0;
        }

        // Where a shot would land, drawn into each eye so that it sits at the target's distance.
        void drawVrCrosshair(dx::UObject* player, const dx::EyeView& eye)
        {
            const dx::Vector place = dx::transformVector(eye.axes, vrTarget - eye.location);
            if (place.x <= 4.0f) {
                return;
            }
            const float width = static_cast<float>(vrSession->width());
            const float height = static_cast<float>(vrSession->height());
            const float scale = width / (eye.tanRight - eye.tanLeft);
            const float x = std::round((place.y / place.x - eye.tanLeft) * scale);
            const float y = std::round((eye.tanUp - place.z / place.x) * height / (eye.tanUp - eye.tanDown));
            if (vrMarkSeen) {
                // The flat screen is 640 units and 75 degrees wide.
                drawVrBrackets(player, x, y, 0.0024f * VrMarkSize * scale);
                return;
            }
            // The gap shows the current accuracy here too.
            const float inner = std::round((0.008f + vrSpread(player) * 0.12f) * VrMarkSize * scale);
            const float length = std::round(0.014f * VrMarkSize * scale);
            const std::array<std::array<float, 4>, 4> bars { { { x - inner - length, y - 1, length, 3 }, { x + inner, y - 1, length, 3 }, { x - 1, y - inner - length, 3, length }, { x - 1, y + inner, 3, length } } };
            drawVrBars(bars);
        }

        // The game's own brackets, in the colour it gives to friends and enemies. They replace the plain
        // crosshair over a target, and close in as the aim gets better.
        void drawVrBrackets(dx::UObject* player, float x, float y, float unit)
        {
            const float spread = vrSpread(player);
            const float outer = std::round((spread > 0 ? std::fmax(spread * 80.0f, 13.0f) : 9.0f) * unit);
            const float length = std::round(9 * unit);
            const float half = std::round(length / 2);
            const std::array<std::array<float, 4>, 8> bars { {
                { x - outer, y - 1, length, 3 },
                { x + outer - length, y - 1, length, 3 },
                { x - 1, y - outer, 3, length },
                { x - 1, y + outer - length, 3, length },
                { x - outer - 1, y - half, 3, half * 2 },
                { x + outer - 1, y - half, 3, half * 2 },
                { x - half, y - outer - 1, half * 2, 3 },
                { x - half, y + outer - 1, half * 2, 3 },
            } };
            drawVrBars(bars);
        }

        template <size_t Count>
        void drawVrBars(const std::array<std::array<float, 4>, Count>& bars)
        {
            dx::Canvas2D& target = renderer->canvas();
            for (const auto& [left, top, w, h] : bars) {
                target.drawRect(left - 1, top - 1, w + 2, h + 2, { 0, 0, 0, 0.6f }, dx::BlendStyle::Normal);
            }
            for (const auto& [left, top, w, h] : bars) {
                target.drawRect(left, top, w, h, vrMarkColour, dx::BlendStyle::Normal);
            }
        }

        // Where the weapon points, magnified as much as the game's scope would.
        void drawVrScope(dx::UObject* player, dx::UObject* view, dx::UObject* viewActor)
        {
            if (!vrSession->beginScope()) {
                return;
            }
            constexpr int size = vr::Session::ScopeSize;
            renderer->beginSecondEye(size, size);
            const float edge = vr::Session::ScopeTangent / vr::scopeZoom(dx::pawn::FovAngle(player));
            dx::EyeView eye;
            // Shots leave from here, so the middle of the picture is the point of aim.
            eye.location = dx::actor::Location(player) + dx::Vector { 0, 0, dx::pawn::BaseEyeHeight(player) };
            eye.headLocation = eye.location;
            eye.axes = dx::rotationAxes({ dx::pawn::ViewRotation(player).pitch, dx::pawn::ViewRotation(player).yaw, 0 });
            eye.tanLeft = -edge;
            eye.tanRight = edge;
            eye.tanUp = edge;
            eye.tanDown = -edge;
            renderer->drawEye(world->level, world->actors, eye, viewActor);
            const uint32_t* binoculars = vrField<uint32_t>(view, "bBinocs");
            const dx::Color* lines = vrField<dx::Color>(view, "colLines");
            dx::LinearColor colour { 1, 1, 1, 1 };
            if (lines) {
                colour = { static_cast<float>(lines->r) / 255.0f, static_cast<float>(lines->g) / 255.0f, static_cast<float>(lines->b) / 255.0f, 1 };
            }
            auto marks = [&](const char* name, float x, float y, float width) {
                auto* texture = dx::cast<dx::UTexture>(dx::objects::loadObject(std::string("DeusExUI.UserInterface.") + name, dx::objects::findClass("Engine.Texture")));
                if (texture) {
                    renderer->canvas().drawTile(texture, x, y, width, width, 0, 0, 256, 256, colour, dx::BlendStyle::Masked, true);
                }
            };
            constexpr auto whole = static_cast<float>(size);
            if (binoculars && *binoculars) {
                marks("HUDBinocularCrosshair_1", 0, whole / 4, whole / 2);
                marks("HUDBinocularCrosshair_2", whole / 2, whole / 4, whole / 2);
            } else {
                marks("HUDScopeCrosshair", 0, 0, whole);
                // The scope has marks of its own. The game's coloured ones join them over a target.
                if (vrMarkSeen) {
                    drawVrBrackets(player, whole / 2, whole / 2, 3.0f);
                }
            }
            renderer->endFrame();
            vrSession->roundScope();
            saveVrShot(".scope.bmp");
            vrSession->endScope();
        }

        // Everything flat, drawn once per frame.
        // Adds what is on the body that the player looks at to its label. The caller puts the old name back,
        // because the game uses it for other things too.
        std::string* vrNameBody(dx::UObject* player, std::string& old)
        {
            dx::UObject** target = vrTracker ? vrField<dx::UObject*>(player, "FrobTarget") : nullptr;
            dx::UClass* carcass = dx::objects::findClass("DeusEx.DeusExCarcass");
            if (!target || !*target || (*target)->destroyed || !carcass || !(*target)->isA(carcass)) {
                return nullptr;
            }
            std::string* name = vrField<std::string>(*target, "itemName");
            const uint32_t* animal = vrField<uint32_t>(*target, "bAnimalCarcass");
            if (!name || (animal && *animal)) {
                return nullptr;
            }
            old = *name;
            *name += "\n" + game::vrcompletion::bodyContents(*target);
            return name;
        }

        void drawVrSheet(dx::UObject* player, dx::UObject* canvasActor)
        {
            if (!vrSession->beginSheet()) {
                return;
            }
            if (vrAway && pcVr) {
                // Closing the runtime's menu brings the player back here, so there is nothing to explain.
                vrSession->endSheet();
                return;
            }
            if (vrAway) {
                drawVrReturnSign();
                return;
            }
            renderer->beginSheet(vr::Session::SheetWidth, vr::Session::SheetHeight);
            // These colour the whole view instead of the panel.
            uint32_t* seeing = vrVision.on ? vrField<uint32_t>(vrVision.display, "bVisionActive") : nullptr;
            if (seeing) {
                *seeing = 0;
            }
            if (vrVision.haze) {
                dx::window::Background(vrVision.hud) = nullptr;
            }
            if (player && canvasActor) {
                // The game's windows are drawn in the flash step.
                static const dx::Name namePostRenderFlash("PostRenderFlash");
                static const dx::Name namePostRender("PostRender");
                std::string bodyName;
                std::string* label = vrNameBody(player, bodyName);
                dx::vm::Call(player, namePostRenderFlash).obj(canvasActor).run();
                dx::vm::Call(player, namePostRender).obj(canvasActor).run();
                if (label) {
                    *label = bodyName;
                }
                if (dx::UObject* console = scriptConsole()) {
                    dx::console::FrameX(console) = static_cast<float>(vr::Session::SheetWidth);
                    dx::console::FrameY(console) = static_cast<float>(vr::Session::SheetHeight);
                    dx::vm::Call(console, namePostRender).obj(canvasActor).run();
                }
            }
            if (seeing) {
                *seeing = 1;
            }
            if (vrVision.haze) {
                dx::window::Background(vrVision.hud) = vrVision.haze;
            }
            drawVrNotice();
            renderer->endSheet();
            saveVrShot(".hud.bmp");
            vrSession->endSheet();

            // One panel for now. Separate HUD items will each show their own part of the sheet.
            vr::Panel panel;
            panel.sheetWidth = vr::Session::SheetWidth;
            panel.sheetHeight = vr::Session::SheetHeight;
            const bool menu = vrGui && vrMenuPlaced;
            panel.width = menu && !vrMenuIsAnswers ? VrPanelWidth : VrHudWidth;
            panel.height = menu && !vrMenuIsAnswers ? VrPanelHeight : VrHudHeight;
            if (menu) {
                panel.followsHead = false;
                panel.position = vrMenuPosition;
                panel.yaw = vrMenuYaw;
            } else {
                panel.position = { 0, -VrHudDrop, -VrPanelDistance };
            }
            if (panel.followsHead != vrPanelFollows) {
                vrPanelFollows = panel.followsHead;
                SDL_Log("DeusExXR_VR: panel %s", vrPanelFollows ? "follows the head" : "stays in place");
            }
            vrSession->showPanel(panel);
        }

        // Says for a few seconds that there is a newer version, near the top of whatever is shown.
        void drawVrNotice()
        {
            float strength = 0;
            const std::string words = game::vrupdate::notice(static_cast<double>(SDL_GetTicks()) / 1000.0, strength);
            if (!words.empty()) {
                game::vrtracker::drawNotice(renderer->canvas(), words, strength);
            }
        }

        void saveVrShot(const char* suffix)
        {
            if (pendingShot.empty()) {
                return;
            }
            std::vector<uint8_t> pixels;
            int shotWidth = 0;
            int shotHeight = 0;
            vrSession->prepareRead();
            renderer->readPixels(pixels, shotWidth, shotHeight);
            saveBmp(pendingShot + suffix, pixels, shotWidth, shotHeight);
        }

        // Where the player's eyes are, without the walking bob, which is uncomfortable in a headset.
        dx::Vector vrBodyLocation(dx::UObject* player) const
        {
            if (player && !player->destroyed && !dx::pawn::bBehindView(player) && !dx::playerpawn::ViewTarget(player)) {
                return dx::actor::Location(player) + dx::Vector { 0, 0, dx::pawn::EyeHeight(player) + vrLeanRise } - vrLeanShift * vrLeanShare;
            }
            return viewLocation;
        }

        // Distance from the camera to a body or object, and how far ahead and to the side it is.
        // Game characters fill only the middle of their collision cylinder.
        float vrGapTo(dx::UObject* actor, const dx::Vector& from, const dx::Vector& forward, float& ahead, float& aside) const
        {
            const dx::Vector offset = dx::actor::Location(actor) - from;
            const float radius = dx::isPawn(actor) ? 8.0f : dx::actor::CollisionRadius(actor);
            ahead = offset.x * forward.x + offset.y * forward.y;
            aside = std::max(std::fabs(offset.y * forward.x - offset.x * forward.y) - radius, 0.0f);
            const float level = std::max(std::hypot(offset.x, offset.y) - radius, 0.0f);
            const float height = std::max(std::fabs(offset.z) - dx::actor::CollisionHeight(actor), 0.0f);
            return std::hypot(level, height);
        }

        bool vrSolid(dx::UObject* actor, dx::UObject* player) const
        {
            if (!actor || actor->destroyed || !actor->data || dx::actor::bHidden(actor) || dx::actor::DrawType(actor) != dx::DT_Mesh) {
                return false;
            }
            if (actor == player) {
                return dx::pawn::bBehindView(player) != 0;
            }
            static const dx::Name decorationName("Engine.Decoration");
            return dx::isPawn(actor) || (actor->cls && actor->cls->isChildOf(dx::objects::findClass(decorationName.str())));
        }

        // Cutscenes choose their own camera. Each new shot starts straight ahead of wherever the
        // player is facing, and steps back when somebody would stand in the player's face.
        void vrFollowShot(dx::UObject* player)
        {
            vrShotHidden.clear();
            if (!player || !world || vrOwnsView(player)) {
                vrShot = {};
                return;
            }
            const auto turned = static_cast<int16_t>(viewRotation.yaw - vrShot.yaw);
            const bool cut = !vrShot.active || (viewLocation - vrShot.camera).sizeSquared() > VrMetre * VrMetre || std::abs(static_cast<int>(turned)) > 2731;
            vrShot.camera = viewLocation;
            vrShot.yaw = viewRotation.yaw;
            if (cut) {
                vrShot.active = true;
                vrShot.back = 0;
                vrShot.anchor.recenter(vrHead.position, vrHead.back);
                vrMenuPlaced = false;
            }
            // Security cameras and other remote views stay where they are.
            const bool staged = dx::deusexplayer::ConPlay(player) || !dx::playerpawn::ViewTarget(player);
            if (!staged || dx::pawn::Health(player) <= 0) {
                vrShot.moved = 0;
                return;
            }
            const dx::Vector forward = dx::rotationVector({ 0, viewRotation.yaw, 0 });
            float ahead = 0;
            float aside = 0;
            if (vrShot.back < VrStepBack) {
                bool close = false;
                for (dx::UObject* actor : world->actors) {
                    // Objects only count when a shot starts, so a moving camera glides past them.
                    if (vrSolid(actor, player) && (cut || dx::isPawn(actor)) && vrGapTo(actor, viewLocation, forward, ahead, aside) < VrPersonalSpace
                        && ahead > 0 && aside < ahead) {
                        close = true;
                        break;
                    }
                }
                if (close) {
                    vrShot.back = cut ? VrStepBack : std::min(vrShot.back + VrStepBack * std::min(vrSession->frameDelta(), 0.05f), VrStepBack);
                }
            }
            vrShot.moved = vrShot.back;
            if (vrShot.back > 0) {
                // Stop short of walls.
                constexpr float margin = 10.0f;
                const float reach = vrShot.back + margin;
                dx::CheckResult hit;
                if (world->lineCheck(hit, viewLocation, viewLocation - forward * reach, { 6, 6, 6 }, player, dx::TRACE_World)) {
                    vrShot.moved = std::clamp(hit.time * reach - margin, 0.0f, vrShot.back);
                }
                // Close-ups are taken from between two people. Whoever was behind the camera and is
                // now around it is left out of the picture.
                const dx::Vector place = viewLocation - forward * vrShot.moved;
                for (dx::UObject* actor : world->actors) {
                    if (vrSolid(actor, player) && dx::isPawn(actor)) {
                        vrGapTo(actor, viewLocation, forward, ahead, aside);
                        if (ahead <= 0 && vrGapTo(actor, place, forward, ahead, aside) < VrPersonalSpace) {
                            vrShotHidden.push_back(actor);
                        }
                    }
                }
                const size_t people = vrShotHidden.size();
                for (dx::UObject* actor : world->actors) {
                    if (people && actor && !actor->destroyed && actor->data && !dx::actor::bHidden(actor)
                        && std::find(vrShotHidden.begin(), vrShotHidden.begin() + static_cast<std::ptrdiff_t>(people), dx::actor::Owner(actor)) != vrShotHidden.begin() + static_cast<std::ptrdiff_t>(people)) {
                        vrShotHidden.push_back(actor);
                    }
                }
            }
            if (cut) {
                SDL_Log("DeusExXR_VR: shot at %.0f %.0f %.0f yaw %d, back %.0f of %.0f, left out %d", static_cast<double>(viewLocation.x),
                    static_cast<double>(viewLocation.y), static_cast<double>(viewLocation.z), viewRotation.yaw & 65535,
                    static_cast<double>(vrShot.moved), static_cast<double>(vrShot.back), static_cast<int>(vrShotHidden.size()));
            }
        }

        void renderVr()
        {
            profHudMs = 0.0f;
            frameWidth = vr::Session::SheetWidth;
            frameHeight = vr::Session::SheetHeight;
            dx::extension::setViewportSize(static_cast<float>(frameWidth), static_cast<float>(frameHeight));
            dx::extension::setAimMarksHidden(true);
            dx::Color mark;
            vrMarkSeen = dx::extension::takeAimMarkColor(mark);
            vrMarkColour = { 1, 1, 1, 0.9f };
            if (vrMarkSeen) {
                vrMarkColour = { static_cast<float>(mark.r) / 255.0f, static_cast<float>(mark.g) / 255.0f, static_cast<float>(mark.b) / 255.0f, 0.9f };
            }
            dx::extension::setBackdropHidden(true);
            dx::extension::setDialogueOnTop(true);
            // Text near the middle is easier to read, and streaming to a headset blurs the edges.
            dx::extension::setCutsceneDrop(VrCutsceneDrop);
            if (world) {
                renderer->setTime(world->timeSeconds);
            }
            renderer->setViewportTime(viewportTime);
            viewLocation = {};
            viewRotation = {};
            viewFov = 90;
            const bool hasView = world && world->calcView(viewLocation, viewRotation, viewFov);
            std::array<vr::EyePose, 2> poses;
            if (vrLocateEyes(poses)) {
                vrHead = poses[0];
                vrHead.position = (poses[0].position + poses[1].position) * 0.5f;
                dx::UObject* player = world ? world->player() : nullptr;
                if (player && player->destroyed) {
                    player = nullptr;
                }
                dx::UObject* viewActor = nullptr;
                if (player && !dx::pawn::bBehindView(player)) {
                    viewActor = dx::playerpawn::ViewTarget(player) ? dx::playerpawn::ViewTarget(player) : player;
                }
                dx::UObject* hero = vrPlayer();
                if (hasView) {
                    vrFollowShot(hero);
                }
                if (hero) {
                    vrTrackLean(hero);
                }
                const int32_t yaw = vrViewYaw(hero);
                const dx::Vector body = vrBodyLocation(player) - dx::rotationVector({ 0, yaw, 0 }) * vrShot.moved;
                const vr::Anchor& anchor = vrShot.active ? vrShot.anchor : vrAnchor;
                vrHeadCamera = vr::composeEye(body, yaw, anchor, vrHead);
                const bool aiming = hasView && vrPlaying(hero);
                dx::UObject* scope = aiming ? vrScopeView(hero) : nullptr;
                if (aiming) {
                    const dx::Vector start = dx::actor::Location(hero) + dx::Vector { 0, 0, dx::pawn::EyeHeight(hero) };
                    vrTarget = start + dx::rotationVector(dx::pawn::ViewRotation(hero)) * 8192.0f;
                    dx::CheckResult hit;
                    if (world->lineCheck(hit, start, vrTarget, {}, hero, dx::TRACE_AllColliding | dx::TRACE_OnlyProjActor)) {
                        vrTarget = hit.location;
                    }
                    dx::UObject** lit = vrField<dx::UObject*>(hero, "FrobTarget");
                    if (lit && !scope && vrHands[1].tracked) {
                        const dx::Vector hand = vr::composeEye(vrBodyLocation(hero), yaw, vrAnchor, vrHands[1].aim).location;
                        dx::UObject* item = vrItemAt(hero, vrTarget, vrHeadCamera.location, hand, !*lit);
                        dx::UClass* items = dx::objects::findClass("Engine.Inventory");
                        // People come first, as in the game, and so does something smaller, like a button.
                        const bool keep = *lit && (dx::isPawn(*lit) || (items && !(*lit)->isA(items) && dx::actor::CollisionRadius(*lit) < dx::actor::CollisionRadius(item ? item : *lit)));
                        if (item && !keep) {
                            *lit = item;
                        }
                    }
                }
                dx::UObject* canvasActor = hasView && player ? canvas(frameWidth, frameHeight) : nullptr;
                if (canvasActor) {
                    static const dx::Name namePreRender("PreRender");
                    dx::vm::Call(player, namePreRender).obj(canvasActor).run();
                }
                vrUpdateEffects(hero, aiming);
                vrFindRays(aiming ? hero : nullptr);
                vrFindVision(aiming ? hero : nullptr);
                for (dx::UObject* actor : vrShotHidden) {
                    dx::actor::bHidden(actor) = 1;
                }
                for (size_t i = 0; i < poses.size(); i++) {
                    if (vrSession->beginEye(i)) {
                        if (i == 0) {
                            renderer->beginFrame(vrSession->width(), vrSession->height());
                        } else {
                            renderer->beginSecondEye(vrSession->width(), vrSession->height());
                        }
                        if (hasView) {
                            const vr::EyeCamera camera = vr::composeEye(body, yaw, anchor, poses[i]);
                            dx::EyeView eye;
                            eye.location = camera.location;
                            eye.axes = camera.axes;
                            eye.headLocation = vrHeadCamera.location;
                            eye.tanLeft = poses[i].tanLeft;
                            eye.tanRight = poses[i].tanRight;
                            eye.tanUp = poses[i].tanUp;
                            eye.tanDown = poses[i].tanDown;
                            renderer->drawEye(world->level, world->actors, eye, viewActor);
                            // The headset shows its own controllers while the game is paused.
                            if (canvasActor && viewActor && !vrAway) {
                                // Held items draw themselves from script. Flat drawing there would land in the
                                // eye picture, so it is switched off.
                                static const dx::Name nameRenderOverlays("RenderOverlays");
                                dx::CanvasHooks& hooks = dx::canvasHooks();
                                hooks.target = nullptr;
                                vrEye = &eye;
                                vrLaserGun = nullptr;
                                // Drink narrows the flat game's view, and guns are left out of a narrowed view. The headset's
                                // view never narrows.
                                const bool narrowed = hero && !scope && dx::deusexplayer::drugEffectTimer(hero) > 0;
                                const float angle = narrowed ? dx::pawn::FovAngle(hero) : 0;
                                const float wantedAngle = narrowed ? dx::playerpawn::DesiredFOV(hero) : 0;
                                if (narrowed) {
                                    dx::pawn::FovAngle(hero) = dx::playerpawn::DefaultFOV(hero);
                                    dx::playerpawn::DesiredFOV(hero) = dx::playerpawn::DefaultFOV(hero);
                                }
                                dx::vm::Call(viewActor, nameRenderOverlays).obj(canvasActor).run();
                                if (narrowed) {
                                    dx::pawn::FovAngle(hero) = angle;
                                    dx::playerpawn::DesiredFOV(hero) = wantedAngle;
                                }
                                vrEye = nullptr;
                                if (vrLaserGun) {
                                    drawVrBeam(eye);
                                }
                                hooks.target = &renderer->canvas();
                            }
                            if (aiming) {
                                drawVrVision(hero, eye);
                            }
                            if (aiming && vrEnhanced) {
                                drawVrEffects(hero, eye);
                            }
                            if (!vrRays.empty() && !scope && !vrAway) {
                                drawVrRays(eye);
                            }
                            if (aiming && !scope && !vrAway && dx::deusexplayer::bCrosshairVisible(hero)) {
                                drawVrCrosshair(hero, eye);
                            }
                            if (player && player->hasClassBit(dx::CLS_PlayerPawn)) {
                                renderer->drawScreenFlash(dx::playerpawn::FlashScale(player), vrFlashFog(player));
                            }
                        }
                        renderer->endFrame();
                        saveVrShot(i == 0 ? "" : ".right.bmp");
                    }
                    vrSession->endEye(i);
                }
                for (dx::UObject* actor : vrShotHidden) {
                    dx::actor::bHidden(actor) = 0;
                }
                if (scope) {
                    drawVrScope(hero, scope, viewActor);
                }
                const float hudStart = dx::profNowMs();
                drawVrSheet(player, canvasActor);
                drawVrTracker(hero);
                profHudMs = dx::profNowMs() - hudStart;
                pendingShot.clear();
            }
            vrSession->endFrame();
        }

        void logVrFrame(float tickMs, float drawMs)
        {
            vrTickMs += tickMs;
            vrDrawMs += drawMs;
            vrWorstMs = std::max(vrWorstMs, tickMs + drawMs);
            if (++vrFrames < 360) {
                return;
            }
            const auto count = static_cast<float>(vrFrames);
            const auto& st = renderer->stats();
            SDL_Log("DeusExXR_VR: rate=%.0f missed=%d of %d game=%.2fms eyes=%.2fms worst=%.2fms rightEye(lgt=%.2f occ=%.2f sky=%.2f bsp=%.2f act=%.2f) dc=%d tri=%d",
                static_cast<double>(vrSession->refreshRate()), vrSession->takeMissedFrames(), vrFrames,
                static_cast<double>(vrTickMs / count), static_cast<double>(vrDrawMs / count), static_cast<double>(vrWorstMs),
                static_cast<double>(st.lightsMs), static_cast<double>(st.occludeMs), static_cast<double>(st.skyMs),
                static_cast<double>(st.bspMs), static_cast<double>(st.actorsMs), st.drawCalls, st.triangles);
            vrFrames = 0;
            vrTickMs = 0;
            vrDrawMs = 0;
            vrWorstMs = 0;
        }
#endif

        // Size of the picture that menus and the HUD are drawn into.
        void canvasSize(int& width, int& height) const
        {
#ifdef OPENDEX_HAS_VR
            if (vrSession) {
                width = vr::Session::SheetWidth;
                height = vr::Session::SheetHeight;
                return;
            }
#endif
            SDL_GetWindowSizeInPixels(window, &width, &height);
        }

        std::vector<uint8_t> captureScene(int width, int height)
        {
            dx::Vector location;
            dx::Rotator rotation;
            float fov = 90.0f;
            if (!world || !world->calcView(location, rotation, fov) || width <= 0 || height <= 0) {
                return {};
            }
            int frameW = 0;
            int frameH = 0;
            canvasSize(frameW, frameH);
            if (frameW <= 0 || frameH <= 0) {
                return {};
            }
#ifdef OPENDEX_HAS_VR
            if (vrSession && !vrSession->beginPicture(frameW, frameH)) {
                return {};
            }
#endif
            renderer->beginFrame(frameW, frameH);
            dx::UObject* player = world->player();
            dx::UObject* viewActor = nullptr;
            if (player && !dx::pawn::bBehindView(player)) {
                viewActor = dx::playerpawn::ViewTarget(player) ? dx::playerpawn::ViewTarget(player) : player;
            }
#ifdef OPENDEX_HAS_VR
            if (vrSession) {
                dx::EyeView eye;
                eye.location = location;
                eye.headLocation = location;
                eye.axes = dx::rotationAxes(rotation);
                eye.tanUp = static_cast<float>(frameH) / static_cast<float>(frameW);
                eye.tanDown = -eye.tanUp;
                renderer->drawEye(world->level, world->actors, eye, viewActor);
            } else
#endif
            {
                renderer->drawScene(world->level, world->actors, location, rotation, displayFov(fov, frameW, frameH), viewActor);
            }
            renderer->endFrame();
            renderer->applyBrightness(static_cast<float>(std::atof(dx::config::system().get(videoSection(), "Brightness").value_or("0.5").c_str())));
            std::vector<uint8_t> pixels;
            int shotWidth = 0;
            int shotHeight = 0;
            renderer->readPixels(pixels, shotWidth, shotHeight);
#ifdef OPENDEX_HAS_VR
            if (vrSession) {
                vrSession->endPicture();
            }
#endif
            if (shotWidth <= 0 || shotHeight <= 0 || pixels.size() < static_cast<size_t>(shotWidth) * static_cast<size_t>(shotHeight) * 4) {
                return {};
            }
            int cropWidth = std::min(shotWidth, shotHeight * width / height);
            int cropHeight = std::min(shotHeight, shotWidth * height / width);
            int left = (shotWidth - cropWidth) / 2;
            int top = (shotHeight - cropHeight) / 2;
            std::vector<uint8_t> out(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
            for (int y = 0; y < height; y++) {
                int y0 = top + y * cropHeight / height;
                int y1 = std::max(top + (y + 1) * cropHeight / height, y0 + 1);
                for (int x = 0; x < width; x++) {
                    int x0 = left + x * cropWidth / width;
                    int x1 = std::max(left + (x + 1) * cropWidth / width, x0 + 1);
                    uint32_t sum[3] = {};
                    for (int sy = y0; sy < y1; sy++) {
                        for (int sx = x0; sx < x1; sx++) {
                            const uint8_t* pixel = pixels.data() + (static_cast<size_t>(sy) * static_cast<size_t>(shotWidth) + static_cast<size_t>(sx)) * 4;
                            sum[0] += pixel[0];
                            sum[1] += pixel[1];
                            sum[2] += pixel[2];
                        }
                    }
                    uint32_t count = static_cast<uint32_t>((y1 - y0) * (x1 - x0));
                    uint8_t* target = out.data() + (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
                    target[0] = static_cast<uint8_t>(sum[0] / count);
                    target[1] = static_cast<uint8_t>(sum[1] / count);
                    target[2] = static_cast<uint8_t>(sum[2] / count);
                    target[3] = 255;
                }
            }
            return out;
        }

        void scriptedAction(const std::string& action)
        {
            size_t space = action.find(' ');
            std::string verb = action.substr(0, space);
            std::string rest = space == std::string::npos ? std::string() : action.substr(space + 1);
            if (verb == "press" || verb == "release") {
                uint8_t key = dx::console::keyFromName(rest);
                if (dx::extension::wantsMouse() && (key == dx::IK_LeftMouse || key == dx::IK_RightMouse)) {
                    dx::extension::mouseButton(key, verb == "press");
                } else {
                    handleKey(key, verb == "press");
                }
#ifdef OPENDEX_HAS_VR
            } else if (verb == "vrgrip") {
                std::sscanf(rest.c_str(), "%f %f %f", &vrGrip.x, &vrGrip.y, &vrGrip.z);
            } else if (verb.rfind("vr", 0) == 0) {
                vrTestCommand(verb, rest);
#endif
            } else if (verb == "cursor") {
                float x = 0;
                float y = 0;
                std::sscanf(rest.c_str(), "%f %f", &x, &y);
                dx::extension::mouseMove(x, y);
            } else if (verb == "type") {
                for (char c : rest) {
                    charEvent(c);
                }
            } else if (verb == "ccursor") {
                float x = 0;
                float y = 0;
                std::sscanf(rest.c_str(), "%f %f", &x, &y);
                x += std::floor(static_cast<float>(frameWidth - options.width) * 0.5f);
                y += std::floor(static_cast<float>(frameHeight - options.height) * 0.5f);
                dx::extension::mouseMove(x, y);
            } else if (verb == "mouse") {
                float dx = 0;
                float dy = 0;
                std::sscanf(rest.c_str(), "%f %f", &dx, &dy);
                dx::console::key(dx::IK_MouseX, dx::IST_Axis, dx);
                dx::console::key(dx::IK_MouseY, dx::IST_Axis, -dy);
            } else if (verb == "exec") {
                std::string output = dx::console::execute(world ? world->player() : nullptr, rest);
                if (!output.empty()) {
                    std::printf("%s\n", output.c_str());
                }
            } else if (verb == "video") {
                const size_t gap = rest.find(' ');
                if (gap != std::string::npos) {
                    dx::config::system().set(videoSection(), rest.substr(0, gap), rest.substr(gap + 1));
                }
            } else if (verb == "shot") {
                pendingShot = rest;
            } else if (verb == "bench") {
                int warm = 300;
                int count = 900;
                char label[64] = {};
                std::sscanf(rest.c_str(), "%d %d %63s", &warm, &count, label);
                benchWarmup = std::max(warm, 0);
                benchFrames = std::max(count, 1);
                benchLabel = label[0] ? label : "run";
                benchSamples.clear();
                benchSamples.reserve(static_cast<size_t>(benchFrames));
                renderer->setBatchProfiling(true);
                SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "OpenDE_Bench: start label=%s warmup=%d frames=%d", benchLabel.c_str(), benchWarmup, benchFrames);
            } else if (verb == "opt") {
                char key[32] = {};
                int value = 1;
                std::sscanf(rest.c_str(), "%31s %d", key, &value);
                if (std::strcmp(key, "noop") == 0) {
                    dx::vm::skipNoopCalls = value != 0;
                } else if (std::strcmp(key, "vmpropertystep") == 0) {
                    dx::vm::fastPropertyStep = value != 0;
                } else if (std::strcmp(key, "basedactorindex") == 0) {
                    dx::World::useBasedActorIndex = value != 0;
                } else if (std::strcmp(key, "singlescrub") == 0) {
                    dx::World::singleScrub = value != 0;
                } else if (std::strcmp(key, "quadscrub") == 0) {
                    dx::World::quadScrub = value != 0;
                } else if (std::strcmp(key, "shortscrub") == 0) {
                    dx::World::shortScrub = value != 0;
                } else if (std::strcmp(key, "parallelscrub") == 0) {
                    dx::World::parallelScrub = value != 0;
                } else if (std::strcmp(key, "paralleldestroy") == 0) {
                    dx::World::parallelDestroy = value != 0;
                } else if (std::strcmp(key, "classexports") == 0) {
                    dx::objects::cacheClassExports = value != 0;
#ifdef __ANDROID__
                } else if (std::strcmp(key, "liveruntimescrub") == 0) {
                    dx::World::liveRuntimeScrub = value != 0;
                } else if (std::strcmp(key, "provedestroyrelations") == 0) {
                    dx::World::proveDestroyRelations = value != 0;
                } else if (std::strcmp(key, "blockdestroyrelations") == 0) {
                    dx::World::blockDestroyRelations = value != 0;
                } else if (std::strcmp(key, "trackdestroyrelations") == 0) {
                    dx::World::trackDestroyRelations = value != 0;
                } else if (std::strcmp(key, "skipunreferencedscrub") == 0) {
                    dx::World::skipUnreferencedScrub = value != 0;
                } else if (std::strcmp(key, "sequentialrangeindices") == 0) {
                    renderer->setSequentialRangeIndices(value != 0);
                } else if (std::strcmp(key, "indexallactors") == 0) {
                    dx::World::indexAllActors = value != 0;
                } else if (std::strcmp(key, "indexradiusactors") == 0) {
                    dx::World::indexRadiusActors = value != 0;
#endif
                } else if (std::strcmp(key, "basedactorreuse") == 0) {
                    dx::World::reuseBasedActorIndex = value != 0;
                } else if (std::strcmp(key, "cyclepawnindex") == 0) {
                    dx::World::useCyclePawnIndex = value != 0;
                } else if (std::strcmp(key, "uiminimalscale") == 0) {
                    dx::extension::setSkipModalScaleAtMinimum(value != 0);
                } else if (std::strcmp(key, "eyespanlimit") == 0) {
                    renderer->setEyeSpanLimit(value);
                } else if (std::strcmp(key, "eyemeshdetail") == 0) {
                    renderer->setEyeMeshDetail(static_cast<float>(value) * 0.01f);
                } else if (std::strcmp(key, "decalclip") == 0) {
                    renderer->setDecalClipCache(value != 0);
                } else if (std::strcmp(key, "mirrorworker") == 0) {
                    renderer->setParallelMirrorActors(value != 0);
                } else if (std::strcmp(key, "parallelprewarm") == 0) {
                    renderer->setParallelPrewarm(value != 0);
                } else if (std::strcmp(key, "mirrorparallelprewarm") == 0) {
                    renderer->setMirrorParallelPrewarm(value != 0);
                } else if (std::strcmp(key, "parallelmeshemit") == 0) {
                    renderer->setParallelMeshEmit(value != 0);
                } else if (std::strcmp(key, "movermirrorspans") == 0) {
                    renderer->setMoverMirrorSpans(value != 0);
                } else if (std::strcmp(key, "fastscripts") == 0) {
                    dx::vm::setOptionalScriptOverridesEnabled(value != 0);
                } else if (std::strcmp(key, "filterimmortalrefs") == 0) {
                    dx::World::filterImmortalRefs = value != 0;
                } else if (std::strcmp(key, "fastdecalandclean") == 0) {
                    dx::World::fastDecalAndClean = value != 0;
                } else if (std::strcmp(key, "parallelgather") == 0) {
                    renderer->setParallelGather(value != 0);
                } else if (std::strcmp(key, "fastcull") == 0) {
                    renderer->setFastCull(value != 0);
                } else if (std::strcmp(key, "fastprewarm") == 0) {
                    renderer->setFastPrewarm(value != 0);
                } else if (std::strcmp(key, "fasttick") == 0) {
                    dx::World::fastTick = value != 0;
                    renderer->setFastTick(value != 0);
                } else if (std::strcmp(key, "skyactorworker") == 0) {
                    renderer->setParallelSkyActors(value != 0);
                } else if (std::strcmp(key, "skylightscan") == 0) {
                    renderer->setSkyActorsWithLights(value != 0);
                } else if (std::strcmp(key, "lightscanprefetch") == 0) {
                    renderer->setLightScanPrefetch(value != 0);
                } else if (std::strcmp(key, "staticlightshader") == 0) {
                    renderer->setStaticLightShader(value != 0);
                } else if (std::strcmp(key, "litlightmapshader") == 0) {
                    renderer->setLitLightmapShader(value != 0);
                } else if (std::strcmp(key, "bakedlightmapshader") == 0) {
                    renderer->setBakedLightmapShader(value != 0);
                } else if (std::strcmp(key, "streamrangehint") == 0) {
                    renderer->setStreamRangeHint(value != 0);
                } else if (std::strcmp(key, "groupedlightupload") == 0) {
                    renderer->setGroupedLightUpload(value != 0);
                } else if (std::strcmp(key, "actormultitex") == 0) {
                    renderer->setActorMultiTexture(value != 0);
                } else if (std::strcmp(key, "clipactormultitex") == 0) {
                    renderer->setClippedActorTextures(value != 0);
                } else if (std::strcmp(key, "movermirrorindex") == 0) {
                    renderer->setMoverMirrorIndex(value != 0);
                } else if (std::strcmp(key, "bspvisibilitycache") == 0) {
                    renderer->setBspVisibilityCache(value != 0);
                } else if (std::strcmp(key, "bsprangehint") == 0) {
                    renderer->setBspRangeHint(value != 0);
                } else if (std::strcmp(key, "mirrorbspbatch") == 0) {
                    renderer->setMirrorBspBatch(value != 0);
                } else if (std::strcmp(key, "canvasmultitex") == 0) {
                    renderer->canvas().setMultiTextureBatches(value != 0);
                } else if (std::strcmp(key, "canvasfast") == 0) {
                    renderer->canvas().setFastPath(value != 0);
                } else if (std::strcmp(key, "detailfast") == 0) {
                    renderer->setDetailFast(value != 0);
                } else if (std::strcmp(key, "mirrorfast") == 0) {
                    renderer->setMirrorFast(value != 0);
                }
                SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "OpenDE_Bench: opt %s=%d", key, value);
            } else if (verb == "profdetail") {
                if (world) {
                    world->profDetail = rest == "1";
                }
            } else if (verb == "vmprof") {
                dx::vm::startProfile(std::clamp(std::atoi(rest.c_str()), 1, 600));
            } else if (verb == "perfhud") {
                int modeVal = std::clamp(std::atoi(rest.c_str()), 0, 2);
                dx::config::system().set(videoSection(), "PerformanceHUD", std::to_string(modeVal));
                perfOverlay.setMode(static_cast<game::PerfOverlayMode>(modeVal));
#ifdef OPENDE_PGO_GEN
            } else if (verb == "pgodump") {
#ifdef __ANDROID__
                mkdir("/storage/emulated/0/OpenDE/pgo", 0775);
#endif
                __llvm_profile_set_filename("/storage/emulated/0/OpenDE/pgo/opende.profraw");
                errno = 0;
                int rc = __llvm_profile_write_file();
                SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "OpenDE_PGO: __llvm_profile_write_file=%d errno=%d", rc, errno);
#endif
            } else if (verb == "gyro") {
                char sub[32] = {};
                int val = 0;
                int parsed = std::sscanf(rest.c_str(), "%31s %d", sub, &val);
                if (parsed >= 2) {
                    if (std::strcmp(sub, "mode") == 0) {
                        dx::config::system().set(videoSection(), "GyroAimMode", std::to_string(std::clamp(val, 0, 2)));
                        applyGyroOptions();
                    } else if (std::strcmp(sub, "sens") == 0) {
                        dx::config::system().set(videoSection(), "GyroSensitivity", std::to_string(std::clamp(val, 0, 5)));
                        applyGyroOptions();
                    } else if (std::strcmp(sub, "axis") == 0) {
                        dx::config::system().set(videoSection(), "GyroAxisMode", std::to_string(std::clamp(val, 0, 2)));
                        applyGyroOptions();
                    } else if (std::strcmp(sub, "inv") == 0) {
                        dx::config::system().set(videoSection(), "GyroInvertY", std::to_string(val != 0 ? 1 : 0));
                        applyGyroOptions();
                    }
                }
                game::GyroDebugInfo gi = gyroAim.debugInfo();
                const game::GyroSettings& gs = gyroAim.settings();
                SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "OpenDE_Gyro: status backend=%s enabled=%d mode=%d sens=%.2f axis=%d invY=%d rot=%d gyro='%s' grav='%s'(fb=%d,has=%d) samples=%llu/%llu raw=[%.4f,%.4f,%.4f] bias=[%.4f,%.4f,%.4f] up=[%.3f,%.3f,%.3f] out=[%.5f,%.5f]",
                    gi.backend.c_str(),
                    gi.enabled ? 1 : 0,
                    static_cast<int>(gs.mode),
                    static_cast<double>(gs.sensitivity),
                    static_cast<int>(gs.axis),
                    gs.invertY ? 1 : 0,
                    gi.displayRotation,
                    gi.gyroSensorName.c_str(),
                    gi.gravitySensorName.c_str(),
                    gi.usingGravityFallbackAccel ? 1 : 0,
                    gi.hasGravitySample ? 1 : 0,
                    static_cast<unsigned long long>(gi.gyroSamples),
                    static_cast<unsigned long long>(gi.gravitySamples),
                    static_cast<double>(gi.lastScreenGyro[0]),
                    static_cast<double>(gi.lastScreenGyro[1]),
                    static_cast<double>(gi.lastScreenGyro[2]),
                    static_cast<double>(gi.lastBias[0]),
                    static_cast<double>(gi.lastBias[1]),
                    static_cast<double>(gi.lastBias[2]),
                    static_cast<double>(gi.upVec[0]),
                    static_cast<double>(gi.upVec[1]),
                    static_cast<double>(gi.upVec[2]),
                    static_cast<double>(gi.lastOutputYawRad),
                    static_cast<double>(gi.lastOutputPitchRad));
            } else if (verb == "rumble") {
                char sub[32] = {};
                char arg[32] = {};
                int parsed = std::sscanf(rest.c_str(), "%31s %31s", sub, arg);
                if (parsed >= 2) {
                    if (std::strcmp(sub, "test") == 0) {
                        rumble.triggerTestPreset(arg);
                    } else if (std::strcmp(sub, "strength") == 0) {
                        dx::config::system().set(videoSection(), "RumbleStrength", std::to_string(std::clamp(std::atoi(arg), 0, 3)));
                        applyRumbleOptions();
                    } else if (std::strcmp(sub, "target") == 0) {
                        dx::config::system().set(videoSection(), "RumbleTarget", std::to_string(std::clamp(std::atoi(arg), 0, 3)));
                        applyRumbleOptions();
                    } else if (std::strcmp(sub, "touch") == 0) {
                        dx::config::system().set(videoSection(), "TouchHapticsEnabled", std::atoi(arg) != 0 ? "1" : "0");
                        applyRumbleOptions();
                    }
                }
                game::RumbleDebugInfo ri = rumble.debugInfo();
                const game::RumbleSettings& rs = rumble.settings();
                SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "OpenDE_Rumble: status strength=%d target=%d touch=%d pad=%d(sdl=%d,trig=%d) androidCaps=0x%x out=%s ch=%d low=%.2f high=%.2f events=%llu",
                    static_cast<int>(rs.strength),
                    static_cast<int>(rs.target),
                    rs.touchButtonHaptics ? 1 : 0,
                    ri.controllerConnected ? 1 : 0,
                    ri.controllerHasRumble ? 1 : 0,
                    ri.controllerHasTriggerRumble ? 1 : 0,
                    ri.androidCaps,
                    ri.activeOutput.c_str(),
                    ri.activeChannels,
                    static_cast<double>(ri.currentLow),
                    static_cast<double>(ri.currentHigh),
                    static_cast<unsigned long long>(ri.eventsTriggered));
            } else if (verb == "state") {
                dx::UObject* player = world ? world->player() : nullptr;
                if (player) {
                    dx::Vector location = dx::actor::Location(player);
                    std::printf("player at %.1f %.1f %.1f yaw %d state %s health %d\n", static_cast<double>(location.x), static_cast<double>(location.y), static_cast<double>(location.z), dx::actor::Rotation(player).yaw & 65535, dx::vm::stateName(player).c_str(), dx::pawn::Health(player));
                }
            }
        }

#ifdef __ANDROID__
        void pollAndroidDebugBridge(float delta)
        {
            if ((frame % 10) != 0) {
                return;
            }
            const char* extPath = SDL_GetAndroidExternalStoragePath();
            if (!extPath || !*extPath) {
                return;
            }
            std::string cmdPath = "/storage/emulated/0/OpenDE/debug_cmd.txt";
            struct stat cmdStat {};
            if (::stat(cmdPath.c_str(), &cmdStat) != 0) {
                cmdPath = std::string(extPath) + "/debug_cmd.txt";
                if (::stat(cmdPath.c_str(), &cmdStat) != 0) {
                    return;
                }
            }
            const long long cmdStamp = static_cast<long long>(cmdStat.st_mtim.tv_sec) * 1000000000LL + static_cast<long long>(cmdStat.st_mtim.tv_nsec) + static_cast<long long>(cmdStat.st_size);
            if (cmdStamp == lastDebugCmdStamp) {
                return;
            }
            std::FILE* f = std::fopen(cmdPath.c_str(), "rb");
            if (!f) {
                return;
            }
            std::string contents;
            char buf[1024];
            while (std::size_t n = std::fread(buf, 1, sizeof(buf), f)) {
                contents.append(buf, n);
            }
            std::fclose(f);
            if (std::remove(cmdPath.c_str()) != 0) {
                lastDebugCmdStamp = cmdStamp;
            }

            std::string lastExecOut;
            std::size_t start = 0;
            while (start < contents.size()) {
                std::size_t end = contents.find('\n', start);
                std::string line = (end == std::string::npos)
                    ? contents.substr(start)
                    : contents.substr(start, end - start);
                while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
                    line.pop_back();
                }
                if (!line.empty()) {
                    if (line.rfind("exec ", 0) == 0) {
                        lastExecOut = dx::console::execute(world ? world->player() : nullptr, line.substr(5));
                    } else if (line != "state") {
                        scriptedAction(line);
                    }
                }
                if (end == std::string::npos) {
                    break;
                }
                start = end + 1;
            }

            dx::UObject* player = world ? world->player() : nullptr;
            dx::Vector loc = player ? dx::actor::Location(player) : dx::Vector{0.0f, 0.0f, 0.0f};
            int yaw = player ? (dx::actor::Rotation(player).yaw & 65535) : 0;
            int pitch = player ? (dx::pawn::ViewRotation(player).pitch & 65535) : 0;
            int health = player ? dx::pawn::Health(player) : 0;
            std::string pState = player ? dx::vm::stateName(player).c_str() : "";
            std::string lang = dx::config::system().get("Engine.Engine", "Language").value_or("int");
            float fps = delta > 0.0001f ? (1.0f / delta) : 0.0f;

            char jsonBuf[2048];
            std::snprintf(
                jsonBuf,
                sizeof(jsonBuf),
                "{\"frame\":%d,\"fps\":%.1f,\"tickMs\":%.2f,\"renderMs\":%.2f,\"swapMs\":%.2f,\"res\":[%d,%d],\"wantsMouse\":%s,\"touchEditor\":%s,\"lang\":\"%s\",\"hasPlayer\":%s,\"pos\":[%.1f,%.1f,%.1f],\"yaw\":%d,\"pitch\":%d,\"health\":%d,\"playerState\":\"%s\",\"execOut\":\"%s\"}\n",
                frame,
                static_cast<double>(fps),
                static_cast<double>(profTickMs),
                static_cast<double>(profRenderMs),
                static_cast<double>(profSwapMs),
                frameWidth,
                frameHeight,
                dx::extension::wantsMouse() ? "true" : "false",
                touchOverlay.isEditorOpen() ? "true" : "false",
                lang.c_str(),
                player ? "true" : "false",
                static_cast<double>(loc.x),
                static_cast<double>(loc.y),
                static_cast<double>(loc.z),
                yaw,
                pitch,
                health,
                pState.c_str(),
                lastExecOut.c_str()
            );

            std::string outPath = std::string(extPath) + "/debug_state.json";
            if (std::FILE* out = std::fopen(outPath.c_str(), "wb")) {
                std::fwrite(jsonBuf, 1, std::strlen(jsonBuf), out);
                std::fclose(out);
            }
            SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "OpenDE_Debug: %s", jsonBuf);
        }
#endif

        void begin()
        {
            for (const std::string& command : options.commands) {
                dx::console::execute(world ? world->player() : nullptr, command);
            }
            last = SDL_GetPerformanceCounter();
        }

        int run()
        {
            begin();
            while (running) {
                step();
            }
            return 0;
        }

        void recordBench(double perfFreqMs, uint64_t tTick0, uint64_t tTick1, uint64_t tRender0, uint64_t tRender1, uint64_t tSwap0, uint64_t tSwap1)
        {
            uint64_t prevSwap = benchLastSwap;
            benchLastSwap = tSwap1;
            if (benchWarmup < 0 || prevSwap == 0) {
                return;
            }
            if (!world || !world->player() || !pendingMap.empty()) {
                return;
            }
            if (benchWarmup > 0) {
                benchWarmup--;
                return;
            }
            auto ms = [perfFreqMs](uint64_t a, uint64_t b) { return static_cast<float>(static_cast<double>(b - a) / perfFreqMs); };
            const auto& st = renderer->stats();
            BenchSample s {};
            s.frame = ms(prevSwap, tSwap1);
            s.tick = ms(tTick0, tTick1);
            s.render = ms(tRender0, tRender1);
            s.hud = profHudMs;
            s.swap = ms(tSwap0, tSwap1);
            s.sync = world->profSyncMs;
            s.actor = world->profActorMs;
            s.ai = world->profAiMs;
            s.cleanup = world->profCleanupMs;
            s.ext = lastExtMs;
            s.proc = lastProcWaitMs;
            s.pg = st.prewarmGatherMs;
            s.p1 = st.prewarmP1Ms;
            s.p2 = st.prewarmP2Ms;
            s.p3 = st.prewarmP3Ms;
            s.actorVm = world->profTickActorVmMs;
            s.playerVm = world->profTickPlayerVmMs;
            s.physics = world->profTickPhysMs;
            s.basedBuilds = world->profBasedIndexBuilds;
            s.basedReuses = world->profBasedIndexReuses;
            s.lgt = st.lightsMs;
            s.occ = st.occludeMs;
            s.sky = st.skyMs;
            s.bsp = st.bspMs;
            s.act = st.actorsMs;
            s.actC = st.actCandMs;
            s.actE = st.actEmitMs;
            s.actVisibility = st.actVisibilityMs;
            s.actMeshEmit = st.actMeshEmitMs;
            s.actBrushEmit = st.actBrushEmitMs;
            s.actF = st.actFlushMs;
            s.brushFlush = st.actBrushFlushMs;
            s.decalFlush = st.actDecalFlushMs;
            s.meshFlush = st.actMeshFlush;
            s.mirrors = st.mirrorsMs;
            s.moverMirrors = st.moverMirrorsMs;
            s.mirrorOcclusion = st.mirrorOcclusionMs;
            s.mirrorScene = st.mirrorSceneMs;
            s.mirrorViews = st.mirrorViews;
            s.ssao = st.ssaoMs;
            s.fxaa = st.fxaaMs;
            s.ticked = world->profTickedCount;
            s.vmCalls = world->profTickVmCount;
            s.actN = st.actActors;
            s.actB = st.actBatches;
            s.dc = st.drawCalls;
            s.tri = st.triangles;
            s.lmUp = st.lightmapUploads;
            benchSamples.push_back(s);
            if (static_cast<int>(benchSamples.size()) < benchFrames) {
                return;
            }
            benchWarmup = -1;
            renderer->setBatchProfiling(false);
            const size_t n = benchSamples.size();
            std::vector<float> frames;
            frames.reserve(n);
            BenchSample sum {};
            double ticked = 0, vmCalls = 0, actN = 0, actB = 0, dc = 0, tri = 0, lmUp = 0, mirrorViews = 0;
            for (const BenchSample& b : benchSamples) {
                frames.push_back(b.frame);
                sum.frame += b.frame; sum.tick += b.tick; sum.render += b.render; sum.swap += b.swap;
                sum.hud += b.hud;
                sum.sync += b.sync; sum.actor += b.actor; sum.ai += b.ai;
                sum.cleanup += b.cleanup; sum.ext += b.ext; sum.proc += b.proc;
                sum.pg += b.pg; sum.p1 += b.p1; sum.p2 += b.p2; sum.p3 += b.p3;
                sum.actorVm += b.actorVm; sum.playerVm += b.playerVm; sum.physics += b.physics;
                sum.basedBuilds += b.basedBuilds; sum.basedReuses += b.basedReuses;
                sum.lgt += b.lgt; sum.occ += b.occ; sum.sky += b.sky; sum.bsp += b.bsp;
                sum.act += b.act; sum.actC += b.actC; sum.actE += b.actE; sum.actF += b.actF;
                sum.actVisibility += b.actVisibility;
                sum.actMeshEmit += b.actMeshEmit;
                sum.actBrushEmit += b.actBrushEmit;
                sum.brushFlush += b.brushFlush;
                sum.decalFlush += b.decalFlush;
                sum.meshFlush.prepareMs += b.meshFlush.prepareMs;
                sum.meshFlush.uploadMs += b.meshFlush.uploadMs;
                sum.meshFlush.submitMs += b.meshFlush.submitMs;
                sum.mirrors += b.mirrors;
                sum.moverMirrors += b.moverMirrors;
                sum.mirrorOcclusion += b.mirrorOcclusion;
                sum.mirrorScene += b.mirrorScene;
                mirrorViews += b.mirrorViews;
                sum.ssao += b.ssao; sum.fxaa += b.fxaa;
                ticked += b.ticked; vmCalls += b.vmCalls; actN += b.actN; actB += b.actB;
                dc += b.dc; tri += b.tri; lmUp += b.lmUp;
            }
            std::sort(frames.begin(), frames.end());
            auto pct = [&frames, n](double p) { return static_cast<double>(frames[std::min(n - 1, static_cast<size_t>(p * static_cast<double>(n - 1) + 0.5))]); };
            const double inv = 1.0 / static_cast<double>(n);
            const double mean = static_cast<double>(sum.frame) * inv;
            char line[1536];
            const int length = std::snprintf(line, sizeof(line),
                "label=%s n=%zu fps=%.2f frame[mean=%.2f p50=%.2f p95=%.2f p99=%.2f max=%.2f] tick=%.2f[sync=%.2f actor=%.2f ai=%.2f ticked=%.0f vm=%.0f] render=%.2f[lgt=%.2f occ=%.2f sky=%.2f bsp=%.2f act=%.2f c=%.2f e=%.2f f=%.2f ssao=%.2f fxaa=%.2f actors=%.1f batches=%.1f dc=%.0f tri=%.0f lmUp=%.1f hud=%.3f] swap=%.2f flush[brush=%.2f decal=%.2f meshPrepare=%.2f meshUpload=%.2f meshSubmit=%.2f] mirrors[total=%.2f occ=%.2f scene=%.2f views=%.1f moverCollect=%.2f] emit[visibility=%.3f mesh=%.3f brush=%.3f] based[builds=%.2f reuses=%.2f]",
                benchLabel.c_str(), n, 1000.0 / mean, mean, pct(0.50), pct(0.95), pct(0.99), static_cast<double>(frames.back()),
                static_cast<double>(sum.tick) * inv, static_cast<double>(sum.sync) * inv, static_cast<double>(sum.actor) * inv, static_cast<double>(sum.ai) * inv, ticked * inv, vmCalls * inv,
                static_cast<double>(sum.render) * inv, static_cast<double>(sum.lgt) * inv, static_cast<double>(sum.occ) * inv, static_cast<double>(sum.sky) * inv, static_cast<double>(sum.bsp) * inv,
                static_cast<double>(sum.act) * inv, static_cast<double>(sum.actC) * inv, static_cast<double>(sum.actE) * inv, static_cast<double>(sum.actF) * inv,
                static_cast<double>(sum.ssao) * inv, static_cast<double>(sum.fxaa) * inv,
                actN * inv, actB * inv, dc * inv, tri * inv, lmUp * inv, sum.hud * inv,
                static_cast<double>(sum.swap) * inv,
                sum.brushFlush * inv, sum.decalFlush * inv,
                sum.meshFlush.prepareMs * inv, sum.meshFlush.uploadMs * inv, sum.meshFlush.submitMs * inv,
                sum.mirrors * inv, sum.mirrorOcclusion * inv, sum.mirrorScene * inv, mirrorViews * inv,
                sum.moverMirrors * inv, sum.actVisibility * inv, sum.actMeshEmit * inv, sum.actBrushEmit * inv,
                sum.basedBuilds * inv, sum.basedReuses * inv);
            const int detailLen = std::snprintf(line + length, (length >= 0 && static_cast<size_t>(length) < sizeof(line)) ? (sizeof(line) - static_cast<size_t>(length)) : 0,
                " tickDetail[cleanup=%.2f ext=%.2f proc=%.2f] prewarm[g=%.2f p1=%.2f p2=%.2f p3=%.2f]",
                sum.cleanup * inv, sum.ext * inv, sum.proc * inv, sum.pg * inv, sum.p1 * inv, sum.p2 * inv, sum.p3 * inv);
            const int totalLen = length + std::max(0, detailLen);
            if (world->profDetail && totalLen >= 0 && static_cast<size_t>(totalLen) < sizeof(line)) {
                std::snprintf(line + totalLen, sizeof(line) - static_cast<size_t>(totalLen),
                    " tickVm[actorVm=%.3f playerVm=%.3f physics=%.3f]",
                    sum.actorVm * inv, sum.playerVm * inv, sum.physics * inv);
            }
            const auto& canvasSt = renderer->stats();
            SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "OpenDE_Bench: %s canvas[b=%d v=%d samp=%d scis=%d tex=%d st=%d]",
                line, canvasSt.canvasBatches, canvasSt.canvasVerts, canvasSt.canvasSamplerSwitches,
                canvasSt.canvasScissorSwitches, canvasSt.canvasTexSwitches, canvasSt.canvasStateSwitches);
#ifdef __ANDROID__
            if (std::FILE* out = std::fopen("/storage/emulated/0/OpenDE/bench_results.txt", "ab")) {
                std::fprintf(out, "%s\n", line);
                std::fclose(out);
            } else if (const char* extPath = SDL_GetAndroidExternalStoragePath()) {
                std::string outPath = std::string(extPath) + "/bench_results.txt";
                if (std::FILE* out2 = std::fopen(outPath.c_str(), "ab")) {
                    std::fprintf(out2, "%s\n", line);
                    std::fclose(out2);
                }
            }
#endif
            benchSamples.clear();
        }

        void step()
        {
            processEvents();
#ifdef OPENDEX_HAS_VR
            if (vrSession) {
                if (!vrSession->poll()) {
                    running = false;
                    return;
                }
                vrCheckFocus();
                if (!vrSession->running() || !vrSession->beginFrame()) {
                    SDL_Delay(10);
                    last = SDL_GetPerformanceCounter();
                    return;
                }
            }
#endif
            if (inBackground && !options.vr) {
                SDL_Delay(50);
                return;
            }
            uint64_t now = SDL_GetPerformanceCounter();
            float delta = static_cast<float>(now - last) / static_cast<float>(SDL_GetPerformanceFrequency());
            last = now;
            if (options.frames >= 0) {
                delta = 1.0f / 30.0f;
            }
#ifdef OPENDEX_HAS_VR
            if (vrSession) {
                delta = vrSession->frameDelta();
            }
#endif
            pollGamepad(delta);
#ifdef OPENDEX_HAS_VR
            if (vrSession) {
                pollVrInput(delta);
            }
#endif
            touchOverlay.emitAxes(touchCallbacks());
            bool modal = dx::extension::isModalOpen();
            if ((modal && !wasModalOpen) || touchOverlay.isEditorOpen()) {
                dx::console::releaseAllKeys();
                resetTouchControls();
            }
            wasModalOpen = modal;
            bool gui = dx::extension::wantsMouse() || modal || touchOverlay.isEditorOpen();
            if (gui != guiMode) {
                guiMode = gui;
                if (!(pcVr && options.vr)) {
                    SDL_SetWindowRelativeMouseMode(window, !gui);
                }
#ifndef __ANDROID__
                float cursorX = 0;
                float cursorY = 0;
                if (gui && !(pcVr && options.vr) && dx::extension::cursorPosition(cursorX, cursorY)) {
                    int windowWidth = 0;
                    int windowHeight = 0;
                    SDL_GetWindowSize(window, &windowWidth, &windowHeight);
                    int drawWidth = 0;
                    int drawHeight = 0;
                    SDL_GetWindowSizeInPixels(window, &drawWidth, &drawHeight);
                    if (drawWidth > 0 && drawHeight > 0) {
                        SDL_WarpMouseInWindow(window, cursorX * static_cast<float>(windowWidth) / static_cast<float>(drawWidth), cursorY * static_cast<float>(windowHeight) / static_cast<float>(drawHeight));
                    }
                }
#endif
            }
            viewportTime += static_cast<double>(delta);
            static float cachedBrightness = 0.5f;
            if (gui || frame == 0 || (frame % 30) == 0) {
                applyPlayerSpeed();
                dx::deusex::applyVanillaFixes();
                applyRenderOptions();
                cachedBrightness = static_cast<float>(std::atof(dx::config::system().get(videoSection(), "Brightness").value_or("0.5").c_str()));
            }
            pollGyro(gui);
            const double perfFreqMs = static_cast<double>(SDL_GetPerformanceFrequency()) / 1000.0;
            uint64_t tTick0 = SDL_GetPerformanceCounter();
            {
                DX_TRACE_SCOPE("DX_Tick");
#ifdef OPENDEX_HAS_VR
                const bool away = vrAway;
                // The world stands still while the player chooses from a wheel. The wheel itself goes on.
                const bool frozen = away || vrWheelHand >= 0;
#else
                constexpr bool away = false;
                constexpr bool frozen = false;
#endif
                if (world && !touchOverlay.isEditorOpen() && !frozen) {
                    if (renderer) {
                        renderer->beginAsyncProcedural(viewportTime);
                    }
                    world->tick(delta);
                }
                dx::deusex::flushPendingLocalization(world.get());
                uint64_t tExt0 = SDL_GetPerformanceCounter();
                if (!away) {
                    dx::extension::tick(delta);
                }
                lastExtMs = static_cast<float>(static_cast<double>(SDL_GetPerformanceCounter() - tExt0) / perfFreqMs);
#ifdef __ANDROID__
                {
                    bool wantTextInput = !lastInputWasGamepad && dx::extension::isEditFocused();
                    if (wantTextInput != textInputRequested) {
                        textInputRequested = wantTextInput;
                        if (wantTextInput) {
                            SDL_StartTextInput(window);
                        } else {
                            SDL_StopTextInput(window);
                        }
                    }
                }
#endif
                dx::UObject* console = scriptConsole();
                if (console && !away) {
                    static const dx::Name nameConsoleTick("Tick");
                    dx::vm::Call(console, nameConsoleTick).f(delta).run();
                    int consoleWidth = 0;
                    int consoleHeight = 0;
                    canvasSize(consoleWidth, consoleHeight);
                    dx::console::ConsoleLines(console) = static_cast<int32_t>(std::min(dx::console::ConsolePos(console) * static_cast<float>(consoleHeight), static_cast<float>(consoleHeight)));
                }
                if (renderer) {
                    uint64_t tProc0 = SDL_GetPerformanceCounter();
                    renderer->waitAsyncProcedural();
                    lastProcWaitMs = static_cast<float>(static_cast<double>(SDL_GetPerformanceCounter() - tProc0) / perfFreqMs);
                }
                handleTravel();
                bool rumbleGameplay = !gui && !inBackground && !frozen && world && !world->paused && !touchOverlay.isEditorOpen();
                rumble.samplePlayerState(world ? world->player() : nullptr, delta, rumbleGameplay);
                rumble.update(delta, gui || inBackground || frozen || !world || world->paused || touchOverlay.isEditorOpen(), lastInputWasGamepad);
            }
            uint64_t tTick1 = SDL_GetPerformanceCounter();
            int width = 0;
            int height = 0;
            SDL_GetWindowSizeInPixels(window, &width, &height);
            uint64_t tRender0 = SDL_GetPerformanceCounter();
            {
                DX_TRACE_SCOPE("DX_Render");
#ifdef OPENDEX_HAS_VR
                if (vrSession) {
                    renderVr();
                } else
#endif
                {
                    render(width, height);
                }
                DX_TRACE_SCOPE("DX_RenderBrightness");
                renderer->applyBrightness(cachedBrightness);
            }
            uint64_t tRender1 = SDL_GetPerformanceCounter();
#ifdef OPENDEX_HAS_VR
            if (vrSession) {
                logVrFrame(static_cast<float>(static_cast<double>(tTick1 - tTick0) / perfFreqMs), static_cast<float>(static_cast<double>(tRender1 - tRender0) / perfFreqMs));
            }
#endif
            if (!options.vr && !pendingShot.empty()) {
                std::vector<uint8_t> pixels;
                int shotWidth = 0;
                int shotHeight = 0;
                renderer->readPixels(pixels, shotWidth, shotHeight);
                saveBmp(pendingShot, pixels, shotWidth, shotHeight);
                pendingShot.clear();
            }
            frame++;
#ifdef __ANDROID__
            pollAndroidDebugBridge(delta);
            {
                std::string vmReport;
                if (dx::vm::finishProfileFrame(vmReport)) {
                    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "OpenDE_VMProf:\n%s", vmReport.c_str());
                }
            }
#endif
            for (const auto& [actionFrame, action] : options.actions) {
                if (actionFrame == frame) {
                    scriptedAction(action);
                }
            }
            if (options.frames >= 0 && frame >= options.frames) {
                if (!options.screenshot.empty()) {
                    std::vector<uint8_t> pixels;
                    int shotWidth = 0;
                    int shotHeight = 0;
                    renderer->readPixels(pixels, shotWidth, shotHeight);
                    saveBmp(options.screenshot, pixels, shotWidth, shotHeight);
                }
                running = false;
            }
            dx::Vector audioLoc = viewLocation;
            dx::Rotator audioRot = viewRotation;
#ifdef OPENDEX_HAS_VR
            if (vrSession && !dx::Vector(vrHeadCamera.axes.xAxis).zero()) {
                audioLoc = vrHeadCamera.location;
                audioRot = dx::vectorRotation(vrHeadCamera.axes.xAxis);
            }
#endif
#ifdef OPENDEX_HAS_VR
            const float audioDelta = vrAway ? 0.0f : delta;
#else
            const float audioDelta = delta;
#endif
            dx::World* syncWorld = (world && world->levelInfo && !world->paused) ? world.get() : nullptr;
            audioWorker.run([audioLoc, audioRot, audioDelta, syncWorld]() {
                dx::audio::update(audioLoc, audioRot, audioDelta);
                if (syncWorld) {
                    syncWorld->preSyncCollisionHash();
                }
            });
            uint64_t tSwap0 = SDL_GetPerformanceCounter();
            {
                DX_TRACE_SCOPE("DX_Swap");
                if (!options.vr) {
                    SDL_GL_SwapWindow(window);
                }
            }
            uint64_t tSwap1 = SDL_GetPerformanceCounter();
            audioWorker.wait();
            auto ema = [](float prev, float sample) { return prev <= 0.001f ? sample : (prev * 0.9f + sample * 0.1f); };
            profTickMs = ema(profTickMs, static_cast<float>(static_cast<double>(tTick1 - tTick0) / perfFreqMs));
            profRenderMs = ema(profRenderMs, static_cast<float>(static_cast<double>(tRender1 - tRender0) / perfFreqMs));
            profSwapMs = ema(profSwapMs, static_cast<float>(static_cast<double>(tSwap1 - tSwap0) / perfFreqMs));
            if (perfOverlay.mode() != game::PerfOverlayMode::Off && perfLastSwap != 0) {
                const auto& st = renderer->stats();
                game::PerfOverlaySample ps {};
                ps.frameMs = static_cast<float>(static_cast<double>(tSwap1 - perfLastSwap) / perfFreqMs);
                ps.tickMs = profTickMs;
                ps.renderMs = profRenderMs;
                ps.swapMs = profSwapMs;
                ps.tickActorMs = world ? world->profActorMs : 0.0f;
                ps.tickAiMs = world ? world->profAiMs : 0.0f;
                ps.tickedActors = world ? world->profTickedCount : 0;
                ps.lightsMs = st.lightsMs;
                ps.occludeMs = st.occludeMs;
                ps.skyMs = st.skyMs;
                ps.bspMs = st.bspMs;
                ps.actorsMs = st.actorsMs;
                ps.actEmitMs = st.actEmitMs;
                ps.actFlushMs = st.actFlushMs;
                ps.ssaoMs = st.ssaoMs;
                ps.fxaaMs = st.fxaaMs;
                ps.actActors = st.actActors;
                ps.actBatches = st.actBatches;
                ps.drawCalls = st.drawCalls;
                ps.triangles = st.triangles;
                ps.meshFast = st.meshFast;
                ps.meshFull = st.meshFull;
                ps.meshRebuild = st.meshRebuild;
                ps.width = width;
                ps.height = height;
                perfOverlay.pushSample(ps);
            }
            perfLastSwap = tSwap1;
            recordBench(perfFreqMs, tTick0, tTick1, tRender0, tRender1, tSwap0, tSwap1);
#ifdef __ANDROID__
            if ((frame % 120) == 0) {
                float fps = delta > 0.0001f ? (1.0f / delta) : 0.0f;
                const auto& st = renderer->stats();
                SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "OpenDE_Perf: frame=%d fps=%.1f tick=%.2f[s=%.2f a=%.2f ai=%.2f n=%d] render=%.2f (lgt=%.2f occ=%.2f sky=%.2f bsp=%.2f act=%.2f[w=%.2f c=%.2f e=%.2f f=%.2f t=%.2f(s=%.2f[%d/%d] u=%.2f d=%.2f[%d]) n=%d b=%d m=%d/%d/%d(g=%d u=%d l=%d)] cor=%.2f hud=%.2f ovl=%.2f(ui=%.2f cf=%.2f) ssao=%.2f fxaa=%.2f dc=%d tri=%d lmUp=%d) swap=%.2f res=%dx%d mirrorBspMerges=%d",
                    frame, static_cast<double>(fps),
                    static_cast<double>(profTickMs),
                    static_cast<double>(world ? world->profSyncMs : 0.0f),
                    static_cast<double>(world ? world->profActorMs : 0.0f),
                    static_cast<double>(world ? world->profAiMs : 0.0f),
                    world ? world->profTickedCount : 0,
                    static_cast<double>(profRenderMs),
                    static_cast<double>(st.lightsMs), static_cast<double>(st.occludeMs),
                    static_cast<double>(st.skyMs), static_cast<double>(st.bspMs),
                    static_cast<double>(st.actorsMs),
                    static_cast<double>(st.actWaitMs),
                    static_cast<double>(st.actCandMs), static_cast<double>(st.actEmitMs), static_cast<double>(st.actFlushMs),
                    static_cast<double>(st.actTransMs),
                    static_cast<double>(st.transSurfMs), st.transSurfCalls, st.transSurfaces,
                    static_cast<double>(st.transUpMs), static_cast<double>(st.transDrawMs), st.transDraws,
                    st.actActors, st.actBatches,
                    st.meshFast, st.meshFull, st.meshRebuild, st.meshRebGeom, st.meshRebUncache, st.meshRebLight,
                    static_cast<double>(st.coronasMs),
                    static_cast<double>(profHudMs), static_cast<double>(profOvlMs),
                    static_cast<double>(profOvlUiMs), static_cast<double>(profOvlCfMs),
                    static_cast<double>(st.ssaoMs), static_cast<double>(st.fxaaMs),
                    st.drawCalls, st.triangles, st.lightmapUploads,
                    static_cast<double>(profSwapMs), width, height, st.mirrorBspMerges);
                if (world && world->profDetail) {
                    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                        "OpenDE_Tick: pVm=%.2f aVm=%.2f cnt=%d top=%s(%.2f) phys=%.2f",
                        static_cast<double>(world->profTickPlayerVmMs),
                        static_cast<double>(world->profTickActorVmMs),
                        world->profTickVmCount,
                        world->profTickTopClass ? world->profTickTopClass : "",
                        static_cast<double>(world->profTickTopMs),
                        static_cast<double>(world->profTickPhysMs));
                    if (!world->profClassStats.empty()) {
                        std::vector<std::pair<dx::UClass*, std::pair<float, int>>> ranked(world->profClassStats.begin(), world->profClassStats.end());
                        std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.second.first > b.second.first; });
                        std::string summary;
                        for (size_t i = 0; i < std::min<size_t>(5, ranked.size()); i++) {
                            char buf[96];
                            std::snprintf(buf, sizeof(buf), "%s(%.2f/%d) ", ranked[i].first->name.c_str(), static_cast<double>(ranked[i].second.first), ranked[i].second.second);
                            summary += buf;
                        }
                        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "OpenDE_TickTop: %s", summary.c_str());
                    }
                }
            }
#endif
            limitFrameRate();
        }

        bool isRunning() const
        {
            return running;
        }

    private:
        SDL_Window* window;
#ifdef OPENDEX_HAS_VR
        vr::Session* vrSession = nullptr;
        vr::Anchor vrAnchor;
        // Two metres away. Menus are 62 degrees wide, like the PC mod.
        static constexpr float VrPanelDistance = 2.0f;
        static constexpr float VrPanelWidth = 2.4f;
        static constexpr float VrPanelHeight = 1.8f;
        // The HUD and dialogue are 48 degrees wide, and their top edge is 17 degrees above eye level.
        static constexpr float VrHudWidth = 1.78f;
        static constexpr float VrHudHeight = VrHudWidth * 0.75f;
        static constexpr float VrHudDrop = VrHudHeight / 2 - 0.61f;
        // Puts cutscene text 9 degrees above eye level instead.
        static constexpr float VrCutsceneDrop = 0.21f;
        static constexpr float VrTurnSpeed = 180.0f;
        // Anybody closer than three feet makes a cutscene camera step back by three feet.
        static constexpr float VrMetre = vr::UnitsPerMetre;
        static constexpr float VrPersonalSpace = 0.91f * VrMetre;
        static constexpr float VrStepBack = 0.91f * VrMetre;
        struct VrShot {
            bool active = false;
            dx::Vector camera;
            int32_t yaw = 0;
            vr::Anchor anchor;
            float back = 0;
            float moved = 0;
        };
        VrShot vrShot;
        std::vector<dx::UObject*> vrShotHidden;
        struct VrTestHand {
            bool used = false;
            bool placed = false;
            dx::Vector position;
            float yaw = 0;
            float pitch = 0;
            vr::Stick stick;
            uint32_t buttons = 0;
            double since = 0;
        };
        std::array<VrTestHand, 2> vrTest {};
        float vrTestTurn = 0;
        bool vrTestLevel = false;
        bool vrTestAway = false;
        float vrTestLookUp = 0;
        // Up from level, in radians: about 32 degrees, clear of a window in front.
        static constexpr float VrSignHeight = 0.56f;
        static constexpr float VrLookSeconds = 1.0f;
        bool vrLookReady = false;
        float vrLookTime = 0;
        bool vrHadFocus = false;
        // Where the hands really point, for the wheels.
        std::array<vr::EyePose, 2> vrSteadyAims {};
        float vrSwayPart = 0;
        float vrSwayTurn = 0;
        bool vrAway = false;
        float vrTestSide = 0;
        float vrTestTilt = 0;
        std::array<vr::HandState, 2> vrHands {};
        std::array<uint32_t, 2> vrHeld {};
        std::array<uint32_t, 2> vrWasHeld {};
        std::array<uint32_t, 2> vrIgnored {};
        vr::EyePose vrHead;
        vr::EyeCamera vrHeadCamera;
        const dx::EyeView* vrEye = nullptr;
        dx::UObject* vrLastPlayer = nullptr;
        // Heading of the body. The hand never turns it.
        float vrBodyYaw = 0;
        int32_t vrAimYaw = 0;
        dx::Vector vrTarget;
        dx::UObject* vrLaserGun = nullptr;
        dx::Vector vrLaserMount;
        static constexpr float VrCloakGlow = 0.35f;
        // The "VR Visual Enhancements" setting: looks that the original game does not have.
        bool vrEnhanced = true;
        std::vector<game::vreffects::ShieldHit> vrShieldHits;
        std::array<float, 7> vrHitTimes { -1, -1, -1, -1, -1, -1, -1 };
        double vrHealedAt = -10;
        double vrUsedAt = -10;
        dx::Vector vrUsedColour;
        double vrFumesAt = -10;
        double vrBubbleAt = -10;
        struct VrVision {
            bool on = false;
            dx::UObject* display = nullptr;
            int32_t level = 0;
            float reach = 0;
            dx::UObject* hud = nullptr;
            dx::UObject* haze = nullptr;
        };
        VrVision vrVision;
        struct VrItem {
            dx::UObject* actor = nullptr;
            double time = -10;
            dx::Vector muzzle;
            dx::Vector port;
            dx::Vector scope;
            dx::Coords axes;
            float silencerScale = 0;
            float scopeScale = 0;
        };
        // The item in the hand, as it was last drawn.
        VrItem vrItem;
        dx::UObject* vrGunPart = nullptr;
        float vrHealGlow = 0;
        float vrStreaks = 0;
        float vrTravelled = 0;
        dx::Vector vrVelocity;
        // The tracker starts just right of the goals screen's frame, and turns towards the player.
        static constexpr float VrSideEdge = 1.06f;
        static constexpr float VrSideTurn = 0.75f;
        bool vrTracker = false;
        std::vector<game::vrtracker::Ray> vrRays;
        game::vrcompletion::Tracker vrCompletion;
        game::vrtracker::Pointer vrSidePointer;
        static constexpr dx::Vector VrBeamColour { 0.45f, 0.02f, 0.02f };
        // Where the hand holds an item, seen from the game's eye point.
        dx::Vector vrGrip { 14, 6, -9 };
        // Where items without a hand sit, seen from the head: 28 degrees below eye level.
        static constexpr dx::Vector VrBareItem { 22, 0, -11.7f };
        static constexpr float VrBareScale = 0.6f;
        vr::Stick vrMove;
        dx::Vector vrMenuPosition;
        bool vrMenuIsAnswers = false;
        float vrMenuYaw = 0;
        float vrScrollWait = 0;
        float vrAmmoTime = 0;
        double vrRestTime = -1;
        double vrScopeTime = -1;
        int vrPushWay = 0;
        float vrPushTime = 0;
        bool vrPushDone = true;
        // In a headset the crosshair looks larger than on a monitor, so it is drawn smaller.
        static constexpr float VrMarkSize = 0.7f;
        dx::LinearColor vrMarkColour { 1, 1, 1, 0.9f };
        bool vrMarkSeen = false;
        // Where the neck was before leaning, which way the character leans, and how far that moved it.
        dx::Vector vrLeanRest;
        dx::Vector vrLeanSide;
        dx::Vector vrLeanShift;
        float vrLeanLast = 0;
        float vrLeanShare = 0;
        float vrLeanEyes = 0;
        float vrLeanRise = 0;
        bool vrLeanStart = true;
        bool vrAmmoPending = false;
        bool vrStartFacing = true;
        bool vrAimed = false;
        bool vrGui = false;
        bool vrMenuPlaced = false;
        bool vrPanelFollows = false;
        size_t vrPointerHand = 1;
        bool vrFireHeld = false;
        bool vrTriggerUses = false;
        bool vrTriggerThrows = false;
        // How far the player can reach items and bodies, 2.7 m. The game's own reach is 2.3 m, but things on the floor look closer in the headset.
        static constexpr float VrItemReach = 130.0f;
        // The tracker's rays are off for anything this close, in metres.
        static constexpr float VrRayNearest = 2.3f;
        VrHold vrGripHold;
        // The text field that had the focus last. Only compared, since the game may have removed it.
        dx::UObject* vrTextField = nullptr;
        bool vrCapitals = false;
        bool vrFirstLetter = false;
        float vrEraseWait = -1;
        VrHold vrLoadHold;
        VrHold vrSaveHold;
        VrHold vrStashHold;
        bool vrStashes = false;
        bool vrSetsDown = false;
        static constexpr float VrSaveSeconds = 0.6f;
        // The hand that opened a wheel, or -1.
        int vrWheelHand = -1;
        vr::EyePose vrWheelAim;
        static constexpr float VrWheelTilt = 0.12f;
        // Counts from zero for F3. The light is on F12.
        int32_t vrAugSlot = 9;
        bool vrUseHeld = false;
        bool vrCrouch = false;
        bool vrWalk = false;
        bool vrDuckSet = false;
        bool vrWalkSet = false;
        int vrFrames = 0;
        float vrTickMs = 0;
        float vrDrawMs = 0;
        float vrWorstMs = 0;
#endif
        Options options;
        std::unique_ptr<dx::SceneRenderer> renderer;
        std::unique_ptr<dx::World> world;
        dx::UObject* canvasObject = nullptr;
        struct BenchSample {
            float frame, tick, render, swap, sync, actor, ai, lgt, occ, sky, bsp, act, actC, actE, actF, ssao, fxaa;
            float hud;
            float actorVm, playerVm, physics;
            float cleanup, ext, proc, pg, p1, p2, p3;
            int basedBuilds, basedReuses;
            float actVisibility, actMeshEmit, actBrushEmit;
            float brushFlush, decalFlush;
            float mirrors, moverMirrors, mirrorOcclusion, mirrorScene;
            dx::BatchFlushStats meshFlush;
            int ticked, vmCalls, actN, actB, dc, tri, lmUp, mirrorViews;
        };
        int benchWarmup = -1;
        long long lastDebugCmdStamp = 0;
        uint64_t benchLastSwap = 0;
        int benchFrames = 0;
        std::string benchLabel;
        std::vector<BenchSample> benchSamples;
        std::string pendingMap;
        int32_t pendingTravelType = dx::TRAVEL_Partial;
        std::string pendingShot;
        dx::Vector viewLocation;
        dx::Rotator viewRotation;
        float viewFov = 90;
        int frameWidth = 1;
        double viewportTime = 0;
        int frameHeight = 1;
        bool running = true;
        uint64_t last = 0;
        int frame = 0;
        bool guiMode = true;
        bool wasModalOpen = false;
        SDL_Gamepad* controller = nullptr;
        SDL_JoystickID controllerId = 0;
        uint32_t prevControllerButtons = 0;
        float prevLeftStickX = 0.0f;
        float prevLeftStickY = 0.0f;
        float prevRightStickX = 0.0f;
        float prevRightStickY = 0.0f;
        float prevLeftTrigger = 0.0f;
        float prevRightTrigger = 0.0f;
        uint8_t repeatKey = dx::IK_None;
        uint8_t prevStickRepeatKey = dx::IK_None;
        float repeatTimer = 0.0f;
        bool hasMenuFinger = false;
        SDL_FingerID menuFinger = 0;
        bool textInputRequested = false;
        bool lastInputWasGamepad = false;
        bool touchCompassOpensImages = false;
        game::TouchOverlayManager touchOverlay;
        game::PerfOverlay perfOverlay;
        game::GyroAim gyroAim;
        game::RumbleEngine rumble;
        int gyroRotationPollCounter = 0;
        uint64_t perfLastSwap = 0;
        dx::UClass* touchEditorChoiceClass = nullptr;
        float appliedPlayerSpeed = 1.0f;
        int appliedVSync = -1;
        bool inBackground = false;
        int appliedFrameRateLimit = 0;
        int displayRefreshRate = 60;
        uint64_t frameDeadline = 0;
        float profTickMs = 0.0f;
        float profRenderMs = 0.0f;
        float profHudMs = 0.0f;
        float profOvlMs = 0.0f;
        float profOvlUiMs = 0.0f;
        float profOvlCfMs = 0.0f;
        float profSwapMs = 0.0f;
        float lastExtMs = 0.0f;
        float lastProcWaitMs = 0.0f;
        std::unordered_map<dx::UClass*, std::pair<float, float>> basePlayerSpeeds;

        struct AudioWorker {
            std::thread thread;
            std::mutex mutex;
            std::condition_variable cv;
            std::function<void()> task;
            bool busy = false;
            bool stop = false;

            AudioWorker()
            {
                thread = std::thread([this]() {
                    while (true) {
                        std::function<void()> fn;
                        {
                            std::unique_lock<std::mutex> lock(mutex);
                            cv.wait(lock, [this]() { return stop || busy; });
                            if (stop && !busy) {
                                return;
                            }
                            fn = std::move(task);
                        }
                        if (fn) {
                            fn();
                        }
                        {
                            std::lock_guard<std::mutex> lock(mutex);
                            task = nullptr;
                            busy = false;
                        }
                        cv.notify_all();
                    }
                });
            }

            ~AudioWorker()
            {
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    stop = true;
                }
                cv.notify_all();
                if (thread.joinable()) {
                    thread.join();
                }
            }

            void run(std::function<void()> fn)
            {
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    task = std::move(fn);
                    busy = true;
                }
                cv.notify_one();
            }

            void wait()
            {
                std::unique_lock<std::mutex> lock(mutex);
                cv.wait(lock, [this]() { return !busy; });
            }
        } audioWorker;
    };
}

int main(int argc, char** argv)
{
    Options options = parseOptions(argc, argv);
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    if (options.vr) {
        // The headset session must keep answering while Android has the app paused.
        SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "0");
    }
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK | SDL_INIT_SENSOR)) {
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK)) {
            if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
                std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
                return 1;
            }
        }
    }
#if defined(OPENDEX_HAS_VR) && defined(_WIN32)
    vr::windows::startLog();
    if (!options.steamVr.empty()) {
        const bool done = vr::windows::registerWithSteamVr(options.steamVr == "add");
        SDL_Quit();
        return done ? 0 : 1;
    }
    options.gameDir = vr::windows::locateGame(options.gameDir).string();
    if (options.gameDir.empty()) {
        SDL_Quit();
        return 1;
    }
    if (const std::string problem = vr::windows::prepareScripts(options.gameDir); !problem.empty()) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", problem.c_str());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "DeusExXR", problem.c_str(), nullptr);
        SDL_Quit();
        return 1;
    }
#endif
    bool returnToLauncher = false;
#ifdef OPENDEX_HAS_DXLAUNCHER
    if (!options.noLauncher && options.frames < 0 && options.map.empty()) {
        game::LauncherParams launcherParams;
#ifdef __ANDROID__
        launcherParams.gameRoot = options.gameDir;
#else
        launcherParams.gameRoot = !options.gameDir.empty()
            ? options.gameDir
            : dx::config::findGameRoot(DEUSEX_GAME_DATA).string();
#endif
        launcherParams.fontsDir = options.launcherFonts;
#ifdef __ANDROID__
        if (launcherParams.fontsDir.empty()) {
            if (const char* extPath = SDL_GetAndroidExternalStoragePath()) {
                launcherParams.fontsDir = (std::filesystem::path(extPath) / "dxlauncher" / "fonts").string();
            }
        }
#endif
        launcherParams.initialMod = options.mod;
        game::LauncherOutcome outcome = game::runDXLauncher(launcherParams);
        if (outcome.action == game::LauncherAction::Quit) {
            SDL_Quit();
            return 0;
        }
        if (!outcome.gameRoot.empty()) {
            options.gameDir = outcome.gameRoot;
        }
        options.mod = outcome.modId;
        if (!outcome.startUrl.empty()) {
            options.map = outcome.startUrl;
        }
        returnToLauncher = outcome.returnAfterPlaying;
    }
#endif
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
#ifdef __ANDROID__
    SDL_WindowFlags gameWindowFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_FULLSCREEN;
#else
    SDL_WindowFlags gameWindowFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE;
#endif
    SDL_Window* window = nullptr;
#ifdef OPENDEX_HAS_VR
    std::unique_ptr<vr::GlContext> vrContext;
    std::unique_ptr<vr::Session> vrSession;
    if (options.vr && pcVr) {
        // The PC runtimes need a newer version than the game itself.
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
        window = SDL_CreateWindow("DeusExXR", options.width, options.height, gameWindowFlags);
    } else if (options.vr) {
        SDL_PropertiesID properties = SDL_CreateProperties();
        SDL_SetStringProperty(properties, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Deus Ex");
        SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, options.width);
        SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, options.height);
        SDL_SetBooleanProperty(properties, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN, true);
        SDL_SetBooleanProperty(properties, SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN, true);
        window = SDL_CreateWindowWithProperties(properties);
        SDL_DestroyProperties(properties);
    } else
#endif
    {
        window = SDL_CreateWindow("Deus Ex", options.width, options.height, gameWindowFlags);
    }
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GLContext context = nullptr;
#ifdef OPENDEX_HAS_VR
    if (options.vr) {
        vrContext = vr::GlContext::create(window);
        if (pcVr && vrContext && !gladLoadGL(reinterpret_cast<GLADloadfunc>(SDL_GL_GetProcAddress))) {
            vrContext.reset();
        }
        vrSession = vrContext ? vr::Session::create() : nullptr;
        if (!vrSession) {
            if (pcVr) {
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "DeusExXR", "No headset was found. Connect it, start SteamVR or your headset's own software, and try again.", window);
            }
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: the headset view could not start");
            return 1;
        }
    } else
#endif
    {
        context = SDL_GL_CreateContext(window);
        if (!context) {
            std::fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
            return 1;
        }
    }
    if (!gladLoadGL(reinterpret_cast<GLADloadfunc>(SDL_GL_GetProcAddress))) {
        std::fprintf(stderr, "failed to load OpenGL\n");
        return 1;
    }
    if (context) {
        SDL_GL_SetSwapInterval(options.frames >= 0 ? 0 : 1);
    }
#ifndef __ANDROID__
    SDL_StartTextInput(window);
#endif
    SDL_HideCursor();
    dx::vm::setCriticalHandler([window](const std::string& message) {
        std::fprintf(stderr, "Critical Error: %s\n", message.c_str());
        std::fflush(stderr);
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Critical Error", message.c_str(), window);
        std::_Exit(1);
    });
#ifdef __EMSCRIPTEN__
    try {
        Game* game = new Game(window, options);
        if (!game->start()) {
            std::fprintf(stderr, "failed to start game\n");
            return 1;
        }
        game->begin();
        emscripten_set_click_callback("#fullscreen", nullptr, true, [](int, const EmscriptenMouseEvent*, void*) -> EM_BOOL {
            dx::console::toggleFullscreenHook();
            return true;
        });
        emscripten_set_main_loop_arg(
            [](void* argument) {
                Game* running = static_cast<Game*>(argument);
                try {
                    running->step();
                } catch (const std::exception& error) {
                    std::fprintf(stderr, "error: %s\n", error.what());
                    emscripten_cancel_main_loop();
                    return;
                }
                if (!running->isRunning()) {
                    emscripten_cancel_main_loop();
                }
            },
            game, 0, true);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "error: %s\n", error.what());
        return 1;
    }
    return 0;
#else
    int result = 0;
    try {
        Game game(window, options);
#ifdef OPENDEX_HAS_VR
        game.setVrSession(vrSession.get());
#endif
        if (!game.start()) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "failed to start game");
            std::fprintf(stderr, "failed to start game\n");
            result = 1;
        } else {
            result = game.run();
        }
    } catch (const std::exception& error) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "error: %s", error.what());
        std::fprintf(stderr, "error: %s\n", error.what());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Deus Ex", error.what(), window);
        result = 1;
    }
    dx::audio::shutdown();
#ifdef OPENDEX_HAS_VR
    vrSession.reset();
    vrContext.reset();
#endif
    if (context) {
        SDL_GL_DestroyContext(context);
    }
    SDL_DestroyWindow(window);
#ifdef __ANDROID__
    if (returnToLauncher && result == 0) {
        callOpenDEActivityVoidMethod("restartToLauncher");
    }
#endif
#ifdef OPENDE_PGO_GEN
    __llvm_profile_write_file();
#endif
    SDL_Quit();
    return result;
#endif
}
