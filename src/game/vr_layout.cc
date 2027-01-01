#include "game/vr_layout.h"
#include "game/vr_names.h"
#include "deusex/headset_menus.h"
#include "game/vr_graphics.h"

#include "core/config.h"
#include "core/objects.h"
#include "core/vm.h"
#include "deusex/deusex.h"
#include "engine/canvas.h"
#include "engine/props_extension.h"
#include "engine/resources.h"
#include "extension/extension.h"
#include "extension/windows.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <string>
#include <vector>

namespace game::vrlayout {
    namespace {
        dx::UClass* pageClass = nullptr;

        struct Point {
            float x = 0;
            float y = 0;
        };

        struct Tint {
            float r = 0;
            float g = 0;
            float b = 0;
            bool operator==(const Tint&) const = default;
        };

        Tint mix(const Tint& a, const Tint& b, float share)
        {
            return { a.r + (b.r - a.r) * share, a.g + (b.g - a.g) * share, a.b + (b.b - a.b) * share };
        }

        // The colours that the player chose for the menus.
        struct Colours {
            Tint back;
            Tint face;
            Tint edge;
            Tint text;
            Tint detail;
            Tint line;
            bool operator==(const Colours&) const = default;
        };

        // One line of the list beside the controller, and the way to its button.
        struct Label {
            const char* text;
            const char* textPt;
            const char* detail;
            const char* detailPt;
            // In millimetres on the controller: the line arrives at this height, runs up to "turn" and then goes to the button.
            float lane;
            float turn;
            Point button;
            // How far from the button's middle the line ends, so that it leaves the letter free.
            float stop = 0;
            // A second line of detail.
            const char* more = "";
            const char* morePt = "";
        };

#ifdef _WIN32
        // SteamVR keeps the menu button for itself.
        constexpr Label Menu { "Game menu", "Menu do jogo", "X and Y together", "X e Y juntos", 51, -4, { 11, 50.5f } };
#else
        constexpr Label Menu { "Game menu", "Menu do jogo", "", "", 57, -13, { -10, 57 } };
#endif

        // The thumb rests keep their sides for a left-handed player.
        constexpr Label RestLeft { "Previous item", "Item anterior", "Double tap", "Toque duplo", 77, 12, { 28, 59 } };
        constexpr Label RestRight { "Next item", "Próximo item", "Double tap", "Toque duplo", 77, 12, { 28, 59 } };

        // Places on the left controller, seen from above: x to the right and y towards the player. The right one is its mirror image.
        constexpr Label LeftHand[] = {
            { "Augmentation on or off", "Ligar ou desligar implante", "Hold: scope", "Segurar: mira", 13, 0, { 7, 13 } },
            { "Goals", "Objetivos", "Hold: quick save", "Segurar: salvar", 27, 3, { 16, 45 }, 5.5f },
            { "Walk", "Andar", "Click: crouch", "Clique: agachar", 41, -12, { -5, 41 } },
            Menu,
            { "Inventory", "Inventário", "Hold: quick load", "Segurar: carregar", 66, -4, { 6, 55 }, 5.5f },
            RestLeft,
            { "Augmentation wheel", "Roda de implantes", "Hold", "Segurar", 88, 6, { 10, 88 } },
        };

        constexpr Label RightHand[] = {
            { "Fire or use item", "Atirar ou usar item", "Throws a carried object", "Arremessa o que carrega", 13, 0, { 7, 13 } },
            { "Jump", "Pular", "", "", 27, 3, { 16, 45 }, 5.5f },
            { "Turn", "Virar", "Up: ammo. Down: drop", "Cima: balas. Baixo: largar", 38, -12, { -5, 38 } },
            { "Walk or run", "Andar ou correr", "Click. Hold: laser", "Clique. Segurar: laser", 51, -9, { -5, 46 } },
            { "Use or pick up", "Usar ou pegar", "Hold: put item away", "Segurar: guardar item", 66, -4, { 6, 55 }, 5.5f, "Drops a carried object", "Larga o que carrega" },
            RestRight,
            { "Reload", "Recarregar", "Hold: item wheel", "Segurar: roda de itens", 88, 6, { 10, 88 } },
        };

