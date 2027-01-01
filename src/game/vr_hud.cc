#include "game/vr_play.h"

#include "core/config.h"

#include <cstdlib>
#include "game/vr_names.h"

namespace game {
    // The sign above the player that says how to get back.
    void VrPlay::drawVrReturnSign()
    {
        constexpr int width = 440;
        constexpr int height = 120;
        renderer->beginSheet(vr::Session::SheetWidth, vr::Session::SheetHeight);
        dx::Canvas2D& canvas = renderer->canvas();
        canvas.drawRect(0, 0, width, height, { 0, 0, 0, 0.8f }, dx::BlendStyle::Normal);
        auto* font = dx::cast<dx::UFont>(dx::objects::loadObject("DeusExUI.FontMenuExtraLarge", game::vrnames::cls("Engine.Font")));
        const auto line = [&](const char* text, float y) {
            dx::drawText(canvas, font, text, (static_cast<float>(width) - dx::textWidth(font, text, 1)) / 2, y, { 1, 1, 1, 1 }, dx::BlendStyle::Normal, 1);
        };
        line("Game paused", 18);
        line("Look up here to return", 50);
        const float done = std::min(vrLookTime / VrLookSeconds, 1.0f);
        canvas.drawRect(40, 92, width - 80, 8, { 0.25f, 0.25f, 0.25f, 1 }, dx::BlendStyle::Normal);
        canvas.drawRect(40, 92, (width - 80) * done, 8, { 0.35f, 0.75f, 1, 1 }, dx::BlendStyle::Normal);
        renderer->endSheet();
        saveVrShot(".hud.bmp");
        vrSession->endSheet();

        // It turns with the player but keeps its height, so looking up finds it from anywhere.
        vr::Panel panel;
        panel.sheetWidth = width;
        panel.sheetHeight = height;
        panel.width = 1.1f;
        panel.height = panel.width * height / width;
        panel.followsHead = false;
        panel.yaw = std::atan2(vrHead.back.x, vrHead.back.z);
        const float level = VrPanelDistance * std::cos(VrSignHeight);
        panel.position = vrHead.position + dx::Vector { -std::sin(panel.yaw) * level, VrPanelDistance * std::sin(VrSignHeight), -std::cos(panel.yaw) * level };
        vrSession->showPanel(panel);
    }

    dx::UObject* VrPlay::vrGoalsScreen() const
    {
        dx::UObject* root = dx::extension::rootWindow();
        if (!vrTracker || !vrGui || !vrMenuPlaced || !root || root->destroyed) {
            return nullptr;
        }
        dx::vm::Call top(root, dx::Name("GetTopWindow"));
        if (!top.valid()) {
            return nullptr;
        }
        top.run();
        dx::UObject* shown = *reinterpret_cast<dx::UObject**>(top.returnValue());
        return shown && !shown->destroyed && shown->cls->name == dx::Name("PersonaScreenGoals") ? shown : nullptr;
    }

    vr::Panel VrPlay::vrSidePanel() const
    {
        vr::Panel panel;
        panel.side = true;
        panel.followsHead = false;
        panel.sheetWidth = vr::Session::SideWidth;
        panel.sheetHeight = vr::Session::SideHeight;
        // As large as the goals screen beside it.
        constexpr float scale = VrPanelWidth / static_cast<float>(vr::Session::SheetWidth);
        panel.width = scale * static_cast<float>(vr::Session::SideWidth);
        panel.height = scale * static_cast<float>(vr::Session::SideHeight);
        panel.yaw = vrMenuYaw - VrSideTurn;
        const dx::Vector along { std::cos(vrMenuYaw), 0, -std::sin(vrMenuYaw) };
        const dx::Vector turned { std::cos(panel.yaw), 0, -std::sin(panel.yaw) };
        panel.position = vrMenuPosition + along * VrSideEdge + turned * (panel.width / 2);
        return panel;
    }

