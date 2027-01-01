#pragma once

// PERF:cast-cache

#include <atomic>
#include <typeinfo>

// Included at the end of core/object.h.
namespace dx {
    // The script interpreter asks for the kind of an object many thousands of times per frame. This remembers the last
    // kind that is a T and the last one that is not, because most calls meet the same kind again.
    template <typename T>
    const T* cast(const UObject* object)
    {
        static std::atomic<const std::type_info*> lastYes = nullptr;
        static std::atomic<const std::type_info*> lastNo = nullptr;
        if (!object) {
            return nullptr;
        }
        const std::type_info* kind = &typeid(*object);
        if (kind == lastYes.load(std::memory_order_relaxed)) {
            return static_cast<const T*>(object);
        }
        if (kind == lastNo.load(std::memory_order_relaxed)) {
            return nullptr;
        }
        const T* result = dynamic_cast<const T*>(object);
        (result ? lastYes : lastNo).store(kind, std::memory_order_relaxed);
        return result;
    }

    template <typename T>
    T* cast(UObject* object)
    {
        return const_cast<T*>(cast<T>(static_cast<const UObject*>(object)));
    }
}
