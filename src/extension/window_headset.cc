// What the headset version changes in the game's windows. window.cc calls these from single lines, so that
// it stays close to OpenDE's.
#include "extension/window_headset.h"

#include "core/objects.h"
#include "engine/props_engine.h"
#include "engine/props_extension.h"
#include "extension/extension.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace dx::extension {
    float fittedHeight();

    static UWindow* liveWindow(UObject* object)
    {
        UWindow* window = cast<UWindow>(object);
        return window && !window->destroyed ? window : nullptr;
    }

    // Small screens and headsets fill the picture with the interface; a tall menu still has to fit.
    float largeInterfaceScale()
    {
        float baseScale = state().uiScale > 0.0f
            ? state().uiScale
            : std::max(1.0f, std::floor((fittedHeight() / 480.0f) * 4.0f) / 4.0f);
        if (URootWindow* rootWin = state().root; rootWin && !rootWin->destroyed) {
            if (UWindow* modal = rootWin->topModal(); modal && modal != rootWin && !modal->destroyed) {
                auto maxModalClientHeight = [](auto& self, UWindow* modalWin, int depth) -> int32_t {
                    if (!modalWin || modalWin->destroyed || !modalWin->visible() || depth > 2) {
                        return 0;
                    }
                    int32_t best = 0;
                    if (modalWin->cls) {
                        static const Name nameClientHeight("ClientHeight");
                        if (UProperty* prop = modalWin->cls->findProperty(nameClientHeight); prop && prop->type == PropType::Int) {
                            best = std::max(best, *reinterpret_cast<const int32_t*>(modalWin->data + prop->offset));
                        }
                    }
                    for (UWindow* modalChild = modalWin->firstChild(); modalChild; modalChild = modalChild->nextSibling()) {
                        best = std::max(best, self(self, modalChild, depth + 1));
                    }
                    return best;
                };
                int32_t clientH = maxModalClientHeight(maxModalClientHeight, modal, 0);
                if (clientH > 0) {
                    float neededH = static_cast<float>(clientH) + 96.0f;
                    float fitScale = std::max(1.0f, std::floor((fittedHeight() / neededH) * 4.0f) / 4.0f);
                    baseScale = std::min(baseScale, fitScale);
                }
            }
        }
        return baseScale;
    }
    bool isOutlined(UWindow* window)
    {
        static const Name speechName("ConWindowSpeech");
        return state().dialogueOnTop && window && window->parent() && window->parent()->cls && window->parent()->cls->name == speechName;
    }

    bool pointerNeeded(URootWindow* rootWindow)
    {
        static const Name conversationName("ConWindowActive");
        for (UWindow* child = rootWindow->lastChild(); child; child = child->prevSibling()) {
            if (child->visible() && cast<UModalWindow>(child) && (state().choosingAnswer || !child->cls || !child->isA(conversationName))) {
                return true;
            }
        }
        return false;
    }

    bool cursorLeftOut(URootWindow* rootWindow)
    {
        return state().cursorHidden || (state().dialogueOnTop && !pointerNeeded(rootWindow));
    }

    // DXController's windows over the whole screen stay there, and two of them only draw while they are open. They must not
    // catch the clicks for what is below them.
    bool letsClicksThrough(UWindow* window)
    {
        if (!window->cls) {
            return false;
        }
        const Name& kind = window->cls->name;
        static const Name passive[] = { Name("MenuFocusOverlay"), Name("ControllerHintOverlay"), Name("AutoSaveToastWindow") };
        static const Name opening[] = { Name("OnScreenKeyboardWindow"), Name("RadialMenuWindow") };
        if (std::find(std::begin(passive), std::end(passive), kind) != std::end(passive)) {
            return true;
        }
        if (std::find(std::begin(opening), std::end(opening), kind) == std::end(opening)) {
            return false;
        }
        const uint8_t* open = window->propertyAddress(Name("bOpen"));
        return open && !*reinterpret_cast<const uint32_t*>(open);
    }

    bool aimMarkLeftOut(UWindow* window)
    {
        static const Name crosshairName("Crosshair");
        static const Name scopeName("DeusExScopeView");
        return state().aimMarksHidden && window->cls && (window->cls->name == crosshairName || window->cls->name == scopeName);
    }

    bool hidesCentreMarks(UWindow* window)
    {
        static const Name augmentationName("AugmentationDisplayWindow");
        return state().aimMarksHidden && window->cls && window->cls->name == augmentationName;
    }

    float cutsceneShift(UWindow* window)
    {
        static const Name hintOverlayName("ControllerHintOverlay");
        return state().cutscene && window->cls && window->cls->name == hintOverlayName ? std::round(window->height() * state().cutsceneDrop) : 0.0f;
    }

    static void placeWindow(UWindow* window, float x, float y, float w, float h)
    {
        if (window->x() != x || window->y() != y || window->width() != w || window->height() != h) {
            window->configureChild(x, y, w, h);
        }
    }

    // The game plays its cutscenes as conversations that it forces to run.
    static bool isCutscene(UWindow* conversation)
    {
        const UProperty* forced = conversation->cls->findProperty(Name("bForcePlay"));
        return forced && *reinterpret_cast<const uint32_t*>(conversation->data + forced->offset);
    }

    // Revision shows the credits of its opening in the bottom left corner. Here they go below the conversation text,
    // at a height that does not move with the length of that text.
    static void raiseCredits(URootWindow* rootWindow, float below)
    {
        static const Name cardName("HUDMissionStartTextDisplay");
        for (UWindow* card = rootWindow->firstChild(); card; card = card->nextSibling()) {
            if (card->destroyed || !card->visible() || !card->isA(cardName)) {
                continue;
            }
            for (UWindow* line = card->firstChild(); line; line = line->nextSibling()) {
                textwindow::HAlign(line) = HALIGN_Center;
            }
            if (window::winVAlign(card) == VALIGN_Top && window::vMargin0(card) == below) {
                continue;
            }
            window::winHAlign(card) = HALIGN_Center;
            window::winVAlign(card) = VALIGN_Top;
            window::hMargin0(card) = window::hMargin1(card) = 0;
            window::vMargin0(card) = window::vMargin1(card) = below;
            window::bNeedsReconfigure(card) = 1;
            card->askParentForReconfigure();
        }
    }

    // The conversation window holds, in this order, the text bar, the bar along the top of the
    // picture and the list of received items.
    void raiseDialogue(URootWindow* rootWindow)
    {
        static const Name conversationName("ConWindowActive");
        static const Name receivedName("HUDReceivedDisplay");
        static const Name choiceName("ConChoiceWindow");
        state().choosingAnswer = false;
        state().cutscene = false;
        for (UWindow* window = rootWindow->firstChild(); window; window = window->nextSibling()) {
            if (window->destroyed || !window->visible() || !window->isA(conversationName)) {
                continue;
            }
            UWindow* bar = nullptr;
            UWindow* upper = nullptr;
            UWindow* received = nullptr;
            for (UWindow* child = window->firstChild(); child; child = child->nextSibling()) {
                if (child->cls && child->cls->name == receivedName) {
                    received = child;
                } else if (!bar) {
                    bar = child;
                } else if (!upper) {
                    upper = child;
                }
            }
            if (!bar || !upper) {
                continue;
            }
            for (UWindow* child = bar->firstChild(); child; child = child->nextSibling()) {
                state().choosingAnswer |= child->cls && child->cls->name == choiceName;
            }
            state().cutscene = isCutscene(window);
            // Level with the top of the HUD, except in cutscenes, which hide the HUD.
            const float top = std::round(window->height() * (0.01f + (state().cutscene ? state().cutsceneDrop : 0.0f)));
            float w = 0;
            float h = 0;
            if (bar->firstChild()) {
                bar->queryPreferredSize(w, h);
                w = std::ceil(std::min(w + 2.0f, window->width() * 0.62f));
                h = std::ceil(bar->queryPreferredHeight(w));
            }
            // The answers are dark blue and need the original black behind them.
            window::bDrawRawBackground(bar) = state().choosingAnswer ? 1 : 0;
            window::backgroundStyle(bar) = DSTY_Modulated;
            placeWindow(bar, std::round((window->width() - w) * 0.5f), top, w, h);
            placeWindow(upper, 0, 0, 0, 0);
            if (received && received->visible()) {
                placeWindow(received, std::round((window->width() - received->width()) * 0.5f), top + h + 10.0f, received->width(), received->height());
            }
            if (state().cutscene) {
                raiseCredits(rootWindow, std::round(top + std::max(h, window->height() * 0.15f) + 10.0f));
            }
            window->updateLayout();
        }
    }

    bool isModalOpen()
    {
        State& s = state();
        return s.root && !s.root->destroyed && s.root->isModalOpen();
    }

    bool takeAimMarkColor(Color& color)
    {
        color = state().aimMarkColor;
        const bool seen = state().aimMarkSeen;
        state().aimMarkSeen = false;
        return seen;
    }

    void setAimMarksHidden(bool hidden)
    {
        state().aimMarksHidden = hidden;
    }

    void setBackdropHidden(bool hidden)
    {
        state().backdropHidden = hidden;
    }

    bool isPointerNeeded()
    {
        State& s = state();
        return s.root && !s.root->destroyed && pointerNeeded(s.root);
    }

    bool isChoosingAnswer()
    {
        return state().choosingAnswer;
    }

    void setCursorHidden(bool hidden)
    {
        state().cursorHidden = hidden;
    }

    void setDialogueOnTop(bool onTop)
    {
        state().dialogueOnTop = onTop;
    }

    void setCutsceneDrop(float share)
    {
        state().cutsceneDrop = share;
    }

    UObject* focusedEdit()
    {
        State& s = state();
        if (!s.root || s.root->destroyed) {
            return nullptr;
        }
        UWindow* focus = s.root->focusWindow();
        if (!focus || focus->destroyed || !focus->visible()) {
            return nullptr;
        }
        UEditWindow* edit = cast<UEditWindow>(focus);
        return edit && editwindow::bEditable(edit) != 0 ? edit : nullptr;
    }

    bool isEditFocused()
    {
        return focusedEdit() != nullptr;
    }

    std::string cursorPlace()
    {
        State& s = state();
        if (!s.root || s.root->destroyed) {
            return "no window";
        }
        float x = 0;
        float y = 0;
        UWindow* focus = s.root->cursorFocus(x, y);
        UWindow* grabbed = liveWindow(rootwindow::grabbedWindow(s.root));
        std::string place = focus && focus->cls ? focus->cls->name.str() : std::string("nothing");
        place += focus && !focus->sensitive() ? ", off" : "";
        place += grabbed && grabbed->cls ? ", held by " + grabbed->cls->name.str() : std::string();
        return place + " at " + std::to_string(static_cast<int>(s.root->mouseX())) + " " + std::to_string(static_cast<int>(s.root->mouseY()));
    }

    bool cursorInWindow(UObject* window, float& x, float& y, float& width, float& height)
    {
        State& s = state();
        UWindow* target = cast<UWindow>(window);
        if (!s.root || s.root->destroyed || !target || target->destroyed) {
            return false;
        }
        target->absolutePosition(x, y);
        x = s.root->mouseX() + s.root->usedX - x;
        y = s.root->mouseY() + s.root->usedY - y;
        width = target->width();
        height = target->height();
        return true;
    }

    void setLargeInterface(bool large)
    {
        state().largeInterface = large;
    }
}