        // For a left-handed player the controllers exchange their lists, but the menu button is always on the left one.
#ifdef _WIN32
        constexpr Label MenuAB { Menu.text, Menu.textPt, "A and B together", "A e B juntos", Menu.lane, Menu.turn, Menu.button };
        constexpr Label OtherLeft[] = { RightHand[0], RightHand[1], RightHand[2], RightHand[3], RightHand[4], RestLeft, RightHand[6] };
        constexpr Label OtherRight[] = { LeftHand[0], LeftHand[1], LeftHand[2], MenuAB, LeftHand[4], RestRight, LeftHand[6] };
#else
        constexpr Label OtherLeft[] = { RightHand[0], RightHand[1], RightHand[2], RightHand[3], Menu, RightHand[4], RestLeft, RightHand[6] };
        constexpr Label OtherRight[] = { LeftHand[0], LeftHand[1], LeftHand[2], LeftHand[4], RestRight, LeftHand[6] };
#endif

        // Places on a game controller, seen from the front and measured from its middle. The right side has no mirror image here.
        constexpr Label PadLeft[] = {
            { "Scope or laser sight", "Mira ou laser", "Hold for the scope", "Segurar para a mira", -51, -56, { -47, -51 } },
            { "Item wheel", "Roda de itens", "Hold", "Segurar", -38.5f, -58, { -48, -38.5f } },
            { "Inventory and goals", "Inventário e objetivos", "Hold: quick save", "Segurar: salvar", -28, -24, { -9, -13 } },
            { "Walk", "Andar", "Click: crouch", "Clique: agachar", -12, -54, { -42, -12 } },
            { "Items 1 to 4", "Itens 1 a 4", "Up, left, right, down", "Cima, esq., dir., baixo", 8, -36, { -30, 8 } },
        };

        constexpr Label PadRight[] = {
            { "Fire or use item", "Atirar ou usar item", "Throws a carried object", "Arremessa o que carrega", -51, 56, { 47, -51 } },
            { "Augmentation wheel", "Roda de implantes", "Hold", "Segurar", -38.5f, 58, { 48, -38.5f } },
            { "Game menu", "Menu do jogo", "Hold: quick load", "Segurar: carregar", -32.5f, 27, { 9, -13 } },
            { "Change ammunition", "Trocar munição", "", "", -24.5f, 48, { 42, -24.5f }, 5.5f },
            { "Reload", "Recarregar", "", "", -13, 58, { 53.5f, -13 }, 5.5f },
            { "Jump", "Pular", "", "", -1.5f, 48, { 42, -1.5f }, 5.5f },
            { "Use or pick up", "Usar ou pegar", "Drops a carried object", "Larga o que carrega", 7, 35, { 30.5f, -13 }, 5.5f },
            { "Aim and turn", "Mirar e virar", "Click: run. Hold: laser", "Clique: correr. Segurar: laser", 19, 32, { 24, 12 } },
        };

        // The picture lies on the page's background, in the units of the game's screens.
        constexpr float PanelLeft = 5;
        constexpr float PanelTop = 8;
        constexpr float PanelWidth = 529;
        constexpr float PanelHeight = 300;
        // Below the picture, the panel goes on behind the page's one row.
        constexpr float PanelRow = 37;
        // Pixels per unit. The headset shows these screens at twice their size.
        constexpr int Fine = 2;
        constexpr float HandScale = 1.65f;
        constexpr float PadScale = 1.5f;
        constexpr float TextGap = 5;
        constexpr float RowTop = 6;

        // One controller on the panel.
        struct Placed {
            Point origin;
            float scale = 1;
            bool mirrored = false;

            Point at(Point p) const
            {
                return { origin.x + (mirrored ? -p.x : p.x) * scale, origin.y + p.y * scale };
            }
        };

        struct Column {
            const Label* labels;
            size_t count;
            Placed device;
            bool right;
            // Where the text ends and the lines begin.
            float edge;
            // Where the lines have reached the height at which they arrive.
            float near;

            float height() const
            {
                return (PanelHeight - 2 * RowTop) / static_cast<float>(count);
            }
            float middle(size_t i) const
            {
                return RowTop + height() * (static_cast<float>(i) + 0.5f);
            }
        };

        constexpr float HandWidth = 122;
        constexpr float PadText = 133;
        constexpr Placed LeftPlaced { { 188, 26 }, HandScale, false };
        constexpr Placed RightPlaced { { PanelWidth - 188, 26 }, HandScale, true };
        constexpr Placed PadPlaced { { PanelWidth / 2, 148 }, PadScale, false };

