#include "game/vr_tracker.h"
#include "game/vr_names.h"

#include "core/objects.h"
#include "engine/resources.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <string_view>

namespace game::vrtracker {
    namespace {
        constexpr float RayStrength = 0.13f;
        constexpr float NumberStrength = 0.36f;

        dx::Vector outwards(float angle)
        {
            return { std::cos(angle), std::sin(angle), 0 };
        }

        float turnBetween(float from, float to)
        {
            return std::remainder(to - from, 2.0f * dx::Pi);
        }

        // A soft line that is brightest in its middle and never thinner than a pixel.
        void addLine(std::vector<dx::GlowPoint>& out, const dx::Vector& from, const dx::Vector& to, const dx::Vector& eye, float half, float pixel,
            const dx::Vector& fromColour, const dx::Vector& toColour)
        {
            auto sideAt = [&](const dx::Vector& place) {
                const dx::Vector toEye = eye - place;
                const dx::Vector across = (to - from).cross(toEye);
                const float size = across.size();
                return size > 0.001f ? across * (std::max(half, toEye.size() * pixel * 1.25f) / size) : dx::Vector {};
            };
            const dx::Vector a = sideAt(from);
            const dx::Vector b = sideAt(to);
            for (const float edge : { -1.0f, 1.0f }) {
                out.push_back({ from, fromColour });
                out.push_back({ from + a * edge, {} });
                out.push_back({ to + b * edge, {} });
                out.push_back({ from, fromColour });
                out.push_back({ to + b * edge, {} });
                out.push_back({ to, toColour });
            }
        }

        void addDot(std::vector<dx::GlowPoint>& out, const dx::Vector& place, const dx::Vector& eye, float size, const dx::Vector& colour)
        {
            const dx::Vector toEye = (eye - place).normal();
            const dx::Vector up = std::abs(toEye.z) < 0.9f ? dx::Vector { 0, 0, 1 } : dx::Vector { 1, 0, 0 };
            const dx::Vector right = up.cross(toEye).normal();
            const dx::Vector above = toEye.cross(right);
            constexpr int corners = 12;
            auto rim = [&](int i) {
                const float around = 2.0f * dx::Pi * static_cast<float>(i) / static_cast<float>(corners);
                return place + (right * std::cos(around) + above * std::sin(around)) * size;
            };
            for (int i = 0; i < corners; i++) {
                out.push_back({ place, colour });
                out.push_back({ rim(i), {} });
                out.push_back({ rim(i + 1), {} });
            }
        }

        dx::UFont* font(const char* name);

        // A letter of the game's own font as bars of light, in the font's pixels from the bottom left.
        struct Letter {
            struct Bar {
                float left, bottom, right, top;
            };
            std::vector<Bar> bars;
            float width = 0;
        };

        const Letter& letterOf(char which)
        {
            static std::map<char, Letter> known;
            const auto [it, first] = known.try_emplace(which);
            Letter& letter = it->second;
            dx::UFont* face = first ? font("FontMenuHeaders") : nullptr;
            dx::UTexture* texture = nullptr;
            const dx::FontCharacter* glyph = face ? face->glyph(static_cast<uint8_t>(which), &texture) : nullptr;
            if (!glyph || !texture) {
                return letter;
            }
            letter.width = static_cast<float>(glyph->width);
            const std::vector<uint8_t> pixels = texture->rgba(0);
            const auto wide = static_cast<int32_t>(texture->width());
            auto lit = [&](int32_t x, int32_t y) {
                const auto at = static_cast<size_t>((glyph->v + y) * wide + glyph->u + x) * 4;
                return x < glyph->width && at + 3 < pixels.size() && pixels[at + 3] > 127 && pixels[at] > 127;
            };
            for (int32_t y = 0; y < glyph->height; y++) {
                for (int32_t x = 0; x < glyph->width; x++) {
                    const int32_t start = x;
                    while (lit(x, y)) {
                        x++;
                    }
                    if (x > start) {
                        letter.bars.push_back({ static_cast<float>(start), static_cast<float>(glyph->height - y - 1), static_cast<float>(x), static_cast<float>(glyph->height - y) });
                    }
                }
            }
            return letter;
        }

