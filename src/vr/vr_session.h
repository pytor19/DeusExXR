#pragma once

#include "vr/vr_math.h"

#include <array>
#include <memory>

namespace vr {
    // An OpenGL ES context that does not depend on the app's flat window, which
    // Android may take away while the headset shows the immersive view.
    class GlContext {
    public:
        static std::unique_ptr<GlContext> create();
        ~GlContext();
        GlContext(const GlContext&) = delete;
        GlContext& operator=(const GlContext&) = delete;

    private:
        GlContext() = default;
    };

    // The headset session. Every call belongs on the thread that owns the GL context.
    class Session {
    public:
        static std::unique_ptr<Session> create();
        ~Session();
        Session(const Session&) = delete;
        Session& operator=(const Session&) = delete;

        // Handles headset events. Returns false once the app should close.
        bool poll();
        bool running() const;

        // Waits for the headset's next frame. After true, endFrame() must follow.
        bool beginFrame();
        // Seconds of game time this frame covers, from the headset's own clock.
        float frameDelta() const;
        // Reads both eye poses. False when nothing should be drawn.
        bool locateEyes(std::array<EyePose, 2>& eyes);
        bool beginEye(size_t eye);
        void endEye(size_t eye);
        void endFrame();

        // True once after starting and after each recentre from the headset.
        bool takeRecenter();

        int width() const;
        int height() const;
        float refreshRate() const;
        // Headset frames skipped since the last call.
        int takeMissedFrames();

    private:
        Session();
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
