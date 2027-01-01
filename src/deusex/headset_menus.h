#pragma once

#include <functional>
#include <string>
#include <string_view>

namespace dx {
    class UClass;
    class UObject;

    namespace deusex {
        // A row of a settings page that opens something instead of changing its value. Also works for classes made from this one.
        void configurePageChoice(UClass* row, const std::function<void(UObject* choice)>& onOpen);
        // The game's fonts have one byte for each letter.
        std::string utf8ToCp1252(std::string_view text);
    }
}
