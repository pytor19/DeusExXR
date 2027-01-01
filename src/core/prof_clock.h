#pragma once

#include <chrono>

namespace dx {
    // Milliseconds since the program first asked. Small enough to fit a float.
    inline float profNowMs()
    {
        static const auto start = std::chrono::steady_clock::now();
        return std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
    }
}
