#include "game/vr_play.h"

namespace game {
    // The on-screen keyboard comes with OpenDE's gamepad support. A headset does not show Android's own.
    dx::UObject* VrPlay::vrKeyboard()
    {
        dx::UObject** keyboard = vrField<dx::UObject*>(dx::extension::rootWindow(), "keyboard");
        return keyboard && *keyboard && !(*keyboard)->destroyed ? *keyboard : nullptr;
    }

    bool VrPlay::vrTyping()
    {
        const uint32_t* open = vrField<uint32_t>(vrKeyboard(), "bOpen");
        return open && *open;
    }

    // The keyboard has capitals only. This gives it small letters too, with "^" as the shift key.
    void VrPlay::vrSetCapitals(dx::UObject* keyboard, bool capitals)
    {
        static constexpr std::array<const char*, 4> large = { "1234567890", "QWERTYUIOP", "ASDFGHJKL#", "ZXCVBNM,'^" };
        static constexpr std::array<const char*, 4> small = { "1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._^" };
        std::string* rows = vrField<std::string>(keyboard, "kbRows");
        for (size_t i = 0; rows && i < large.size(); i++) {
            rows[i] = capitals ? large[i] : small[i];
        }
        vrCapitals = capitals;
    }

    void VrPlay::vrOpenKeyboard(dx::UObject* field)
    {
        dx::UObject* keyboard = vrKeyboard();
        if (!keyboard) {
            return;
        }
        const std::string* allowed = vrField<std::string>(field, "filterString");
        // Opening moves the cursor to the end. Typing should replace what the field has selected, such as a suggested name.
        const std::array<int32_t*, 3> places { vrField<int32_t>(field, "selectStart"), vrField<int32_t>(field, "selectEnd"), vrField<int32_t>(field, "insertPos") };
        std::array<int32_t, 3> kept {};
        for (size_t i = 0; i < places.size(); i++) {
            kept[i] = places[i] ? *places[i] : 0;
        }
        dx::vm::Call(keyboard, dx::Name("Open")).obj(field).obj(field).s("ENTER TEXT").s(allowed ? *allowed : std::string()).run();
        for (size_t i = 0; i < places.size(); i++) {
            if (places[i]) {
                *places[i] = kept[i];
            }
        }
        // A solid background, since the screen behind it would show through and make the keys hard to read.
        if (uint8_t* style = vrField<uint8_t>(keyboard, "backgroundDrawStyle")) {
            constexpr uint8_t styleNormal = 1;
            *style = styleNormal;
        }
        // A new text starts with a capital.
        vrFirstLetter = std::abs(kept[1] - kept[0]) >= vrTextLength(field);
        vrSetCapitals(keyboard, vrFirstLetter);
        vrEraseWait = -1;
        SDL_Log("DeusExXR_VR: keyboard opened for %s", field->cls ? field->cls->name.str().c_str() : "?");
    }

    int32_t VrPlay::vrTextLength(dx::UObject* field)
    {
        dx::vm::Call length(field, dx::Name("GetTextLength"));
        if (!length.valid()) {
            return 0;
        }
        length.run();
        return *reinterpret_cast<int32_t*>(length.returnValue());
    }

    void VrPlay::vrCloseKeyboard()
    {
        dx::vm::Call(dx::extension::rootWindow(), dx::Name("CloseGamepadKeyboard")).run();
        SDL_Log("DeusExXR_VR: keyboard closed");
    }

    // As on a phone, the keyboard opens when a text field gets the focus and closes when the field loses it.
    void VrPlay::vrFollowTextField()
    {
        dx::UObject* field = dx::extension::focusedEdit();
        if (field == vrTextField) {
            return;
        }
        vrTextField = field;
        if (vrTyping()) {
            vrCloseKeyboard();
        }
        if (field) {
            vrOpenKeyboard(field);
        }
    }

