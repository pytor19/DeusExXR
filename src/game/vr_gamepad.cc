#include "game/vr_layout.h"
#include "game/vr_play.h"
#include "game/vr_wheel.h"

namespace game {
    namespace {
        constexpr uint32_t vrPadBit(uint8_t key)
        {
            return 1u << (key - dx::IK_Joy1);
        }
    }

    // The buttons that need more than the game's own gamepad support: Back, Start and both sticks, and the use button
    // while something is carried. A press in a menu or while a wheel is open stays with the game, and so does its release.
    bool VrPlay::takesPadButton(uint8_t key, bool pressed)
    {
        if (key < dx::IK_Joy1 || key > dx::IK_Joy10) {
            return false;
        }
        const uint32_t bit = vrPadBit(key);
        if (!pressed) {
            const bool taken = (vrPadTaken & bit) != 0;
            vrPadTaken &= ~bit;
            return taken;
        }
        dx::UObject* player = vrPlayer();
        const uint32_t* wheel = vrField<uint32_t>(vrRadial(), "bOpen");
        if (!vrSession || vrAway || !player || dx::extension::isPointerNeeded() || !vrPlaying(player) || (wheel && *wheel)) {
            return false;
        }
        bool takes = key == dx::IK_Joy7 || key == dx::IK_Joy8 || key == dx::IK_Joy9 || key == dx::IK_Joy10;
        if (key == dx::IK_Joy3) {
            dx::UObject* item = dx::deusexplayer::inHand(player);
            dx::UClass* body = dx::objects::findClass("DeusEx.POVCorpse");
            takes = dx::pawn::carriedDecoration(player) || (body && item && item->isA(body));
        }
        if (takes) {
            vrPadTaken |= bit;
        }
        return takes;
    }

    // Back and Start keep what a tap does, and holding them saves and loads. The right trigger throws what is carried.
    void VrPlay::vrPadInput(dx::UObject* player, float delta)
    {
        if (vrPadPulled && dx::pawn::carriedDecoration(player) && !dx::deusexplayer::bSpyDroneActive(player)) {
            dropHeld(false);
        }
        const bool back = (vrPadTaken & vrPadBit(dx::IK_Joy7)) != 0;
        const bool start = (vrPadTaken & vrPadBit(dx::IK_Joy8)) != 0;
        const VrPress save = vrTapOrHold(vrPadBackHold, back && !vrPadBack, back, delta, VrSaveSeconds);
        const VrPress load = vrTapOrHold(vrPadStartHold, start && !vrPadStart, start, delta, VrSaveSeconds);
        vrPadBack = back;
        vrPadStart = start;
        if (save == VrPress::Tap) {
            vrTapKey(dx::IK_Joy7);
        } else if (load == VrPress::Tap) {
            vrTapKey(dx::IK_Joy8);
        } else if (save == VrPress::Hold) {
            vrQuickSave(player);
        } else if (load == VrPress::Hold) {
            vrQuickLoad(player);
        }
    }

