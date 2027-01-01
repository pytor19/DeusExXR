#include "engine/mapped_file.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif !defined(__EMSCRIPTEN__)
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace dx {
    MappedFile MappedFile::open([[maybe_unused]] const std::filesystem::path& path)
    {
        MappedFile result;
#ifdef _WIN32
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            return result;
        }
        LARGE_INTEGER size {};
        const HANDLE mapping = GetFileSizeEx(file, &size) && size.QuadPart > 0 ? CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr) : nullptr;
        CloseHandle(file);
        if (!mapping) {
            return result;
        }
        const void* start = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
        CloseHandle(mapping);
        if (start) {
            result.keeper = std::shared_ptr<const void>(start, [](const void* p) { UnmapViewOfFile(p); });
            result.bytes = { static_cast<const uint8_t*>(start), static_cast<size_t>(size.QuadPart) };
        }
#elif !defined(__EMSCRIPTEN__)
        const int file = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (file < 0) {
            return result;
        }
        struct stat info {};
        const size_t size = fstat(file, &info) == 0 && info.st_size > 0 ? static_cast<size_t>(info.st_size) : 0;
        void* start = size ? mmap(nullptr, size, PROT_READ, MAP_PRIVATE, file, 0) : MAP_FAILED;
        ::close(file);
        if (start != MAP_FAILED) {
            result.keeper = std::shared_ptr<const void>(start, [size](const void* p) { munmap(const_cast<void*>(p), size); });
            result.bytes = { static_cast<const uint8_t*>(start), size };
        }
#endif
        return result;
    }
}
