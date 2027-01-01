#pragma once

#include <chrono>
#include <cstdint>
#include <fstream>
#include <string>

// Writes the speed of the game to speed.csv in the user's folder, one line for each second of play.
// Only when there is a file named speed.on.
namespace game {
    struct SpeedFrame {
        float tickMs = 0;
        float drawMs = 0;
        int missed = 0;
        int drawCalls = 0;
        int triangles = 0;
        // Since the game started.
        uint64_t textures = 0;
        uint64_t textureBytes = 0;
        float textureMs = 0;
        // Still on the graphics chip.
        uint64_t textureHeld = 0;
    };

    class SpeedLog {
    public:
        bool on();
        void add(const SpeedFrame& frame, const std::string& level, float rate);

    private:
        using Clock = std::chrono::steady_clock;

        bool asked = false;
        std::ofstream file;
        Clock::time_point began;
        Clock::time_point second;
        Clock::time_point last;
        SpeedFrame before;
        int frames = 0;
        int missed = 0;
        int slow = 0;
        float tickMs = 0;
        float drawMs = 0;
        float worstMs = 0;
        float gapMs = 0;
    };
}