    // Returns whether the hand points at the tracker, which then gets its trigger.
    bool VrPlay::vrPointAtTracker(dx::UObject* player, const vr::HandState& hand)
    {
        vrSidePointer.shown = false;
        const bool held = (vrHeld[vrPointerHand] & vr::BUTTON_Trigger) != 0;
        vrDragsList = vrDragsList && held;
        if (!player || !hand.tracked || !vrGoalsScreen()) {
            return false;
        }
        const vr::Panel panel = vrSidePanel();
        const vr::PanelHit hit = vr::pointAtPanel(hand.aim.position, -hand.aim.back, panel.position, panel.yaw, panel.width, panel.height);
        if (!hit.hit) {
            return false;
        }
        vrSidePointer = { true, hit.u * static_cast<float>(game::vrtracker::PageWidth), hit.v * static_cast<float>(game::vrtracker::PageHeight) };
        if (vrPressed(vrPointerHand, vr::BUTTON_Trigger)) {
            vrPressTracker(player, vrSidePointer.x, vrSidePointer.y);
        }
        if (vrDragsList) {
            vrCompletion.scrollTo(game::vrtracker::firstAt(vrCompletion.page(dx::actor::Location(player), VrMetre), vrSidePointer.y));
        }
        return true;
    }

    void VrPlay::vrScrollTracker(dx::UObject* player, int rows)
    {
        vrCompletion.scrollTo(vrCompletion.page(dx::actor::Location(player), VrMetre).first + rows);
    }

    void VrPlay::vrPressTracker(dx::UObject* player, float x, float y)
    {
        const dx::Vector body = dx::actor::Location(player);
        const game::vrtracker::Spot spot = game::vrtracker::spotAt(vrCompletion.page(body, VrMetre), x, y);
        vrDragsList = spot.kind == game::vrtracker::Spot::Bar;
        if (vrCompletion.press(spot, body)) {
            static const dx::Name nameSound("PlaySound");
            if (dx::UObject* click = dx::objects::loadObject("DeusExSounds.UserInterface.Menu_Press", game::vrnames::cls("Engine.Sound"))) {
                dx::vm::Call(player, nameSound).obj(click).run();
            }
        }
    }

    // Beside the goals screen and turned towards the player, in the colours that the player chose for it.
    void VrPlay::drawVrTracker(dx::UObject* player)
    {
        if (!player || !vrGoalsScreen() || !vrSession->beginSide()) {
            return;
        }
        game::vrtracker::Colours colours;
        dx::UObject** manager = vrField<dx::UObject*>(player, "ThemeManager");
        dx::UObject* theme = nullptr;
        if (manager && *manager) {
            dx::vm::Call current(*manager, dx::Name("GetCurrentHUDColorTheme"));
            current.run();
            theme = *reinterpret_cast<dx::UObject**>(current.returnValue());
        }
        auto themed = [&](const char* name) -> dx::LinearColor {
            if (!theme) {
                return {};
            }
            dx::vm::Call colour(theme, dx::Name("GetColorFromName"));
            colour.n(dx::Name(name)).run();
            const auto* c = reinterpret_cast<const dx::Color*>(colour.returnValue());
            return { static_cast<float>(c->r) / 255.0f, static_cast<float>(c->g) / 255.0f, static_cast<float>(c->b) / 255.0f, 1 };
        };
        colours.background = themed("HUDColor_Background");
        colours.border = themed("HUDColor_Borders");
        colours.title = themed("HUDColor_TitleText");
        colours.header = themed("HUDColor_HeaderText");
        colours.text = themed("HUDColor_NormalText");
        colours.face = themed("HUDColor_ButtonFace");
        colours.focus = themed("HUDColor_ButtonTextFocus");
        dx::vm::Call seeThrough(player, dx::Name("GetHUDBackgroundTranslucency"));
        if (seeThrough.valid()) {
            seeThrough.run();
            colours.seeThrough = *reinterpret_cast<const uint32_t*>(seeThrough.returnValue()) != 0;
        }
        renderer->beginSheet(vr::Session::SideWidth, vr::Session::SideHeight);
        game::vrtracker::drawPage(renderer->canvas(), vrCompletion.page(dx::actor::Location(player), VrMetre), colours, vrSidePointer);
        renderer->endSheet();
        saveVrShot(".side.bmp");
        vrSession->endSide();

        vrSession->showPanel(vrSidePanel());
    }

    // Zero is a perfect aim. It shrinks while standing still.
    float VrPlay::vrSpread(dx::UObject* player) const
    {
        dx::UObject* held = dx::deusexplayer::inHand(player);
        dx::UClass* gunClass = game::vrnames::cls("DeusEx.DeusExWeapon");
        if (held && !held->destroyed && held->cls && gunClass && held->cls->isChildOf(gunClass) && !dx::deusexweapon::bHandToHand(held)) {
            return std::clamp(dx::deusexweapon::currentAccuracy(held), 0.0f, 1.0f);
        }
        return 0;
    }

