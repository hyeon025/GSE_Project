#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <iostream>
#include "../SimpleGame/WorldCombat.h"

void CheckResidentCombat()
{
    Game::World world;
    world.time = 60;
    world.player.p = {1000, 850};
    world.npcs.resize(2);
    auto& resident = world.npcs.front();
    resident.id = 1;
    resident.p = resident.home = {30, 0};
    auto& bystander = world.npcs.back();
    bystander.id = 2;
    bystander.p = {80, 0};
    world.wildlife.resize(2);
    auto& wolf = world.wildlife.front();
    wolf.actor.p = wolf.actor.home = {130, 0};
    auto& goat = world.wildlife.back();
    goat.species = 4;
    goat.actor.p = {70, 0};
    const float goatHealth = goat.health;

    WorldCombat::Update(world, .01f, false, bystander.id);
    assert(world.worldShots.size() == 1 && resident.monsterShotAnimation > 0);
    assert(world.worldAttackAnimation == 0 && world.worldShotTimer == 0);
    assert(world.worldShots.front().speed == 430);
    assert(world.worldShots.front().damage == LevelOne::BaseDamage(world.levelOne));
    assert(std::abs(resident.monsterShotCooldown - LevelOne::Cooldown(world.levelOne)) < .001f);
    for (int i = 0; i < 30; ++i) WorldCombat::Update(world, .01f, false, bystander.id);
    assert(world.worldShots.empty() && wolf.health == wolf.maxHealth - LevelOne::BaseDamage(world.levelOne));
    assert(wolf.actor.life.target == resident.id);

    wolf.health = 1;
    resident.monsterShotCooldown = 0;
    const int bread = world.player.bread, combatEcho = world.player.echo[0];
    const int goods = resident.life.goods;
    for (int i = 0; i < 30; ++i) WorldCombat::Update(world, .01f, false, bystander.id);
    assert(wolf.health == 0 && wolf.respawn == 45);
    assert(world.player.bread == bread && world.player.echo[0] == combatEcho);
    assert(resident.life.goods == goods + 1);
    assert(bystander.life.health == 100 && goat.health == goatHealth);
}

void CheckResidentTargetingRules()
{
    Game::World world;
    world.time = 60;
    world.npcs.resize(1);
    auto& resident = world.npcs.front();
    resident.id = 1;
    resident.p = Game::HouseEntrance(0, 0);
    world.wildlife.resize(1);
    auto& animal = world.wildlife.front();
    const auto noShot = [&](int conversationNpc = 0)
    {
        resident.monsterShotCooldown = 0;
        WorldCombat::Update(world, .01f, false, conversationNpc);
        assert(world.worldShots.empty());
    };

    const auto house = Game::HousePosition(0, 0);
    animal.actor.p = {house.x, house.y + 45};
    noShot();
    resident.p = {0, 0};
    animal.actor.p = {WorldCombat::Range(world) + 10, 0};
    noShot();
    animal.actor.p = {100, 0};
    animal.species = 4;
    noShot();
    animal.species = 0;
    noShot(resident.id);
    Society::BeginWildlifeReaction(resident, {-10, 0});
    noShot();
    resident.wildlifeReaction = {};
    resident.home = resident.p;
    resident.life.activity = Society::Resting;
    world.time = 200;
    assert(Game::ResidentIndoors(world, resident));
    noShot();
    world.time = 60;
    resident.life.alive = false;
    noShot();
}

void CheckHallCombatBoundary()
{
    Game::World world;
    world.time = 60;
    world.player.p = Game::VillageHallInsideDoor(0);
    world.wildlife.emplace_back();
    auto& wolf = world.wildlife.back();
    wolf.actor.p = Game::VillageHallEntrance(0);
    assert(!NpcNavigation::Clear(world.player.p, wolf.actor.p));
    assert(!WorldCombat::Fire(world, true));

    const auto direction = WorldCombat::FireProjectile(world, world.player.p, wolf.actor.p, 20.f, 0);
    assert(direction.y < 0);
    WorldCombat::Update(world, .1f, false);
    assert(world.worldShots.empty() && wolf.health == wolf.maxHealth);

    wolf.actor.p = Game::VillageHallCenter(0);
    assert(WorldCombat::Fire(world, true));
}

int main()
{
    CheckResidentCombat();
    CheckResidentTargetingRules();
    CheckHallCombatBoundary();
    Game::World w;w.levelOne.active=false;w.player.p={0,0};
    Game::Animal wolf;wolf.actor.p={100,0};wolf.actor.home=wolf.actor.p;
    w.wildlife.push_back(wolf);
    assert(WorldCombat::Range(w)==LevelOne::Range(w.levelOne));
    WorldCombat::Update(w,.01f);
    assert(w.worldShots.size()==1 && w.worldAttackAnimation>0);
    assert(!WorldCombat::Fire(w,true));
    for(int i=0;i<30;++i)WorldCombat::Update(w,.01f,false);
    assert(w.worldShots.empty() && w.wildlife[0].health<w.wildlife[0].maxHealth && w.wildlife[0].hitFlash>0);
    w.worldShotTimer=0;w.wildlife[0].actor.p={WorldCombat::Range(w)+10,0};
    assert(!WorldCombat::Fire(w));
    w.wildlife[0].species=4;w.wildlife[0].actor.p={100,0};
    w.wildlife[0].chasing=false;
    assert(!WorldCombat::Fire(w)); // Passive animals are not attacked automatically.
    assert(WorldCombat::Fire(w,true));
    w.worldShots.clear();w.worldShotTimer=0;
    w.player.p=Game::HouseEntrance(0,0);
    auto house=Game::HousePosition(0,0);
    w.wildlife[0].species=0;w.wildlife[0].actor.p={house.x,house.y+45};
    assert(!WorldCombat::Fire(w)); // No targeting through a building.
    w.player.p={0,0};w.wildlife[0].actor.p={100,0};w.wildlife[0].health=1;
    int bread=w.player.bread;assert(WorldCombat::Fire(w));
    for(int i=0;i<30;++i)WorldCombat::Update(w,.01f,false);
    assert(w.wildlife[0].health==0 && w.wildlife[0].respawn==45 && w.player.bread==bread+1);
    for(int i=0;i<30;++i)WorldCombat::Update(w,.01f,false);
    assert(w.player.bread==bread+1);
    std::cout<<"World combat tests passed: shared range, auto/manual shots, cooldown, hit/death effects, obstruction, passive safety\n";
}
