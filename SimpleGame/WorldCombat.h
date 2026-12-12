#pragma once
#include "Wildlife.h"

namespace WorldCombat
{
    inline float Range(const Game::World& w) { return LevelOne::BaseRange(w.levelOne) + Game::SkillRange(w.player); }

    enum class TargetPolicy { PlayerAuto, PlayerManual, Npc };

    inline const Game::Animal* FindTarget(Game::World& w, Game::Vec from, TargetPolicy policy)
    {
        const Game::Animal* target = nullptr;
        const double range = policy == TargetPolicy::Npc ? LevelOne::BaseRange(w.levelOne) : Range(w);
        const int hall = Game::VillageHallAt(from);
        double nearestSquared = range * range;
        for (auto& animal : w.wildlife)
        {
            const bool hostile = Wildlife::IsHostile(animal);
            if (policy == TargetPolicy::Npc && !hostile) continue;
            Wildlife::InitializeStats(animal, w.levelOne, w.time);
            if (!Wildlife::CanFight(w, animal) ||
                (policy == TargetPolicy::PlayerAuto && !hostile && !animal.chasing))
            {
                continue;
            }

            const double dx = animal.actor.p.x - from.x, dy = animal.actor.p.y - from.y;
            const double distanceSquared = dx * dx + dy * dy;
            if (distanceSquared <= nearestSquared && Game::VillageHallAt(animal.actor.p) == hall &&
                NpcNavigation::Clear(from, animal.actor.p))
            {
                target = &animal;
                nearestSquared = distanceSquared;
            }
        }
        return target;
    }

    inline Game::Vec FireProjectile(Game::World& w, Game::Vec from, Game::Vec to, float damage, int ownerNpcId)
    {
        const Game::Vec aim(to.x - from.x, to.y - from.y);
        const double length = std::max(.001, std::hypot(aim.x, aim.y));
        Game::WorldProjectile shot;
        shot.p = {from.x, from.y};
        shot.direction = {aim.x / length, aim.y / length};
        shot.remaining = ownerNpcId ? LevelOne::BaseRange(w.levelOne) : Range(w);
        shot.damage = damage;
        shot.speed = 430;
        shot.ownerNpcId = ownerNpcId;
        w.worldShots.push_back(shot);
        GameAudio::Emit(GameAudio::Cue::Attack, from.x, from.y);
        return aim;
    }

    inline bool Fire(Game::World& w, bool manual = false, float bonusDamage = 0)
    {
        if (w.worldShotTimer > 0 || Game::ActiveHallSeat(w.player) >= 0) return false;
        const auto* target = FindTarget(w, w.player.p, manual ? TargetPolicy::PlayerManual : TargetPolicy::PlayerAuto);
        if (!target) return false;

        const float damage = LevelOne::BaseDamage(w.levelOne) * Game::EquipmentDamageMultiplier(w.player) + bonusDamage;
        w.worldAttackAim = FireProjectile(w, w.player.p, target->actor.p, damage, 0);
        w.worldShotTimer = LevelOne::CooldownForLevel(w.levelOne.level) * Game::SkillCooldown(w.player);
        w.worldAttackAnimation = LevelOne::ShotAnimationDuration;
        return true;
    }

    inline float NpcShotDamage(const Game::World& w, const Game::Npc& npc, const Game::Animal& target)
    {
        const float upgrades = Society::NpcRangedDamageBonus(w, npc);
        if (!target.disasterBoss) return LevelOne::BaseDamage(w.levelOne) + upgrades;
        const float power = std::max(0, std::min(80, npc.power - 20)) / 80.f;
        return 1 + 64 * power * power + upgrades;
    }

    inline void UpdateNpcFire(Game::World& w, float dt, int conversationNpc)
    {
        const bool hasHostile = std::any_of(w.wildlife.begin(), w.wildlife.end(), [&](const Game::Animal& animal)
        {
            return Wildlife::IsHostile(animal) && Wildlife::CanFight(w, animal);
        });
        for (auto& npc : w.npcs)
        {
            npc.monsterShotCooldown = std::max(0.f, npc.monsterShotCooldown - dt);
            npc.monsterShotAnimation = std::max(0.f, npc.monsterShotAnimation - dt);
            if (!hasHostile || npc.monsterShotCooldown > 0 || npc.id <= 0 || npc.id == conversationNpc ||
                !npc.life.alive || npc.life.health <= 0 || Society::IsWildlifeKnockbackActive(npc) ||
                Game::ResidentIndoors(w, npc))
            {
                continue;
            }

            const auto* target = FindTarget(w, npc.p, TargetPolicy::Npc);
            if (!target)
            {
                // Stagger scans for NPCs waiting for a clear target.
                npc.monsterShotCooldown = .16f + .02f * (npc.id % 7);
                continue;
            }

            npc.monsterShotAim = FireProjectile(w, npc.p, target->actor.p, NpcShotDamage(w, npc, *target), npc.id);
            const float cooldown = LevelOne::CooldownForLevel(w.levelOne.level);
            npc.monsterShotCooldown = target->disasterBoss ? std::max(.65f, cooldown) : cooldown;
            npc.monsterShotAnimation = LevelOne::ShotAnimationDuration;
        }
    }

