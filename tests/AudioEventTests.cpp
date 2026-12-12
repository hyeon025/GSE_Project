#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include "../SimpleGame/WorldCombat.h"

int main()
{
    using namespace GameAudio;
    ClearEvents();
    LevelOne::Session encounter;
    encounter.phase = LevelOne::Fighting;
    encounter.health = 100;
    encounter.p = {12, 34};
    LevelOne::Hurt(encounter, 10);
    assert(Pending(Space::Encounter).count == 1 && Pending(Space::Encounter).events[0].cue == Cue::PlayerHurt);
    assert(
        Pending(Space::Encounter).events[0].space == Space::Encounter && Pending(Space::Encounter).events[0].x == 12
    );
    LevelOne::Hurt(encounter, 10); // Invulnerability must not emit another hit.
    assert(Pending(Space::Encounter).count == 1);
    encounter.invulnerable = 0;
    LevelOne::Hurt(encounter, 0);
    assert(Pending(Space::Encounter).count == 1);
    ClearEvents();
    LevelOne::Hurt(encounter, LevelOne::MaxHealth(encounter), false); // Scripted timeout.
    assert(Pending(Space::Encounter).count == 0);

    LevelOne::Session bossArena;
    bossArena.p = {300, 0};
    LevelOne::Enemy boss;
    boss.kind = LevelOne::Boss;
    boss.p = {20, 10};
    boss.aim = {100, 40};
    LevelOne::ExecuteBossPattern(bossArena, boss);
    auto& bossAudio = Pending(Space::Encounter);
    assert(bossAudio.count == 1 && bossAudio.events[0].cue == Cue::BossAreaImpact);
    assert(bossAudio.events[0].x == boss.aim.x && bossAudio.events[0].y == boss.aim.y);
    assert(bossArena.health == LevelOne::MaxHealth(bossArena)); // A missed area still makes an impact sound.
    ClearEvents();
    boss.attack = 1;
    LevelOne::ExecuteBossPattern(bossArena, boss);
    assert(bossArena.projectiles.size() == 5);
    assert(bossAudio.count == 1 && bossAudio.events[0].cue == Cue::BossProjectileAttack);
    assert(bossAudio.events[0].x == boss.p.x && bossAudio.events[0].y == boss.p.y);
    ClearEvents();

    Game::World world;
    LevelOne::Session loot;
    loot.health = LevelOne::MaxHealth(loot);
    loot.drops.push_back({loot.p, LevelOne::Healing});
    LevelOne::CollectDrops(loot, 0);
    assert(bossAudio.count == 0);
    loot.drops.push_back({loot.p, LevelOne::Soul});
    loot.drops.push_back({loot.p, LevelOne::Magnet});
    LevelOne::CollectDrops(loot, 0);
    assert(bossAudio.count == 1 && bossAudio.events[0].cue == Cue::Pickup);
    ClearEvents();
    loot.drops.push_back({loot.p, LevelOne::Weapon});
    LevelOne::CollectDrops(loot, 0, true);
    assert(bossAudio.count == 1 && bossAudio.events[0].cue == Cue::Growth);
    assert(Pending().count == 0);
    EmitVillageReward(10, 20, 100);
    assert(Pending().count == 1 && Pending().events[0].cue == Cue::Growth);
    ClearEvents();
    EmitVillageReward(10, 20, 0);
    assert(Pending().count == 0);
    EmitVillageReward(10, 20, 100);
    assert(Pending().count == 1 && Pending().events[0].cue == Cue::Trade);
    ClearEvents();
    Wildlife::RewardPlayerKill(world, Game::Animal{});
    assert(Pending().count == 1 && Pending().events[0].cue == Cue::Pickup);
    ClearEvents();
    world.player.bread = 1000;
    Wildlife::RewardPlayerKill(world, Game::Animal{});
    assert(Pending().count == 0);

    world.player.p = {0, 0};
    Game::Animal animal;
    animal.actor.p = {100, 0};
    world.wildlife.push_back(animal);
    assert(WorldCombat::Fire(world));
    assert(Pending().count == 1 && Pending().events[0].cue == Cue::Attack);
    assert(Pending().events[0].space == Space::World);
    assert(!WorldCombat::Fire(world));
    assert(Pending().count == 1);
    for (int i = 0; i < 30; ++i)
    {
        WorldCombat::Update(world, .01f, false);
    }
    assert(Pending().count == 2 && Pending().events[1].cue == Cue::MonsterHit);
    ClearEvents();
    Game::Npc attacker, resident;
    attacker.id = 1;
    resident.id = 2;
    resident.life.target = attacker.id;
    Society::Attack(world, attacker, resident);
    assert(Pending().count == 1 && Pending().events[0].cue == Cue::ResidentHurt);
    Society::Attack(world, attacker, resident);
    assert(Pending().count == 1);

    ClearEvents();
    for (int i = 0; i < 200; ++i)
    {
        Emit(Cue::MonsterHit, i, 0);
    }
    assert(Pending().count == Pending().events.size());
    Emit(Cue::PlayerHurt, 1, 2);
    assert(Pending().count == Pending().events.size());
    assert(Pending().events.back().cue == Cue::PlayerHurt);
    Emit(Cue::Attack, 0, 0, Space::Encounter);
    assert(Pending(Space::Encounter).count == 1);
    ClearEvents();
    assert(Pending().count == 0);
    assert(Pending(Space::Encounter).count == 0);
}
