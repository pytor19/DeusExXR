#include "deusex/script_changes.h"

#include "core/config.h"
#include "core/objects.h"
#include "core/vm.h"
#include "deusex/script_additions.h"
#include "engine/actor.h"
#include "engine/input.h"
#include "engine/props_engine.h"
#include "engine/props_extension.h"
#include "extension/windows.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace dx::additions {
    namespace {
        // How far a trigger has to be pulled, and how far the stick has to be pushed to run.
        constexpr float TriggerPulled = 0.3f;
        constexpr float RunFrom = 0.6f;
        constexpr float WalkBelow = 0.55f;
        constexpr float SlowestSpeed = 30.0f;

        template <typename T>
        T* member(UObject* object, const char* name)
        {
            uint8_t* address = object ? object->propertyAddress(Name(name)) : nullptr;
            return reinterpret_cast<T*>(address);
        }

        template <typename T>
        T value(UObject* object, const char* name)
        {
            const T* found = member<T>(object, name);
            return found ? *found : T {};
        }

        void set(UObject* object, const char* name, bool on)
        {
            if (uint32_t* found = member<uint32_t>(object, name)) {
                *found = on ? 1 : 0;
            }
        }

        template <typename T>
        T answer(vm::Call& call)
        {
            call.run();
            const uint8_t* result = call.returnValue();
            return result ? *reinterpret_cast<const T*>(result) : T {};
        }

        UObject* rootOf(UObject* player)
        {
            return value<UObject*>(player, "rootWindow");
        }

        bool padHasCursor(UObject* root)
        {
            vm::Call call(root, Name("IsGamepadCursorMode"));
            return answer<uint32_t>(call) != 0;
        }

        // Runs what the game itself does in a function that is changed here, with the same parameters.
        void runOwn(UObject* self, Frame& stack, void* result)
        {
            UFunction* function = static_cast<UFunction*>(stack.node);
            struct Pause {
                UFunction* function;
                NativeFunction change;
                ~Pause() { function->scriptOverride = change; }
            } pause { function, function->scriptOverride };
            function->scriptOverride = nullptr;
            vm::Call call(self, function);
            if (!call.valid()) {
                return;
            }
            for (size_t i = 0; i < function->params.size(); i++) {
                const UProperty* property = function->params[i];
                std::memcpy(call.parameter(i), stack.locals + property->offset, property->totalSize());
            }
            call.run();
            if (result && call.returnValue()) {
                std::memcpy(result, call.returnValue(), function->returnParm->totalSize());
            }
        }

        template <typename T>
        T argument(Frame& stack, size_t index)
        {
            const UFunction* function = static_cast<UFunction*>(stack.node);
            return index < function->params.size() ? *reinterpret_cast<T*>(stack.locals + function->params[index]->offset) : T {};
        }

        // Keeps the part of a turn that is too small for the game's whole numbers, so that slow turns are not lost.
        int32_t whole(float turn, float& rest)
        {
            turn += rest;
            const int32_t steps = static_cast<int32_t>(turn);
            rest = turn - static_cast<float>(steps);
            return steps;
        }

        // --- What DXController calls ---

        void nothing(UObject*, Frame& stack, void*)
        {
            vm::finish(stack);
        }

        void ignoreText(UObject*, Frame& stack, void*)
        {
            vm::get<std::string>(stack);
            vm::finish(stack);
        }

        void answerNo(UObject*, Frame& stack, void* result)
        {
            vm::finish(stack);
            vm::retBool(result, false);
        }

        void leftStick(UObject* self, Frame& stack, void*)
        {
            const float x = vm::get<float>(stack);
            const float y = vm::get<float>(stack);
            vm::finish(stack);
            *member<float>(self, "GamepadStickX") = x;
            *member<float>(self, "GamepadStickY") = y;
            *member<float>(self, "GamepadStickMag") = std::min(std::hypot(x, y) / 1000.0f, 1.0f);
        }

        void leftTrigger(UObject* self, Frame& stack, void*)
        {
            const bool held = vm::get<float>(stack) >= TriggerPulled;
            vm::finish(stack);
            if (held == (value<uint32_t>(self, "bGamepadLeftTriggerHeld") != 0)) {
                return;
            }
            set(self, "bGamepadLeftTriggerHeld", held);
            UObject* weapon = pawn::Weapon(self);
            if (!weapon || !weapon->isA(Name("DeusExWeapon"))) {
                return;
            }
            if (value<uint32_t>(weapon, "bHasScope")) {
                if (vm::stateName(weapon) == Name("Reload")) {
                    // The weapon goes back to this once it is loaded.
                    set(weapon, "bWasZoomed", held);
                } else {
                    vm::Call(weapon, Name(held ? "ScopeOn" : "ScopeOff")).run();
                }
            } else if (held && value<uint32_t>(weapon, "bHasLaser")) {
                vm::Call(weapon, Name("LaserToggle")).run();
            }
        }

        void rightTrigger(UObject* self, Frame& stack, void*)
        {
            const bool held = vm::get<float>(stack) >= TriggerPulled;
            vm::finish(stack);
            if (held == (value<uint32_t>(self, "bGamepadRightTriggerHeld") != 0)) {
                return;
            }
            set(self, "bGamepadRightTriggerHeld", held);
            if (held) {
                vm::Call(self, Name("ParseLeftClick")).run();
                pawn::bFire(self) = 1;
                vm::Call(self, Name("Fire")).f(0).run();
            } else {
                pawn::bFire(self) = 0;
            }
        }

        void crouch(UObject* self, Frame& stack, void*)
        {
            vm::finish(stack);
            pawn::bDuck(self) = 1;
        }

        void standUp(UObject* self, Frame& stack, void*)
        {
            vm::finish(stack);
            pawn::bDuck(self) = 0;
        }

        void itemWheel(UObject* self, Frame& stack, void*)
        {
            const bool held = vm::getBool(stack);
            vm::finish(stack);
            set(self, "bGamepadLBHeld", held);
        }

        void augmentationWheel(UObject* self, Frame& stack, void*)
        {
            const bool held = vm::getBool(stack);
            vm::finish(stack);
            set(self, "bGamepadRBHeld", held);
        }

        // Back: closes the inventory pages, or opens the one that was last open.
        void toggleScreens(UObject* self, Frame& stack, void*)
        {
            vm::finish(stack);
            UObject* root = rootOf(self);
            UClass** last = member<UClass*>(self, "LastPersonaScreen");
            if (!root || !last) {
                return;
            }
            vm::Call top(root, Name("GetTopWindow"));
            if (UObject* open = answer<UObject*>(top); open && open->isA(Name("PersonaScreenBaseWindow"))) {
                *last = open->cls;
                vm::Call(root, Name("ClearWindowStack")).run();
                return;
            }
            vm::Call restricted(self, Name("RestrictInput"));
            if (answer<uint32_t>(restricted)) {
                return;
            }
            if (!*last) {
                *last = objects::findClass("DeusEx.PersonaScreenInventory");
            }
            vm::Call(self, Name("InvokeUIScreen")).obj(*last).run();
        }

        // Security cameras on a computer.
        void turnCamera(UObject* self, Frame& stack, void*)
        {
            const float yaw = vm::get<float>(stack);
            const float pitch = vm::get<float>(stack);
            vm::finish(stack);
            static float restYaw = 0;
            static float restPitch = 0;
            UObject* selected = value<UObject*>(self, "selectedCamera");
            UObject* camera = value<UObject*>(selected, "camera");
            UObject* view = value<UObject*>(selected, "winCamera");
            const Rotator* now = member<Rotator>(camera, "ReplicatedRotation");
            if (!view || !now) {
                return;
            }
            const float zoom = value<float>(view, "fov") / 90.0f;
            Rotator turned = *now;
            turned.yaw += whole(yaw * zoom, restYaw);
            turned.pitch += whole(pitch * zoom, restPitch);
            vm::Call(value<UObject*>(self, "player"), Name("UpdateCameraRotation")).obj(camera).r(turned).run();
        }

        void zoomCamera(UObject* self, Frame& stack, void*)
        {
            const float change = vm::get<float>(stack);
            vm::finish(stack);
            if (UObject* view = value<UObject*>(value<UObject*>(self, "selectedCamera"), "winCamera")) {
                vm::Call(view, Name("SetFOVAngle")).f(std::clamp(value<float>(view, "fov") + change, 5.0f, 90.0f)).run();
            }
        }

        // The settings menu gets its last button when this function runs, see menus.cc. Without that, it opens like any menu.
        void openSettings(UObject* self, Frame& stack, void*)
        {
            vm::finish(stack);
            const UClass* menu = objects::findClass("DeusEx.MenuUIMenuWindow");
            if (UFunction* open = menu ? menu->findFunction(Name("InitWindow")) : nullptr) {
                vm::Call(self, open).run();
            }
        }

        // DXController's own root window replaces the ones of DeusExRootWindow. They only matter without it.
        constexpr Function NewFunctions[] = {
            { "DeusExRootWindow", "PreTravelNotify", "", nothing },
            { "DeusExRootWindow", "GamepadNavLog", "s", ignoreText },
            { "DeusExRootWindow", "GamepadDebugLog", "s", ignoreText },
            { "DeusExRootWindow", "CloseGamepadKeyboard", "B", answerNo },
            { "DeusExRootWindow", "IsGamepadCursorMode", "B", answerNo },
            { "DeusExPlayer", "OnGamepadLeftStick", "ff", leftStick },
            { "DeusExPlayer", "OnGamepadLeftTrigger", "f", leftTrigger },
            { "DeusExPlayer", "OnGamepadRightTrigger", "f", rightTrigger },
            { "DeusExPlayer", "OnGamepadCrouchPress", "", crouch },
            { "DeusExPlayer", "OnGamepadCrouchRelease", "", standUp },
            { "DeusExPlayer", "OnGamepadWeaponWheel", "b", itemWheel },
            { "DeusExPlayer", "OnGamepadAugWheel", "b", augmentationWheel },
            { "DeusExPlayer", "TogglePlayerMenuWindow", "", toggleScreens, true },
            { "ComputerScreenSecurity", "GamepadPan", "ff", turnCamera },
            { "ComputerScreenSecurity", "GamepadZoom", "f", zoomCamera },
            { "MenuSettings", "InitWindow", "", openSettings },
        };

        // --- What the game itself does differently ---

        float stick(UObject* player)
        {
            return value<float>(player, "GamepadStickMag");
        }

        float slowed(UObject* player, float speed)
        {
            const float pushed = stick(player);
            return pushed > 0 ? std::max(speed * pushed, SlowestSpeed) : speed;
        }

        // A shadow whose owner has not moved keeps its place: the game's own function finds that out after a
        // script call for each of some fifty shadows in every frame. The check here is the first one the script
        // makes. [DeusExXR.Speed] QuickShadows=0 in DeusEx.ini always runs the script.
        // PERF:quick-shadows
        void shadowTick(UObject* self, Frame& stack, void* result)
        {
            static const bool wanted = config::system().get("DeusExXR.Speed", "QuickShadows").value_or("1") != "0";
            static const Name nameHasDecal("bHasDecal");
            static const Name nameLastLocation("lastLocation");
            UObject* owner = actor::Owner(self);
            if (wanted && owner && !owner->destroyed) {
                const uint32_t* hasDecal = reinterpret_cast<const uint32_t*>(self->propertyAddress(nameHasDecal));
                const Vector* last = reinterpret_cast<const Vector*>(self->propertyAddress(nameLastLocation));
                if (hasDecal && *hasDecal && last && (actor::Location(owner) - *last).size() < 0.1f) {
                    return;
                }
            }
            runOwn(self, stack, result);
        }

        void preTravel(UObject* self, Frame& stack, void* result)
        {
            // The wheels hold on to augmentations that are about to go.
            if (UObject* root = rootOf(self)) {
                vm::Call(root, Name("PreTravelNotify")).run();
            }
            runOwn(self, stack, result);
        }

        void handleWalking(UObject* self, Frame& stack, void* result)
        {
            runOwn(self, stack, result);
            if (const float pushed = stick(self); pushed > 0) {
                pawn::bIsWalking(self) = pushed < (pawn::bIsWalking(self) ? RunFrom : WalkBelow) ? 1 : 0;
            }
        }

        // The game's own move comes last in the one of DeusExPlayer, which has just set the speed.
        void walk(UObject* self, Frame& stack, void* result)
        {
            pawn::GroundSpeed(self) = slowed(self, pawn::GroundSpeed(self));
            runOwn(self, stack, result);
        }

        void enterWater(UObject* self, Frame& stack, void* result)
        {
            runOwn(self, stack, result);
            if (float* full = member<float>(self, "BaseWaterSpeed")) {
                *full = pawn::WaterSpeed(self);
            }
        }

        void swim(UObject* self, Frame& stack, void* result)
        {
            if (float* full = member<float>(self, "BaseWaterSpeed")) {
                // A game saved under water without a controller does not know it yet.
                if (*full <= 0) {
                    *full = pawn::WaterSpeed(self);
                }
                pawn::WaterSpeed(self) = slowed(self, *full);
            }
            runOwn(self, stack, result);
        }

        void paceSteps(UObject* self, float fullSpeedShare, float slowest)
        {
            float* rate = member<float>(self, "humanAnimRate");
            UObject* usual = self->cls->defaultObject;
            const float usualSpeed = usual ? pawn::GroundSpeed(usual) : 0;
            if (rate && usualSpeed > 0 && stick(self) > 0) {
                const float share = std::clamp(pawn::GroundSpeed(self) / usualSpeed, 0.0f, 1.5f);
                *rate = std::clamp(value<float>(usual, "humanAnimRate") * share / fullSpeedShare, slowest, 2.0f);
            }
        }

        void playWalking(UObject* self, Frame& stack, void* result)
        {
            paceSteps(self, 0.5f, 0.25f);
            runOwn(self, stack, result);
        }

        void playRunning(UObject* self, Frame& stack, void* result)
        {
            paceSteps(self, 1.0f, 0.5f);
            runOwn(self, stack, result);
        }

        void updateRotation(UObject* self, Frame& stack, void* result)
        {
            if (!self->isA(Name("DeusExPlayer"))) {
                runOwn(self, stack, result);
                return;
            }
            static float restPitch = 0;
            static float restYaw = 0;
            const float delta = argument<float>(stack, 0);
            float& up = playerpawn::aLookUp(self);
            float& turn = playerpawn::aTurn(self);
            const float wantedUp = up;
            const float wantedTurn = turn;
            const Rotator before = pawn::ViewRotation(self);
            Rotator& view = pawn::ViewRotation(self);
            view.pitch = (view.pitch + whole(32.0f * delta * up, restPitch)) & 65535;
            if (view.pitch > 18000 && view.pitch < 49152) {
                view.pitch = up > 0 ? 18000 : 49152;
                restPitch = 0;
            }
            view.yaw += whole(32.0f * delta * turn, restYaw);
            // The game does the rest, without turning a second time.
            up = 0;
            turn = 0;
            runOwn(self, stack, result);
            up = wantedUp;
            turn = wantedTurn;
            actor::DesiredRotation(self) = before;
        }

        // The game drops a weak tint of the view at the end of each frame. At a high frame rate one frame adds so little that
        // a lasting tint, such as the blue under water, never gets past that. So it keeps what it is on the way to.
        void viewFlash(UObject* self, Frame& stack, void* result)
        {
            constexpr float speed = 10.0f;
            constexpr float leastFog = 0.001f;
            constexpr float nearlyFull = 0.981f;
            const float delta = std::clamp(argument<float>(stack, 0), 0.0f, 0.1f);
            const bool instant = playerpawn::bNoFlash(self) == 0;
            UObject* zone = reinterpret_cast<const PointRegion*>(pawn::HeadRegion(self))->zone;
            const Vector fogBefore = playerpawn::FlashFog(self);
            const Vector fogExtra = instant ? playerpawn::InstantFog(self) : Vector {};
            const float scaleBefore = playerpawn::FlashScale(self).x;
            const float scaleExtra = instant ? playerpawn::InstantFlash(self) : 0.0f;
            Vector fogGoal = playerpawn::DesiredFlashFog(self) + playerpawn::ConstantGlowFog(self);
            float scaleGoal = 1.0f + playerpawn::DesiredFlashScale(self) + playerpawn::ConstantGlowScale(self);
            if (zone && zone->data && !zone->destroyed) {
                fogGoal = fogGoal + zoneinfo::ViewFog(zone);
                scaleGoal += zoneinfo::ViewFlash(zone).x;
            }
            runOwn(self, stack, result);
            Vector& fog = playerpawn::FlashFog(self);
            for (float Vector::* part : { &Vector::x, &Vector::y, &Vector::z }) {
                if (fog.*part == 0 && fogGoal.*part > leastFog) {
                    fog.*part = std::max(fogBefore.*part + (fogGoal.*part - fogBefore.*part + fogExtra.*part) * speed * delta, 0.0f);
                }
            }
            if (playerpawn::FlashScale(self).x == 1.0f && scaleGoal <= nearlyFull) {
                const float scale = std::min(scaleBefore + (scaleGoal - scaleBefore + scaleExtra) * speed * delta, 1.0f);
                playerpawn::FlashScale(self) = Vector { scale, scale, scale };
            }
        }

        // In conversations, the arrow is not wanted while a controller chooses the answers.
        void showCursor(UObject* self, Frame& stack, void*)
        {
            const bool show = vm::getBoolOpt(stack, true);
            vm::finish(stack);
            const UObject* asking = stack.node ? stack.node->outer : nullptr;
            static const Name conversation("ConWindowActive");
            if (asking && asking->name == conversation && padHasCursor(self)) {
                return;
            }
            rootwindow::bCursorVisible(self) = show ? 1 : 0;
        }

        bool fromModPackage(const UClass* cls)
        {
            return cls->linker && cls->linker->packageName != Name("DeusEx") && cls->linker->packageName != Name("DXController");
        }

        // Conversations swallow every key. The ones that they have no use for go on to DXController.
        void conversationKey(UObject* self, Frame& stack, void* result)
        {
            constexpr int32_t f9 = 120;
            constexpr int32_t zero = 48;
            constexpr int32_t padZero = 96;
            const int32_t key = argument<uint8_t>(stack, 0);
            const bool own = key == IK_Escape || key == IK_Enter || key == IK_Space || key == f9
                // In some mods, numbers choose an answer.
                || (fromModPackage(self->cls) && ((key >= zero && key < zero + 10) || (key >= padZero && key < padZero + 10)))
                || value<uint32_t>(self, "bRestrictInput") || value<uint32_t>(self, "bForcePlay")
                || value<uint32_t>(value<UObject*>(self, "conPlay"), "interactiveCamera");
            runOwn(self, stack, result);
            if (!own) {
                vm::retBool(result, false);
            }
        }

        // Escape closes the on-screen keyboard first, and only then the computer's page.
        void computerKey(UObject* self, Frame& stack, void* result)
        {
            if (argument<uint8_t>(stack, 0) == IK_Escape) {
                vm::Call root(self, Name("GetRootWindow"));
                vm::Call close(answer<UObject*>(root), Name("CloseGamepadKeyboard"));
                if (answer<uint32_t>(close)) {
                    vm::retBool(result, true);
                    return;
                }
            }
            runOwn(self, stack, result);
        }

        // A window that is moved by its title takes the mouse for itself and never gives it back, so that nothing else in the menu
        // can be clicked any more. The message boxes do not even notice that the button was let go.
        void letGoOfWindow(UObject* self, Frame& stack, void* result)
        {
            const uint32_t* moved = member<uint32_t>(self, "bWindowBeingDragged");
            const bool ends = moved && *moved && argument<uint8_t>(stack, 2) == IK_LeftMouse;
            runOwn(self, stack, result);
            extension::UWindow* held = ends && !self->destroyed ? cast<extension::UWindow>(self) : nullptr;
            if (held) {
                set(self, "bWindowBeingDragged", false);
                held->ungrabMouse();
            }
        }

        // The skills page forgets to pass on the keys that it does not use, such as Escape.
        void skillsKey(UObject* self, Frame& stack, void* result)
        {
            uint32_t used = 0;
            runOwn(self, stack, &used);
            if (!used) {
                const UClass* page = objects::findClass("DeusEx.PersonaScreenBaseWindow");
                if (UFunction* next = page ? page->findFunction(stack.node->name) : nullptr) {
                    vm::Call call(self, next);
                    call.byte(argument<uint8_t>(stack, 0)).b(argument<uint32_t>(stack, 1) != 0);
                    used = answer<uint32_t>(call);
                }
            }
            vm::retBool(result, used != 0);
        }

        // The game sorts saves by a number that is only good for about two minutes. This key is exact.
        void addSave(UObject* self, Frame& stack, void* result)
        {
            UObject* info = argument<UObject*>(stack, 0);
            runOwn(self, stack, result);
            UObject* list = value<UObject*>(self, "lstGames");
            if (!info || !list) {
                return;
            }
            vm::Call count(list, Name("GetNumRows"));
            vm::Call row(list, Name("IndexToRowId"));
            row.i(answer<int32_t>(count) - 1);
            char key[32];
            std::snprintf(key, sizeof(key), "%04d%02d%02d%02d%02d%02d", value<int32_t>(info, "Year"), value<int32_t>(info, "Month"), value<int32_t>(info, "Day"),
                value<int32_t>(info, "Hour"), value<int32_t>(info, "Minute"), value<int32_t>(info, "Second"));
            constexpr int32_t dateColumn = 2;
            constexpr uint8_t text = 0;
            vm::Call(list, Name("SetColumnType")).i(dateColumn).byte(text).run();
            vm::Call(list, Name("SetField")).i(answer<int32_t>(row)).i(dateColumn).s(key).run();
        }

        // DXController knows the game's own pages. Those that a mod puts in their place work like the ones they are made from.
        void findPage(UObject* self, Frame& stack, void* result)
        {
            int32_t place = -1;
            runOwn(self, stack, &place);
            UClass* page = argument<UClass*>(stack, 0);
            const auto known = [&](const UClass* wanted) {
                const int32_t count = value<int32_t>(self, "navCount");
                for (int32_t i = 0; wanted && i < count; i++) {
                    if (const uint8_t* key = self->propertyAddress(Name("navScreenKeys"), i); key && *reinterpret_cast<UClass* const*>(key) == wanted) {
                        return i;
                    }
                }
                return -1;
            };
            const UClass* made = page;
            for (; place < 0 && made && fromModPackage(made); made = made->superClass()) {
                place = known(made->superClass());
            }
            if (place < 0 && page && fromModPackage(page)) {
                // Pages of the mod itself: a list of buttons, or a list of settings.
                if (page->isChildOf(objects::findClass("DeusEx.MenuUIMenuWindow"))) {
                    place = known(objects::findClass("DeusEx.MenuSettings"));
                } else if (page->isChildOf(objects::findClass("DeusEx.MenuUIScreenWindow")) && value<UObject*>(page->defaultObject, "choices")) {
                    place = known(objects::findClass("DeusEx.MenuScreenOptions"));
                }
            }
            vm::ret<int32_t>(result, place);
        }

        void findTab(UObject* self, Frame& stack, void* result)
        {
            int32_t place = -1;
            runOwn(self, stack, &place);
            const UClass* page = argument<UClass*>(stack, 0);
            constexpr int32_t tabs = 8;
            while (place < 0 && page && fromModPackage(page)) {
                page = page->superClass();
                for (int32_t i = 0; place < 0 && i < tabs; i++) {
                    if (const uint8_t* tab = self->propertyAddress(Name("PersonaScreens"), i); tab && *reinterpret_cast<UClass* const*>(tab) == page) {
                        place = i;
                    }
                }
            }
            vm::ret<int32_t>(result, place);
        }

        struct Change {
            const char* owner;
            const char* state;
            const char* name;
            NativeFunction native;
            // Also changes the windows of a mod that answer the keys in their own way.
            bool inModsToo = false;
        };

        constexpr Change Changes[] = {
            { "DeusEx.DeusExPlayer", nullptr, "PreTravel", preTravel },
            // PERF:quick-shadows
            { "DeusEx.Shadow", nullptr, "Tick", shadowTick },
            { "DeusEx.DeusExPlayer", nullptr, "HandleWalking", handleWalking },
            { "DeusEx.DeusExPlayer", nullptr, "ViewFlash", viewFlash },
            { "DeusEx.DeusExPlayer", "PlayerSwimming", "BeginState", enterWater },
            { "DeusEx.DeusExPlayer", "PlayerSwimming", "PlayerTick", swim },
            { "Engine.PlayerPawn", "PlayerWalking", "ProcessMove", walk },
            { "Engine.PlayerPawn", nullptr, "UpdateRotation", updateRotation },
            { "DeusEx.Human", nullptr, "PlayWalking", playWalking },
            { "DeusEx.Human", nullptr, "PlayRunning", playRunning },
            { "DeusEx.ConWindowActive", nullptr, "VirtualKeyPressed", conversationKey, true },
            { "DeusEx.ComputerUIWindow", nullptr, "VirtualKeyPressed", computerKey, true },
            { "DeusEx.PersonaScreenSkills", nullptr, "VirtualKeyPressed", skillsKey, true },
            { "DeusEx.MenuUIWindow", nullptr, "MouseButtonReleased", letGoOfWindow, true },
            { "DeusEx.MenuUIMessageBoxWindow", nullptr, "MouseButtonReleased", letGoOfWindow },
            { "DeusEx.ComputerUIWindow", nullptr, "MouseButtonReleased", letGoOfWindow, true },
            { "DeusEx.ToolWindow", nullptr, "MouseButtonReleased", letGoOfWindow },
            { "DeusEx.ToolMessageBoxWindow", nullptr, "MouseButtonReleased", letGoOfWindow },
            { "DeusEx.MenuScreenLoadGame", nullptr, "AddSaveRow", addSave },
            { "DXController.ControllerRootWindow", nullptr, "FindNavIndex", findPage },
            { "DXController.ControllerRootWindow", nullptr, "FindPersonaScreenIndex", findTab },
        };
    }

    std::span<const Function> newFunctions()
    {
        return NewFunctions;
    }

    void registerChanges()
    {
        constexpr int32_t showCursorNative = 1522;
        vm::registerNative(showCursorNative, showCursor);
    }

    void applyChanges()
    {
        static bool applied = false;
        if (applied || !made(objects::findClass("DeusEx.DeusExPlayer"), "OnGamepadLeftStick")) {
            return;
        }
        applied = true;
        for (const Change& change : Changes) {
            UClass* cls = objects::findClass(change.owner);
            if (!cls && change.onlyInMod) {
                continue;
            }
            UState* place = cls && change.state ? cls->findState(Name(change.state)) : cls;
            UFunction* function = !place ? nullptr : change.state ? place->findStateFunction(Name(change.name)) : cls->findFunction(Name(change.name));
            if (!function || function->outer != place) {
                std::fprintf(stderr, "not changed for controllers: %s.%s\n", change.owner, change.name);
                continue;
            }
            function->scriptOverride = change.native;
            if (!change.inModsToo) {
                continue;
            }
            for (UObject* object : objects::all()) {
                UClass* window = cast<UClass>(object);
                if (!window || window == cls || !fromModPackage(window) || !window->isChildOf(cls)) {
                    continue;
                }
                UFunction* own = window->findFunction(Name(change.name));
                if (own && own->outer == window) {
                    own->scriptOverride = change.native;
                }
            }
        }
    }
}
