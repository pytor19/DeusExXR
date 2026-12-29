#include "game/vr_tracker.h"

#include "core/objects.h"
#include "engine/resources.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <string_view>

namespace game::vrtracker {
    namespace {
        constexpr dx::Vector RayColour { 0.13f, 0.13f, 0.14f };
        constexpr dx::Vector NumberColour { 0.36f, 0.36f, 0.38f };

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

        // Strokes on a grid of 4 by 6, as pairs of corners "xyxy" from the bottom left.
        std::string_view strokes(char letter)
        {
            switch (letter) {
            case '0': return "0040404646060600";
            case '1': return "20260526";
            case '2': return "0646464343030300" "0040";
            case '3': return "0646464040000343";
            case '4': return "060303434640";
            case '5': return "4606060303434340" "4000";
            case '6': return "4606060000404043" "4303";
            case '7': return "06464610";
            case '8': return "0040404646060600" "0343";
            case '9': return "4303030606464640" "4000";
            case 'm': return "00040444202444" "40";
            default: return {};
            }
        }

        // Starts just right of a place on the ray, so the line does not cross it.
        void addNumber(std::vector<dx::GlowPoint>& out, const std::string& text, const dx::Vector& place, const dx::Vector& eye, const dx::Vector& head,
            float height, float pixel)
        {
            const dx::Vector toHead = (head - place).normal();
            // Right as the player sees it. The world is left handed: x forward, y right, z up.
            const dx::Vector right = dx::Vector { 0, 0, 1 }.cross(dx::Vector {} - toHead).normal();
            const dx::Vector up = (dx::Vector {} - toHead).cross(right);
            const float unit = height / 6.0f;
            const float step = unit * 5.6f;
            for (size_t i = 0; i < text.size(); i++) {
                const std::string_view lines = strokes(text[i]);
                const dx::Vector corner = place + right * (unit * 3 + step * static_cast<float>(i));
                auto at = [&](size_t place) {
                    return corner + right * (static_cast<float>(lines[place] - '0') * unit) + up * (static_cast<float>(lines[place + 1] - '0') * unit);
                };
                for (size_t k = 0; k + 3 < lines.size(); k += 4) {
                    addLine(out, at(k), at(k + 2), eye, unit * 0.55f, pixel, NumberColour, NumberColour);
                }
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
            return dx::cast<dx::UTexture>(dx::objects::loadObject("DeusExUI.UserInterface." + name, dx::objects::findClass("Engine.Texture")));
        }

        dx::UFont* font(const char* name)
        {
            return dx::cast<dx::UFont>(dx::objects::loadObject(std::string("DeusExUI.") + name, dx::objects::findClass("Engine.Font")));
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
            ray.near = ray.distance < 1.0f;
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
        if (ray.near) {
            addDot(out, ray.end, eye, 0.06f * metre, NumberColour);
            return;
        }
        const dx::Vector along = ray.end - ray.start;
        const float length = along.size();
        addDot(out, ray.start, eye, 0.012f * metre, NumberColour);
        constexpr int steps = 16;
        for (int i = 0; i < steps; i++) {
            // Shorter pieces near the player, where the width changes fastest.
            const float a = static_cast<float>(i) / static_cast<float>(steps);
            const float b = static_cast<float>(i + 1) / static_cast<float>(steps);
            addLine(out, ray.start + along * (a * a), ray.start + along * (b * b), eye, 0.004f * metre, pixel, RayColour, RayColour);
        }
        addDot(out, ray.end, eye, std::max(0.05f * metre, (ray.end - eye).size() * pixel * 5.0f), NumberColour);
        const dx::Vector label = ray.start + along * (std::min(0.5f * metre, length * 0.5f) / length);
        addNumber(out, std::to_string(static_cast<int>(std::lround(ray.distance))) + " m", label, eye, head, 0.05f * metre, pixel);
    }

    void drawPage(dx::Canvas2D& canvas, const Page& page, const Colours& colours)
    {
        Doubled target(canvas);
        dx::UFont* bold = font("FontMenuHeaders");
        dx::UFont* small = font("FontMenuSmall");
        auto text = [&](dx::UFont* face, const std::string& words, float x, float y, const dx::LinearColor& colour) {
            dx::drawText(target, face, words, x, y, colour, dx::BlendStyle::Masked, 0);
        };
        auto textRight = [&](dx::UFont* face, const std::string& words, float x, float y, const dx::LinearColor& colour) {
            text(face, words, x - dx::textWidth(face, words, 0), y, colour);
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

        constexpr float left = 20;
        constexpr float right = width - 20;
        text(bold, "Tracker", 13, 6, colours.title);
        text(bold, page.place, left, 32, colours.header);
        textRight(small, page.summary, right, 34, colours.text);

        float y = 56;
        text(small, "Rays", left, y + 4, colours.text);
        constexpr std::array<const char*, 4> choices { "Off", "Nearest", "Nearest 3", "Tracked" };
        constexpr std::array<float, 4> widths { 38, 62, 72, 62 };
        float x = 58;
        for (size_t i = 0; i < choices.size(); i++) {
            const bool chosen = static_cast<int>(i) == page.choice;
            if (chosen) {
                target.drawRect(x, y, widths[i], 19, colours.face, dx::BlendStyle::Normal);
            }
            outline(x, y, widths[i], 19, chosen ? colours.focus : colours.border);
            text(small, choices[i], x + (widths[i] - dx::textWidth(small, choices[i], 0)) / 2, y + 4, chosen ? colours.focus : colours.text);
            x += widths[i] + 3;
        }

        y = 88;
        for (const Group& group : page.groups) {
            if (dx::UTexture* box = art(group.rays ? "PersonaCheckBox_On" : "PersonaCheckBox_Off")) {
                target.drawTile(box, left, y + 1, 16, 16, 0, 0, 16, 16, colours.text, dx::BlendStyle::Masked, false);
            }
            text(bold, group.name, left + 20, y + 2, colours.text);
            textRight(bold, std::to_string(group.found) + " / " + std::to_string(group.total), right, y + 2, group.found == group.total ? colours.text : colours.focus);
            y += 24;
        }

        y += 6;
        target.drawRect(left, y, right - left, 1, colours.border, dx::BlendStyle::Normal);
        y += 10;
        text(bold, page.listed, left, y, colours.header);
        y += 20;
        for (const Entry& entry : page.entries) {
            const dx::LinearColor& colour = entry.tracked ? colours.focus : colours.text;
            if (entry.tracked) {
                target.drawRect(left - 4, y - 3, right - left + 8, 20, colours.face, dx::BlendStyle::Normal);
                outline(left - 4, y - 3, right - left + 8, 20, colours.focus);
            }
            text(small, entry.name, left + 2, y, colour);
            textRight(small, entry.worth, right - 52, y, colour);
            textRight(small, entry.distance, right - 2, y, colour);
            y += 21;
        }
    }

    Page samplePage()
    {
        Page page;
        page.place = "Liberty Island";
        page.summary = "915 of 1390 points";
        page.choice = 2;
        page.groups = { { "Experience", 3, 7, true }, { "Upgrades", 1, 3, true }, { "Data cubes", 4, 6, false }, { "Nanokeys", 1, 1, false } };
        page.listed = "Experience";
        page.entries = { { "Exploration", "50 points", "24 m", false }, { "Exploration", "25 points", "61 m", true }, { "Exploration", "250 points", "118 m", false },
            { "Progress", "115 points", "142 m", false } };
        return page;
    }
}
