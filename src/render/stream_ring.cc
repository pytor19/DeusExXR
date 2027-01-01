#include "render/stream_ring.h"

#ifdef __ANDROID__
#include <glad/gl.h>

#include <algorithm>
#include <cstring>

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
        if (buffer) {
            glDeleteBuffers(1, &buffer);
            buffer = 0;
        }
        memory = nullptr;
    }

    void StreamRing::create(size_t size)
    {
        release();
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
        if (!memory || bytes > sectionSize) {
            size_t size = std::max(sectionSize, size_t { 2 } << 20);
            while (size < bytes) {
                size *= 2;
            }
            create((size + stride - 1) / stride * stride);
            created = true;
            if (!memory) {
                return 0;
            }
        } else if (used + bytes > sectionSize) {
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
        const size_t at = section * sectionSize + used;
        std::memcpy(memory + at, data, bytes);
        used += bytes;
        return at;
    }
}
#else
namespace dx {
    StreamRing::~StreamRing() = default;
    bool StreamRing::supported() { return false; }
    size_t StreamRing::write(const void*, size_t, size_t, bool&) { return 0; }
}
#endif