        std::array<Column, 2> columns(Device device)
        {
            if (device == Gamepad) {
                return { Column { PadLeft, std::size(PadLeft), PadPlaced, false, PadText, PadText + 26 },
                    Column { PadRight, std::size(PadRight), PadPlaced, true, PanelWidth - PadText, PanelWidth - PadText - 26 } };
            }
            if (vrgraphics::leftHanded()) {
                return { Column { OtherLeft, std::size(OtherLeft), LeftPlaced, false, HandWidth, HandWidth + 19 },
                    Column { OtherRight, std::size(OtherRight), RightPlaced, true, PanelWidth - HandWidth, PanelWidth - HandWidth - 19 } };
            }
            return { Column { LeftHand, std::size(LeftHand), LeftPlaced, false, HandWidth, HandWidth + 19 },
                Column { RightHand, std::size(RightHand), RightPlaced, true, PanelWidth - HandWidth, PanelWidth - HandWidth - 19 } };
        }

        float toCircle(Point p, Point centre, float radius)
        {
            return std::hypot(p.x - centre.x, p.y - centre.y) - radius;
        }

        float toBox(Point p, Point centre, Point half, float round)
        {
            const float x = std::fabs(p.x - centre.x) - half.x + round;
            const float y = std::fabs(p.y - centre.y) - half.y + round;
            return std::hypot(std::max(x, 0.0f), std::max(y, 0.0f)) + std::min(std::max(x, y), 0.0f) - round;
        }

        float toLine(Point p, Point a, Point b)
        {
            const Point way { b.x - a.x, b.y - a.y };
            const float length = way.x * way.x + way.y * way.y;
            const float along = length > 0 ? std::clamp(((p.x - a.x) * way.x + (p.y - a.y) * way.y) / length, 0.0f, 1.0f) : 0.0f;
            return std::hypot(p.x - a.x - way.x * along, p.y - a.y - way.y * along);
        }

        // Below zero inside.
        float toOutline(Point p, const std::vector<Point>& outline)
        {
            float nearest = 1e9f;
            bool inside = false;
            for (size_t i = 0, j = outline.size() - 1; i < outline.size(); j = i++) {
                const Point a = outline[i];
                const Point b = outline[j];
                nearest = std::min(nearest, toLine(p, a, b));
                if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) {
                    inside = !inside;
                }
            }
            return inside ? -nearest : nearest;
        }

        // Cuts the corners of an outline until it is round.
        std::vector<Point> rounded(std::vector<Point> outline)
        {
            for (int round = 0; round < 3; round++) {
                std::vector<Point> next;
                for (size_t i = 0; i < outline.size(); i++) {
                    const Point a = outline[i];
                    const Point b = outline[(i + 1) % outline.size()];
                    next.push_back({ a.x * 0.75f + b.x * 0.25f, a.y * 0.75f + b.y * 0.25f });
                    next.push_back({ a.x * 0.25f + b.x * 0.75f, a.y * 0.25f + b.y * 0.75f });
                }
                outline = std::move(next);
            }
            return outline;
        }

        class Picture {
        public:
            explicit Picture(const Tint& back)
                : pixels(static_cast<size_t>(Wide * High), back)
            {
            }

            // Colours what is closer than zero, with soft edges. The distance is asked for in units of the panel.
            template <typename Distance>
            void paint(Point low, Point high, const Tint& colour, Distance distance)
            {
                const int left = std::max(static_cast<int>(low.x * Fine) - 2, 0);
                const int top = std::max(static_cast<int>(low.y * Fine) - 2, 0);
                const int right = std::min(static_cast<int>(high.x * Fine) + 2, Wide);
                const int bottom = std::min(static_cast<int>(high.y * Fine) + 2, High);
                for (int y = top; y < bottom; y++) {
                    for (int x = left; x < right; x++) {
                        const Point place { (static_cast<float>(x) + 0.5f) / Fine, (static_cast<float>(y) + 0.5f) / Fine };
                        const float cover = std::clamp(0.5f - distance(place) * Fine, 0.0f, 1.0f);
                        if (cover > 0) {
                            Tint& pixel = pixels[static_cast<size_t>(y * Wide + x)];
                            pixel = mix(pixel, colour, cover);
                        }
                    }
                }
            }

            template <typename Distance>
            void shape(Point low, Point high, const Tint& face, const Tint& edge, float width, Distance distance)
            {
                paint(low, high, edge, distance);
                paint(low, high, face, [&](Point p) { return distance(p) + width; });
            }

            void circle(Point centre, float radius, const Tint& face, const Tint& edge, float width)
            {
                shape({ centre.x - radius, centre.y - radius }, { centre.x + radius, centre.y + radius }, face, edge, width, [&](Point p) { return toCircle(p, centre, radius); });
            }

