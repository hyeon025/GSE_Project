#pragma once
#include <cmath>
#include <limits>

namespace Game
{
    enum class Weather { Clear, Rain, Fog, Storm };
    constexpr double WeatherIntervalSeconds = 75.0;

    inline Weather WeatherAt(double worldTime)
    {
        if (!(worldTime > 0) || !std::isfinite(worldTime)) return Weather::Clear;
        using W = Weather;
        constexpr W forecast[] = {
            W::Clear, W::Rain, W::Fog, W::Storm,
            W::Rain, W::Clear, W::Storm, W::Fog,
            W::Clear, W::Fog, W::Rain, W::Storm
        };
        constexpr double interval = WeatherIntervalSeconds;
        constexpr double period = interval * (sizeof(forecast) / sizeof(forecast[0]));
        return forecast[static_cast<int>(std::fmod(worldTime, period) / interval)];
    }

    inline const wchar_t* WeatherName(Weather weather)
    {
        switch (weather)
        {
        case Weather::Rain: return L"\ube44";
        case Weather::Fog: return L"\uc548\uac1c";
        case Weather::Storm: return L"\ud3ed\ud48d";
        default: return L"\ub9d1\uc74c";
        }
    }

    constexpr int WeatherPricePercent(Weather weather)
    {
        switch (weather)
        {
        case Weather::Rain: return 80;
        case Weather::Fog: return 115;
        case Weather::Storm: return 130;
        default: return 100;
        }
    }

    constexpr int WeatherPrice(int base, Weather weather)
    {
        if (base <= 0) return 0;
        const auto price = (1LL * base * WeatherPricePercent(weather) + 50) / 100;
        constexpr int cap = (std::numeric_limits<int>::max)();
        return price > cap ? cap : static_cast<int>(price);
    }

    constexpr int WeatherRestock(Weather weather)
    {
        switch (weather)
        {
        case Weather::Rain: return 28;
        case Weather::Fog: return 16;
        case Weather::Storm: return 10;
        default: return 20;
        }
    }
}
