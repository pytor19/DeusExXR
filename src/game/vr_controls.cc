#include "game/vr_play.h"

namespace game {
    bool VrPlay::vrPressed(size_t hand, uint32_t button) const
    {
        return (vrHeld[hand] & button) && !(vrWasHeld[hand] & button);
    }

    void VrPlay::vrTapKey(uint8_t key)
    {
        handleKey(key, true);
        handleKey(key, false);
    }

    // Presses or releases a mouse button, on the open window if there is one.
    void VrPlay::vrMouse(uint8_t key, bool& held, bool wanted, bool gui)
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

    void VrPlay::vrPlaceMenu()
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
    void VrPlay::vrAim(dx::UObject* player)
    {
        const vr::EyePose& pointer = vrPadUsed ? vrPadAim : vrHands[1].tracked ? vrHands[1].aim : vrHead;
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
    bool VrPlay::vrInReach(const dx::Vector& place, const dx::Vector& eyes, const dx::Vector& head, const dx::Vector& hand)
    {
        const float nearest = std::min({ (place - eyes).sizeSquared(), (place - head).sizeSquared(), (place - hand).sizeSquared() });
        return nearest < VrItemReach * VrItemReach;
    }

    // The game highlights what is in line with the character's eyes and close to them. A player who bends towards an
    // item sees the crosshair on it from somewhere else, so items and bodies under the crosshair are looked up again.
    // Items also count when the crosshair just misses them and there is nothing else to use.
    dx::UObject* VrPlay::vrItemAt(dx::UObject* player, const dx::Vector& shown, const dx::Vector& head, const dx::Vector& hand, bool nothingElse) const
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
    dx::UObject* VrPlay::vrScopeView(dx::UObject* player) const
    {
        dx::UObject** view = vrField<dx::UObject*>(dx::extension::rootWindow(), "scopeView");
        const uint32_t* open = view ? vrField<uint32_t>(*view, "bViewVisible") : nullptr;
        return open && *open && vrPlaying(player) ? *view : nullptr;
    }

    // Right stick up throws what is held, down lets it fall. Losing a weapon in a fight is costly, so it takes
    // a full, straight push of half a second. Turning, firing or using a wheel calls it off until the stick
    // has been back in the middle.
    void VrPlay::vrDropOrThrow(dx::UObject* player, int push, float delta)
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

    void VrPlay::vrToggleScope(dx::UObject* player)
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
    void VrPlay::vrTrackLean(dx::UObject* player)
    {
        const float lean = dx::deusexplayer::curLeanDist(player);
        vrLeanShift = vrLeanShift + vrLeanSide * (lean - vrLeanLast);
        vrLeanLast = lean;
    }

    // Leaning or tilting the head sideways makes the character lean, so that it can really look and
    // shoot around a corner. The game decides whether there is room.
    void VrPlay::vrLean(dx::UObject* player, float delta, bool playing)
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

    void VrPlay::vrReload(dx::UObject* player)
    {
        dx::UObject* held = dx::deusexplayer::inHand(player);
        dx::UClass* gunClass = dx::objects::findClass("DeusEx.DeusExWeapon");
        if (held && !held->destroyed && held->cls && gunClass && held->cls->isChildOf(gunClass) && !dx::deusexweapon::bHandToHand(held)
            && dx::weapon::ReloadCount(held) > 0 && dx::deusexweapon::ClipCount(held) > 0) {
            vrCommand("ReloadWeapon");
        }
    }

    // A tap is known when the button comes up, a hold once it has lasted.
    VrPlay::VrPress VrPlay::vrTapOrHold(VrHold& hold, size_t hand, uint32_t button, float delta, float seconds)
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

    // The item and augmentation wheels come with OpenDE's gamepad support.
    dx::UObject* VrPlay::vrRadial() const
    {
        dx::UObject** radial = vrField<dx::UObject*>(dx::extension::rootWindow(), "radial");
        return radial && *radial && !(*radial)->destroyed ? *radial : nullptr;
    }

    // Right grip: a tap reloads, holding it opens the item wheel.
    // Left grip: opens the augmentation wheel for as long as it is held.
    // Left trigger: switches the selected augmentation.
    void VrPlay::vrWheels(dx::UObject* player, float delta)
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

    void VrPlay::vrOpenWheel(int hand)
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
    void VrPlay::vrTurnWheel()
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
    void VrPlay::vrDropWheel()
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

    // The game lets the aim of a drunk player wander in a circle, faster the more there is to sleep off. Here the hand
    // sets the aim, so the hand wanders, with all that it holds. The view stays with the head, or it would be sickening.
    void VrPlay::vrSwayHand(dx::UObject* player, float delta)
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
        for (vr::EyePose* aim : { &vrHands[1].aim, &vrPadAim }) {
            const dx::Vector right = aim->right * std::cos(yaw) + aim->back * std::sin(yaw);
            const dx::Vector back = aim->back * std::cos(yaw) - aim->right * std::sin(yaw);
            aim->right = right;
            aim->back = back * std::cos(pitch) - aim->up * std::sin(pitch);
            aim->up = aim->up * std::cos(pitch) + back * std::sin(pitch);
        }
    }

