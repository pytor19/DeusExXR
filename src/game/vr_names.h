#pragma once

// PERF:class-names

#include "core/objects.h"

#include <string>
#include <string_view>
#include <unordered_map>

// Classes by name, looked up once. The search through a package's list takes long enough to show when it is done
// many times in every frame; a class that was found stays where it is for as long as the game runs.
namespace game::vrnames {
    inline dx::UClass* cls(std::string_view path)
    {
        static std::unordered_map<std::string, dx::UClass*> found;
        const std::string key(path);
        const auto it = found.find(key);
        if (it != found.end()) {
            return it->second;
        }
        dx::UClass* result = dx::objects::findClass(path);
        if (result) {
            found.emplace(key, result);
        }
        return result;
    }
}
