#pragma once

// The inside of the headset version, shared by vr_play.cc, vr_controls.cc, vr_gamepad.cc, vr_keyboard.cc, vr_view.cc, vr_items.cc,
// vr_looks.cc, vr_hud.cc, vr_menu.cc and vr_test.cc. Other code uses vr_game.h.

#include "core/config.h"
#include "core/objects.h"
#include "core/prof_clock.h"
#include "core/vm.h"
#include "deusex/deusex.h"
#include "engine/actor.h"
#include "engine/canvas_hooks.h"
#include "engine/console.h"
#include "engine/input.h"
#include "engine/props_deusex.h"
#include "engine/props_extension.h"
#include "engine/world.h"
#include "extension/extension.h"
#include "game/rumble.h"
#include "game/vr_completion.h"
#include "game/vr_effects.h"
#include "game/vr_game.h"
#include "game/vr_graphics.h"
#include "game/vr_gun.h"
#include "game/vr_tracker.h"
#include "game/vr_update.h"
#include "vr/vr_session.h"

#include "game/sdl.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace game {
    // On a PC, the window next to the headset view only shows what the player sees.
#ifdef _WIN32
    constexpr bool pcVr = true;
#else
    constexpr bool pcVr = false;
#endif

    class VrPlay final : public VrGame, private VrHost {
    public:
        // Without a session, only some of the test commands work.
        VrPlay(vr::Session* session, const VrHost& host);

        void prepareSettings() override;
        dx::UClass* addMenus(dx::UClass* gameplay, dx::UClass* graphics) override;
        void addModsPage(dx::UClass* page) override;
        void say(const std::string& words) override;
        void askRestart() override;
        bool restarts() const override { return vrRestarts; }
        void localizeMenus(bool portuguese) override;
        void attachHooks() override;
        void attachWorld(dx::World& entered) override;
        void applyOptions(dx::RenderOptions& render) override;
        bool beginFrame(bool& running) override;
        float frameDelta() const override;
        void pollInput(float delta) override;
        void render() override;
        void logFrame(double tickMs, double drawMs) override;
        void placeEars(dx::Vector& location, dx::Rotator& rotation) const override;
        bool away() const override;
        bool frozen() const override;
        bool mirrorsWindow() const override;
        bool takesPadButton(uint8_t key, bool pressed) override;
        bool ignores(const SDL_Event& event) const override;
        void canvasSize(int& width, int& height) const override;
        bool beginPicture(int width, int height) override;
        void drawPicture(const dx::Vector& location, const dx::Rotator& rotation, int width, int height, dx::UObject* viewActor) override;
        void endPicture() override;

        bool runTestCommand(const std::string& verb, const std::string& rest);

    private:
        struct VrHold {
            bool pending = false;
            float time = 0;
        };

        enum class VrPress { None, Tap, Hold };

        template <typename T>
        static T* vrField(dx::UObject* object, const char* name)
        {
            dx::UProperty* property = object && !object->destroyed && object->cls && object->data ? object->cls->findProperty(dx::Name(name)) : nullptr;
            return property ? reinterpret_cast<T*>(object->data + property->offset) : nullptr;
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

        // The running game
        dx::UObject* vrPlayer() const;
        bool vrOwnsView(dx::UObject* player) const;
        bool vrPlaying(dx::UObject* player) const;
        int32_t vrViewYaw(dx::UObject* player) const;
        void vrCommand(const char* command);
        static void vrAutosaveOnFirstRun();
        void vrTell(dx::UObject* player, const char* text);
        static std::filesystem::file_time_type vrNewestSave();
        static bool vrHasQuickSave();
        void vrQuickSave(dx::UObject* player);
        void vrQuickLoad(dx::UObject* player);
        bool vrLocateEyes(std::array<vr::EyePose, 2>& eyes);
        void vrCheckFocus();
        void vrLetGo();
        void vrLookToReturn(float delta);
        void applyVrMovement(dx::UObject* player, float delta);
        bool vrPlaceSpawn(dx::UObject* spawner, dx::UClass* cls, dx::Vector& location, dx::Rotator& rotation);
        dx::Vector vrBodyLocation(dx::UObject* player) const;
        void logVrFrame(float tickMs, float drawMs);

        // Controllers
        bool vrPressed(size_t hand, uint32_t button) const;
        void vrTapKey(uint8_t key);
        void vrMouse(uint8_t key, bool& held, bool wanted, bool gui);
        void vrPlaceMenu();
        void vrAim(dx::UObject* player);
        static bool vrInReach(const dx::Vector& place, const dx::Vector& eyes, const dx::Vector& head, const dx::Vector& hand);
        dx::UObject* vrItemAt(dx::UObject* player, const dx::Vector& shown, const dx::Vector& head, const dx::Vector& hand, bool nothingElse) const;
        dx::UObject* vrScopeView(dx::UObject* player) const;
        void vrStickPush(dx::UObject* player, int push, float delta);
        void vrSwitchScope(dx::UObject* player);
        void vrSwitchLaser(dx::UObject* player);
        void vrTrackLean(dx::UObject* player);
        void vrLean(dx::UObject* player, float delta, bool playing);
        void vrReload(dx::UObject* player);
        static VrPress vrTapOrHold(VrHold& hold, bool pressed, bool down, float delta, float seconds);
        VrPress vrTapOrHold(VrHold& hold, size_t hand, uint32_t button, float delta, float seconds = 0.25f);
        void vrOrderHands();
        size_t vrSide(bool right) const;
        bool vrZoom(dx::UObject* player);
        bool vrZooms(dx::UObject* player) const;
        void vrRaiseScope(dx::UObject* player, float delta);
        void vrSteadyGun(dx::UObject* player, float delta);
        static bool vrHoldsGun(dx::UObject* player);
        dx::UObject* vrRadial() const;
        void vrWheels(dx::UObject* player, float delta);
        void vrOpenWheel(int hand);
        void vrTurnWheel();
        void vrDropWheel();
        void vrSwayHand(dx::UObject* player, float delta);
        void pollVrInput(float delta);
        void vrMenuInput(float delta);
        void vrAnswerInput(float delta);
        void vrSceneInput(dx::UObject* player);
        static bool vrHandsEmpty(dx::UObject* player);
        void vrPlayInput(dx::UObject* player, float delta);

        // A game controller instead of the headset's own
        void vrReadGamepad(float delta);
        void vrPadPoint(float right, float up);
        void vrPadInput(dx::UObject* player, float delta);
        bool vrPadWheel() const;
        bool vrPadVibrates(float left, float right, float seconds);

        // Typing
        static dx::UObject* vrKeyboard();
        static bool vrTyping();
        void vrSetCapitals(dx::UObject* keyboard, bool capitals);
        void vrOpenKeyboard(dx::UObject* field);
        static int32_t vrTextLength(dx::UObject* field);
        void vrCloseKeyboard();
        void vrFollowTextField();
        void vrType(float delta);

        // The eyes' pictures
        bool projectVr(const dx::Vector& location, float& pixelX, float& pixelY) const;
        float vrGapTo(dx::UObject* actor, const dx::Vector& from, const dx::Vector& forward, float& ahead, float& aside) const;
        bool vrSolid(dx::UObject* actor, dx::UObject* player) const;
        void vrFollowShot(dx::UObject* player);
        float vrRoomAt(const dx::Vector& place, dx::UObject* player) const;
        bool vrFindRoom(dx::UObject* player, const dx::Vector& camera, int32_t yaw, const dx::Vector& place, dx::Vector& shift, int32_t& turn) const;
        void renderVr();

        // What the hand holds
        void drawVrHeldActor(dx::UObject* actor, const dx::EyeView& eye);
        void placeVrFreeHand(dx::UObject* actor, const game::vrgun::FreeHand& free, const vr::EyeCamera& hand);
        void vrMeasureItem(dx::UObject* item);
        void drawVrGunParts(dx::UObject* gun, const dx::EyeView& eye, bool cloaked);
        void drawVrGunPart(dx::UObject* gun, dx::UMesh* mesh, const dx::Vector& place, float scale, const dx::EyeView& eye, bool cloaked);
        static float vrChance();
        dx::Vector vrMouth() const;
        void vrHearItem(std::string_view sound);
        void vrBreathe(dx::UObject* player);
        static bool vrWearing(dx::UObject* player, const char* name);
        static bool vrCloaked(dx::UObject* player);
        void drawVrCloaked(dx::UObject* actor, const dx::EyeView& eye, float brightness = VrCloakGlow);
        bool vrFindLaserPlace(dx::UObject* gun);
        void vrFindLaserMount(dx::UObject* gun);
        void drawVrBeam(const dx::EyeView& eye);

        // Vision, effects and rays
        void vrFindVision(dx::UObject* player);
        void drawVrVision(dx::UObject* player, const dx::EyeView& eye);
        static dx::UObject* vrAugmentation(dx::UObject* player, const char* name);
        static bool vrAugmentationOn(dx::UObject* player, const char* name);
        void vrFindShieldHits(dx::UObject* player);
        void vrUpdateEffects(dx::UObject* player, bool playing);
        void drawVrEffects(dx::UObject* player, const dx::EyeView& eye);
        void vrFindRays(dx::UObject* player);
        void drawVrRays(const dx::EyeView& eye);
        dx::Vector vrFlashFog(dx::UObject* player) const;

        // Panels and the crosshair
        void drawVrReturnSign();
        dx::UObject* vrGoalsScreen() const;
        vr::Panel vrSidePanel() const;
        bool vrPointAtTracker(dx::UObject* player, const vr::HandState& hand);
        void vrPressTracker(dx::UObject* player, float x, float y);
        void vrScrollTracker(dx::UObject* player, int rows);
        void drawVrTracker(dx::UObject* player);
        float vrSpread(dx::UObject* player) const;
        void drawVrCrosshair(dx::UObject* player, const dx::EyeView& eye);
        void drawVrBrackets(dx::UObject* player, float x, float y, float unit);
        void drawVrSteady(float x, float y, float half);
        void drawVrScope(dx::UObject* player, dx::UObject* view, dx::UObject* viewActor);
        std::string* vrNameBody(dx::UObject* player, std::string& old);
        void drawVrSheet(dx::UObject* player, dx::UObject* canvasActor);
        void drawVrNotice();
        void drawVrMods();

        // Trying things out
        bool vrTestCommand(const std::string& verb, const std::string& rest);
        void vrLayOutKit(dx::UObject* player);
        void applyVrTestInput();
        void saveVrShot(const char* suffix, size_t eye = 0);

        vr::Session* vrSession;
        dx::UClass* vrOptionsScreen = nullptr;
        dx::UClass* vrControlsScreen = nullptr;
        bool vrRestarts = false;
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
        // Further away in glasses with a narrow view, where these two would not fit.
        float vrHudAway = VrPanelDistance;
        float vrMenuAway = VrPanelDistance;
        static constexpr float VrTurnSpeed = 180.0f;
        // Anybody closer than three feet makes a cutscene camera step back by three feet.
        static constexpr float VrMetre = vr::UnitsPerMetre;
        static constexpr float VrPersonalSpace = 0.91f * VrMetre;
        static constexpr float VrStepBack = 0.91f * VrMetre;
        // So that leaning a little does not put the head into a wall.
        static constexpr float VrShotRoom = 0.7f * VrMetre;
        struct VrShot {
            bool active = false;
            dx::Vector camera;
            int32_t yaw = 0;
            vr::Anchor anchor;
            float back = 0;
            float moved = 0;
            // Away from walls, and how far to turn to see the same thing from there.
            bool settled = false;
            dx::Vector shift;
            int32_t turn = 0;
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
        float vrTestNod = 0;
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
        // The free hand, then the one that holds things: left and right, or the other way round for a left-handed player.
        std::array<vr::HandState, 2> vrHands {};
        bool vrLeftHanded = false;
        bool vrMirrorsItem = false;
        bool vrEyeScope = false;
        bool vrTwoHanded = false;
        // The free hand is on the gun. Where it took hold, to the right of the barrel and above it, and where the gun points.
        bool vrSteadies = false;
        float vrSteadyRight = 0;
        float vrSteadyUp = 0;
        dx::Vector vrSteadyWay;
        // Whether the weapon is at the eye, whether that opened the scope, and for how long it has been about to change.
        bool vrRaised = false;
        bool vrRaiseOpened = false;
        bool vrRaiseReady = false;
        float vrRaiseTime = 0;
        std::array<uint32_t, 2> vrHeld {};
        std::array<uint32_t, 2> vrWasHeld {};
        std::array<uint32_t, 2> vrIgnored {};
        vr::EyePose vrHead;
        vr::EyeCamera vrHeadCamera;
        const dx::EyeView* vrEye = nullptr;
        // The graphics card refused to draw both eyes at once.
        bool vrBothFailed = false;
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
        // The game controller was used last. The head aims then, and the item floats where the right hand would be.
        bool vrPadUsed = false;
        vr::Stick vrPadMove;
        float vrPadTurn = 0;
        vr::EyePose vrPadAim;
        // Where the crosshair is, as seen from the player's own room.
        float vrPadYaw = 0;
        float vrPadPitch = 0;
        bool vrPadAimed = false;
        SDL_Joystick* vrTestPad = nullptr;
        dx::Vector vrMenuPosition;
        bool vrMenuIsAnswers = false;
        float vrMenuYaw = 0;
        float vrScrollWait = 0;
        bool vrDragsList = false;
        float vrPadScroll = 0;
        // The game controller's buttons that are held and that the game does not get, one bit for each from IK_Joy1 on.
        uint32_t vrPadTaken = 0;
        bool vrPadBack = false;
        bool vrPadStart = false;
        bool vrPadPulled = false;
        bool vrPadPulls = false;
        VrHold vrPadBackHold;
        VrHold vrPadStartHold;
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
        bool vrStartFacing = true;
        bool vrAimed = false;
        bool vrGui = false;
        bool vrMenuPlaced = false;
        bool vrPanelFollows = false;
        bool vrSheetStays();
        double vrSheetAge = 0;
        bool vrSheetWasBusy = true;
        size_t vrPointerHand = 1;
        bool vrFireHeld = false;
        // Where the pointer was when the trigger was pulled on a menu, and how far it may stray, as a share of the height.
        static constexpr float VrPullSlack = 0.05f;
        float vrPullX = 0;
        float vrPullY = 0;
        bool vrPullDrags = false;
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
        VrHold vrClickHold;
        // When the left and the right thumb rest were last touched.
        std::array<double, 2> vrRestTimes { -1, -1 };
        VrHold vrAugHold;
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
    };
}