    void VrPlay::pollVrInput(float delta)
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
        vrReadGamepad(delta);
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
            // With a game controller, OpenDE's own gamepad support opens the keyboard.
            if (!vrPadUsed) {
                vrFollowTextField();
            }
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

    void VrPlay::vrMenuInput(float delta)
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
        // The tracker shows a cursor of its own, and a game controller moves from button to button.
        dx::extension::setCursorHidden(onTracker || vrPadUsed);
        if (hand.tracked && !onTracker) {
            const vr::PanelHit hit = vr::pointAtPanel(hand.aim.position, -hand.aim.back, vrMenuPosition, vrMenuYaw,
                vrMenuIsAnswers ? VrHudWidth : VrPanelWidth, vrMenuIsAnswers ? VrHudHeight : VrPanelHeight);
            if (hit.hit) {
                dx::extension::mouseMove(hit.u * static_cast<float>(vr::Session::SheetWidth), hit.v * static_cast<float>(vr::Session::SheetHeight));
            }
        }
        if (vrTyping() && !vrPadUsed) {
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
        // The right stick scrolls lists. A game controller cannot point, so there it is the tracker's, and the game sees to its own.
        const bool scrollsTracker = onTracker || (vrPadUsed && vrPlayer() && vrGoalsScreen());
        const float push = !vrPadUsed ? vrHands[1].stickY : scrollsTracker ? vrPadScroll : 0;
        vrScrollWait -= delta;
        if (std::fabs(push) < 0.5f) {
            vrScrollWait = 0;
        } else if (vrScrollWait <= 0) {
            vrScrollWait = 0.12f;
            if (scrollsTracker) {
                vrScrollTracker(vrPlayer(), push > 0 ? -1 : 1);
                return;
            }
            const uint8_t wheel = push > 0 ? dx::IK_MouseWheelUp : dx::IK_MouseWheelDown;
            dx::extension::mouseButton(wheel, true);
            dx::extension::mouseButton(wheel, false);
        }
    }

    // Title sequence, cutscenes and conversations without choices.
    void VrPlay::vrSceneInput(dx::UObject* player)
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
    bool VrPlay::vrHandsEmpty(dx::UObject* player)
    {
        return !dx::deusexplayer::inHand(player) && !dx::deusexplayer::inHandPending(player) && !dx::pawn::Weapon(player)
            && !dx::pawn::carriedDecoration(player) && !dx::deusexplayer::bSpyDroneActive(player);
    }

    void VrPlay::vrPlayInput(dx::UObject* player, float delta)
    {
        vrMenuPlaced = false;
        const vr::HandState& left = vrHands[0];
        const vr::HandState& right = vrHands[1];
        vrMove = vrPadUsed ? vrPadMove : vr::shapeMoveStick(left.stickX, left.stickY);
        vrBodyYaw += vrPadTurn;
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
}
