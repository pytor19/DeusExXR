#ifdef OPENDEX_HAS_VR
#include "game/vr_update.h"

#include "vr/vr_platform.h"

#include "game/sdl.h"

#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <regex>
#include <thread>
#include <utility>

namespace game::vrupdate {
    namespace {
        constexpr const char* Releases = "https://api.github.com/repos/pytor19/DeusExXR/releases?per_page=15";
#ifdef __ANDROID__
        constexpr const char* File = ".apk";
#else
        constexpr const char* File = "PCVR";
#endif

        std::mutex access;
        std::string found;
        double shownAt = -1;
    }

    int compare(std::string_view a, std::string_view b)
    {
        auto part = [](std::string_view& text) {
            int value = 0;
            while (!text.empty() && text.front() >= '0' && text.front() <= '9') {
                value = value * 10 + (text.front() - '0');
                text.remove_prefix(1);
            }
            if (!text.empty() && text.front() == '.') {
                text.remove_prefix(1);
            }
            return value;
        };
        for (int i = 0; i < 4; i++) {
            const int left = part(a);
            const int right = part(b);
            if (left != right) {
                return left < right ? -1 : 1;
            }
        }
        if (a.empty() != b.empty()) {
            return a.empty() ? 1 : -1;
        }
        return a.compare(b);
    }

    std::string newerVersion(const std::string& releases, std::string_view current, std::string_view file)
    {
        static const std::regex tag("\"tag_name\"\\s*:\\s*\"[^\"0-9]*([0-9][^\"]*)\"");
        static const std::regex link("\"browser_download_url\"\\s*:\\s*\"([^\"]*)\"");
        std::string best;
        for (std::sregex_iterator it(releases.begin(), releases.end(), tag), end; it != end; ++it) {
            const std::string version = (*it)[1];
            const auto next = std::next(it);
            const auto last = next == end ? releases.end() : releases.begin() + next->position();
            const auto first = releases.begin() + it->position() + it->length();
            const bool has = std::any_of(std::sregex_iterator(first, last, link), end, [&](const std::smatch& match) { return match[1].str().find(file) != std::string::npos; });
            if (has && compare(version, current) > 0 && (best.empty() || compare(version, best) > 0)) {
                best = version;
            }
        }
        return best;
    }

    void start(std::string current, std::string file)
    {
        if (current.empty()) {
            current = DEUSEXXR_VERSION;
            file = File;
        }
        std::thread([current = std::move(current), file = std::move(file)] {
            const std::string version = newerVersion(vr::platform::download(Releases), current, file);
            SDL_Log("DeusExXR_VR: this is %s, newer on GitHub: %s", current.c_str(), version.empty() ? "none" : version.c_str());
            const std::lock_guard lock(access);
            if (version.empty()) {
                return;
            }
            found = "DeusExXR " + version + " is available on GitHub";
            shownAt = -1;
        }).detach();
    }

    void say(std::string words)
    {
        const std::lock_guard lock(access);
        found = std::move(words);
        shownAt = -1;
    }

    std::string notice(double now, float& strength)
    {
        constexpr double seconds = 7;
        constexpr double fade = 0.5;
        const std::lock_guard lock(access);
        if (found.empty()) {
            return {};
        }
        if (shownAt < 0) {
            shownAt = now;
        }
        const double age = now - shownAt;
        if (age > seconds) {
            found.clear();
            return {};
        }
        strength = static_cast<float>(std::clamp(std::min(age, seconds - age) / fade, 0.0, 1.0));
        return found;
    }
}
#endif
