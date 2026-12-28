#ifdef _WIN32

#include "vr/windows/steamvr.h"

#include "core/config.h"

#include <SDL3/SDL.h>

#include <windows.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace vr::windows {
    namespace {
        constexpr const char* AppKey = "pytor19.deusexxr";
        // Values of OpenVR's public interface.
        constexpr int UtilityApplication = 4;
        constexpr const char* ApplicationsInterface = "FnTable:IVRApplications_007";

        // The first entries of that interface's table.
        struct Applications {
            int(__stdcall* addManifest)(const char* path, bool temporary);
            int(__stdcall* removeManifest)(const char* path);
            bool(__stdcall* isInstalled)(const char* key);
        };

        // The first of the "runtime" folders in OpenVR's list of installations.
        std::filesystem::path findRuntime()
        {
            std::filesystem::path list;
            if (const char* other = std::getenv("VR_PATHREG_OVERRIDE")) {
                list = other;
            } else if (const char* local = std::getenv("LOCALAPPDATA")) {
                list = std::filesystem::path(local) / "openvr" / "openvrpaths.vrpath";
            }
            std::ifstream in(list, std::ios::binary);
            const std::string text { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
            size_t at = text.find("\"runtime\"");
            at = at == std::string::npos ? at : text.find('[', at);
            const size_t end = at == std::string::npos ? at : text.find(']', at);
            at = at == std::string::npos ? at : text.find('"', at);
            if (at == std::string::npos || end == std::string::npos || at > end) {
                return {};
            }
            std::string folder;
            for (at++; at < text.size() && text[at] != '"'; at++) {
                if (text[at] == '\\' && at + 1 < text.size()) {
                    at++;
                }
                folder += text[at];
            }
            return folder;
        }
    }

    bool registerWithSteamVr(bool add)
    {
        const std::filesystem::path runtime = findRuntime();
        const std::filesystem::path manifest = std::filesystem::path(SDL_GetBasePath()) / "deusexxr.vrmanifest";
        if (runtime.empty()) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: SteamVR is not installed");
            return false;
        }
        const HMODULE library = LoadLibraryExW((runtime / "bin" / "win64" / "openvr_api.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!library) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: openvr_api.dll does not load from %s", runtime.string().c_str());
            return false;
        }
        const auto init = reinterpret_cast<uint32_t (*)(int*, int, const char*)>(GetProcAddress(library, "VR_InitInternal2"));
        const auto shutdown = reinterpret_cast<void (*)()>(GetProcAddress(library, "VR_ShutdownInternal"));
        const auto getInterface = reinterpret_cast<void* (*)(const char*, int*)>(GetProcAddress(library, "VR_GetGenericInterface"));
        int error = -1;
        bool done = false;
        if (init && shutdown && getInterface) {
            init(&error, UtilityApplication, nullptr);
            if (error == 0) {
                const auto* applications = static_cast<const Applications*>(getInterface(ApplicationsInterface, &error));
                if (applications && error == 0) {
                    const std::string path = manifest.string();
                    error = add ? applications->addManifest(path.c_str(), false) : applications->removeManifest(path.c_str());
                    done = error == 0 && (!add || applications->isInstalled(AppKey));
                }
                shutdown();
            }
        }
        FreeLibrary(library);
        if (done) {
            SDL_Log("DeusExXR_VR: %s the SteamVR library", add ? "added to" : "removed from");
        } else {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: the SteamVR library was not changed (%d)", error);
        }
        return done;
    }
}

#endif
