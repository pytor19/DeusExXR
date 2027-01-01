#pragma once

#include "vr/vr_math.h"

#include <array>
#include <cstdint>
#include <memory>

struct SDL_Window;

namespace vr {
    // The OpenGL context of the headset view. On the Quest it does not depend on the app's flat window, which
    // Android may take away while the headset shows the immersive view. On a PC it belongs to the window that
    // shows the player's view on the monitor.
    class GlContext {
    public:
        static std::unique_ptr<GlContext> create(SDL_Window* window);
        ~GlContext();
        GlContext(const GlContext&) = delete;
        GlContext& operator=(const GlContext&) = delete;

    private:
        GlContext() = default;
    };

    enum HandButton : uint32_t {
        BUTTON_Trigger = 0x01,
        BUTTON_Grip = 0x02,
        BUTTON_Stick = 0x04,
        BUTTON_Lower = 0x08, // X on the left, A on the right
        BUTTON_Upper = 0x10, // Y on the left, B on the right
        BUTTON_ThumbRest = 0x20,
        BUTTON_Menu = 0x40,
    };

    struct HandState {
        // Where the controller points. Only valid while it is tracked.
        bool tracked = false;
        EyePose aim;
        float stickX = 0;
        float stickY = 0;
        uint32_t buttons = 0;
        // Tracked fingers instead of a controller.
        bool bare = false;
    };

    // A flat picture floating in front of the player: one part of the panel sheet.
    // Several panels can show different parts of the sheet at the same time.
    struct Panel {
        // Fixed to the head, or to a place in the room.
        bool followsHead = true;
        dx::Vector position { 0, 0, -2 };
        float yaw = 0;
        // Metres.
        float width = 1;
        float height = 1;
        // Pixels of the sheet, from its top left corner.
        int sheetX = 0;
        int sheetY = 0;
        int sheetWidth = 0;
        int sheetHeight = 0;
        // Shows the side sheet instead.
        bool side = false;
    };

    // The headset session. Every call belongs on the thread that owns the GL context.
    class Session {
    public:
        static std::unique_ptr<Session> create();
        ~Session();
        Session(const Session&) = delete;
        Session& operator=(const Session&) = delete;

        // Edge smoothing samples (1, 2 or 4) and picture size relative to the headset's recommendation, and whether
        // one drawing pass should fill the pictures of both eyes.
        // Call between frames. The old settings stay if the headset refuses the new ones.
        void setEyeQuality(int samples, float scale, bool bothEyes);
        // Less detail towards the edges of the picture: off (0), low, medium or high (3). Only where the headset offers it.
        void setFoveation(int level);
        // Asks for the nearest refresh rate that the headset offers. Without that choice, the headset decides.
        void setRefreshRate(float wanted);

        // Handles headset events. Returns false once the app should close.
        bool poll();
        bool running() const;
        // False while something else has the controllers, such as the headset's menu or a browser window.
        bool focused() const;

        // Waits for the headset's next frame. After true, endFrame() must follow.
        bool beginFrame();
        // Seconds of game time this frame covers, from the headset's own clock.
        float frameDelta() const;
        // Reads both eye poses. False when nothing should be drawn.
        bool locateEyes(std::array<EyePose, 2>& eyes);
        bool beginEye(size_t eye);
        void endEye(size_t eye);
        // Whether both eyes are drawn at once. Then these two take the place of the two above.
        bool drawsBothEyes() const;
        void drawEyesApart();
        bool beginEyes();
        void endEyes();
        void endFrame();

        // The controllers at the time this frame will be shown. Left, then right.
        void readHands(std::array<HandState, 2>& hands);

        // Everything flat is drawn once per frame into the panel sheet.
        static constexpr int SheetWidth = 1280;
        static constexpr int SheetHeight = 960;
        bool beginSheet();
        bool keepSheet();
        void markHelpers();
        void endSheet();
        // A second, smaller sheet for a panel beside the menu. It is drawn only when needed.
        static constexpr int SideWidth = 640;
        static constexpr int SideHeight = 800;
        bool beginSide();
        void endSide();
        // Shows part of the sheet this frame. Ignored unless the sheet was drawn.
        void showPanel(const Panel& panel);

        // The magnified view of a scope or binoculars. It is shown as a round picture straight ahead,
        // behind the panels, in every frame that draws it.
        static constexpr int ScopeSize = 1024;
        // Half of its width as a tangent: 28 degrees across, which ends just above the item bar.
        static constexpr float ScopeTangent = 0.25f;
        bool beginScope();
        // Cuts the finished picture to a round glass with a dark rim.
        void roundScope();
        void endScope();

        // Makes the picture being drawn readable, for screenshots. Nothing more may be drawn into it after that.
        void prepareRead(size_t eye = 0);

        // An off-screen picture, for savegame images. endPicture() restores the previous target.
        bool beginPicture(int width, int height);
        void endPicture();

        // True once after starting and after each recentre from the headset.
        bool takeRecenter();

        int width() const;
        int height() const;
        float refreshRate() const;
        // Vibrates the left (0) or right (1) controller. The strength goes up to 1.
        void vibrate(size_t hand, float strength, float seconds);
        // Headset frames skipped since the last call.
        int takeMissedFrames();

    private:
        Session();
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