    // Where a shot would land, drawn into each eye so that it sits at the target's distance.
    void VrPlay::drawVrCrosshair(dx::UObject* player, const dx::EyeView& eye)
    {
        const dx::EyeView& first = eye.eyes ? eye.eyes[0] : eye;
        const float width = static_cast<float>(vrSession->width());
        const float height = static_cast<float>(vrSession->height());
        const float scale = width / (first.tanRight - first.tanLeft);
        float x = 0;
        float y = 0;
        if (!dx::SceneRenderer::pixelPlace(first, vrTarget, width, height, x, y)) {
            return;
        }
        x = std::round(x);
        y = std::round(y);
        if (eye.eyes) {
            float rightX = 0;
            float rightY = 0;
            if (!dx::SceneRenderer::pixelPlace(eye.eyes[1], vrTarget, width, height, rightX, rightY)) {
                return;
            }
            renderer->shiftRightEye(std::round(rightX) - x, std::round(rightY) - y);
        }
        const float corners = (0.030f + vrSpread(player) * 0.16f) * VrMarkSize * scale;
        if (vrMarkSeen) {
            // The flat screen is 640 units and 75 degrees wide.
            drawVrBrackets(player, x, y, 0.0024f * VrMarkSize * scale);
            drawVrSteady(x, y, corners);
            renderer->shiftRightEye(0, 0);
            return;
        }
        // The gap shows the current accuracy here too.
        const float inner = std::round((0.008f + vrSpread(player) * 0.12f) * VrMarkSize * scale);
        const float length = std::round(0.014f * VrMarkSize * scale);
        const std::array<std::array<float, 4>, 4> bars { { { x - inner - length, y - 1, length, 3 }, { x + inner, y - 1, length, 3 }, { x - 1, y - inner - length, 3, length }, { x - 1, y + inner, 3, length } } };
        drawVrBars(bars);
        drawVrSteady(x, y, corners);
        renderer->shiftRightEye(0, 0);
    }

    // Four corners around the crosshair while both hands hold the gun, since the free hand itself is not drawn.
    void VrPlay::drawVrSteady(float x, float y, float half)
    {
        if (!vrSteadies) {
            return;
        }
        half = std::round(half);
        const float length = std::round(half * 0.4f);
        std::array<std::array<float, 4>, 8> bars {};
        size_t next = 0;
        for (const float across : { -1.0f, 1.0f }) {
            for (const float down : { -1.0f, 1.0f }) {
                const float cornerX = x + across * half;
                const float cornerY = y + down * half;
                bars[next++] = { across < 0 ? cornerX - 1 : cornerX + 2 - length, cornerY - 1, length, 3 };
                bars[next++] = { cornerX - 1, down < 0 ? cornerY - 1 : cornerY + 2 - length, 3, length };
            }
        }
        drawVrBars(bars);
    }

    // The game's own brackets, in the colour it gives to friends and enemies. They replace the plain
    // crosshair over a target, and close in as the aim gets better.
    void VrPlay::drawVrBrackets(dx::UObject* player, float x, float y, float unit)
    {
        const float spread = vrSpread(player);
        const float outer = std::round((spread > 0 ? std::fmax(spread * 80.0f, 13.0f) : 9.0f) * unit);
        const float length = std::round(9 * unit);
        const float half = std::round(length / 2);
        const std::array<std::array<float, 4>, 8> bars { {
            { x - outer, y - 1, length, 3 },
            { x + outer - length, y - 1, length, 3 },
            { x - 1, y - outer, 3, length },
            { x - 1, y + outer - length, 3, length },
            { x - outer - 1, y - half, 3, half * 2 },
            { x + outer - 1, y - half, 3, half * 2 },
            { x - half, y - outer - 1, half * 2, 3 },
            { x - half, y + outer - 1, half * 2, 3 },
        } };
        drawVrBars(bars);
    }

