#include "deusex/natives_nameless.h"

#include "core/vm.h"

#include <cstdint>
#include <regex>
#include <string>
#include <vector>

// The searching functions of The Nameless Mod's tnmRegEx. Its computers find files with them.
namespace dx::additions {
    namespace {
        // The parts of the match that the loop is at.
        std::vector<std::string>& parts()
        {
            static std::vector<std::string> instance;
            return instance;
        }

        void regexSearch(UObject*, Frame& stack, void*)
        {
            const std::string text = vm::get<std::string>(stack);
            const std::string pattern = vm::get<std::string>(stack);
            std::string* match = vm::getRef<std::string>(stack);
            vm::finish(stack);
            std::vector<std::vector<std::string>> found;
            try {
                const std::regex wanted(pattern);
                for (std::sregex_iterator each(text.begin(), text.end(), wanted), end; each != end; ++each) {
                    std::vector<std::string> groups;
                    for (const auto& group : *each) {
                        groups.push_back(group.str());
                    }
                    found.push_back(groups);
                }
            } catch (const std::regex_error&) {
                found.clear();
            }
            size_t next = 0;
            vm::iterate(stack, [&]() {
                if (next >= found.size()) {
                    return false;
                }
                parts() = found[next++];
                if (match) {
                    *match = parts().front();
                }
                return true;
            });
        }

        void searchPart(UObject*, Frame& stack, void* result)
        {
            const int32_t index = vm::get<int32_t>(stack);
            vm::finish(stack);
            const bool there = index >= 0 && static_cast<size_t>(index) < parts().size();
            vm::ret<std::string>(result, there ? parts()[static_cast<size_t>(index)] : std::string());
        }
    }

    void registerNamelessNatives()
    {
        vm::registerNative(3054, regexSearch);
        vm::registerNative(3055, searchPart);
    }
}
