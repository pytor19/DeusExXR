#pragma once

// PERF:fast-helpers

#include <atomic>
#include <mutex>
#include <vector>

// The helper threads of the game announce themselves here, so that the headset code can ask the headset's software
// to run them on its fast cores. The number is the thread's id as the system knows it.
namespace dx::helpers {
    inline std::mutex& guard()
    {
        static std::mutex mutex;
        return mutex;
    }

    inline std::vector<int>& list()
    {
        static std::vector<int> threads;
        return threads;
    }

    inline std::atomic<int>& count()
    {
        static std::atomic<int> number { 0 };
        return number;
    }

    inline void announce(int thread)
    {
        const std::lock_guard lock(guard());
        list().push_back(thread);
        count() = static_cast<int>(list().size());
    }
}
