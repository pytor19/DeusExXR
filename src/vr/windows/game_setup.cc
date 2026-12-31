#ifdef _WIN32

#include "vr/windows/game_setup.h"

#include "core/config.h"

#include <SDL3/SDL.h>
#include <stb_image.h>

#include <windows.h>
#include <bcrypt.h>
#include <shobjidl.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <system_error>
#include <vector>

namespace vr::windows {
    namespace {
        using Bytes = std::vector<uint8_t>;
        using Hash = std::array<uint8_t, 32>;

        std::FILE* logFile = nullptr;

        void writeLog(void*, int, SDL_LogPriority priority, const char* message)
        {
            if (logFile) {
                std::fprintf(logFile, "%8.3f %s%s\n", static_cast<double>(SDL_GetTicks()) / 1000.0, priority >= SDL_LOG_PRIORITY_ERROR ? "ERROR " : "", message);
                std::fflush(logFile);
            }
        }

        std::optional<Bytes> readFile(const std::filesystem::path& path)
        {
            std::ifstream in(path, std::ios::binary);
            if (!in) {
                return std::nullopt;
            }
            return Bytes(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }

        // A half-written file must never take the place of a good one.
        void writeFile(const std::filesystem::path& path, const Bytes& data)
        {
            std::filesystem::path fresh = path;
            fresh += ".tmp";
            {
                std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
                out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
                out.flush();
                if (!out) {
                    throw std::runtime_error("cannot write " + fresh.string());
                }
            }
            std::filesystem::rename(fresh, path);
        }

        Hash hashOf(const Bytes& data)
        {
            Hash result {};
            const NTSTATUS status = BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, const_cast<uint8_t*>(data.data()), static_cast<ULONG>(data.size()), result.data(), static_cast<ULONG>(result.size()));
            if (status < 0) {
                throw std::runtime_error("cannot compute a checksum");
            }
            return result;
        }

        bool isGame(const std::filesystem::path& folder)
        {
            std::error_code error;
            return !folder.empty() && std::filesystem::is_regular_file(folder / "System" / "DeusEx.u", error)
                && std::filesystem::is_directory(folder / "Maps", error);
        }

        // GOG lists every installed game in the registry.
        std::filesystem::path findGogGame()
        {
            HKEY games = nullptr;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\GOG.com\\Games", 0, KEY_READ | KEY_WOW64_32KEY, &games) != ERROR_SUCCESS) {
                return {};
            }
            std::filesystem::path result;
            wchar_t name[256];
            for (DWORD i = 0; result.empty(); i++) {
                DWORD length = static_cast<DWORD>(std::size(name));
                if (RegEnumKeyExW(games, i, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
                    break;
                }
                wchar_t folder[1024];
                DWORD bytes = sizeof(folder);
                if (RegGetValueW(games, name, L"path", RRF_RT_REG_SZ, nullptr, folder, &bytes) == ERROR_SUCCESS && isGame(folder)) {
                    result = folder;
                }
            }
            RegCloseKey(games);
            return result;
        }

        std::filesystem::path askForFolder()
        {
            std::filesystem::path result;
            const HRESULT started = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            IFileOpenDialog* dialog = nullptr;
            if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
                DWORD flags = 0;
                dialog->GetOptions(&flags);
                dialog->SetOptions(flags | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
                dialog->SetTitle(L"Select your Deus Ex folder");
                IShellItem* item = nullptr;
                if (SUCCEEDED(dialog->Show(nullptr)) && SUCCEEDED(dialog->GetResult(&item))) {
                    PWSTR text = nullptr;
                    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &text))) {
                        result = text;
                        CoTaskMemFree(text);
                    }
                    item->Release();
                }
                dialog->Release();
            }
            if (SUCCEEDED(started)) {
                CoUninitialize();
            }
            return result;
        }
    }

    void startLog()
    {
        const std::filesystem::path path = dx::config::userDirectory() / "DeusExXR.log";
        logFile = _wfopen(path.c_str(), L"w");
        SDL_SetLogOutputFunction(writeLog, nullptr);
    }

    std::filesystem::path locateGame(const std::string& given)
    {
        if (!given.empty()) {
            return given;
        }
        const std::filesystem::path note = dx::config::userDirectory() / "game-folder.txt";
        if (const auto text = readFile(note)) {
            const std::filesystem::path chosen(std::u8string(text->begin(), text->end()));
            if (isGame(chosen)) {
                return chosen;
            }
        }
        // DeusExXR may have been put into the game's own folder.
        if (const char* base = SDL_GetBasePath()) {
            const std::filesystem::path here = std::filesystem::path(base).parent_path();
            for (const std::filesystem::path& folder : { here, here.parent_path() }) {
                if (isGame(folder)) {
                    return folder;
                }
            }
        }
        if (const std::filesystem::path found = dx::config::findGameRoot({}); isGame(found)) {
            return found;
        }
        if (const std::filesystem::path found = findGogGame(); !found.empty()) {
            return found;
        }
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "DeusExXR", "Deus Ex was not found on this computer. Please select its folder: the one that contains System and Maps.", nullptr);
        while (true) {
            const std::filesystem::path chosen = askForFolder();
            if (chosen.empty()) {
                return {};
            }
            if (isGame(chosen)) {
                const std::u8string text = chosen.u8string();
                writeFile(note, Bytes(text.begin(), text.end()));
                return chosen;
            }
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "DeusExXR", "That is not a Deus Ex folder. It must contain System and Maps.", nullptr);
        }
    }

    std::string prepareScripts()
    {
        try {
            const std::filesystem::path system = dx::config::userDirectory() / "System";
            std::filesystem::create_directories(system);
            const auto controller = readFile(std::filesystem::path(SDL_GetBasePath()) / "dxcontroller" / "DXController.u");
            if (!controller) {
                return "Files are missing from the \"dxcontroller\" folder next to DeusExXR.exe. Please install DeusExXR again.";
            }
            if (readFile(system / "DXController.u") != controller) {
                writeFile(system / "DXController.u", *controller);
            }
            // Other versions of DeusExXR make a changed DeusEx.u here, and make it again when it is gone. This one uses the player's own.
            constexpr Hash changed = { 0xd6, 0xe8, 0xb4, 0xf4, 0x54, 0x3a, 0x79, 0xa9, 0xa8, 0x1f, 0x77, 0xf4, 0x74, 0xb7, 0xc2, 0xa9,
                0x37, 0x77, 0x79, 0xb8, 0x0e, 0xae, 0xf8, 0xff, 0xd4, 0x58, 0xf9, 0x09, 0x44, 0x82, 0x33, 0x5a };
            const std::filesystem::path scripts = system / "DeusEx.u";
            if (const auto existing = readFile(scripts); existing && hashOf(*existing) == changed) {
                std::filesystem::remove(scripts);
            }
            return {};
        } catch (const std::exception& error) {
            return std::string("The game's scripts could not be prepared: ") + error.what();
        }
    }
}

#endif