    inline void HitAnimal(Game::World& w, Game::WorldProjectile& shot, Game::Animal& animal)
    {
        auto* shooter = Society::Find(w, shot.ownerNpcId);
        const float damage = animal.disasterBoss && shooter ? NpcShotDamage(w, *shooter, animal) : shot.damage;
        animal.health = std::max(0.f, animal.health - damage);
        GameAudio::Emit(GameAudio::Cue::MonsterHit, animal.actor.p.x, animal.actor.p.y);
        animal.hitFlash = Society::HitFlashDuration;
        shot.remaining = 0;
        w.dirty = true;
        if (animal.health <= 0 && !animal.disasterBoss) animal.respawn = 45;
        Wildlife::SyncDisaster(w, animal);

        if (shot.ownerNpcId == 0)
        {
            animal.chasing = Wildlife::IsHostile(animal);
            if (animal.health <= 0)
            {
                Wildlife::RewardPlayerKill(w, animal);
            }
            return;
        }

        if (animal.health > 0 && animal.actor.life.target != 0) return;
        if (!shooter || !shooter->life.alive || shooter->life.health <= 0) return;
        if (animal.health <= 0)
        {
            shooter->life.goods = std::min(1000, shooter->life.goods + (animal.disasterBoss ? 12 : 1));
        }
        else if (!Game::ResidentIndoors(w, *shooter))
        {
            animal.actor.life.target = shooter->id;
            animal.chasing = true;
        }
    }

    inline void Update(Game::World& w, float dt, bool automatic = true, int conversationNpc = 0)
    {
        dt = std::max(0.f, std::min(.1f, dt));
        w.worldShotTimer = std::max(0.f, w.worldShotTimer - dt);
        w.worldAttackAnimation = std::max(0.f, w.worldAttackAnimation - dt);
        if (automatic) Fire(w);
        UpdateNpcFire(w, dt, conversationNpc);
        const bool disasterWasActive = w.disaster.expiresAt > 0;
        for (auto& shot : w.worldShots)
        {
            const double travel = std::min((double)shot.remaining, (double)shot.speed * dt);
            const int steps = std::max(1, (int)std::ceil(travel / 4));
            for (int i = 0; i < steps && shot.remaining > 0; ++i)
            {
                const Game::Vec before(shot.p.x, shot.p.y);
                shot.p.x += shot.direction.x * travel / steps;
                shot.p.y += shot.direction.y * travel / steps;
                shot.remaining -= (float)(travel / steps);
                const int hall = Game::VillageHallAt({shot.p.x, shot.p.y});
                if (Game::VillageHallAt(before) != hall ||
                    !NpcNavigation::Clear(before, {shot.p.x, shot.p.y}))
                {
                    shot.remaining = 0;
                    break;
                }
                for (auto& animal : w.wildlife)
                {
                    if (shot.ownerNpcId != 0 && !Wildlife::IsHostile(animal)) continue;
                    Wildlife::InitializeStats(animal, w.levelOne, w.time);
                    if (!Wildlife::CanFight(w, animal)) continue;
                    const double radius = animal.disasterBoss ? 36 : animal.species == 2 ? 23 : 16;
                    const double dx = animal.actor.p.x - shot.p.x, dy = animal.actor.p.y - shot.p.y;
                    if (dx * dx + dy * dy > radius * radius || Game::VillageHallAt(animal.actor.p) != hall) continue;
                    HitAnimal(w, shot, animal);
                    break;
                }
            }
        }
        w.worldShots.erase(std::remove_if(w.worldShots.begin(), w.worldShots.end(),
            [](const LevelOne::Projectile& p) { return p.remaining <= 0; }), w.worldShots.end());
        if (disasterWasActive && w.disaster.expiresAt <= 0) Wildlife::RemoveInactiveDisaster(w);
    }
}