        // Starts just right of a place on the ray, so the line does not cross it.
        void addNumber(std::vector<dx::GlowPoint>& out, const std::string& text, const dx::Vector& place, const dx::Vector& head, float unit, const dx::Vector& colour)
        {
            const dx::Vector toHead = (head - place).normal();
            // Right as the player sees it. The world is left handed: x forward, y right, z up.
            const dx::Vector right = dx::Vector { 0, 0, 1 }.cross(dx::Vector {} - toHead).normal();
            const dx::Vector up = (dx::Vector {} - toHead).cross(right);
            float along = 3;
            for (const char which : text) {
                const Letter& letter = letterOf(which);
                for (const Letter::Bar& bar : letter.bars) {
                    auto at = [&](float x, float y) { return place + right * ((along + x) * unit) + up * (y * unit); };
                    const dx::Vector a = at(bar.left, bar.bottom);
                    const dx::Vector b = at(bar.right, bar.bottom);
                    const dx::Vector c = at(bar.right, bar.top);
                    const dx::Vector d = at(bar.left, bar.top);
                    for (const dx::Vector& corner : { a, b, c, a, c, d }) {
                        out.push_back({ corner, colour });
                    }
                }
                along += letter.width;
            }
        }

        // Draws the game's own art and fonts at twice their size, as its screens do in the headset.
        class Doubled final : public dx::Canvas2D {
        public:
            explicit Doubled(dx::Canvas2D& canvas)
                : target(canvas)
            {
            }
            float width() const override { return target.width() / 2; }
            float height() const override { return target.height() / 2; }
            void setClip(float x, float y, float w, float h) override { target.setClip(x * 2, y * 2, w * 2, h * 2); }
            void clearClip() override { target.clearClip(); }
            void drawTile(dx::UTexture* texture, float x, float y, float w, float h, float u, float v, float ul, float vl, dx::LinearColor color, dx::BlendStyle style,
                bool smooth) override
            {
                target.drawTile(texture, x * 2, y * 2, w * 2, h * 2, u, v, ul, vl, color, style, smooth);
            }
            void drawRect(float x, float y, float w, float h, dx::LinearColor color, dx::BlendStyle style) override
            {
                target.drawRect(x * 2, y * 2, w * 2, h * 2, color, style);
            }
            void drawLine(float x1, float y1, float x2, float y2, dx::LinearColor color) override { target.drawLine(x1 * 2, y1 * 2, x2 * 2, y2 * 2, color); }

        private:
            dx::Canvas2D& target;
        };

        dx::UTexture* art(const std::string& name)
        {
            return dx::cast<dx::UTexture>(dx::objects::loadObject("DeusExUI.UserInterface." + name, game::vrnames::cls("Engine.Texture")));
        }

        dx::UFont* font(const char* name)
        {
            return dx::cast<dx::UFont>(dx::objects::loadObject(std::string("DeusExUI.") + name, game::vrnames::cls("Engine.Font")));
        }

        // Part of a picture that the game keeps in three columns and two rows of 256.
        void drawPart(dx::Canvas2D& canvas, const std::string& name, float u, float v, float ul, float vl, float x, float y, float w, float h, dx::LinearColor colour, dx::BlendStyle style)
        {
            constexpr float tile = 256;
            for (float top = v; top < v + vl;) {
                const float row = std::floor(top / tile);
                const float bottom = std::min(v + vl, (row + 1) * tile);
                for (float left = u; left < u + ul;) {
                    const float column = std::floor(left / tile);
                    const float right = std::min(u + ul, (column + 1) * tile);
                    if (dx::UTexture* texture = art(name + std::to_string(static_cast<int>(row * 3 + column) + 1))) {
                        canvas.drawTile(texture, x + (left - u) * w / ul, y + (top - v) * h / vl, (right - left) * w / ul, (bottom - top) * h / vl, left - column * tile,
                            top - row * tile, right - left, bottom - top, colour, style, false);
                    }
                    left = right;
                }
                top = bottom;
            }
        }

