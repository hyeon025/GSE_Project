#pragma once

#include "AudioEvents.h"
#include <cstdint>
#include <memory>

namespace GameAudio
{
    enum class BattleScore { Regular, RaidCaptain, Abelon, Enoch, Interlude };

    struct Context
    {
        double listenerX = 0;
        double listenerY = 0;
        float village = 0;
        float danger = 0;
        float activity = 0;
        bool audible = true;
        bool indoors = false;
        std::uint64_t scene = 0;
        BattleScore battleScore = BattleScore::Regular;
    };

    // Initialize, Update, Play, ToggleMute and Shutdown belong to the game thread.
    // Destroy on the Initialize thread so that COM apartment ownership is balanced.
    class Engine
    {
    public:
        Engine();
        ~Engine();

        bool Initialize();
        void Shutdown();
        void Update(float dt, const Context& context);
        void Play(Cue cue, double x, double y);
        void ToggleMute();
        bool IsMuted() const;
        void SetVolumePercent(int percent);
        int VolumePercent() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };
}
