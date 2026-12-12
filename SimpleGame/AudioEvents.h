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
        BossProjectileAttack,
        Pickup,
        Trade,
        Consume,
        Equip,
        Growth,
        Count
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

    // The village becomes audible before the final battle's pickup events are drained.
    inline void EmitVillageReward(double x, double y, int silver)
    {
        Cue reward = silver > 0 ? Cue::Trade : Cue::Count;
        const auto& battle = Pending(Space::Encounter);
        for (std::size_t i = 0; i < battle.count; ++i)
        {
            const Cue cue = battle.events[i].cue;
            if (cue == Cue::Growth || (cue == Cue::Pickup && reward == Cue::Count))
            {
                reward = cue;
            }
        }
        if (reward != Cue::Count)
        {
            Emit(reward, x, y);
        }
    }

    inline void ClearEvents()
    {
        Pending().count = 0;
        Pending(Space::Encounter).count = 0;
    }
}
