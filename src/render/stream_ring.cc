// PERF:stream-buffer
#include "render/stream_ring.h"

#ifdef __ANDROID__
#include <glad/gl.h>

#include <algorithm>
#include <cstring>
#include <utility>

namespace dx {
    namespace {
        PFNGLBUFFERSTORAGEEXTPROC bufferStorage()
        {
            static const auto function = dxHasGlExtension("GL_EXT_buffer_storage") ? reinterpret_cast<PFNGLBUFFERSTORAGEEXTPROC>(eglGetProcAddress("glBufferStorageEXT")) : nullptr;
            return function;
        }
    }

    bool StreamRing::supported()
    {
        return bufferStorage() != nullptr;
    }

    StreamRing::~StreamRing()
    {
        release();
    }

    void StreamRing::release()
    {
        for (void*& fence : fences) {
            if (fence) {
                glDeleteSync(static_cast<GLsync>(fence));
                fence = nullptr;
            }
        }
        if (!retired.empty()) {
            glDeleteBuffers(static_cast<GLsizei>(retired.size()), retired.data());
            retired.clear();
        }
        if (buffer) {
            glDeleteBuffers(1, &buffer);
            buffer = 0;
        }
        memory = nullptr;
    }

    void StreamRing::nextPicture()
    {
        if (!retired.empty()) {
            glDeleteBuffers(static_cast<GLsizei>(retired.size()), retired.data());
            retired.clear();
        }
        // With less than half of a section used, the next picture fits behind it.
        if (!memory || used <= sectionSize / 2) {
            return;
        }
        fences[section] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        section = (section + 1) % Sections;
        used = 0;
        if (fences[section]) {
            const auto fence = static_cast<GLsync>(fences[section]);
            while (glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000) == GL_TIMEOUT_EXPIRED) {
            }
            glDeleteSync(fence);
            fences[section] = nullptr;
        }
    }

    void StreamRing::create(size_t size)
    {
        // What was drawn from the old buffer so far still needs it.
        if (buffer) {
            retired.push_back(std::exchange(buffer, 0));
        }
        for (void*& fence : fences) {
            if (fence) {
                glDeleteSync(static_cast<GLsync>(std::exchange(fence, nullptr)));
            }
        }
        sectionSize = size;
        section = 0;
        used = 0;
        const GLbitfield access = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT_EXT | GL_MAP_COHERENT_BIT_EXT;
        const auto total = static_cast<GLsizeiptr>(size * Sections);
        glGenBuffers(1, &buffer);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        bufferStorage()(GL_ARRAY_BUFFER, total, nullptr, access);
        memory = static_cast<uint8_t*>(glMapBufferRange(GL_ARRAY_BUFFER, 0, total, access));
    }

    size_t StreamRing::write(const void* data, size_t bytes, size_t stride, bool& created)
    {
        created = false;
        // A full section must not wait for the next one here. That ends the picture being drawn halfway, and the Quest
        // then loses all of it. A larger buffer does not, and is soon large enough.
        if (!memory || used + bytes > sectionSize) {
            size_t size = memory ? sectionSize * 2 : size_t { 2 } << 20;
            while (size < bytes) {
                size *= 2;
            }
            create((size + stride - 1) / stride * stride);
            created = true;
            if (!memory) {
                return 0;
            }
        }
        const size_t at = section * sectionSize + used;
        std::memcpy(memory + at, data, bytes);
        used += bytes;
        return at;
    }
}
#else
namespace dx {
    StreamRing::~StreamRing() = default;
    void StreamRing::nextPicture() { }
    bool StreamRing::supported() { return false; }
    size_t StreamRing::write(const void*, size_t, size_t, bool&) { return 0; }
}
#endif
