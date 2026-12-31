#include "deusex/script_additions.h"

#include "core/object.h"
#include "core/objects.h"
#include "core/vm.h"

#include <string>
#include <unordered_map>

namespace dx::additions {
    namespace {
        template <typename T>
        T* create(T* field, UObject* outer, const char* name, const char* type)
        {
            field->name = Name(name);
            field->outer = outer;
            field->flags = RF_Public;
            field->cls = objects::intrinsicClass(Name(type));
            field->loaded = true;
            objects::registerObject(field);
            return field;
        }

        UProperty* parameter(UFunction* function, PropType type, const char* name, const char* kind, uint32_t flags)
        {
            UProperty* property = create(new UProperty(type), function, name, kind);
            property->propertyFlags = CPF_Parm | flags;
            property->next = function->children;
            function->children = property;
            return property;
        }

        // DXController's own root window replaces these. They only matter without it.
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

        struct Function {
            const char* name;
            NativeFunction native;
        };

        constexpr Function RootFunctions[] = {
            { "PreTravelNotify", nothing },
            { "GamepadNavLog", ignoreText },
            { "GamepadDebugLog", ignoreText },
            { "CloseGamepadKeyboard", answerNo },
            { "IsGamepadCursorMode", answerNo },
        };

        bool has(const UClass* cls, Name name)
        {
            for (const UField* field = cls->children; field; field = field->next) {
                if (field->name == name) {
                    return true;
                }
            }
            return false;
        }

        std::vector<UField*> make(UClass* cls)
        {
            std::vector<UField*> fields;
            if (cls->name == Name("DeusExPlayer")) {
                for (const char* name : { "bGamepadLBHeld", "bGamepadRBHeld" }) {
                    fields.push_back(create(new UProperty(PropType::Bool), cls, name, "BoolProperty"));
                }
                for (const char* name : { "GamepadStickX", "GamepadStickY", "GamepadStickMag" }) {
                    fields.push_back(create(new UProperty(PropType::Float), cls, name, "FloatProperty"));
                }
                UProperty* screen = create(new UProperty(PropType::Class), cls, "LastPersonaScreen", "ClassProperty");
                screen->objectClass = objects::classClass();
                screen->metaClass = cast<UClass>(cls->linker->object(cls->linker->findExport(Name("PersonaScreenBaseWindow"), Name("Class"), "*")));
                fields.push_back(screen);
            } else if (cls->name == Name("DeusExRootWindow")) {
                for (const Function& wanted : RootFunctions) {
                    UFunction* function = create(new UFunction(), cls, wanted.name, "Function");
                    function->friendlyName = function->name;
                    function->functionFlags = FUNC_Native | FUNC_Defined;
                    if (wanted.native == ignoreText) {
                        parameter(function, PropType::Str, "msg", "StrProperty", CPF_CoerceParm);
                    } else if (wanted.native == answerNo) {
                        parameter(function, PropType::Bool, "ReturnValue", "BoolProperty", CPF_OutParm | CPF_ReturnParm);
                    }
                    fields.push_back(function);
                }
            }
            std::erase_if(fields, [&](const UField* field) { return has(cls, field->name); });
            return fields;
        }
    }

    void registerNatives()
    {
        for (const Function& function : RootFunctions) {
            vm::registerNative("DeusExRootWindow", function.name, function.native);
        }
    }

    // Only what is missing, since DXController's changed DeusEx.u has all of it.
    const std::vector<UField*>& of(UClass* cls)
    {
        static const std::vector<UField*> none;
        static std::unordered_map<UClass*, std::vector<UField*>> made;
        if (!cls || !cls->linker || objects::editorMode() || cls->linker->packageName != Name("DeusEx") || (cls->name != Name("DeusExPlayer") && cls->name != Name("DeusExRootWindow"))) {
            return none;
        }
        if (const auto known = made.find(cls); known != made.end()) {
            return known->second;
        }
        // Registered first, since making a member can lead back here.
        made.emplace(cls, std::vector<UField*>());
        return made[cls] = make(cls);
    }
}