            void box(Point centre, Point half, float round, const Tint& face, const Tint& edge, float width)
            {
                shape({ centre.x - half.x, centre.y - half.y }, { centre.x + half.x, centre.y + half.y }, face, edge, width, [&](Point p) { return toBox(p, centre, half, round); });
            }

            void line(Point a, Point b, float width, const Tint& colour)
            {
                paint({ std::min(a.x, b.x) - width, std::min(a.y, b.y) - width }, { std::max(a.x, b.x) + width, std::max(a.y, b.y) + width }, colour,
                    [&](Point p) { return toLine(p, a, b) - width / 2; });
            }

            void outline(const std::vector<Point>& corners, const Tint& face, const Tint& edge, float width)
            {
                Point low = corners.front();
                Point high = low;
                for (const Point& p : corners) {
                    low = { std::min(low.x, p.x), std::min(low.y, p.y) };
                    high = { std::max(high.x, p.x), std::max(high.y, p.y) };
                }
                shape(low, high, face, edge, width, [&](Point p) { return toOutline(p, corners); });
            }

            dx::UTexture* texture() const
            {
                auto* made = dx::cast<dx::UTexture>(dx::objects::newObject(game::vrnames::cls("Engine.Texture"), pageClass->outer, dx::Name(), dx::RF_Public | dx::RF_Transient));
                constexpr uint8_t rgba8 = 5;
                *made->propertyAddress(dx::Name("Format")) = rgba8;
                dx::TextureMip mip;
                mip.width = static_cast<uint32_t>(Wide);
                mip.height = static_cast<uint32_t>(High);
                auto byte = [](float part) { return static_cast<uint8_t>(std::lround(std::clamp(part, 0.0f, 1.0f) * 255.0f)); };
                for (const Tint& pixel : pixels) {
                    for (const uint8_t part : { byte(pixel.b), byte(pixel.g), byte(pixel.r), uint8_t { 255 } }) {
                        mip.data.push_back(part);
                    }
                }
                made->mips.push_back(std::move(mip));
                return made;
            }

            static constexpr int Wide = static_cast<int>(PanelWidth) * Fine;
            static constexpr int High = static_cast<int>(PanelHeight + PanelRow) * Fine;

        private:
            std::vector<Tint> pixels;
        };

        // A stick with its ring, as a round cap on a darker well.
        void drawStick(Picture& picture, Point centre, float radius, const Colours& c)
        {
            picture.circle(centre, radius * 1.25f, mix(c.back, c.face, 0.25f), mix(c.face, c.edge, 0.35f), 0.7f);
            picture.circle(centre, radius, mix(c.face, c.edge, 0.3f), c.edge, 0.9f);
            picture.circle(centre, radius * 0.62f, mix(c.back, c.face, 0.8f), mix(c.face, c.edge, 0.5f), 0.7f);
        }

        void drawHand(Picture& picture, const Placed& device, const Colours& c)
        {
            const float s = device.scale;
            const Tint button = mix(c.face, c.edge, 0.22f);
            picture.box(device.at({ 7, 15 }), { 15 * s, 11 * s }, 6 * s, button, c.edge, 1);
            // Measured on the controllers of the Quest 3.
            std::vector<Point> body;
            for (const Point& p : { Point { 2, 17 }, { 18, 17 }, { 32, 23 }, { 40, 34 }, { 42, 48 }, { 40, 60 }, { 34, 71 }, { 22, 78 }, { 13, 84 }, { 10, 96 }, { 9, 112 }, { 8, 128 }, { 4, 143 },
                     { -5, 149 }, { -15, 146 }, { -21, 136 }, { -23, 120 }, { -23, 100 }, { -23, 80 }, { -25, 62 }, { -27, 46 }, { -24, 31 }, { -13, 20 } }) {
                body.push_back(device.at(p));
            }
            // The grip looks out from behind the handle.
            picture.box(device.at({ 9, 88 }), { 8 * s, 12 * s }, 4 * s, button, c.edge, 1);
            picture.outline(rounded(std::move(body)), c.face, c.edge, 1.1f);
            drawStick(picture, device.at({ -5, 41 }), 9 * s, c);
            for (const Point& p : { Point { 16, 45 }, { 6, 55 } }) {
                picture.circle(device.at(p), 5.6f * s, button, c.edge, 0.9f);
            }
            picture.circle(device.at({ -10, 57 }), 3.4f * s, button, c.edge, 0.8f);
            picture.box(device.at({ 28, 59 }), { 6 * s, 7 * s }, 5 * s, mix(c.back, c.face, 0.7f), mix(c.face, c.edge, 0.45f), 0.8f);
        }

