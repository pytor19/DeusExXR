#include "deusex/headset_menus.h"

#include "core/object.h"
#include "core/objects.h"
#include "core/vm.h"

namespace dx::deusex {
    namespace {
        UClass* pageRow = nullptr;
        std::function<void(UObject*)> openPage;

        // Both mouse buttons and the arrow keys step through the values of a row.
        void stepValue(UObject* self, Frame& stack, void*)
        {
            vm::finish(stack);
            if (pageRow && self->isA(pageRow) && openPage) {
                openPage(self);
                return;
            }
            UFunction* function = static_cast<UFunction*>(stack.node);
            function->scriptOverride = nullptr;
            vm::Call(self, function).run();
            function->scriptOverride = stepValue;
        }
    }

    void configurePageChoice(UClass* row, const std::function<void(UObject* choice)>& onOpen)
    {
        pageRow = row;
        openPage = onOpen;
        UClass* choice = objects::findClass("DeusEx.MenuUIChoiceEnum");
        for (const char* name : { "CycleNextValue", "CyclePreviousValue" }) {
            if (UFunction* function = choice ? choice->findFunction(Name(name)) : nullptr) {
                function->scriptOverride = stepValue;
            }
        }
    }

    void replaceMenuButton(UObject* menu, int index, const std::string& label, UClass* invoke)
    {
        uint8_t* button = menu->propertyAddress(Name("buttonDefaults"), index);
        UStruct* type = menu->cls->findProperty(Name("buttonDefaults"))->structType;
        uint8_t* text = menu->cls->findProperty(Name("ButtonNames")) ? menu->propertyAddress(Name("ButtonNames"), index) : button + type->findProperty(Name("Text"))->offset;
        *reinterpret_cast<std::string*>(text) = label;
        *reinterpret_cast<UObject**>(button + type->findProperty(Name("Invoke"))->offset) = invoke;
    }

    std::string utf8ToCp1252(std::string_view text)
    {
        std::string out;
        for (size_t i = 0; i < text.size(); i++) {
            const unsigned char first = static_cast<unsigned char>(text[i]);
            // Two bytes hold everything up to the letters with accents.
            if ((first & 0xFEu) == 0xC2u && i + 1 < text.size()) {
                i++;
                out.push_back(static_cast<char>((first & 3u) << 6 | (static_cast<unsigned char>(text[i]) & 0x3Fu)));
            } else {
                out.push_back(static_cast<char>(first));
            }
        }
        return out;
    }
}
