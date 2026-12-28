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

        class Reader {
        public:
            explicit Reader(std::span<const uint8_t> source)
                : rest(source)
            {
            }

            std::span<const uint8_t> take(size_t count)
            {
                if (count > rest.size()) {
                    throw std::runtime_error("the patch ends early");
                }
                const auto result = rest.first(count);
                rest = rest.subspan(count);
                return result;
            }

            int32_t number()
            {
                const auto b = take(4);
                return static_cast<int32_t>(static_cast<uint32_t>(b[0]) << 24 | static_cast<uint32_t>(b[1]) << 16 | static_cast<uint32_t>(b[2]) << 8 | b[3]);
            }

            Hash hash()
            {
                Hash result;
                std::ranges::copy(take(result.size()), result.begin());
                return result;
            }

            std::span<const uint8_t> remaining() const
            {
                return rest;
            }

        private:
            std::span<const uint8_t> rest;
        };

        // android/tools/MakePatch.java makes the patch and describes its format.
        Bytes applyPatch(const Bytes& original, std::span<const uint8_t> packed, size_t size)
        {
            int unpackedSize = 0;
            char* unpacked = stbi_zlib_decode_malloc(reinterpret_cast<const char*>(packed.data()), static_cast<int>(packed.size()), &unpackedSize);
            if (!unpacked) {
                throw std::runtime_error("the patch cannot be unpacked");
            }
            const Bytes steps(reinterpret_cast<const uint8_t*>(unpacked), reinterpret_cast<const uint8_t*>(unpacked) + unpackedSize);
            std::free(unpacked);

            Reader reader(steps);
            Bytes result;
            result.reserve(size);
            for (int32_t from = reader.number(); from >= 0; from = reader.number()) {
                const int32_t length = reader.number();
                const int32_t fresh = reader.number();
                if (length < 0 || fresh < 0 || static_cast<size_t>(from) + static_cast<size_t>(length) > original.size()) {
                    throw std::runtime_error("the patch is damaged");
                }
                const auto changes = reader.take(static_cast<size_t>(length));
                for (size_t k = 0; k < changes.size(); k++) {
                    result.push_back(static_cast<uint8_t>(changes[k] + original[static_cast<size_t>(from) + k]));
                }
                const auto added = reader.take(static_cast<size_t>(fresh));
                result.insert(result.end(), added.begin(), added.end());
            }
            if (result.size() != size) {
                throw std::runtime_error("the patch ends early");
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

    std::string prepareScripts(const std::filesystem::path& gameRoot)
    {
        try {
            const std::filesystem::path parts = std::filesystem::path(SDL_GetBasePath()) / "dxcontroller";
            const std::filesystem::path system = dx::config::userDirectory() / "System";
            std::filesystem::create_directories(system);

            const auto controller = readFile(parts / "DXController.u");
            const auto patch = readFile(parts / "DeusEx.u.patch");
            if (!controller || !patch) {
                return "Files are missing from the \"dxcontroller\" folder next to DeusExXR.exe. Please install DeusExXR again.";
            }
            if (readFile(system / "DXController.u") != controller) {
                writeFile(system / "DXController.u", *controller);
            }

            Reader head(*patch);
            if (std::memcmp(head.take(4).data(), "DXP1", 4) != 0) {
                throw std::runtime_error("not a patch");
            }
            head.number();
            const Hash originalHash = head.hash();
            const int32_t resultSize = head.number();
            const Hash resultHash = head.hash();
            const std::filesystem::path target = system / "DeusEx.u";
            if (const auto existing = readFile(target); existing && hashOf(*existing) == resultHash) {
                return {};
            }

            const auto original = readFile(gameRoot / "System" / "DeusEx.u");
            if (!original) {
                return "System\\DeusEx.u is missing from " + gameRoot.string() + ".";
            }
            const Hash found = hashOf(*original);
            if (found == resultHash) {
                // The player has already installed DXController.
                writeFile(target, *original);
                return {};
            }
            if (found != originalHash) {
                return "DeusExXR needs the original System\\DeusEx.u of version 1.112fm, but yours is different. Please install the game again without mods.";
            }
            const Bytes result = applyPatch(*original, head.remaining(), static_cast<size_t>(resultSize));
            if (hashOf(result) != resultHash) {
                throw std::runtime_error("the result is wrong");
            }
            writeFile(target, result);
            SDL_Log("DeusExXR_VR: made DeusEx.u from %s", gameRoot.string().c_str());
            return {};
        } catch (const std::exception& error) {
            return std::string("The game's scripts could not be prepared: ") + error.what();
        }
    }
}

#endif
