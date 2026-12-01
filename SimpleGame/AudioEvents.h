#pragma once
#include <array>
#include <cstddef>

// Published and drained on the game thread. Audio backend callbacks never access this queue.
namespace GameAudio
{
    enum class Cue
    {
        Attack,
        MonsterHit,
        PlayerHurt,
        ResidentHurt,
        AffinityGain,
        BossAreaImpact,
        BossProjectileAttack
    };

    enum class Space
    {
        World,
        Encounter
    };

    struct Event
    {
        Cue cue = Cue::Attack;
        double x = 0, y = 0;
        Space space = Space::World;
    };

    struct PendingEvents
    {
        std::array<Event, 128> events;
        std::size_t count = 0;
    };

    inline PendingEvents& Pending(Space space = Space::World)
    {
        static std::array<PendingEvents, 2> pending;
        return pending[space == Space::Encounter ? 1 : 0];
    }

    inline void Emit(Cue cue, double x, double y, Space space = Space::World)
    {
        auto& pending = Pending(space);
        if (pending.count < pending.events.size())
        {
            pending.events[pending.count++] = {cue, x, y, space};
        }
        else if (cue == Cue::PlayerHurt)
        {
            pending.events.back() = {cue, x, y, space};
        }
    }

    inline void ClearEvents()
    {
        Pending().count = 0;
        Pending(Space::Encounter).count = 0;
    }
}
