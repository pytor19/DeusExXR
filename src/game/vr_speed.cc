#include "game/vr_speed.h"

#include "core/config.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

namespace game {
    namespace {
        // In megabytes, from lines such as "VmRSS:   123456 kB".
        long readMegabytes([[maybe_unused]] const char* path, [[maybe_unused]] const std::string& name)
        {
#ifndef _WIN32
            std::ifstream in(path);
            std::string line;
            while (std::getline(in, line)) {
                if (line.rfind(name + ":", 0) == 0) {
                    return std::atol(line.c_str() + name.size() + 1) / 1024;
                }
            }
#endif
            return 0;
        }

        float milliseconds(std::chrono::steady_clock::duration time)
        {
            return std::chrono::duration<float, std::milli>(time).count();
        }
    }

    bool SpeedLog::on()
    {
        if (!asked) {
            asked = true;
            std::error_code error;
            const std::filesystem::path folder = dx::config::baseUserDirectory();
            if (std::filesystem::exists(folder / "speed.on", error)) {
                file.open(folder / "speed.csv", std::ios::app);
                file << "seconds,level,rate,frames,missed,slow,game_ms,draw_ms,worst_ms,longest_gap_ms,draw_calls,triangles,new_textures,new_textures_mb,new_textures_ms,all_textures_mb,memory_mb,swapped_mb,free_mb\n";
                began = second = last = Clock::now();
            }
        }
        return file.is_open();
    }

    void SpeedLog::add(const SpeedFrame& frame, const std::string& level, float rate)
    {
        const Clock::time_point now = Clock::now();
        const float gap = milliseconds(now - last);
        last = now;
        frames++;
        missed += frame.missed;
        tickMs += frame.tickMs;
        drawMs += frame.drawMs;
        worstMs = std::max(worstMs, frame.tickMs + frame.drawMs);
        gapMs = std::max(gapMs, gap);
        slow += rate > 0 && gap > 1500.0f / rate ? 1 : 0;
        if (now - second < std::chrono::seconds(1)) {
            return;
        }
        const auto count = static_cast<float>(frames);
        char line[320];
        std::snprintf(line, sizeof line, "%.0f,%s,%.0f,%d,%d,%d,%.2f,%.2f,%.1f,%.1f,%d,%d,%llu,%.1f,%.1f,%.0f,%ld,%ld,%ld\n",
            static_cast<double>(milliseconds(now - began) / 1000.0f), level.c_str(), static_cast<double>(rate), frames, missed, slow,
            static_cast<double>(tickMs / count), static_cast<double>(drawMs / count), static_cast<double>(worstMs), static_cast<double>(gapMs),
            frame.drawCalls, frame.triangles, static_cast<unsigned long long>(frame.textures - before.textures),
            static_cast<double>(frame.textureBytes - before.textureBytes) / 1048576.0, static_cast<double>(frame.textureMs - before.textureMs),
            static_cast<double>(frame.textureHeld) / 1048576.0, readMegabytes("/proc/self/status", "VmRSS"), readMegabytes("/proc/self/status", "VmSwap"),
            readMegabytes("/proc/meminfo", "MemAvailable"));
        // Right away, so that nothing is lost if the system closes the game.
        file << line << std::flush;
        before = frame;
        second = now;
        frames = missed = slow = 0;
        tickMs = drawMs = worstMs = gapMs = 0;
    }
}
