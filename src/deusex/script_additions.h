#pragma once

#include <vector>

namespace dx {
    class UClass;
    class UField;

    // What DXController expects of the game's own scripts. It is added to the classes in memory when they load,
    // so that the game's DeusEx.u, or that of a mod, can stay as it is.
    namespace additions {
        void registerNatives();
        // The members that this class gets. Empty for most classes, and for members that it already has.
        const std::vector<UField*>& of(UClass* cls);
        // Whether the class got this member here, and did not bring it along.
        bool made(UClass* cls, const char* name);
    }
}
