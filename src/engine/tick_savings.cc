// PERF:skip-empty-ticks
#include "engine/tick_savings.h"

#include "core/config.h"
#include "core/objects.h"
#include "core/vm.h"

#include <unordered_map>

namespace dx::ticksavings {
    namespace {
        // A function without statements holds nothing but the bytes that end it.
        bool empty(UFunction* function)
        {
            if ((function->functionFlags & FUNC_Native) || function->scriptOverride) {
                return false;
            }
            objects::ensureLoaded(function);
            function->link();
            if (function->scriptOverride || function->script.size() > 4) {
                return false;
            }
            for (uint8_t code : function->script) {
                if (code != 0x04 && code != vm::EX_Nothing && code != 0x53) { // return, nothing, end of script
                    return false;
                }
            }
            return true;
        }
    }

    UFunction* tickOf(UObject* object, Name name)
    {
        static const bool wanted = config::system().get("DeusExXR.Speed", "SkipEmptyTicks").value_or("1") != "0";
        UFunction* function = vm::findEvent(object, name);
        if (!function || !wanted) {
            return function;
        }
        static std::unordered_map<UFunction*, bool> known;
        auto it = known.find(function);
        if (it == known.end()) {
            it = known.emplace(function, empty(function)).first;
        }
        return it->second ? nullptr : function;
    }
}