        void drawPad(Picture& picture, const Placed& device, const Colours& c)
        {
            const float s = device.scale;
            const Tint button = mix(c.face, c.edge, 0.22f);
            for (const float side : { -1.0f, 1.0f }) {
                picture.box(device.at({ side * 47, -47 }), { 9 * s, 10 * s }, 6 * s, button, c.edge, 1);
            }
            for (const float side : { -1.0f, 1.0f }) {
                const Point outer = device.at({ side * 57, -34 });
                const Point inner = device.at({ side * 25, -38 });
                picture.shape({ std::min(outer.x, inner.x) - 6 * s, inner.y - 6 * s }, { std::max(outer.x, inner.x) + 6 * s, outer.y + 6 * s }, button, c.edge, 1,
                    [&](Point p) { return toLine(p, outer, inner) - 5 * s; });
            }
            constexpr Point half[] = { { 0, -33 }, { 18, -33 }, { 28, -36 }, { 46, -36 }, { 60, -31 }, { 67, -15 }, { 72, 6 }, { 77, 30 }, { 78, 48 }, { 72, 60 }, { 61, 60 }, { 51, 50 }, { 42, 34 },
                { 33, 26 }, { 20, 23 }, { 0, 23 } };
            std::vector<Point> body;
            for (const Point& p : half) {
                body.push_back(device.at(p));
            }
            for (size_t i = std::size(half); i-- > 0;) {
                body.push_back(device.at({ -half[i].x, half[i].y }));
            }
            picture.outline(rounded(std::move(body)), c.face, c.edge, 1.1f);
            drawStick(picture, device.at({ -42, -12 }), 9 * s, c);
            drawStick(picture, device.at({ 21, 8 }), 9 * s, c);
            const Point cross = device.at({ -21, 8 });
            picture.circle(cross, 12.5f * s, mix(c.back, c.face, 0.4f), mix(c.face, c.edge, 0.35f), 0.7f);
            picture.shape({ cross.x - 10 * s, cross.y - 10 * s }, { cross.x + 10 * s, cross.y + 10 * s }, button, c.edge, 0.9f, [&](Point p) {
                return std::min(toBox(p, cross, { 9.5f * s, 3.2f * s }, s), toBox(p, cross, { 3.2f * s, 9.5f * s }, s));
            });
            for (const Point& p : { Point { 42, -24.5f }, { 53.5f, -13 }, { 42, -1.5f }, { 30.5f, -13 } }) {
                picture.circle(device.at(p), 5.4f * s, button, c.edge, 0.9f);
            }
            for (const float side : { -1.0f, 1.0f }) {
                picture.circle(device.at({ side * 9, -13 }), 3.2f * s, button, c.edge, 0.8f);
            }
            picture.circle(device.at({ 0, -25 }), 5 * s, mix(c.back, c.face, 0.7f), mix(c.face, c.edge, 0.45f), 0.8f);
        }

        dx::UTexture* drawn(Device device, const Colours& c)
        {
            struct Kept {
                Colours colours;
                dx::UTexture* texture = nullptr;
            };
            static std::array<Kept, 3> kept;
            Kept& known = kept[device == Motion && vrgraphics::leftHanded() ? 2 : static_cast<size_t>(device)];
            if (known.texture && known.colours == c) {
                return known.texture;
            }
            Picture picture(c.back);
            const std::array<Column, 2> sides = columns(device);
            if (device == Gamepad) {
                drawPad(picture, PadPlaced, c);
            } else {
                drawHand(picture, LeftPlaced, c);
                drawHand(picture, RightPlaced, c);
            }
            // First a dark rim for all lines, so that they stand out on the controller.
            for (const bool rim : { true, false }) {
                const Tint& colour = rim ? c.back : c.line;
                const float width = rim ? 3.0f : 1.0f;
                for (const Column& side : sides) {
                    for (size_t i = 0; i < side.count; i++) {
                        const Label& label = side.labels[i];
                        const float lane = side.device.at({ 0, label.lane }).y;
                        const Point centre = side.device.at(label.button);
                        const Point turn { side.device.at({ label.turn, 0 }).x, lane };
                        const float share = label.stop > 0 ? label.stop * side.device.scale / std::hypot(turn.x - centre.x, turn.y - centre.y) : 0.0f;
                        const std::array<Point, 5> way { Point { side.edge, side.middle(i) }, { side.edge + (side.right ? -5.0f : 5.0f), side.middle(i) }, { side.near, lane },
                            turn, { centre.x + (turn.x - centre.x) * share, centre.y + (turn.y - centre.y) * share } };
                        for (size_t k = 0; k + 1 < way.size(); k++) {
                            picture.line(way[k], way[k + 1], width, colour);
                        }
                        picture.circle(way.back(), rim ? 3.0f : 2.0f, colour, colour, 0);
                    }
                }
            }
            const Tint frame = mix(c.back, c.face, 0.6f);
            constexpr float bottom = PanelHeight + PanelRow;
            picture.line({ 0, 0 }, { PanelWidth, 0 }, 2, frame);
            picture.line({ 0, bottom }, { PanelWidth, bottom }, 2, frame);
            picture.line({ 0, 0 }, { 0, bottom }, 2, frame);
            picture.line({ PanelWidth, 0 }, { PanelWidth, bottom }, 2, frame);
            picture.line({ 0, PanelHeight }, { PanelWidth, PanelHeight }, 1, frame);
            known = { c, picture.texture() };
            return known.texture;
        }

