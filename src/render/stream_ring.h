#pragma once

// PERF:stream-buffer

#include <cstddef>
#include <cstdint>
#include <vector>

namespace dx {
    // Vertex memory for what is drawn once and thrown away, for the graphics chips of headsets.
    // The memory stays open to the processor. It has sections: while the chip still reads one, the next is written.
    class StreamRing {
    public:
        StreamRing() = default;
        ~StreamRing();
        StreamRing(const StreamRing&) = delete;
        StreamRing& operator=(const StreamRing&) = delete;

        static bool supported();
        // Copies the data and returns where it starts. The buffer is bound to GL_ARRAY_BUFFER if it is a new one.
        size_t write(const void* data, size_t bytes, size_t stride, bool& created);
        // Call before anything is drawn into a picture. Only here it may move on to the next section.
        void nextPicture();
        uint32_t id() const { return buffer; }

    private:
        static constexpr size_t Sections = 4;
        void create(size_t section);
        void release();

        uint32_t buffer = 0;
        std::vector<uint32_t> retired;
        uint8_t* memory = nullptr;
        size_t sectionSize = 0;
        size_t section = 0;
        size_t used = 0;
        void* fences[Sections] = {};
    };
}
