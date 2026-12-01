#pragma once

#include <algorithm>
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

    inline Color Paper() { return Color(.80f, .75f, .67f, .82f); }
    inline Color Ink() { return Color(.19f, .13f, .09f); }
    inline Color Muted() { return Color(.32f, .24f, .17f); }
    inline Color Accent() { return Color(.39f, .21f, .075f); }
    inline Color Shade() { return Color(.09f, .065f, .05f, .48f); }

    inline float ButtonLabelX(float x, float width, const std::wstring& label, int size)
    {
        float labelWidth = 0;
        for (wchar_t letter : label)
        {
            labelWidth += (letter == L' ' ? .35f : letter < 128 ? .58f : 1.f) * size;
        }
        return x + std::max(8.f, (width - labelWidth) * .5f);
    }

    template <class Box>
    void Frame(const Box& box, float x, float y, float w, float h, float thickness, Color edge, Color highlight)
    {
        box(x, y, w, thickness, highlight);
        box(x, y + h - thickness, w, thickness, edge);
        box(x, y + thickness, thickness, h - 2 * thickness, edge);
        box(x + w - thickness, y + thickness, thickness, h - 2 * thickness, edge);
    }

    template <class Box>
    void Panel(Box box, float x, float y, float w, float h, Color fill = Paper())
    {
        box(x + 3, y + h, w, 3, Color(.12f, .085f, .065f, .28f));
        Frame(box, x, y, w, h, 2, Color(.31f, .26f, .21f, .78f), Color(.76f, .69f, .58f, .70f));
        box(x + 2, y + 2, w - 4, h - 4, fill);
        box(x + 2, y + 2, 4, 4, Color(.74f, .63f, .47f, .58f));
        box(x + w - 6, y + h - 6, 4, 4, Color(.56f, .46f, .36f, .58f));
    }

    template <class Box>
    Color Button(Box box, float x, float y, float w, float h, Tone tone, bool hover, bool enabled = true)
    {
        Color face(.70f, .60f, .47f);
        Color edge(.80f, .72f, .60f, .72f);
        Color label = Ink();
        switch (tone)
        {
            case Tone::Green:
                face = Color(.30f, .39f, .32f);
                edge = Color(.53f, .61f, .54f, .72f);
                label = Color(1.f, .98f, .85f);
                break;
            case Tone::Blue:
                face = Color(.30f, .37f, .45f);
                edge = Color(.52f, .59f, .67f, .72f);
                label = Color(1.f, .98f, .85f);
                break;
            case Tone::Gold:
                face = Color(.75f, .66f, .51f);
                break;
            case Tone::Red:
                face = Color(.44f, .31f, .29f);
                edge = Color(.65f, .52f, .48f, .72f);
                label = Color(1.f, .96f, .84f);
                break;
        }
        if (!enabled)
        {
            face = Color(.65f, .60f, .53f);
            edge = Color(.71f, .66f, .59f, .60f);
            label = Ink();
        }
        else if (hover)
        {
            face.r += .045f;
            face.g += .045f;
            face.b += .045f;
        }

        face.a = enabled && hover ? .92f : .86f;
        box(x + 2, y + h, w, 2, Color(.14f, .10f, .07f, .28f));
        Frame(box, x, y, w, h, 2, Color(.25f, .21f, .17f, .78f), edge);
        box(x + 2, y + 2, w - 4, h - 4, face);
        return label;
    }

    template <class Box>
    void Meter(Box box, float x, float y, float w, float h, float fraction, Color fill)
    {
        const Color edge(.25f, .21f, .17f, .76f);
        Frame(box, x, y, w, h, 1, edge, edge);
        const float innerWidth = w - 2;
        const float amount = innerWidth * std::max(0.f, std::min(1.f, fraction));
        if (amount > 0)
        {
            const float gray = (fill.r + fill.g + fill.b) / 3.f;
            const Color tint(fill.r * .75f + gray * .25f, fill.g * .75f + gray * .25f,
                             fill.b * .75f + gray * .25f, fill.a * .80f);
            box(x + 1, y + 1, amount, h - 2, tint);
        }
        if (amount < innerWidth)
        {
            box(x + 1 + amount, y + 1, innerWidth - amount, h - 2, Color(.34f, .29f, .24f, .68f));
        }
        for (int segment = 1; segment < 5; ++segment)
        {
            box(x + 1 + innerWidth * segment / 5.f, y + 1, 1, h - 2, Color(.19f, .15f, .12f, .30f));
        }
    }
}