        Colours themed(dx::UObject* player)
        {
            dx::UObject* theme = nullptr;
            const uint8_t* place = player ? player->propertyAddress(dx::Name("ThemeManager")) : nullptr;
            if (dx::UObject* manager = place ? *reinterpret_cast<dx::UObject* const*>(place) : nullptr) {
                dx::vm::Call current(manager, dx::Name("GetCurrentMenuColorTheme"));
                current.run();
                theme = *reinterpret_cast<dx::UObject**>(current.returnValue());
            }
            auto named = [&](const char* name) -> Tint {
                if (!theme) {
                    return { 0.5f, 0.5f, 0.5f };
                }
                dx::vm::Call colour(theme, dx::Name("GetColorFromName"));
                colour.n(dx::Name(name)).run();
                const auto* c = reinterpret_cast<const dx::Color*>(colour.returnValue());
                return { static_cast<float>(c->r) / 255.0f, static_cast<float>(c->g) / 255.0f, static_cast<float>(c->b) / 255.0f };
            };
            const Tint black;
            const Tint background = named("MenuColor_Background");
            const Tint face = named("MenuColor_ButtonFace");
            Colours c;
            c.back = mix(black, background, 0.12f);
            c.face = mix(black, background, 0.38f);
            c.edge = face;
            c.text = named("MenuColor_ListText");
            c.detail = mix(c.back, c.text, 0.62f);
            c.line = named("MenuColor_ButtonTextFocus");
            return c;
        }

        dx::Color solid(const Tint& tint)
        {
            auto byte = [](float part) { return static_cast<uint8_t>(std::lround(std::clamp(part, 0.0f, 1.0f) * 255.0f)); };
            return { byte(tint.r), byte(tint.g), byte(tint.b), 255 };
        }

        dx::UFont* font(const char* name)
        {
            return dx::cast<dx::UFont>(dx::objects::loadObject(std::string("DeusExUI.") + name, game::vrnames::cls("Engine.Font")));
        }

