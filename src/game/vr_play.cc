#include "game/vr_play.h"

#include "audio/audio.h"
#include "engine/ladder_hooks.h"
#include "engine/rumble_hooks.h"
#include "engine/savegame.h"
#include "engine/spawn_hooks.h"
#include "render/texture_cache.h"

#ifdef __ANDROID__
#include <jni.h>
#endif

#ifndef __ANDROID__
#include "vr/vr_platform.h"
#endif

#include <filesystem>

namespace game {
#ifdef __ANDROID__
    namespace {
        void callActivity(const char* method)
        {
            JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
            jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
            if (!env || !activity) {
                return;
            }
            if (jclass cls = env->GetObjectClass(activity)) {
                if (jmethodID id = env->GetStaticMethodID(cls, method, "()V")) {
                    env->CallStaticVoidMethod(cls, id);
                }
                if (env->ExceptionCheck()) {
                    env->ExceptionClear();
                }
                env->DeleteLocalRef(cls);
            }
            env->DeleteLocalRef(activity);
        }
    }
#endif

    VrPlay::VrPlay(vr::Session* session, const VrHost& host)
        : VrHost(host)
        , vrSession(session)
    {
    }

    void VrPlay::prepareSettings()
    {
        for (const std::filesystem::path& file : dx::objects::packageFiles(".u")) {
            if (dx::iequals(file.stem().string(), "DeusEx") || dx::iequals(file.stem().string(), "DXController")) {
                SDL_Log("DeusExXR_VR: scripts from %s", file.string().c_str());
            }
        }
        vrgraphics::selectOnFirstRun();
        vrAutosaveOnFirstRun();
        vrupdate::start();
    }