    // Where the weapon points, magnified as much as the game's scope would.
    void VrPlay::drawVrScope(dx::UObject* player, dx::UObject* view, dx::UObject* viewActor)
    {
        if (!vrSession->beginScope()) {
            return;
        }
        constexpr int size = vr::Session::ScopeSize;
        renderer->beginSecondEye(size, size);
        const float edge = vr::Session::ScopeTangent / vr::scopeZoom(dx::pawn::FovAngle(player));
        dx::EyeView eye;
        // Shots leave from here, so the middle of the picture is the point of aim.
        eye.location = dx::actor::Location(player) + dx::Vector { 0, 0, dx::pawn::BaseEyeHeight(player) };
        eye.headLocation = eye.location;
        eye.axes = dx::rotationAxes({ dx::pawn::ViewRotation(player).pitch, dx::pawn::ViewRotation(player).yaw, 0 });
        eye.tanLeft = -edge;
        eye.tanRight = edge;
        eye.tanUp = edge;
        eye.tanDown = -edge;
        renderer->drawEye(world->level, world->actors, eye, viewActor);
        const uint32_t* binoculars = vrField<uint32_t>(view, "bBinocs");
        const dx::Color* lines = vrField<dx::Color>(view, "colLines");
        dx::LinearColor colour { 1, 1, 1, 1 };
        if (lines) {
            colour = { static_cast<float>(lines->r) / 255.0f, static_cast<float>(lines->g) / 255.0f, static_cast<float>(lines->b) / 255.0f, 1 };
        }
        auto marks = [&](const char* name, float x, float y, float width) {
            auto* texture = dx::cast<dx::UTexture>(dx::objects::loadObject(std::string("DeusExUI.UserInterface.") + name, game::vrnames::cls("Engine.Texture")));
            if (texture) {
                renderer->canvas().drawTile(texture, x, y, width, width, 0, 0, 256, 256, colour, dx::BlendStyle::Masked, true);
            }
        };
        constexpr auto whole = static_cast<float>(size);
        if (binoculars && *binoculars) {
            marks("HUDBinocularCrosshair_1", 0, whole / 4, whole / 2);
            marks("HUDBinocularCrosshair_2", whole / 2, whole / 4, whole / 2);
        } else {
            marks("HUDScopeCrosshair", 0, 0, whole);
            // The scope has marks of its own. The game's coloured ones join them over a target.
            if (vrMarkSeen) {
                drawVrBrackets(player, whole / 2, whole / 2, 3.0f);
            }
            drawVrSteady(whole / 2, whole / 2, whole / 8);
        }
        renderer->endFrame();
        vrSession->roundScope();
        saveVrShot(".scope.bmp");
        vrSession->endScope();
    }

    // Everything flat, drawn once per frame.
    // Adds what is on the body that the player looks at to its label. The caller puts the old name back,
    // because the game uses it for other things too.
    std::string* VrPlay::vrNameBody(dx::UObject* player, std::string& old)
    {
        dx::UObject** target = vrTracker ? vrField<dx::UObject*>(player, "FrobTarget") : nullptr;
        dx::UClass* carcass = game::vrnames::cls("DeusEx.DeusExCarcass");
        if (!target || !*target || (*target)->destroyed || !carcass || !(*target)->isA(carcass)) {
            return nullptr;
        }
        std::string* name = vrField<std::string>(*target, "itemName");
        const uint32_t* animal = vrField<uint32_t>(*target, "bAnimalCarcass");
        if (!name || (animal && *animal)) {
            return nullptr;
        }
        old = *name;
        *name += "\n" + game::vrcompletion::bodyContents(*target);
        return name;
    }

    // The sheet with the game's own display changes slowly, so while nothing on it needs the hand's pointer it is
    // drawn afresh a fixed number of times a second and shown as it was in between. [DeusExXR.Speed] HudRate in
    // DeusEx.ini, 0 for every frame. Off unless asked for: the aim marks are drawn with the sheet, so the sight
    // flashed on the frames that kept the old one.
    // PERF:hud-rate
    bool VrPlay::vrSheetStays()
    {
        static const double gap = [] {
            const int rate = std::atoi(dx::config::system().get("DeusExXR.Speed", "HudRate").value_or("0").c_str());
            return rate > 0 ? 1.0 / static_cast<double>(rate) - 0.002 : 0.0;
        }();
        vrSheetAge += static_cast<double>(vrSession->frameDelta());
        const bool busy = vrGui || vrAway || vrVision.on || !pendingShot.empty();
        if (gap <= 0 || busy || vrSheetWasBusy || vrSheetAge >= gap) {
            vrSheetWasBusy = busy;
            vrSheetAge = 0;
            return false;
        }
        return vrSession->keepSheet();
    }

