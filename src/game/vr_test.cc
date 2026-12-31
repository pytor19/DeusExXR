#include "game/vr_play.h"

namespace game {
    // Everything that starts with "vr", and these:
    // "video VRResolution 3" changes a setting, and "opt eyespanlimit 2" or "opt eyemeshdetail 50" the drawing.
    bool VrPlay::runTestCommand(const std::string& verb, const std::string& rest)
    {
        const size_t gap = rest.find(' ');
        if (verb == "video" && gap != std::string::npos) {
            dx::config::system().set(dx::config::system().get("Engine.Engine", "ViewportManager").value_or("WinDrv.WindowsClient"), rest.substr(0, gap), rest.substr(gap + 1));
            return true;
        }
        if (verb == "opt") {
            char key[32] = {};
            int value = 1;
            std::sscanf(rest.c_str(), "%31s %d", key, &value);
            if (std::strcmp(key, "eyespanlimit") == 0) {
                renderer->setEyeSpanLimit(value);
                return true;
            }
            if (std::strcmp(key, "eyemeshdetail") == 0) {
                renderer->setEyeMeshDetail(static_cast<float>(value) * 0.01f);
                return true;
            }
            return false;
        }
        if (verb.rfind("vr", 0) != 0) {
            return false;
        }
        vrTestCommand(verb, rest);
        return true;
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
    // "vrhead 60 20" turns the head left and up by that many degrees. "vrtalk PaulDenton" moves next to the nearest such character and starts a conversation.
    // "vrradio DL_StartGame" plays that radio message.
    bool VrPlay::vrTestCommand(const std::string& verb, const std::string& rest)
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
        // "vrgrip 14 6 -9" moves the place where the hand holds an item.
        if (verb == "vrgrip") {
            std::sscanf(rest.c_str(), "%f %f %f", &vrGrip.x, &vrGrip.y, &vrGrip.z);
            return true;
        }
        // "vrpad 0x8 0 -1 0.5 0 0 1" plugs in a game controller with those buttons held (one bit for each SDL button), left stick,
        // right stick and triggers. "vrpad off" pulls it out. "vrpadlog" writes to the log what it does.
        if (verb == "vrpad") {
            unsigned int buttons = 0;
            std::array<float, 6> axes {};
            if (rest == "off") {
                if (vrTestPad) {
                    const SDL_JoystickID id = SDL_GetJoystickID(vrTestPad);
                    SDL_CloseJoystick(vrTestPad);
                    SDL_DetachVirtualJoystick(id);
                    vrTestPad = nullptr;
                }
                return true;
            }
            std::sscanf(rest.c_str(), "%x %f %f %f %f %f %f", &buttons, &axes[0], &axes[1], &axes[2], &axes[3], &axes[4], &axes[5]);
            if (!vrTestPad) {
                SDL_VirtualJoystickDesc desc;
                SDL_INIT_INTERFACE(&desc);
                desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
                desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
                desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
                desc.name = "DeusExXR test";
                vrTestPad = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&desc));
            }
            for (int i = 0; vrTestPad && i < SDL_GAMEPAD_BUTTON_COUNT; i++) {
                SDL_SetJoystickVirtualButton(vrTestPad, i, (buttons >> i) & 1u);
            }
            for (int i = 0; vrTestPad && i < SDL_GAMEPAD_AXIS_COUNT; i++) {
                // Triggers rest at the lowest value.
                const float value = axes[static_cast<size_t>(i)];
                SDL_SetJoystickVirtualAxis(vrTestPad, i, static_cast<Sint16>((i >= SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? value * 2 - 1 : value) * 32767));
            }
            return vrTestPad != nullptr;
        }
        if (verb == "vrpadlog") {
            if (dx::UObject* hero = vrPlayer()) {
                dx::UObject* held = dx::deusexplayer::inHand(hero);
                const dx::Vector place = dx::actor::Location(hero);
                SDL_Log("DeusExXR_VR: pad %d, body %.0f degrees, at %.0f %.0f %.0f, crouched %d, wheel %d, window %d, holding %s, crosshair %.0f right %.0f up of the head", vrPadUsed ? 1 : 0,
                    static_cast<double>(std::fmod(vrBodyYaw, 65536.0f) * 360.0f / 65536.0f), static_cast<double>(place.x), static_cast<double>(place.y), static_cast<double>(place.z),
                    dx::pawn::bDuck(hero) ? 1 : 0, vrPadWheel() ? 1 : 0, vrGui ? 1 : 0, held ? held->cls->name.str().c_str() : "nothing",
                    static_cast<double>(std::remainder(std::atan2(vrHead.back.x, vrHead.back.z) - vrPadYaw, 2.0f * dx::Pi) * 180.0f / dx::Pi),
                    static_cast<double>((vrPadPitch + std::asin(std::clamp(vrHead.back.y, -1.0f, 1.0f))) * 180.0f / dx::Pi));
            }
            return true;
        }
        // "vrpage MenuScreenVROptions" opens that settings page, and "vrpages" writes the rows of all of them to the log.
        if (verb == "vrpage") {
            dx::UClass* page = dx::objects::findClass(rest.find('.') == std::string::npos ? "DeusEx." + rest : rest);
            dx::vm::Call open(dx::extension::rootWindow(), dx::Name("InvokeMenuScreen"));
            if (page && open.valid()) {
                open.obj(page).run();
            }
            return page != nullptr;
        }
        if (verb == "vrpages") {
            for (const char* name : { "MenuScreenControls", "MenuScreenOptions", "MenuScreenExtraGameplayOptions", "MenuScreenDisplay", "MenuScreenExtraGraphicsOptions", "MenuScreenSound", "MenuScreenVROptions", "MenuScreenVRControls" }) {
                dx::UClass* page = dx::objects::findClass(std::string("DeusEx.") + name);
                dx::UProperty* choices = page ? page->findProperty(dx::Name("choices")) : nullptr;
                for (int i = 0; choices && i < choices->arrayDim; i++) {
                    if (dx::UObject* choice = *reinterpret_cast<dx::UObject**>(page->defaultObject->propertyAddress(dx::Name("choices"), i))) {
                        SDL_Log("DeusExXR_VR: page %s: %s", name, choice->name.str().c_str());
                    }
                }
            }
            return true;
        }
        // "vrreset" presses Restore Defaults on the open settings page and saves it, "vrreset keep" only saves it. Both write the VR switches to the log.
        if (verb == "vrreset") {
            dx::vm::Call top(dx::extension::rootWindow(), dx::Name("GetTopWindow"));
            dx::UObject* page = nullptr;
            if (top.valid()) {
                top.run();
                page = *reinterpret_cast<dx::UObject**>(top.returnValue());
            }
            for (const char* name : { "ResetToDefaults", "SaveSettings" }) {
                if (!page) {
                    break;
                }
                dx::vm::Call step(page, dx::Name(name));
                if (step.valid() && (rest != "keep" || std::strcmp(name, "SaveSettings") == 0)) {
                    step.run();
                }
            }
            const std::string section = dx::config::system().get("Engine.Engine", "ViewportManager").value_or("WinDrv.WindowsClient");
            for (const char* key : { "VRLeftHanded", "VRScopeAtEye", "VRTwoHanded", "VRVisualEnhancements", "VRCompletionTracker", "FXAA", "LimitTextureAnimation" }) {
                SDL_Log("DeusExXR_VR: saved %s=%s", key, dx::config::system().get(section, key).value_or("").c_str());
            }
            return true;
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
                dx::UObject** ammo = vrField<dx::UObject*>(item, "AmmoType");
                SDL_Log("DeusExXR_VR: loaded with %s", ammo && *ammo ? (*ammo)->cls->name.str().c_str() : "nothing");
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
            float left = 0;
            float up = 0;
            std::sscanf(rest.c_str(), "%f %f", &left, &up);
            vrTestTurn = left * dx::Pi / 180.0f;
            vrTestNod = up * dx::Pi / 180.0f;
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
            vrTestNod = 0;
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
    void VrPlay::vrLayOutKit(dx::UObject* player)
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

    void VrPlay::applyVrTestInput()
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

    void VrPlay::saveVrShot(const char* suffix, size_t eye)
    {
        if (pendingShot.empty()) {
            return;
        }
        std::vector<uint8_t> pixels;
        int shotWidth = 0;
        int shotHeight = 0;
        vrSession->prepareRead(eye);
        renderer->readPixels(pixels, shotWidth, shotHeight);
        saveBmp(pendingShot + suffix, pixels, shotWidth, shotHeight);
    }
}