        struct Frame {
            float u, v, w, h;
            float left, top, right, bottom;
        };

        // Keeps the corners of a frame and stretches what is between them.
        void drawFrame(dx::Canvas2D& canvas, const std::string& name, const Frame& f, float x, float y, float w, float h, dx::LinearColor colour, dx::BlendStyle style)
        {
            const std::array<std::array<float, 4>, 3> columns { { { f.u, f.left, x, f.left }, { f.u + f.left, f.w - f.left - f.right, x + f.left, w - f.left - f.right },
                { f.u + f.w - f.right, f.right, x + w - f.right, f.right } } };
            const std::array<std::array<float, 4>, 3> rows { { { f.v, f.top, y, f.top }, { f.v + f.top, f.h - f.top - f.bottom, y + f.top, h - f.top - f.bottom },
                { f.v + f.h - f.bottom, f.bottom, y + h - f.bottom, f.bottom } } };
            for (const auto& row : rows) {
                for (const auto& column : columns) {
                    drawPart(canvas, name, column[0], row[0], column[1], row[1], column[2], row[2], column[3], row[3], colour, style);
                }
            }
        }
    }

    void placeRays(std::vector<Ray>& rays, const std::vector<Ray>& old, const dx::Vector& body, float metre)
    {
        for (Ray& ray : rays) {
            const dx::Vector way = ray.end - body;
            const float flat = way.size2D();
            const auto before = std::find_if(old.begin(), old.end(), [&](const Ray& other) { return other.target == ray.target; });
            // Straight up or down, a small step would send the start around the circle.
            const bool steep = flat < std::abs(way.z) * 0.15f || flat < 0.3f * metre;
            ray.angle = steep && before != old.end() ? before->angle : std::atan2(way.y, way.x);
            ray.distance = way.size() / metre;
        }
        // Keeps the numbers of neighbours apart.
        constexpr float apart = 14.0f * dx::Pi / 180.0f;
        std::vector<size_t> order(rays.size());
        std::iota(order.begin(), order.end(), size_t { 0 });
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return rays[a].angle < rays[b].angle; });
        for (int round = 0; round < 8; round++) {
            for (size_t i = 0; i < order.size() && order.size() > 1; i++) {
                Ray& one = rays[order[i]];
                Ray& next = rays[order[(i + 1) % order.size()]];
                const float missing = apart - std::abs(turnBetween(one.angle, next.angle));
                if (missing > 0.0f) {
                    one.angle -= missing / 2;
                    next.angle += missing / 2;
                }
            }
        }
        for (Ray& ray : rays) {
            ray.start = body + outwards(ray.angle) * metre;
        }
    }

    void addRay(std::vector<dx::GlowPoint>& out, const Ray& ray, const dx::Vector& eye, const dx::Vector& head, float pixel, float metre)
    {
        const dx::Vector faint = ray.colour * RayStrength;
        const dx::Vector clear = ray.colour * NumberStrength;
        const dx::Vector along = ray.end - ray.start;
        const float length = along.size();
        addDot(out, ray.start, eye, 0.012f * metre, clear);
        constexpr int steps = 16;
        for (int i = 0; i < steps; i++) {
            // Shorter pieces near the player, where the width changes fastest.
            const float a = static_cast<float>(i) / static_cast<float>(steps);
            const float b = static_cast<float>(i + 1) / static_cast<float>(steps);
            addLine(out, ray.start + along * (a * a), ray.start + along * (b * b), eye, 0.004f * metre, pixel, faint, faint);
        }
        addDot(out, ray.end, eye, std::max(0.05f * metre, (ray.end - eye).size() * pixel * 5.0f), clear);
        const dx::Vector label = ray.start + along * (std::min(0.5f * metre, length * 0.5f) / length);
        addNumber(out, std::to_string(static_cast<int>(std::lround(ray.distance))) + " m", label, head, 0.0065f * metre, clear);
    }

    namespace {
        constexpr float PageLeft = 20;
        constexpr float PageRight = PageWidth - 20;
        constexpr float ChoicesLeft = 58;
        constexpr float ChoicesTop = 56;
        constexpr float ChoiceHeight = 19;
        constexpr std::array<const char*, 4> ChoiceNames { "Off", "Nearest", "Nearest 3", "Tracked" };
        constexpr std::array<float, 4> ChoiceWidths { 38, 62, 72, 62 };
        constexpr float GroupsTop = 88;
        constexpr float GroupStep = 22;
        constexpr float BoxWidth = 20;
        constexpr float EntryStep = 21;

        float listTop(const Page& page)
        {
            return GroupsTop + GroupStep * static_cast<float>(page.groups.size()) + 16;
        }

        float entryTop(const Page& page, size_t index)
        {
            return listTop(page) + 20 + EntryStep * static_cast<float>(index);
        }

        constexpr float BarLeft = PageRight - 4;
        constexpr float BarWidth = 8;
        constexpr float BarHeight = EntryStep * PageEntries - 2;

        bool scrolls(const Page& page)
        {
            return page.count > PageEntries;
        }

        // The right edge of the entries, which leave room for the bar.
        float entryRight(const Page& page)
        {
            return scrolls(page) ? BarLeft - 8 : PageRight;
        }

        float handleHeight(const Page& page)
        {
            return std::max(16.0f, std::round(BarHeight * static_cast<float>(PageEntries) / static_cast<float>(page.count)));
        }
    }

    int firstAt(const Page& page, float y)
    {
        const float handle = handleHeight(page);
        const float part = (y - (entryTop(page, 0) - 3) - handle / 2) / (BarHeight - handle);
        return static_cast<int>(std::lround(std::clamp(part, 0.0f, 1.0f) * static_cast<float>(page.count - PageEntries)));
    }

    Spot spotAt(const Page& page, float x, float y)
    {
        float left = ChoicesLeft;
        for (size_t i = 0; i < ChoiceNames.size(); i++) {
            if (x >= left && x < left + ChoiceWidths[i] && y >= ChoicesTop && y < ChoicesTop + ChoiceHeight) {
                return { Spot::Choice, static_cast<int>(i) };
            }
            left += ChoiceWidths[i] + 3;
        }
        // Wider than it looks, as it is hard to hit from a distance.
        if (scrolls(page) && x >= BarLeft - 5 && x < BarLeft + BarWidth + 8 && y >= entryTop(page, 0) - 3 && y < entryTop(page, 0) - 3 + BarHeight) {
            return { Spot::Bar, 0 };
        }
        if (x < PageLeft - 4 || x >= PageRight + 4) {
            return {};
        }
        for (size_t i = 0; i < page.groups.size(); i++) {
            const float top = GroupsTop + GroupStep * static_cast<float>(i) - 3;
            if (y >= top && y < top + GroupStep) {
                return { x < PageLeft + BoxWidth ? Spot::Box : Spot::Group, static_cast<int>(i) };
            }
        }
        for (size_t i = 0; i < page.entries.size(); i++) {
            const float top = entryTop(page, i) - 3;
            if (y >= top && y < top + EntryStep) {
                return { Spot::Entry, page.first + static_cast<int>(i) };
            }
        }
        return {};
    }

    void drawNotice(dx::Canvas2D& canvas, const std::string& words, float strength)
    {
        Doubled target(canvas);
        dx::UFont* face = font("FontMenuHeaders");
        const float wide = dx::textWidth(face, words, 0) + 24;
        const float x = std::floor((target.width() - wide) / 2);
        constexpr float y = 24;
        target.drawRect(x, y, wide, 24, { 0, 0, 0, 0.75f * strength }, dx::BlendStyle::Normal);
        // The game's fonts cannot fade, so they show while the box is nearly there.
        if (strength > 0.6f) {
            dx::drawText(target, face, words, x + 12, y + 6, { 1, 1, 1, 1 }, dx::BlendStyle::Masked, 0);
        }
    }

    void drawPage(dx::Canvas2D& canvas, const Page& page, const Colours& colours, const Pointer& pointer)
    {
        Doubled target(canvas);
        dx::UFont* bold = font("FontMenuHeaders");
        dx::UFont* small = font("FontMenuSmall");
        const Spot under = pointer.shown ? spotAt(page, pointer.x, pointer.y) : Spot {};
        auto text = [&](dx::UFont* face, const std::string& words, float x, float y, const dx::LinearColor& colour) {
            dx::drawText(target, face, words, x, y, colour, dx::BlendStyle::Masked, 0);
        };
        auto textRight = [&](dx::UFont* face, const std::string& words, float x, float y, const dx::LinearColor& colour) {
            text(face, words, x - dx::textWidth(face, words, 0), y, colour);
        };
        auto textCut = [&](dx::UFont* face, std::string words, float x, float y, float room, const dx::LinearColor& colour) {
            if (dx::textWidth(face, words, 0) > room) {
                while (!words.empty() && dx::textWidth(face, words + "...", 0) > room) {
                    words.pop_back();
                }
                words += "...";
            }
            text(face, words, x, y, colour);
        };
        auto outline = [&](float x, float y, float w, float h, const dx::LinearColor& colour) {
            target.drawRect(x, y, w, 1, colour, dx::BlendStyle::Normal);
            target.drawRect(x, y + h - 1, w, 1, colour, dx::BlendStyle::Normal);
            target.drawRect(x, y, 1, h, colour, dx::BlendStyle::Normal);
            target.drawRect(x + w - 1, y, 1, h, colour, dx::BlendStyle::Normal);
        };
        constexpr float width = PageWidth;
        constexpr float height = PageHeight;
        // The upper half of the goals screen, made narrower and taller.
        drawFrame(target, "GoalsBackground_", { 0, 0, 603, 196, 126, 24, 20, 20 }, 3, 2, width - 6, height - 4, colours.background,
            colours.seeThrough ? dx::BlendStyle::Translucent : dx::BlendStyle::Masked);
        drawFrame(target, "GoalsBorder_", { 13, 8, 608, 200, 10, 10, 10, 10 }, 1, 0, width - 2, height, colours.border, dx::BlendStyle::Masked);

        text(bold, "Tracker", 13, 6, colours.title);
        const float summary = dx::textWidth(small, page.summary, 0);
        textCut(bold, page.place, PageLeft, 32, PageRight - PageLeft - summary - 8, colours.header);
        textRight(small, page.summary, PageRight, 34, colours.text);

        text(small, "Rays", PageLeft, ChoicesTop + 4, colours.text);
        float x = ChoicesLeft;
        for (size_t i = 0; i < ChoiceNames.size(); i++) {
            const bool chosen = static_cast<int>(i) == page.choice;
            const bool lit = chosen || under == Spot { Spot::Choice, static_cast<int>(i) };
            if (chosen) {
                target.drawRect(x, ChoicesTop, ChoiceWidths[i], ChoiceHeight, colours.face, dx::BlendStyle::Normal);
            }
            outline(x, ChoicesTop, ChoiceWidths[i], ChoiceHeight, lit ? colours.focus : colours.border);
            text(small, ChoiceNames[i], x + (ChoiceWidths[i] - dx::textWidth(small, ChoiceNames[i], 0)) / 2, ChoicesTop + 4, lit ? colours.focus : colours.text);
            x += ChoiceWidths[i] + 3;
        }

        for (size_t i = 0; i < page.groups.size(); i++) {
            const Group& group = page.groups[i];
            const float y = GroupsTop + GroupStep * static_cast<float>(i);
            const bool boxLit = under == Spot { Spot::Box, static_cast<int>(i) };
            const bool lit = static_cast<int>(i) == page.shown || under == Spot { Spot::Group, static_cast<int>(i) };
            if (static_cast<int>(i) == page.shown) {
                target.drawRect(PageLeft + BoxWidth - 2, y - 2, PageRight - PageLeft - BoxWidth + 6, 20, colours.face, dx::BlendStyle::Normal);
            }
            if (dx::UTexture* box = art(group.rays ? "PersonaCheckBox_On" : "PersonaCheckBox_Off")) {
                target.drawTile(box, PageLeft, y + 1, 16, 16, 0, 0, 16, 16, boxLit ? colours.focus : colours.text, dx::BlendStyle::Masked, false);
            }
            text(bold, group.name, PageLeft + BoxWidth + 2, y + 2, lit ? colours.focus : colours.text);
            textRight(bold, group.total < 0 ? std::to_string(group.found) + " nearby" : std::to_string(group.found) + " / " + std::to_string(group.total), PageRight, y + 2, lit || group.found < group.total ? colours.focus : colours.text);
        }

        if (!page.groups.empty()) {
            const float top = listTop(page);
            target.drawRect(PageLeft, top - 10, PageRight - PageLeft, 1, colours.border, dx::BlendStyle::Normal);
            text(bold, page.listed, PageLeft, top, colours.header);
            textRight(small, page.elsewhere, PageRight, top + 2, colours.text);
        }
        const float edge = entryRight(page);
        for (size_t i = 0; i < page.entries.size(); i++) {
            const Entry& entry = page.entries[i];
            const float y = entryTop(page, i);
            const bool lit = entry.tracked || (under == Spot { Spot::Entry, page.first + static_cast<int>(i) } && !entry.distance.empty());
            const dx::LinearColor& colour = lit ? colours.focus : colours.text;
            if (entry.tracked) {
                target.drawRect(PageLeft - 4, y - 3, edge - PageLeft + 8, 20, colours.face, dx::BlendStyle::Normal);
                outline(PageLeft - 4, y - 3, edge - PageLeft + 8, 20, colours.focus);
            }
            const float worth = entry.worth.empty() ? 0 : dx::textWidth(small, entry.worth, 0) + 8;
            textCut(small, entry.name, PageLeft + 2, y, edge - PageLeft - 56 - worth, colour);
            textRight(small, entry.worth, edge - 52, y, colour);
            textRight(small, entry.distance, edge - 2, y, colour);
        }
        if (scrolls(page)) {
            const float top = entryTop(page, 0) - 3;
            const float handle = handleHeight(page);
            const float down = (BarHeight - handle) * static_cast<float>(page.first) / static_cast<float>(page.count - PageEntries);
            const bool lit = under.kind == Spot::Bar;
            outline(BarLeft, top, BarWidth, BarHeight, lit ? colours.focus : colours.border);
            target.drawRect(BarLeft + 2, std::round(top + down) + 2, BarWidth - 4, handle - 4, lit ? colours.focus : colours.text, dx::BlendStyle::Normal);
        }

        if (pointer.shown) {
            if (dx::UTexture* cursor = art("DeusExCursor1")) {
                const float w = static_cast<float>(cursor->width());
                const float h = static_cast<float>(cursor->height());
                // The tip of the arrow is in the middle of the picture.
                target.drawTile(cursor, pointer.x - w / 2, pointer.y - h / 2, w, h, 0, 0, w, h, { 1, 1, 1, 1 }, dx::BlendStyle::Masked, false);
            }
        }
    }
}