        void drawPage(dx::extension::UGC* gc, dx::UObject* player, Device device)
        {
            const Colours c = themed(player);
            gc->drawTile(drawn(device, c), gc->offsetX + PanelLeft, gc->offsetY + PanelTop, PanelWidth, PanelHeight + PanelRow, 0, 0, static_cast<float>(Picture::Wide), static_cast<float>(Picture::High),
                { 255, 255, 255, 255 }, dx::BlendStyle::Normal, true);

            const bool portuguese = dx::iequals(dx::config::system().get("Engine.Engine", "Language").value_or("int"), "ptb");
            dx::UFont* large = font("FontMenuHeaders");
            dx::UFont* small = font("FontMenuSmall");
            const float smallHeight = dx::textHeight(small);
            gc->setStyle(dx::extension::DSTY_Masked);
            dx::gc::bWordWrap(gc) = 0;
            dx::gc::bParseMetachars(gc) = 0;
            auto text = [&](dx::UFont* face, const Tint& colour, uint8_t align, float x, float y, float width, const char* words) {
                gc->setFonts(face, face);
                dx::gc::TextColor(gc) = solid(colour);
                dx::gc::HAlign(gc) = align;
                gc->drawText(PanelLeft + std::floor(x), PanelTop + std::floor(y), width, dx::textHeight(face) + 2, dx::deusex::utf8ToCp1252(words));
            };
            for (const Column& side : columns(device)) {
                const float width = (side.right ? PanelWidth - side.edge : side.edge) - TextGap - 4;
                const float left = side.right ? side.edge + TextGap : 4;
                const uint8_t align = side.right ? dx::extension::HALIGN_Left : dx::extension::HALIGN_Right;
                for (size_t i = 0; i < side.count; i++) {
                    const Label& label = side.labels[i];
                    const bool detailed = label.detail[0] != '\0';
                    const bool longer = label.more[0] != '\0';
                    const float top = side.middle(i) - smallHeight * (longer ? 1.5f : (detailed ? 1.0f : 0.5f));
                    text(small, c.text, align, left, top, width, portuguese ? label.textPt : label.text);
                    if (detailed && vrgraphics::twoHanded() && label.text == LeftHand[std::size(LeftHand) - 1].text && device == Motion) {
                        text(small, c.detail, align, left, top + smallHeight, width, portuguese ? "Na arma: firmar a mira" : "At the gun: steady aim");
                    } else if (detailed) {
                        text(small, c.detail, align, left, top + smallHeight, width, portuguese ? label.detailPt : label.detail);
                    }
                    if (longer) {
                        text(small, c.detail, align, left, top + 2 * smallHeight, width, portuguese ? label.morePt : label.more);
                    }
                }
            }
            // Movements instead of buttons stand in the middle, between the two controllers or below the one.
            struct Motions {
                bool shown;
                const char* text;
                const char* textPt;
                const char* detail;
                const char* detailPt;
            };
            const Motions motions[] = {
                { true, "Lean", "Inclinar-se", "Tilt or move your head", "Incline ou mova a cabeça" },
                { device == Motion && vrgraphics::eyeScope() && !vrgraphics::twoHanded(), "Scope", "Mira", "Raise it to eye level", "Leve à altura dos olhos" },
                { device == Motion && vrgraphics::eyeScope() && vrgraphics::twoHanded(), "Scope", "Mira", "Steady at eye level", "Firme à altura dos olhos" },
                { device == Motion && vrgraphics::twoHanded(), "Steady aim", "Firmar a mira", "Free hand in line with gun", "Mão livre alinhada à arma" },
            };
            const float block = 2 * smallHeight + 9;
            const auto count = static_cast<float>(std::count_if(std::begin(motions), std::end(motions), [](const Motions& motion) { return motion.shown; }));
            float top = (device == Motion ? 245.0f : 262.0f) - (count * block - 9) / 2;
            for (const Motions& motion : motions) {
                if (motion.shown) {
                    text(small, c.text, dx::extension::HALIGN_Center, HandWidth, top, PanelWidth - 2 * HandWidth, portuguese ? motion.textPt : motion.text);
                    text(small, c.detail, dx::extension::HALIGN_Center, HandWidth, top + smallHeight, PanelWidth - 2 * HandWidth, portuguese ? motion.detailPt : motion.detail);
                    top += block;
                }
            }
            auto letter = [&](const Placed& on, Point button, const char* which) {
                const Point place = on.at(button);
                text(large, c.text, dx::extension::HALIGN_Center, place.x - 10, place.y - dx::textHeight(large) / 2, 21, which);
            };
            if (device == Gamepad) {
                letter(PadPlaced, { 42, -24.5f }, "Y");
                letter(PadPlaced, { 53.5f, -13 }, "B");
                letter(PadPlaced, { 42, -1.5f }, "A");
                letter(PadPlaced, { 30.5f, -13 }, "X");
            } else {
                letter(LeftPlaced, { 16, 45 }, "Y");
                letter(LeftPlaced, { 6, 55 }, "X");
                letter(RightPlaced, { 16, 45 }, "B");
                letter(RightPlaced, { 6, 55 }, "A");
            }
        }

        dx::UFunction* drawClient = nullptr;