    // Takes over the places where the game draws, vibrates and spawns. What was there before still gets its turn.
    void VrPlay::attachHooks()
    {
        dx::canvasHooks().drawActor = [this, before = dx::canvasHooks().drawActor](dx::UObject* actor, bool clearZ) {
            if (vrEye) {
                drawVrHeldActor(actor, *vrEye);
            } else {
                before(actor, clearZ);
            }
        };
        dx::extension::setProjector([this](const dx::Vector& location, float& pixelX, float& pixelY) {
            return projectVr(location, pixelX, pixelY);
        });
        // Shaking the view makes people sick in a headset. The controllers thump instead.
        dx::rumbleHooks().onHeavyStep = [this](float strength) {
            rumble.playHeavyStep(strength);
        };
        rumble.setHeadsetOutput([this](float left, float right, float seconds) {
            if (!vrSession->focused()) {
                return;
            }
            if (vrPadVibrates(left, right, seconds)) {
                return;
            }
            if (vrLeftHanded) {
                std::swap(left, right);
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
        dx::rumbleHooks().onHearSound = [this, before = dx::rumbleHooks().onHearSound](std::string_view sound, float distance, float radius, bool fromPlayerOrOwned) {
            before(sound, distance, radius, fromPlayerOrOwned);
            if (fromPlayerOrOwned && world) {
                vrHearItem(sound);
            }
        };
        dx::spawnHooks().place = [this](dx::UObject* spawner, dx::UClass* cls, dx::Vector& location, dx::Rotator& rotation) {
            return vrPlaceSpawn(spawner, cls, location, rotation);
        };
    }

    void VrPlay::attachWorld(dx::World& entered)
    {
        vrLastPlayer = nullptr;
        entered.inputHook = [this, before = entered.inputHook](dx::UObject* player, float delta) {
            before(player, delta);
            applyVrMovement(player, delta);
        };
    }

    void VrPlay::applyOptions(dx::RenderOptions& render)
    {
        dx::extension::setLargeInterface(true);
        vrEnhanced = vrgraphics::enhancements();
        vrTracker = vrgraphics::tracker();
        vrEyeScope = vrgraphics::eyeScope();
        vrTwoHanded = vrgraphics::twoHanded();
        if (vrLeftHanded != vrgraphics::leftHanded()) {
            vrLeftHanded = !vrLeftHanded;
            // What is held now would become a press of the other hand.
            vrIgnored = { ~0u, ~0u };
            SDL_Log("DeusExXR_VR: %s-handed", vrLeftHanded ? "left" : "right");
        }
        // The eye images have their own edge smoothing, and these screen effects cost too much twice.
        const int percent = vrgraphics::ResolutionPercent[static_cast<size_t>(vrgraphics::resolution())];
        vrSession->setEyeQuality(std::max(render.multisample, 1), static_cast<float>(percent) / 100.0f, vrgraphics::bothEyes() && !vrBothFailed);
        vrSession->setFoveation(vrgraphics::foveation());
        vrSession->setRefreshRate(static_cast<float>(vrgraphics::refreshRate()));
        render.multisample = 0;
        render.fxaa = false;
        render.ambientOcclusion = dx::OcclusionQuality::Off;
    }

    void VrDisplay::startAgain()
    {
#ifdef __ANDROID__
        callActivity("startAgain");
#else
        vr::platform::startAgain();
#endif
    }

    bool VrPlay::beginFrame(bool& running)
    {
        if (!vrSession->poll()) {
            running = false;
            return false;
        }
        if (vrRestarts) {
            running = false;
            return false;
        }
        vrCheckFocus();
        if (!vrSession->running() || !vrSession->beginFrame()) {
            SDL_Delay(10);
            return false;
        }
        return true;
    }

    float VrPlay::frameDelta() const
    {
        return vrSession->frameDelta();
    }

    void VrPlay::pollInput(float delta)
    {
        pollVrInput(delta);
    }

    void VrPlay::render()
    {
        renderVr();
    }

    void VrPlay::logFrame(double tickMs, double drawMs)
    {
        logVrFrame(static_cast<float>(tickMs), static_cast<float>(drawMs));
    }

    void VrPlay::placeEars(dx::Vector& location, dx::Rotator& rotation) const
    {
        if (!dx::Vector(vrHeadCamera.axes.xAxis).zero()) {
            location = vrHeadCamera.location;
            rotation = dx::vectorRotation(vrHeadCamera.axes.xAxis);
        }
    }

    bool VrPlay::away() const
    {
        return vrAway;
    }

    bool VrPlay::frozen() const
    {
        return vrAway || vrWheelHand >= 0 || vrPadWheel();
    }

    bool VrPlay::mirrorsWindow() const
    {
        return pcVr;
    }

    bool VrPlay::ignores(const SDL_Event& event) const
    {
        // The controllers point at the menus. The computer's mouse would only pull the pointer away.
        return pcVr && event.type >= SDL_EVENT_MOUSE_MOTION && event.type <= SDL_EVENT_MOUSE_WHEEL;
    }

    dx::UObject* VrPlay::vrPlayer() const
    {
        dx::UObject* player = world ? world->player() : nullptr;
        const bool usable = player && !player->destroyed && player->cls && player->data && dx::isPlayerPawn(player);
        return usable && player->cls->isChildOf(dx::objects::findClass("DeusEx.DeusExPlayer")) ? player : nullptr;
    }

    // False while the game moves the camera itself: title sequence, cutscenes and security cameras.
    bool VrPlay::vrOwnsView(dx::UObject* player) const
    {
        return player && !dx::pawn::bBehindView(player) && !dx::playerpawn::ViewTarget(player)
            && dx::vm::stateName(player) != dx::Name("Interpolating") && dx::vm::stateName(player) != dx::Name("Paralyzed");
    }

    bool VrPlay::vrPlaying(dx::UObject* player) const
    {
        if (!vrOwnsView(player) || !world || world->paused || dx::extension::isPointerNeeded()
            || dx::deusexplayer::ConPlay(player) || dx::pawn::Health(player) <= 0) {
            return false;
        }
        const dx::Name state = dx::vm::stateName(player);
        return state != dx::Name("Conversation") && state != dx::Name("Dying");
    }

    int32_t VrPlay::vrViewYaw(dx::UObject* player) const
    {
        return vrOwnsView(player) ? static_cast<int32_t>(std::lround(vrBodyYaw)) & 65535 : viewRotation.yaw;
    }

    void VrPlay::vrCommand(const char* command)
    {
        dx::console::execute(world ? world->player() : nullptr, command);
    }

    // Turns on the autosave of OpenDE's gamepad support, once. Whoever turns it off in the menu keeps it off.
    void VrPlay::vrAutosaveOnFirstRun()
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
    void VrPlay::vrTell(dx::UObject* player, const char* text)
    {
        SDL_Log("DeusExXR_VR: told: %s", text);
        dx::vm::Call message(player, dx::Name("ClientMessage"));
        if (message.valid()) {
            message.s(text).run();
        }
    }

    // The time of the newest save. Mods such as GMDX keep several quick saves, each in a place of its own.
    std::filesystem::file_time_type VrPlay::vrNewestSave()
    {
        std::filesystem::file_time_type newest = std::filesystem::file_time_type::min();
        std::error_code ignored;
        for (const auto& entry : std::filesystem::directory_iterator(dx::savegame::saveRoot(), ignored)) {
            const auto time = std::filesystem::last_write_time(entry.path() / "SaveInfo.dxs", ignored);
            if (!ignored && time > newest) {
                newest = time;
            }
        }
        return newest;
    }

    // With a mod, any save will do: the mod knows which of them are quick saves.
    bool VrPlay::vrHasQuickSave()
    {
        std::error_code ignored;
        return std::filesystem::is_regular_file(dx::savegame::slotDirectory(dx::savegame::QuickSaveIndex) / "SaveInfo.dxs", ignored)
            || (!dx::config::modDirectories().empty() && vrNewestSave() != std::filesystem::file_time_type::min());
    }

    // The game refuses to save during a radio message and does not say so.
    void VrPlay::vrQuickSave(dx::UObject* player)
    {
        const int32_t before = dx::deusexplayer::saveCount(player);
        const auto newest = vrNewestSave();
        const uint64_t start = SDL_GetTicks();
        vrCommand("QuickSave");
        if (dx::deusexplayer::saveCount(player) == before) {
            vrTell(player, "Cannot save right now. Try again in a moment.");
            return;
        }
        vrTell(player, vrNewestSave() > newest ? "Quick save done." : "The game could not be saved. Is the headset full?");
        SDL_Log("DeusExXR_VR: quick save took %d ms", static_cast<int>(SDL_GetTicks() - start));
    }

    // The game asks before it loads.
    void VrPlay::vrQuickLoad(dx::UObject* player)
    {
        if (vrHasQuickSave()) {
            vrCommand("QuickLoad");
        } else {
            vrTell(player, "There is no quick save yet.");
        }
    }

    bool VrPlay::vrLocateEyes(std::array<vr::EyePose, 2>& eyes)
    {
        if (!vrSession->locateEyes(eyes)) {
            return false;
        }
        const float hud = vr::panelDistance(eyes[0], VrPanelDistance, VrHudHeight / 2 - VrHudDrop, VrHudHeight / 2 + VrHudDrop, VrHudWidth / 2);
        const float menu = vr::panelDistance(eyes[0], VrPanelDistance, VrPanelHeight / 2, VrPanelHeight / 2, VrPanelWidth / 2);
        if (hud != vrHudAway || menu != vrMenuAway) {
            vrHudAway = hud;
            vrMenuAway = menu;
            SDL_Log("DeusExXR_VR: menus %.2f m away, HUD %.2f m", static_cast<double>(menu), static_cast<double>(hud));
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
        if (vrTestNod != 0) {
            const float c = std::cos(vrTestNod);
            const float s = std::sin(vrTestNod);
            for (vr::EyePose& eye : eyes) {
                const dx::Vector up = eye.up;
                eye.up = up * c + eye.back * s;
                eye.back = eye.back * c - up * s;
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
    void VrPlay::vrCheckFocus()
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

    // Lets go of everything. The press that brings the player back must end before it can do anything here.
    void VrPlay::vrLetGo()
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
    void VrPlay::vrLookToReturn(float delta)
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
        callActivity("returnToGame");
#endif
    }

    // Runs after the game has read its own keys, right before it moves the player.
    void VrPlay::applyVrMovement(dx::UObject* player, float delta)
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
        if (playing && vrPadUsed) {
            // How far the stick is pushed chooses between walking and running there, and would undo the choice made here.
            if (float* pushed = vrWalk ? vrField<float>(player, "GamepadStickMag") : nullptr) {
                *pushed = 0;
            }
            // The game has read the sticks itself, but it knows nothing of the head. Both are done here instead.
            dx::playerpawn::aBaseY(player) = 0;
            dx::playerpawn::aStrafe(player) = 0;
            dx::playerpawn::aTurn(player) = 0;
            dx::playerpawn::aLookUp(player) = 0;
        }
        const dx::Coords head = vr::composeEye({}, vrViewYaw(player), vrAnchor, vrHead).axes;
        // On a ladder, the hand or the head leads up from 10 degrees above level, and so does a cursor above the eyes.
        // Otherwise either one leads down from 25 degrees below level. With both about level it goes up.
        const float hand = vrHands[1].tracked ? -vrHands[1].aim.back.y : 0;
        const int16_t cursor = static_cast<int16_t>(dx::pawn::ViewRotation(player).pitch);
        const bool up = head.xAxis.z > 0.17f || hand > 0.17f || cursor > 0;
        dx::ladderHooks().leadsDown = playing && !up && (head.xAxis.z < -0.42f || hand < -0.42f);
        if (!playing || (vrMove.x == 0.0f && vrMove.y == 0.0f)) {
            return;
        }
        // The stick follows where the head looks. The game moves the character along its own heading.
        // Looking steeply up or down, for example along a ladder, the top of the head tells the heading better.
        const dx::Vector look = std::fabs(head.xAxis.z) > 0.7f ? head.xAxis - head.zAxis * head.xAxis.z : head.xAxis;
        const float level = look.size2D();
        const float lookYaw = level > 0.01f ? std::atan2(look.y, look.x) : dx::unrToRad(vrViewYaw(player));
        constexpr float FullSpeed = 6000.0f;
        if (dx::vm::stateName(player) == dx::Name("PlayerSwimming")) {
            const float pointed = vrHands[1].tracked && !vrPadUsed ? std::asin(std::clamp(hand, -1.0f, 1.0f)) : dx::unrToRad(cursor);
            const float pitch = vr::swimPitch(std::asin(std::clamp(head.xAxis.z, -1.0f, 1.0f)), pointed);
            dx::Rotator& aim = dx::pawn::ViewRotation(player);
            // The game lets a swimmer climb out only while the aim is up as well.
            const dx::UObject* eyes = reinterpret_cast<dx::PointRegion*>(dx::pawn::HeadRegion(player))->zone;
            if (vrMove.y > 0 && pitch > 0.4f && eyes && !dx::zoneinfo::bWaterZone(const_cast<dx::UObject*>(eyes)) && !dx::pawn::bFire(player)) {
                aim.pitch = static_cast<int32_t>(pitch * 32768.0f / dx::Pi);
            }
            // The game swims along the aim, sideways and up at 0.2, 0.1 and 0.1 of these numbers. They are chosen to end up in the wanted direction.
            const dx::Vector ahead { std::cos(lookYaw) * std::cos(pitch), std::sin(lookYaw) * std::cos(pitch), std::sin(pitch) };
            const dx::Vector right { -std::sin(lookYaw), std::cos(lookYaw), 0 };
            const dx::Vector way = (ahead * vrMove.y + right * vrMove.x) * FullSpeed;
            const float aimYaw = dx::unrToRad(aim.yaw);
            const float aimPitch = dx::unrToRad(static_cast<int16_t>(aim.pitch));
            const float along = (way.x * std::cos(aimYaw) + way.y * std::sin(aimYaw)) / std::max(std::cos(aimPitch), 0.05f);
            dx::playerpawn::aBaseY(player) += along;
            dx::playerpawn::aStrafe(player) += (way.y * std::cos(aimYaw) - way.x * std::sin(aimYaw)) * 2.0f;
            dx::playerpawn::aUp(player) += (way.z - along * std::sin(aimPitch)) * 2.0f;
            return;
        }
        const float turn = lookYaw - dx::unrToRad(dx::actor::Rotation(player).yaw);
        dx::playerpawn::aBaseY(player) += (vrMove.y * std::cos(turn) - vrMove.x * std::sin(turn)) * FullSpeed;
        dx::playerpawn::aStrafe(player) += (vrMove.y * std::sin(turn) + vrMove.x * std::cos(turn)) * FullSpeed;
    }

    // The game starts bullet trails and empty cases at the player's eyes, where a flat screen has the gun.
    // Bullets still hit the same place.
    bool VrPlay::vrPlaceSpawn(dx::UObject* spawner, dx::UClass* cls, dx::Vector& location, dx::Rotator& rotation)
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
            // The game throws it to the right, whichever hand holds the gun.
            location = vrItem.port + vrItem.axes.yAxis * (vrMirrorsItem ? -1.5f : 1.5f);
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

    // Where the player's eyes are, without the walking bob, which is uncomfortable in a headset.
    dx::Vector VrPlay::vrBodyLocation(dx::UObject* player) const
    {
        if (player && !player->destroyed && !dx::pawn::bBehindView(player) && !dx::playerpawn::ViewTarget(player)) {
            return dx::actor::Location(player) + dx::Vector { 0, 0, dx::pawn::EyeHeight(player) + vrLeanRise } - vrLeanShift * vrLeanShare;
        }
        return viewLocation;
    }

    void VrPlay::logVrFrame(float tickMs, float drawMs)
    {
        vrTickMs += tickMs;
        vrDrawMs += drawMs;
        vrWorstMs = std::max(vrWorstMs, tickMs + drawMs);
        const int missed = vrSession->takeMissedFrames();
        vrMissed += missed;
        if (vrSpeed.on()) {
            const auto& drawn = renderer->stats();
            const auto& textures = dx::TextureCache::uploaded();
            vrSpeed.add({ tickMs, drawMs, missed, drawn.drawCalls, drawn.triangles, textures.count, textures.bytes, textures.ms, textures.held },
                world ? dx::savegame::mapBaseName(world->url) : std::string(), vrSession->refreshRate());
        }
        if (++vrFrames < 360) {
            return;
        }
        const auto count = static_cast<float>(vrFrames);
        const auto& st = renderer->stats();
        SDL_Log("DeusExXR_VR: rate=%.0f missed=%d of %d game=%.2fms eyes=%.2fms worst=%.2fms rightEye(lgt=%.2f occ=%.2f sky=%.2f bsp=%.2f act=%.2f) dc=%d tri=%d",
            static_cast<double>(vrSession->refreshRate()), vrMissed, vrFrames,
            static_cast<double>(vrTickMs / count), static_cast<double>(vrDrawMs / count), static_cast<double>(vrWorstMs),
            static_cast<double>(st.lightsMs), static_cast<double>(st.occludeMs), static_cast<double>(st.skyMs),
            static_cast<double>(st.bspMs), static_cast<double>(st.actorsMs), st.drawCalls, st.triangles);
        vrMissed = 0;
        vrFrames = 0;
        vrTickMs = 0;
        vrDrawMs = 0;
        vrWorstMs = 0;
    }
}