    void VrPlay::drawVrSheet(dx::UObject* player, dx::UObject* canvasActor)
    {
        // PERF:hud-rate
        if (vrSheetStays()) {
            vr::Panel panel;
            panel.sheetWidth = vr::Session::SheetWidth;
            panel.sheetHeight = vr::Session::SheetHeight;
            panel.width = VrHudWidth;
            panel.height = VrHudHeight;
            panel.position = { 0, -VrHudDrop, -vrHudAway };
            vrSession->showPanel(panel);
            return;
        }
        if (!vrSession->beginSheet()) {
            return;
        }
        if (vrAway && pcVr) {
            // Closing the runtime's menu brings the player back here, so there is nothing to explain.
            vrSession->endSheet();
            return;
        }
        if (vrAway) {
            drawVrReturnSign();
            return;
        }
        renderer->beginSheet(vr::Session::SheetWidth, vr::Session::SheetHeight);
        // These colour the whole view instead of the panel.
        uint32_t* seeing = vrVision.on ? vrField<uint32_t>(vrVision.display, "bVisionActive") : nullptr;
        if (seeing) {
            *seeing = 0;
        }
        if (vrVision.haze) {
            dx::window::Background(vrVision.hud) = nullptr;
        }
        if (player && canvasActor) {
            // The game's windows are drawn in the flash step.
            static const dx::Name namePostRenderFlash("PostRenderFlash");
            static const dx::Name namePostRender("PostRender");
            std::string bodyName;
            std::string* label = vrNameBody(player, bodyName);
            dx::vm::Call(player, namePostRenderFlash).obj(canvasActor).run();
            dx::vm::Call(player, namePostRender).obj(canvasActor).run();
            if (label) {
                *label = bodyName;
            }
            if (dx::UObject* console = scriptConsole()) {
                dx::console::FrameX(console) = static_cast<float>(vr::Session::SheetWidth);
                dx::console::FrameY(console) = static_cast<float>(vr::Session::SheetHeight);
                dx::vm::Call(console, namePostRender).obj(canvasActor).run();
            }
        }
        if (seeing) {
            *seeing = 1;
        }
        if (vrVision.haze) {
            dx::window::Background(vrVision.hud) = vrVision.haze;
        }
        drawVrNotice();
        renderer->endSheet();
        saveVrShot(".hud.bmp");
        vrSession->endSheet();

        // One panel for now. Separate HUD items will each show their own part of the sheet.
        vr::Panel panel;
        panel.sheetWidth = vr::Session::SheetWidth;
        panel.sheetHeight = vr::Session::SheetHeight;
        const bool menu = vrGui && vrMenuPlaced;
        panel.width = menu && !vrMenuIsAnswers ? VrPanelWidth : VrHudWidth;
        panel.height = menu && !vrMenuIsAnswers ? VrPanelHeight : VrHudHeight;
        if (menu) {
            panel.followsHead = false;
            panel.position = vrMenuPosition;
            panel.yaw = vrMenuYaw;
        } else {
            panel.position = { 0, -VrHudDrop, -vrHudAway };
        }
        if (panel.followsHead != vrPanelFollows) {
            vrPanelFollows = panel.followsHead;
            SDL_Log("DeusExXR_VR: panel %s", vrPanelFollows ? "follows the head" : "stays in place");
        }
        vrSession->showPanel(panel);
    }

    // Above the main menu: what is being played.
    void VrPlay::drawVrMods()
    {
        const dx::UClass* mainMenu = dx::objects::findClass("DeusEx.MenuMain");
        dx::vm::Call top(dx::extension::rootWindow(), dx::Name("GetTopWindow"));
        if (!vrGui || !mainMenu || !top.valid()) {
            return;
        }
        top.run();
        const uint8_t* window = top.returnValue();
        const dx::UObject* shown = window ? *reinterpret_cast<dx::UObject* const*>(window) : nullptr;
        if (!shown || !shown->isA(mainMenu)) {
            return;
        }
        std::string names;
        for (const std::filesystem::path& mod : dx::config::modDirectories()) {
            names += (names.empty() ? "" : ", ") + mod.filename().string();
        }
        game::vrtracker::drawNotice(renderer->canvas(), names.empty() ? "Original game, no mod active" : "Active mod: " + names, 1);
    }

    // Says for a few seconds that there is a newer version, near the top of whatever is shown.
    void VrPlay::drawVrNotice()
    {
        float strength = 0;
        const std::string words = game::vrupdate::notice(static_cast<double>(SDL_GetTicks()) / 1000.0, strength);
        if (!words.empty()) {
            game::vrtracker::drawNotice(renderer->canvas(), words, strength);
        } else {
            drawVrMods();
        }
    }
}
