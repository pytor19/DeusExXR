#include "game/vr_wheel.h"

#include "core/objects.h"
#include "core/vm.h"
#include "engine/props_deusex.h"
#include "engine/props_engine.h"
#include "engine/props_extension.h"
#include "extension/extension.h"
#include "extension/windows.h"

#include <cmath>

namespace game::vrwheel {
    namespace {
        // From RadialMenuWindow.uc.
        constexpr int32_t ItemWheel = 1;
        constexpr int32_t AugWheel = 2;
        constexpr int Slots = 10;
        constexpr float Radius = 130;
        constexpr float Frame = 58;

        dx::UFunction* drawBackplate = nullptr;
        int selected = -1;

        // The place of the current choice on the open wheel, or -1.
        int current(dx::UObject* wheel, dx::UObject* player)
        {
            const int32_t mode = *reinterpret_cast<const int32_t*>(wheel->propertyAddress(dx::Name("mode")));
            if (mode == ItemWheel) {
                dx::UObject* item = player && !player->destroyed ? dx::deusexplayer::inHand(player) : nullptr;
                return item && !item->destroyed && dx::inventory::bInObjectBelt(item) ? dx::inventory::beltPos(item) : -1;
            }
            if (mode == AugWheel && selected >= 0 && selected < Slots) {
                return *reinterpret_cast<dx::UObject* const*>(wheel->propertyAddress(dx::Name("augSlots"), selected)) ? selected : -1;
            }
            return -1;
        }

        // The background comes first, so the glow of the entry that is pointed at and the icons end up on top of the frame.
        void onDrawBackplate(dx::UObject* object, dx::Frame& stack, void*)
        {
            auto* gc = static_cast<dx::extension::UGC*>(dx::vm::get<dx::UObject*>(stack));
            const float middleX = dx::vm::get<float>(stack);
            const float middleY = dx::vm::get<float>(stack);
            dx::vm::finish(stack);
            const uint32_t flags = drawBackplate->functionFlags;
            drawBackplate->functionFlags &= ~static_cast<uint32_t>(dx::FUNC_Native);
            dx::vm::Call(object, drawBackplate).obj(gc).f(middleX).f(middleY).run();
            drawBackplate->functionFlags = flags;

            auto* wheel = dx::cast<dx::extension::UWindow>(object);
            const int slot = gc && wheel ? current(wheel, wheel->playerPawn()) : -1;
            if (slot < 0 || slot >= Slots) {
                return;
            }
            const float angle = static_cast<float>(slot) * 2.0f * dx::Pi / static_cast<float>(Slots);
            const float x = std::floor(middleX + Radius * std::sin(angle) - Frame / 2);
            const float y = std::floor(middleY - Radius * std::cos(angle) - Frame / 2);
            gc->setStyle(dx::extension::DSTY_Masked);
            dx::gc::tileColor(gc) = { 255, 255, 255, 255 };
            gc->drawBox(x, y, Frame, Frame, 2, nullptr);
        }
    }

    void prepare()
    {
        dx::UClass* wheel = dx::objects::findClass("DXController.RadialMenuWindow");
        dx::UFunction* function = wheel ? wheel->findFunction(dx::Name("DrawBackplate")) : nullptr;
        if (function && !drawBackplate) {
            drawBackplate = function;
            function->functionFlags |= dx::FUNC_Native;
            function->native = &onDrawBackplate;
        }
    }

    void select(int augmentation)
    {
        selected = augmentation;
    }
}
