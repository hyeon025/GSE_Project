#pragma once
#include "Renderer.h"

namespace Rain
{
    inline void DrawStreak(Renderer& r, float x, float y, float length, float slope, float width, float alpha)
    {
        if (alpha <= 0.0f || length <= 0.0f || width <= 0.0f)
            return;

        const float halfWidth = width * 0.5f;
        const Color head(0.80f, 0.89f, 1.0f, alpha);
        const Color tail(0.56f, 0.73f, 0.94f, 0.0f);
        r.Triangle(x - halfWidth, y, x + halfWidth, y, x - length * slope, y - length,
                   head, head, tail);
    }

    inline void DrawSplash(Renderer& r, float x, float y, float scale, float progress, float alpha)
    {
        if (alpha <= 0.0f || progress >= 1.0f)
            return;

        const float fade = alpha * (1.0f - progress);
        const float radius = scale * (1.0f + 5.0f * progress);
        const float depth = radius * 0.25f;
        const float width = 0.8f * scale;
        const Color ripple(0.68f, 0.83f, 1.0f, 0.65f * fade);
        r.Line(x - radius, y, x - radius * 0.6f, y + depth, width, ripple);
        r.Line(x - radius * 0.6f, y + depth, x + radius * 0.6f, y + depth, width, ripple);
        r.Line(x + radius * 0.6f, y + depth, x + radius, y, width, ripple);

        // The droplets land before the ripple fades.
        const float t = progress * 1.5f;
        if (t < 1.0f)
        {
            const float dx = scale * (0.7f + 3.5f * t);
            const float lift = 12.0f * scale * t * (1.0f - t);
            const Color drop(0.82f, 0.91f, 1.0f, alpha * (1.0f - t));
            r.Line(x - dx, y - lift, x - dx - width, y - lift - width, width, drop);
            r.Line(x + dx, y - lift * 0.75f, x + dx + width, y - lift * 0.75f - width, width, drop);
        }
    }
}