        // Every page's background comes through here. Only this page gets something on top.
        void onDrawClient(dx::UObject* object, dx::Frame& stack, void*)
        {
            auto* gc = static_cast<dx::extension::UGC*>(dx::vm::get<dx::UObject*>(stack));
            dx::vm::finish(stack);
            const uint32_t flags = drawClient->functionFlags;
            drawClient->functionFlags &= ~static_cast<uint32_t>(dx::FUNC_Native);
            dx::vm::Call(object, drawClient).obj(gc).run();
            drawClient->functionFlags = flags;

            auto* client = dx::cast<dx::extension::UWindow>(object);
            dx::extension::UWindow* page = client ? client->parent() : nullptr;
            if (!gc || !page || !pageClass || !page->isA(pageClass)) {
                return;
            }
            dx::UClass* row = game::vrnames::cls("DeusEx.MenuUIChoiceEnum");
            for (dx::extension::UWindow* child = client->firstChild(); child; child = child->nextSibling()) {
                if (!child->destroyed && child->isA(row)) {
                    drawPage(gc, client->playerPawn(), *reinterpret_cast<const int32_t*>(child->propertyAddress(dx::Name("currentValue"))) == Gamepad ? Gamepad : Motion);
                    return;
                }
            }
        }
    }

    void prepare(dx::UClass* page)
    {
        pageClass = page;
        dx::UObject* defaults = page->defaultObject;
        auto number = [&](const char* name) -> int32_t& { return *reinterpret_cast<int32_t*>(defaults->propertyAddress(dx::Name(name))); };
        // The page has room for nine rows. The picture covers the first eight.
        number("choiceStartY") += 8 * number("choiceVerticalGap");
        // There is nothing to cancel or to reset, so one button is enough.
        dx::UProperty* buttons = page->findProperty(dx::Name("actionButtons"));
        dx::UProperty* action = buttons && buttons->structType ? buttons->structType->findProperty(dx::Name("action")) : nullptr;
        for (int i = 0; action && i < buttons->arrayDim; i++) {
            constexpr uint8_t none = 0;
            constexpr uint8_t ok = 1;
            *(defaults->propertyAddress(dx::Name("actionButtons"), i) + action->offset) = i == 0 ? ok : none;
        }
        dx::UClass* client = game::vrnames::cls("DeusEx.MenuUIClientWindow");
        dx::UFunction* function = client ? client->findFunction(dx::Name("DrawWindow")) : nullptr;
        if (function && !drawClient) {
            drawClient = function;
            function->functionFlags |= dx::FUNC_Native;
            function->native = &onDrawClient;
        }
    }

    void openPage(dx::UClass* page)
    {
        dx::UObject* root = dx::extension::rootWindow();
        if (!page || !root || root->destroyed) {
            return;
        }
        // Lets a game controller move around on the page, as on the other ones.
        dx::UClass* moves = game::vrnames::cls("DXController.OptionsNavController");
        dx::vm::Call known(root, dx::Name("FindNavIndex"));
        dx::vm::Call add(root, dx::Name("RegisterNav"));
        if (moves && known.valid() && add.valid()) {
            known.obj(page).run();
            if (*reinterpret_cast<const int32_t*>(known.returnValue()) < 0) {
                add.obj(page).obj(moves).run();
            }
        }
        dx::vm::Call invoke(root, dx::Name("InvokeMenuScreen"));
        if (invoke.valid()) {
            invoke.obj(page).run();
        }
    }

    void open(dx::UClass* page, Device shown)
    {
        dx::config::system().set(dx::config::system().get("Engine.Engine", "ViewportManager").value_or("WinDrv.WindowsClient"), ShownKey, std::to_string(static_cast<int>(shown)));
        openPage(page);
    }

    void follow(Device used, bool pressed)
    {
        static Device before = Motion;
        static int hold = 0;
        if (used != before) {
            before = used;
            hold = 10;
        }
        if (hold <= 0) {
            return;
        }
        // The press that woke the controller may also be a click on the page's own switch. It should not count as one.
        hold = pressed ? 10 : hold - 1;
        dx::vm::Call top(dx::extension::rootWindow(), dx::Name("GetTopWindow"));
        if (!pageClass || !top.valid()) {
            return;
        }
        top.run();
        auto* page = dx::cast<dx::extension::UWindow>(*reinterpret_cast<dx::UObject**>(top.returnValue()));
        if (!page || page->destroyed || !page->isA(pageClass)) {
            return;
        }
        dx::UClass* row = game::vrnames::cls("DeusEx.MenuUIChoiceEnum");
        for (dx::extension::UWindow* client = page->firstChild(); client; client = client->nextSibling()) {
            for (dx::extension::UWindow* child = client->firstChild(); child; child = child->nextSibling()) {
                if (!child->destroyed && child->isA(row) && *reinterpret_cast<const int32_t*>(child->propertyAddress(dx::Name("currentValue"))) != used) {
                    dx::vm::Call(child, dx::Name("SetValue")).i(used).run();
                }
            }
        }
    }
}
