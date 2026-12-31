#include "deusex/script_additions.h"
#include "deusex/natives_nameless.h"
#include "deusex/natives_revision.h"
#include "deusex/script_changes.h"

#include "core/object.h"
#include "core/objects.h"
#include "core/vm.h"

#include <algorithm>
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

        // The parameters by their kind, in order: f a number, b a yes or no, s text. A B at the end is the answer.
        void parameters(UFunction* function, const char* kinds)
        {
            UField** last = &function->children;
            for (const char* kind = kinds; *kind; kind++) {
                UProperty* property = nullptr;
                const std::string name = *kind == 'B' ? "ReturnValue" : "value" + std::to_string(kind - kinds);
                if (*kind == 'f') {
                    property = create(new UProperty(PropType::Float), function, name.c_str(), "FloatProperty");
                } else if (*kind == 's') {
                    property = create(new UProperty(PropType::Str), function, name.c_str(), "StrProperty");
                    property->propertyFlags = CPF_CoerceParm;
                } else {
                    property = create(new UProperty(PropType::Bool), function, name.c_str(), "BoolProperty");
                    property->propertyFlags = *kind == 'B' ? CPF_OutParm | CPF_ReturnParm : 0;
                }
                property->propertyFlags |= CPF_Parm;
                *last = property;
                last = &property->next;
            }
        }

        bool extended(Name name)
        {
            return name == Name("DeusExPlayer") || name == Name("DeusExRootWindow") || name == Name("ComputerScreenSecurity") || name == Name("MenuSettings") || name == Name("ConEventAnimation");
        }

        bool has(const UClass* cls, Name name)
        {
            for (UField* field = cls->children; field; field = field->next) {
                objects::ensureLoaded(field);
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
                for (const char* name : { "bGamepadLBHeld", "bGamepadRBHeld", "bGamepadLeftTriggerHeld", "bGamepadRightTriggerHeld" }) {
                    fields.push_back(create(new UProperty(PropType::Bool), cls, name, "BoolProperty"));
                }
                for (const char* name : { "GamepadStickX", "GamepadStickY", "GamepadStickMag", "BaseWaterSpeed" }) {
                    fields.push_back(create(new UProperty(PropType::Float), cls, name, "FloatProperty"));
                }
                UProperty* screen = create(new UProperty(PropType::Class), cls, "LastPersonaScreen", "ClassProperty");
                screen->objectClass = objects::classClass();
                fields.push_back(screen);
            }
            // The engine expects this one, and some mods have a ConSys.u without it.
            if (cls->name == Name("ConEventAnimation")) {
                fields.push_back(create(new UProperty(PropType::Bool), cls, "bLoopAnim", "BoolProperty"));
            }
            for (const Function& wanted : newFunctions()) {
                if (cls->name == Name(wanted.owner)) {
                    UFunction* function = create(new UFunction(), cls, wanted.name, "Function");
                    function->friendlyName = function->name;
                    function->functionFlags = FUNC_Native | FUNC_Defined | (wanted.command ? FUNC_Exec : 0);
                    parameters(function, wanted.parameters);
                    fields.push_back(function);
                }
            }
            std::erase_if(fields, [&](const UField* field) { return has(cls, field->name); });
            return fields;
        }
    }

    bool made(UClass* cls, const char* name)
    {
        const std::vector<UField*>& fields = of(cls);
        return std::any_of(fields.begin(), fields.end(), [&](const UField* field) { return field->name == Name(name); });
    }

    void registerNatives()
    {
        for (const Function& function : newFunctions()) {
            vm::registerNative(function.owner, function.name, function.native);
        }
        registerChanges();
        registerNamelessNatives();
        registerRevisionNatives();
    }

    // Only what is missing, since DXController's changed DeusEx.u has all of it.
    const std::vector<UField*>& of(UClass* cls)
    {
        static const std::vector<UField*> none;
        static std::unordered_map<UClass*, std::vector<UField*>> members;
        if (!cls || !cls->linker || objects::editorMode() || !extended(cls->name)) {
            return none;
        }
        if (const auto known = members.find(cls); known != members.end()) {
            return known->second;
        }
        if (cls->linker->packageName != Name(cls->name == Name("ConEventAnimation") ? "ConSys" : "DeusEx")) {
            return none;
        }
        // Reading the class can lead back here, and so can the screen's class below. Both have to find the finished list.
        objects::ensureLoaded(cls);
        if (const auto known = members.find(cls); known != members.end()) {
            return known->second;
        }
        const std::vector<UField*>& fields = members.emplace(cls, make(cls)).first->second;
        for (UField* field : fields) {
            if (UProperty* property = cast<UProperty>(field); property && property->type == PropType::Class) {
                property->metaClass = cast<UClass>(cls->linker->object(cls->linker->findExport(Name("PersonaScreenBaseWindow"), Name("Class"), "*")));
            }
        }
        return fields;
    }
}
