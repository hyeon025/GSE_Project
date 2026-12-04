#pragma once

#include <algorithm>
#include <array>
#include <string>
#include "Renderer.h"

namespace PixelUi
{
    enum class Tone
    {
        Green,
        Blue,
        Gold,
        Red
    };

    inline Color Paper() { return Color(.076f, .137f, .181f, .96f); }
    inline Color Inset() { return Color(.056f, .099f, .135f, .96f); }
    inline Color Edge() { return Color(.40f, .57f, .65f); }
    inline Color Ink() { return Color(.93f, .93f, .88f); }
    inline Color Muted() { return Color(.68f, .78f, .82f); }
    inline Color Accent() { return Color(.38f, .80f, .92f); }
    inline Color Gold() { return Color(.89f, .80f, .57f); }
    inline Color Health() { return Color(.92f, .37f, .37f); }
    inline Color Stamina() { return Color(.35f, .77f, .91f); }
    inline Color Positive() { return Color(.57f, .82f, .68f); }
    inline Color Shade() { return Color(.026f, .056f, .084f, .56f); }

    inline float ButtonLabelX(float x, float width, const std::wstring& label, int size)
    {
        float labelWidth = 0;
        for (wchar_t letter : label)
        {
            labelWidth += (letter == L' ' ? .35f : letter < 128 ? .58f : 1.f) * size;
        }
        return x + std::max(8.f, (width - labelWidth) * .5f);
    }

    inline void Panel(Renderer& renderer, float scale, float x, float y, float w, float h,
                      Color fill = Paper(), Color edge = Edge(), float cut = 8)
    {
        if (w <= 0 || h <= 0) return;
        cut = std::min(cut, std::min(w, h) * .35f);
        struct Point { float x, y; };
        const std::array<Point, 8> corners = {{
            {x + cut, y}, {x + w - cut, y}, {x + w, y + cut}, {x + w, y + h - cut},
            {x + w - cut, y + h}, {x + cut, y + h}, {x, y + h - cut}, {x, y + cut}
        }};
        const auto& origin = corners.front();
        for (size_t i = 1; i + 1 < corners.size(); ++i)
        {
            const auto a = corners[i], b = corners[i + 1];
            renderer.Triangle(origin.x * scale, origin.y * scale, a.x * scale, a.y * scale,
                              b.x * scale, b.y * scale, fill, fill, fill);
        }
        for (size_t i = 0; i < corners.size(); ++i)
        {
            const auto a = corners[i], b = corners[(i + 1) % corners.size()];
            renderer.Line(a.x * scale, a.y * scale, b.x * scale, b.y * scale, 1.25f * scale, edge);
        }
    }

    inline Color Button(Renderer& renderer, float scale, float x, float y, float w, float h,
                        Tone tone, bool hover, bool enabled = true)
    {
        Color face = Paper(), edge = Edge(), label = Ink();
        if (!enabled)
        {
            face = Color(.10f, .15f, .18f, .90f);
            edge = Color(.31f, .41f, .46f);
            label = Color(.56f, .64f, .66f);
        }
        else
        {
            if (tone == Tone::Blue) face = Color(.10f, .19f, .27f, .96f);
            if (tone == Tone::Green) edge = Color(.42f, .67f, .70f);
            if (tone == Tone::Red) edge = Color(.72f, .42f, .44f);
            if (hover)
            {
                face = Color(.16f, .27f, .34f);
                edge = Accent();
            }
        }
        Panel(renderer, scale, x, y, w, h, face, edge, 6);
        return label;
    }

    inline void Keycap(Renderer& renderer, float scale, float x, float y, float w, float h,
                       const std::wstring& key, bool selected = false)
    {
        Panel(renderer, scale, x, y, w, h, Inset(), selected ? Accent() : Edge(), 3);
        const float textX = x + (w - key.size() * 7.f) * .5f;
        renderer.Text(textX * scale, (y + (h - 13) * .5f - 1) * scale, key,
                      selected ? Accent() : Ink(), std::max(8, (int)(12 * scale)));
    }

    template <class Box>
    void Meter(Box box, float x, float y, float w, float h, float fraction, Color fill)
    {
        box(x, y, w, h, Inset());
        const float amount = (w - 2) * std::max(0.f, std::min(1.f, fraction));
        if (amount <= 0) return;
        box(x + 1, y + 1, amount, h - 2, fill);
        box(x + 1, y + 1, amount, 1, Color(1, 1, 1, .17f));
    }
}
