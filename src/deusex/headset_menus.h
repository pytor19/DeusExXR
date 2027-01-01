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
        // Gives a button of a menu another label and another page to open.
        void replaceMenuButton(UObject* menu, int index, const std::string& label, UClass* invoke);
        // The game's fonts have one byte for each letter.
        std::string utf8ToCp1252(std::string_view text);
    }
}
