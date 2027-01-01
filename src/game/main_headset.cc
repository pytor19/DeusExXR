// Parts of the headset and controller version that main.cc calls from single lines.
#include "game/main_headset.h"

#include "core/objects.h"
#include "core/vm.h"
#include "engine/actor.h"
#include "engine/console.h"
#include "engine/props_engine.h"
#include "engine/rumble_hooks.h"
#include "engine/world.h"

namespace game {
    // Puts down what the player carries, or drops what is in the hand.
    void dropHeld(dx::World* world, bool softly)
    {
        dx::UObject* player = world ? world->player() : nullptr;
        if (!player) {
            return;
        }
        dx::UObject* carried = dx::pawn::carriedDecoration(player);
        if (!carried || carried->destroyed) {
            dx::console::execute(player, softly ? "DropItem None True" : "DropItem");
            return;
        }
        dx::console::execute(player, "DropItem");
        if (softly && !carried->destroyed && !dx::pawn::carriedDecoration(player)) {
            dx::actor::Velocity(carried) = {};
        }
    }

    // Landings and sounds near the player are felt in the controllers.
    void attachRumble(RumbleEngine& rumble)
    {
    dx::rumbleHooks().onPlayerLanded = [&rumble](dx::UObject* player, float speed) {
        dx::UObject* system = *reinterpret_cast<dx::UObject**>(player->propertyAddress(dx::Name("AugmentationSystem")));
        dx::vm::Call level(system, dx::Name("GetClassLevel"));
        int32_t speedLevel = -1;
        if (system && level.valid()) {
            level.obj(dx::objects::findClass("DeusEx.AugSpeed")).run();
            speedLevel = *reinterpret_cast<const int32_t*>(level.returnValue());
        }
        rumble.playLanding(speed, speedLevel >= 0);
    };
    dx::rumbleHooks().onHearSound = [&rumble](std::string_view sound, float distance, float radius, bool own) {
        rumble.onHearSound(sound, distance, radius, own);
    };
    }
}