    // Point at a key and pull a trigger. The buttons do what the keyboard's own hints say: A picks, X erases, B closes.
    void VrPlay::vrType(float delta)
    {
        vrMouse(dx::IK_LeftMouse, vrFireHeld, false, true);
        dx::UObject* keyboard = vrKeyboard();
        float x = 0;
        float y = 0;
        float width = 0;
        float height = 0;
        int32_t* focusRow = vrField<int32_t>(keyboard, "focusRow");
        int32_t* focusCol = vrField<int32_t>(keyboard, "focusCol");
        if (!focusRow || !focusCol || !dx::extension::cursorInWindow(keyboard, x, y, width, height)) {
            return;
        }
        // The layout of OnScreenKeyboardWindow, which is centred in its window.
        constexpr float panelWidth = 332;
        constexpr float panelHeight = 252;
        constexpr float keysLeft = 18;
        constexpr float keysTop = 76;
        constexpr float columnStep = 30;
        constexpr float rowStep = 26;
        constexpr float wideKey = 130;
        constexpr int32_t lastRow = 4;
        x -= (width - panelWidth) / 2;
        y -= (height - panelHeight) / 2;
        const bool onPanel = x >= 0 && x < panelWidth && y >= 0 && y < panelHeight;
        const float keysX = x - keysLeft;
        const float keysY = y - keysTop;
        constexpr float keysWidth = panelWidth - 2 * keysLeft;
        int32_t row = -1;
        int32_t column = -1;
        // The gaps between the keys belong to the key before them, so that no pull is lost.
        if (keysX >= 0 && keysX < keysWidth && keysY >= 0 && keysY < rowStep * (lastRow + 1)) {
            row = static_cast<int32_t>(keysY / rowStep);
            if (row < lastRow) {
                column = std::min(static_cast<int32_t>(keysX / columnStep), 9);
            } else if (keysX < wideKey) {
                column = 0;
            } else if (keysX >= keysWidth - wideKey) {
                column = 1;
            } else {
                row = -1;
            }
        }
        *focusRow = row;
        *focusCol = column;

        const bool pull = vrPressed(vrPointerHand, vr::BUTTON_Trigger);
        // The letters stay on their own controllers for a left-handed player too.
        const size_t buttonsAB = vrSide(true);
        const size_t buttonsXY = vrSide(false);
        const bool pick = pull || vrPressed(buttonsAB, vr::BUTTON_Lower);
        const bool pickHeld = (vrHeld[vrPointerHand] & vr::BUTTON_Trigger) || (vrHeld[buttonsAB] & vr::BUTTON_Lower);
        const bool close = vrPressed(1, vr::BUTTON_Upper) || vrPressed(0, vr::BUTTON_Upper) || vrPressed(0, vr::BUTTON_Menu)
            || vrPressed(0, vr::BUTTON_Grip) || (pull && !onPanel);
        if (close) {
            vrCloseKeyboard();
            return;
        }
        const bool onErase = row == lastRow && column == 1;
        if (vrPressed(buttonsXY, vr::BUTTON_Lower) || (pick && onErase)) {
            dx::vm::Call(keyboard, dx::Name("DoBackspace")).run();
            vrEraseWait = 0.45f;
            return;
        }
        // Erases on while the button is held.
        if (vrEraseWait >= 0 && ((vrHeld[buttonsXY] & vr::BUTTON_Lower) || (pickHeld && onErase))) {
            vrEraseWait -= delta;
            if (vrEraseWait < 0) {
                dx::vm::Call(keyboard, dx::Name("DoBackspace")).run();
                vrEraseWait = 0.08f;
            }
            return;
        }
        vrEraseWait = -1;
        if (!pick || row < 0) {
            return;
        }
        const std::string* rows = vrField<std::string>(keyboard, "kbRows");
        const char key = row < lastRow && rows ? rows[row][static_cast<size_t>(column)] : ' ';
        if (key == '^') {
            vrFirstLetter = false;
            vrSetCapitals(keyboard, !vrCapitals);
            return;
        }
        dx::vm::Call(keyboard, dx::Name("ActivateFocusedKey")).run();
        if (vrFirstLetter && std::isalpha(static_cast<unsigned char>(key))) {
            vrFirstLetter = false;
            vrSetCapitals(keyboard, false);
        }
    }
}
