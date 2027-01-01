#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>

namespace dx {
    // A file that the system reads piece by piece, as it is used, and drops again when memory is short.
    struct MappedFile {
        std::shared_ptr<const void> keeper;
        std::span<const uint8_t> bytes;

        // Without bytes if the system cannot do it.
        static MappedFile open(const std::filesystem::path& path);
    };
}
