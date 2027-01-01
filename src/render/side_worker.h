#pragma once

// PERF:second-eye-core

#include "core/helper_threads.h"

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#ifdef __ANDROID__
#include <unistd.h>
#endif

namespace dx {
    // A second thread that takes one job at a time, so that the work for both eyes can run side by side.
    class SideWorker {
    public:
        SideWorker()
            : thread([this] { loop(); })
        {
        }

        ~SideWorker()
        {
            {
                const std::lock_guard lock(mutex);
                stopping = true;
            }
            changed.notify_all();
            thread.join();
        }

        SideWorker(const SideWorker&) = delete;
        SideWorker& operator=(const SideWorker&) = delete;

        void start(std::function<void()> work)
        {
            {
                const std::lock_guard lock(mutex);
                job = std::move(work);
                busy = true;
            }
            changed.notify_all();
        }

        void wait()
        {
            std::unique_lock lock(mutex);
            changed.wait(lock, [this] { return !busy; });
        }

    private:
        void loop()
        {
#ifdef __ANDROID__
            // PERF:fast-helpers
            helpers::announce(static_cast<int>(gettid()));
#endif
            std::unique_lock lock(mutex);
            for (;;) {
                changed.wait(lock, [this] { return stopping || busy; });
                if (stopping) {
                    return;
                }
                lock.unlock();
                job();
                lock.lock();
                busy = false;
                changed.notify_all();
            }
        }

        std::mutex mutex;
        std::condition_variable changed;
        std::function<void()> job;
        bool busy = false;
        bool stopping = false;
        std::thread thread;
    };
}
