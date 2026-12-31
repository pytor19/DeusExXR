#include "deusex/mod_windows.h"

#include "core/config.h"
#include "core/objects.h"

#include <optional>

namespace dx::additions {
    namespace {
        struct Stand {
            const char* key;
            // Where the mod's own class is kept, since the first key names DXController's class from then on.
            const char* kept;
            const char* package;
            const char* original;
            UClass* mod = nullptr;
        };

        Stand stands[] = {
            { "Root", "RootOfMod", "DeusEx", "DeusExRootWindow" },
            { "Console", "ConsoleOfMod", "Engine", "Console" },
        };

        constexpr const char* Section = "Engine.Engine";

        bool startsWith(const std::string& text, const std::string& start)
        {
            return text.size() >= start.size() && iequals(text.substr(0, start.size()), start);
        }

        bool find(Stand& stand)
        {
            Ini& ini = config::system();
            std::string wanted = ini.get(Section, stand.key).value_or("");
            if (startsWith(wanted, "DXController.")) {
                wanted = ini.get(Section, stand.kept).value_or("");
            }
            const std::string original = std::string(stand.package) + "." + stand.original;
            if (wanted.empty() || iequals(wanted, original)) {
                return true;
            }
            UClass* cls = objects::findClass(wanted);
            UClass* base = objects::findClass(original);
            if (!cls || !base || !cls->isChildOf(base)) {
                return false;
            }
            ini.set(Section, stand.kept, wanted);
            stand.mod = cls;
            return true;
        }
    }

    bool buildOnMod()
    {
        if (config::modDirectories().empty()) {
            return true;
        }
        for (Stand& stand : stands) {
            if (!find(stand)) {
                for (Stand& each : stands) {
                    each.mod = nullptr;
                }
                return false;
            }
        }
        return true;
    }

    UObject* fromMod(Name asking, Name package, const std::string& group, Name object, Name type)
    {
        static const Name dxController("DXController");
        if (asking != dxController) {
            return nullptr;
        }
        for (const Stand& stand : stands) {
            if (!stand.mod || package != Name(stand.package)) {
                continue;
            }
            if (group.empty() && type == Name("Class") && object == Name(stand.original)) {
                return stand.mod;
            }
            if (type == Name("Function") && iequals(group, stand.original)) {
                return stand.mod->findFunction(object);
            }
        }
        return nullptr;
    }
}
