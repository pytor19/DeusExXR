#pragma once

#include "core/math.h"
#include "render/scene_renderer.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dx {
    class UClass;
    class UObject;
    class World;
}

// All that main.cc knows about the headset version. Everything else is in the other vr_ files.
namespace game {
    class RumbleEngine;

    struct VrOptions {
#if defined(OPENDEX_HAS_VR) && defined(_WIN32)
        bool on = true;
#else
        bool on = false;
#endif
        // "add" or "remove", to do only that and quit.
        std::string steamVr;

        // Takes one argument of the command line, if it is about VR.
        bool parse(int argc, char** argv, int& i);
    };

    // What the headset version uses of the main program.
    struct VrHost {
        std::unique_ptr<dx::SceneRenderer>& renderer;
        std::unique_ptr<dx::World>& world;
        RumbleEngine& rumble;
        SDL_Gamepad*& gamepad;
        std::string& pendingShot;
        dx::Vector& viewLocation;
        dx::Rotator& viewRotation;
        float& viewFov;
        int& frameWidth;
        int& frameHeight;
        const double& viewportTime;
        bool& lastInputWasGamepad;
        const bool& inBackground;
        float& profHudMs;
        std::function<dx::UObject*(int width, int height)> canvas;
        std::function<dx::UObject*()> scriptConsole;
        std::function<void(uint8_t key, bool pressed)> handleKey;
        std::function<void(bool softDrop)> dropHeld;
        std::function<void(const std::string& path, const std::vector<uint8_t>& rgba, int width, int height)> saveBmp;
        std::function<dx::UClass*(const char* name, const char* title)> createScreen;
        std::function<void(dx::UClass* screen, int index, const char* name, const char* action, const char* help, const char* key, const std::vector<const char*>& values, int fallback)> addEnumChoice;
        std::function<void(dx::UClass* screen, int index, const char* name, const char* action, const char* help, const char* key, bool fallback)> addSwitchChoice;
    };

    // The game's window and the headset session that goes with it.
    class VrDisplay {
    public:
        // Before SDL starts, and right after. The second one returns an exit code if the program should end.
        static void beforeStart(const VrOptions& options);
        static std::optional<int> prepare(const VrOptions& options, std::string& gameDir);
        // Tells the player when there is no headset, and returns nothing then.
        static std::unique_ptr<VrDisplay> open(int width, int height, SDL_WindowFlags flags);

        virtual ~VrDisplay() = default;
        // Starts the program again with the same arguments. Comes last, just before it ends.
        static void startAgain();
        // The window outlives this object.
        virtual SDL_Window* window() const = 0;
    };

    // The running game in the headset.
    class VrGame {
    public:
        static std::unique_ptr<VrGame> create(VrDisplay& display, const VrHost& host);
        // Commands for testing. Some also work without a headset, when there is no running game.
        static bool testCommand(VrGame* running, const VrHost& host, const std::string& verb, const std::string& rest);

        virtual ~VrGame() = default;

        // Starting up, in this order.
        virtual void prepareSettings() = 0;
        virtual dx::UClass* addMenus(dx::UClass* gameplay, dx::UClass* graphics) = 0;
        // A page with a switch for each mod. Comes right after the other menus.
        virtual void addModsPage(dx::UClass* page) = 0;
        virtual void localizeMenus(bool portuguese) = 0;
        virtual void attachHooks() = 0;
        virtual void attachWorld(dx::World& world) = 0;
        virtual void applyOptions(dx::RenderOptions& render) = 0;

        // One frame, in this order. False when there is nothing to do in this one.
        virtual bool beginFrame(bool& running) = 0;
        virtual float frameDelta() const = 0;
        virtual void pollInput(float delta) = 0;
        // True for a game controller's button that does something else in the headset. The game does not get it then.
        virtual bool takesPadButton(uint8_t key, bool pressed) = 0;
        virtual void render() = 0;
        virtual void logFrame(double tickMs, double drawMs) = 0;
        virtual void placeEars(dx::Vector& location, dx::Rotator& rotation) const = 0;

        // Something else has the controllers, such as the headset's own menu.
        virtual bool away() const = 0;
        // Shows a line for a few seconds.
        virtual void say(const std::string& words) = 0;
        // The player chose other mods. Asks whether to start again with them.
        virtual void askRestart() = 0;
        // The player wants the program to start again once it has ended.
        virtual bool restarts() const = 0;
        // The world stands still, also while the player chooses from a wheel. The wheel itself goes on.
        virtual bool frozen() const = 0;
        // The window only shows what the player sees, and the computer's mouse does nothing.
        virtual bool mirrorsWindow() const = 0;
        virtual bool ignores(const SDL_Event& event) const = 0;

        // Size of the picture that menus and the HUD are drawn into.
        virtual void canvasSize(int& width, int& height) const = 0;
        // The picture that goes with a saved game.
        virtual bool beginPicture(int width, int height) = 0;
        virtual void drawPicture(const dx::Vector& location, const dx::Rotator& rotation, int width, int height, dx::UObject* viewActor) = 0;
        virtual void endPicture() = 0;
    };
}
