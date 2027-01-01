#pragma once

#include "core/math.h"
#include "engine/canvas.h"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace dx {
    class UObject;

    namespace extension {
        struct ViewportRequest {
            float x = 0;
            float y = 0;
            float width = 0;
            float height = 0;
            Vector location;
            Rotator rotation;
            float fov = 90;
            UObject* originActor = nullptr;
            UObject* watchActor = nullptr;
            bool showActor = false;
            bool showWeapons = false;
            bool clearZ = true;
        };

        struct ActorDrawRequest {
            UObject* actor = nullptr;
            float x = 0;
            float y = 0;
            float width = 0;
            float height = 0;
            bool clearZ = false;
            bool constrain = false;
            bool unlit = false;
            float drawScale = 1;
            float scaleGlow = 1;
            UObject* skin = nullptr;
        };

        using ViewportDrawer = std::function<void(Canvas2D& canvas, const ViewportRequest& request)>;
        using ActorDrawer = std::function<void(Canvas2D& canvas, const ActorDrawRequest& request)>;
        using Projector = std::function<bool(const Vector& location, float& pixelX, float& pixelY)>;
        using SoundPlayer = std::function<void(UObject* sound, UObject* source, float volume, float pitch)>;
        using TextTranslator = std::function<std::string(std::string_view text)>;

        void registerNatives();
        void tick(float deltaSeconds);
        void render(Canvas2D& canvas);
        bool keyEvent(uint8_t key, uint8_t action, float delta);
        bool charEvent(char character);
        void mouseMove(float x, float y);
        bool cursorPosition(float& x, float& y);
        bool mouseButton(uint8_t key, bool pressed);
        struct HudTouchHit {
            uint8_t key = 0;
            const char* command = nullptr;
        };

        uint8_t hitTestHudBeltKey(float screenX, float screenY);
        HudTouchHit hitTestHudTouch(float screenX, float screenY, bool compassOpensImages);
        void setTouchInputActive(bool active);
        UObject* rootWindow();
        bool wantsMouse();
        bool isModalOpen();
        // The colour of the accuracy marks left out since the last call: green for a friend, red for an enemy.
        // False if the game drew none, because nothing in range is being aimed at.
        bool takeAimMarkColor(Color& color);
        // In a headset the crosshair and accuracy marks belong at the target, not in the middle of the view.
        // The scope's black screen goes too, since the magnified view is a picture of its own there.
        void setAimMarksHidden(bool hidden);
        // Drops the full-screen tint or snapshot behind menus, so only the panels themselves show.
        void setBackdropHidden(bool hidden);
        // For headsets: shows conversation text in a box at the top centre instead of a bar across the
        // bottom, and the cursor only while there is something to click.
        void setDialogueOnTop(bool onTop);
        // Leaves the cursor out while the player points at something beside the game's windows.
        void setCursorHidden(bool hidden);
        // Moves the text and the skip prompt of cutscenes down, as a share of the height.
        void setCutsceneDrop(float share);
        // True while there is something to click: a menu, or a conversation with answers to pick.
        // The game also counts a conversation without answers as a modal window.
        bool isPointerNeeded();
        bool isChoosingAnswer();
        bool isEditFocused();
        // The text field that has the focus and takes text, or null.
        UObject* focusedEdit();
        // Where the cursor is in a window, in the window's own units, with the window's size.
        bool cursorInWindow(UObject* window, float& x, float& y, float& width, float& height);
        // For the log: what the cursor is on, and whether a window holds the mouse.
        std::string cursorPlace();
        bool keypadScreenRect(float& outX, float& outY, float& outW, float& outH);
        bool closeKeypad();

        void setViewportSize(float width, float height);
        void setUIScale(float scale);
        // Small screens and headsets fill the picture with the interface instead of keeping it small.
        void setLargeInterface(bool large);
        void setSkipModalScaleAtMinimum(bool enabled);
        void setFrameCanvas(Canvas2D* canvas);
        void setViewportDrawer(ViewportDrawer drawer);
        void setActorDrawer(ActorDrawer drawer);
        void setProjector(Projector projector);
        void setSoundPlayer(SoundPlayer player);
        void setTextTranslator(TextTranslator translator);
        void reset();
    }
}
