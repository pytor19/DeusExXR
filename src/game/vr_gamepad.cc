#include "game/vr_layout.h"
#include "game/vr_names.h"
#include "engine/gamepad_input.h"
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
            dx::UClass* body = game::vrnames::cls("DeusEx.POVCorpse");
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
        std::array<int, PadAxes> axes {};
        bool pad = false;
        if (gamepad) {
            for (int i = 0; i < PadAxes; i++) {
                axes[static_cast<size_t>(i)] = SDL_GameControllerGetAxis(gamepad, static_cast<SDL_GameControllerAxis>(i));
                pad = pad || std::abs(axes[static_cast<size_t>(i)]) > static_cast<int>(moved * 32767);
            }
            for (int i = 0; i < PadButtons; i++) {
                pad = pad || SDL_GameControllerGetButton(gamepad, static_cast<SDL_GameControllerButton>(i));
            }
        }
        vrPadUsed = gamepad && !hands && (pad || vrPadUsed);
        vrlayout::follow(vrPadUsed ? vrlayout::Gamepad : vrlayout::Motion, hands || pad);
        // A game controller switches an augmentation right on the wheel, so none is selected there.
        vrwheel::select(vrPadUsed ? -1 : vrAugSlot);
        if (vrPadUsed != before) {
            SDL_Log("DeusExXR_VR: played with %s", vrPadUsed ? "a game controller" : "the headset's controllers");
        }
        dx::UObject* player = vrPlayer();
        if (!vrPadUsed || !vrPlaying(player)) {
            vrPadAimed = false;
        }
        vrPadPoint(0, 0);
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
        const bool pulls = axes[SDL_CONTROLLER_AXIS_TRIGGERRIGHT] > 32767 / 2;
        vrPadPulled = pulls && !vrPadPulls;
        vrPadPulls = pulls;
        if (dx::extension::isPointerNeeded()) {
            vrPadScroll = static_cast<float>(-axes[SDL_CONTROLLER_AXIS_RIGHTY]) / 32767.0f;
            return;
        }
        const dx::console::GamepadSettings& settings = dx::console::gamepadSettings();
        float x = 0;
        float y = 0;
        dx::console::shapeStick(axes[SDL_CONTROLLER_AXIS_LEFTX], -axes[SDL_CONTROLLER_AXIS_LEFTY], settings.leftDeadzone, settings.leftCurve, 1.0f, x, y);
        vrPadMove = { x / 1000.0f, y / 1000.0f };
        // The stick chooses from a wheel while one is open.
        if (!vrPadWheel()) {
            // The player's own setting for the speed counts here too. Its usual value turns as fast as the headset's controllers do.
            const float usual = dx::console::GamepadSettings {}.rightScale;
            dx::console::shapeStick(axes[SDL_CONTROLLER_AXIS_RIGHTX], -axes[SDL_CONTROLLER_AXIS_RIGHTY], settings.rightDeadzone, settings.rightCurve, settings.rightScale / usual, x, y);
            // A scope magnifies the movement as well.
            const float zoom = player && vrScopeView(player) ? std::fmax(vr::scopeZoom(dx::pawn::FovAngle(player)), 1.0f) : 1.0f;
            const float step = std::fmin(delta, 0.05f) * VrTurnSpeed * dx::Pi / 180.0f / 1000.0f / zoom;
            vrPadPoint(x * step, (settings.invertLookY ? -y : y) * step * 0.5f);
        }
        // Beside the chin and turned in a little, so that the item points at the crosshair.
        vr::HandState& hand = vrHands[1];
        hand.tracked = true;
        hand.aim = vrPadAim;
        hand.aim.position = vrHead.position + vrPadAim.right * (vrLeftHanded ? -0.16f : 0.16f) - vrPadAim.up * 0.2f - vrPadAim.back * 0.34f;
        const dx::Vector target = vrHead.position - vrPadAim.back * 6.0f;
        hand.aim.back = (hand.aim.position - target).normal();
        hand.aim.right = vrPadAim.up.cross(hand.aim.back).normal();
        hand.aim.up = hand.aim.back.cross(hand.aim.right);
    }

    // The right stick aims: sideways it turns the player, which also brings the crosshair back to the middle of the view, and
    // up and down it moves the crosshair. The head looks around freely, but the crosshair never leaves the view.
    void VrPlay::vrPadPoint(float right, float up)
    {
        const float headYaw = std::atan2(vrHead.back.x, vrHead.back.z);
        const float headPitch = std::asin(std::clamp(-vrHead.back.y, -1.0f, 1.0f));
        if (!vrPadAimed) {
            vrPadYaw = headYaw;
            vrPadPitch = headPitch;
            vrPadAimed = true;
        }
        const float degree = dx::Pi / 180.0f;
        const float side = std::fmin(std::atan(std::fmin(std::fabs(vrHead.tanLeft), std::fabs(vrHead.tanRight))) * 0.6f, 20.0f * degree)
            / std::fmax(std::cos(headPitch), 0.3f);
        const float rise = std::fmin(std::atan(std::fmin(std::fabs(vrHead.tanUp), std::fabs(vrHead.tanDown))) * 0.75f, 20.0f * degree);
        const float before = std::clamp(std::remainder(headYaw - vrPadYaw, 2.0f * dx::Pi), -side, side);
        const float after = before * std::exp(-std::fabs(right) / (15.0f * degree));
        // The aim turns by just as much as the stick says, and the view turns more or less to catch up.
        vrPadTurn = (right + before - after) * 32768.0f / dx::Pi;
        vrPadYaw = headYaw - after;
        vrPadPitch = std::clamp(std::clamp(vrPadPitch + up, headPitch - rise, headPitch + rise), -88.0f * degree, 88.0f * degree);
        const float level = std::cos(vrPadPitch);
        vrPadAim = vrHead;
        vrPadAim.back = { std::sin(vrPadYaw) * level, -std::sin(vrPadPitch), std::cos(vrPadYaw) * level };
        vrPadAim.right = { std::cos(vrPadYaw), 0, -std::sin(vrPadYaw) };
        vrPadAim.up = vrPadAim.back.cross(vrPadAim.right);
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
        SDL_GameControllerRumble(gamepad, strength(left), strength(right), static_cast<Uint32>(seconds * 1000.0f));
        return true;
    }
}