    // Buttons and triggers reach the game the way they do without a headset. The sticks and the aim need the head.
    void VrPlay::vrReadGamepad(float delta)
    {
        vrPadMove = {};
        vrPadTurn = 0;
        vrPadScroll = 0;
        vrPadAim = vrHead;
        const bool before = vrPadUsed;
        // A stick that is slightly off its middle does not count.
        constexpr float moved = 0.3f;
        const bool hands = std::any_of(vrHands.begin(), vrHands.end(), [this](const vr::HandState& hand) {
            // Fingers around a game controller can look like a pinch.
            if (hand.bare && gamepad && vrPadUsed) {
                return false;
            }
            // A thumb may lie on its rest without playing.
            return (hand.buttons & ~static_cast<uint32_t>(vr::BUTTON_ThumbRest)) || std::hypot(hand.stickX, hand.stickY) > moved;
        });
        std::array<int, SDL_GAMEPAD_AXIS_COUNT> axes {};
        bool pad = false;
        if (gamepad) {
            for (int i = 0; i < SDL_GAMEPAD_AXIS_COUNT; i++) {
                axes[static_cast<size_t>(i)] = SDL_GetGamepadAxis(gamepad, static_cast<SDL_GamepadAxis>(i));
                pad = pad || std::abs(axes[static_cast<size_t>(i)]) > static_cast<int>(moved * 32767);
            }
            for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++) {
                pad = pad || SDL_GetGamepadButton(gamepad, static_cast<SDL_GamepadButton>(i));
            }
        }
        vrPadUsed = gamepad && !hands && (pad || vrPadUsed);
        vrlayout::follow(vrPadUsed ? vrlayout::Gamepad : vrlayout::Motion, hands || pad);
        // A game controller switches an augmentation right on the wheel, so none is selected there.
        vrwheel::select(vrPadUsed ? -1 : vrAugSlot);
        if (vrPadUsed != before) {
            SDL_Log("DeusExXR_VR: played with %s", vrPadUsed ? "a game controller" : "the headset's controllers");
        }
        if (!vrPadUsed) {
            return;
        }
        vrHands = {};
        // These three do the same as on the headset's controllers: crouch, laser or walk, and setting down what is carried.
        if (vrPadTaken & vrPadBit(dx::IK_Joy9)) {
            vrHands[0].buttons |= vr::BUTTON_Stick;
        }
        if (vrPadTaken & vrPadBit(dx::IK_Joy10)) {
            vrHands[1].buttons |= vr::BUTTON_Stick;
        }
        if (vrPadTaken & vrPadBit(dx::IK_Joy3)) {
            vrHands[1].buttons |= vr::BUTTON_Lower;
        }
        const bool pulls = axes[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER] > 32767 / 2;
        vrPadPulled = pulls && !vrPadPulls;
        vrPadPulls = pulls;
        if (dx::extension::isPointerNeeded()) {
            vrPadScroll = static_cast<float>(-axes[SDL_GAMEPAD_AXIS_RIGHTY]) / 32767.0f;
            return;
        }
        const dx::console::GamepadSettings& settings = dx::console::gamepadSettings();
        float x = 0;
        float y = 0;
        dx::console::shapeStick(axes[SDL_GAMEPAD_AXIS_LEFTX], -axes[SDL_GAMEPAD_AXIS_LEFTY], settings.leftDeadzone, settings.leftCurve, 1.0f, x, y);
        vrPadMove = { x / 1000.0f, y / 1000.0f };
        // The stick chooses from a wheel while one is open.
        if (!vrPadWheel()) {
            // The player's own setting for the speed counts here too. Its usual value turns as fast as the headset's controllers do.
            const float usual = dx::console::GamepadSettings {}.rightScale;
            dx::console::shapeStick(axes[SDL_GAMEPAD_AXIS_RIGHTX], 0, settings.rightDeadzone, settings.rightCurve, settings.rightScale / usual, x, y);
            vrPadTurn = x / 1000.0f * std::fmin(delta, 0.05f) * VrTurnSpeed * 65536.0f / 360.0f;
        }
        // Beside the chin and turned in a little, so that the item points at what the head aims at.
        vr::HandState& hand = vrHands[1];
        hand.tracked = true;
        hand.aim = vrHead;
        hand.aim.position = vrHead.position + vrHead.right * (vrLeftHanded ? -0.16f : 0.16f) - vrHead.up * 0.2f - vrHead.back * 0.34f;
        const dx::Vector target = vrHead.position - vrHead.back * 6.0f;
        hand.aim.back = (hand.aim.position - target).normal();
        hand.aim.right = vrHead.up.cross(hand.aim.back).normal();
        hand.aim.up = hand.aim.back.cross(hand.aim.right);
    }

    // The game's own gamepad support opens the wheels then.
    bool VrPlay::vrPadWheel() const
    {
        const uint32_t* open = vrPadUsed ? vrField<uint32_t>(vrRadial(), "bOpen") : nullptr;
        return open && *open;
    }

    bool VrPlay::vrPadVibrates(float left, float right, float seconds)
    {
        if (!vrPadUsed || !gamepad) {
            return false;
        }
        auto strength = [](float part) { return static_cast<Uint16>(std::clamp(part, 0.0f, 1.0f) * 65535.0f); };
        SDL_RumbleGamepad(gamepad, strength(left), strength(right), static_cast<Uint32>(seconds * 1000.0f));
        return true;
    }
}
