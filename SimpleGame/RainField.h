#pragma once
#include "Weather.h"
#include "IsometricView.h"
#include <cstdint>

namespace Rain
{
    inline float Intensity(double time, Game::Weather weather)
    {
        if (weather != Game::Weather::Rain && weather != Game::Weather::Storm) return 0;
        const double phase = std::fmod(time, Game::WeatherIntervalSeconds);
        const double edge = std::min(phase, Game::WeatherIntervalSeconds - phase);
        return IsometricView::SmoothUnit(edge / 2.0);
    }

    inline float Random(std::uint32_t seed)
    {
        seed ^= seed >> 16;
        seed *= 0x7feb352du;
        seed ^= seed >> 15;
        seed *= 0x846ca68bu;
        seed ^= seed >> 16;
        return (seed >> 8) * (1.f / 16777216.f);
    }

    struct Drop
    {
        float x, groundY, elevation, length, slope, scale, alpha;
        float splash; // Negative until impact.
    };

    // Cells live on the projected world plane, before camera translation and zoom.
    // A cell gets a fresh landing point only after the previous ripple has faded.
    template<class Visit>
    void Sample(double time, IsometricView::Point camera, int width, int height, float zoom, Visit visit)
    {
        const auto weather = Game::WeatherAt(time);
        const float intensity = Intensity(time, weather);
        if (intensity <= 0 || zoom <= 0 || width <= 0 || height <= 0) return;

        const bool storm = weather == Game::Weather::Storm;
        const double cell = storm ? 49 : 70;
        constexpr double splashDuration = .24;
        const double fallDuration = storm ? .38 : .56;
        const float baseLength = storm ? 17.f : 10.f;
        const float opacity = intensity * (storm ? .39f : .28f);
        const double left = camera.x - width * .5 / zoom;
        const double top = camera.y - height * IsometricView::AnchorY / zoom;
        const int x0 = (int)std::floor((left - 10) / cell);
        const int x1 = (int)std::floor((left + width / zoom + 220) / cell);
        const int y0 = (int)std::floor((top - 10) / cell);
        const int y1 = (int)std::floor((top + height / zoom + 400) / cell);
        const float wind = (storm ? .46f : .16f) +
            (float)(.055 * std::sin(time * 1.32) + .026 * std::sin(time * 2.07));
        // Keep thinning independent of camera movement at high resolutions.
        const double cells = ((width / zoom + 230) / cell + 1) * ((height / zoom + 410) / cell + 1);
        const float density = (float)std::min(1., 1600. / cells);
        for (int row = y0; row <= y1; ++row)
        {
            for (int column = x0; column <= x1; ++column)
            {
                const std::uint32_t seed = column * 0x9e3779b9u + row * 0x85ebca6bu;
                if (Random(seed + 1) >= density) continue;
                const double fall = fallDuration + .12 * Random(seed + 2);
                const double period = fall + splashDuration;
                const double cycle = time / period + Random(seed + 3);
                const double index = std::floor(cycle);
                const double age = (cycle - index) * period;
                const std::uint32_t id = seed + (std::uint32_t)std::fmod(index, 65536.) * 0xc2b2ae35u;
                const float x = (float)(((column + (double)Random(id + 4)) * cell - left) * zoom);
                const float y = (float)(((row + (double)Random(id + 5)) * cell - top) * zoom);
                const float scale = .72f + .55f * Random(id + 6);
                const float slope = wind + .065f * (Random(id + 7) - .5f);
                const float elevation = (float)std::max(0., 1 - age / fall) * 340.f * zoom;
                const float length = baseLength * scale * zoom;
                const float splash = (float)((age - fall) / splashDuration);
                const float headX = x - elevation * slope;
                const float headY = y - elevation;
                if (headX < -12 || headX - length * slope > width + 12 ||
                    headY < -12 || headY - length > height + 12) continue;
                const float alpha = opacity * scale * IsometricView::SmoothUnit(age / .07);
                visit(Drop{x, y, elevation, length, slope, scale * zoom, alpha, splash});
            }
        }
    }
}
