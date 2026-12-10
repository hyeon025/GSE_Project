#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <iostream>
#include <sstream>
#include "../SimpleGame/WorldCombat.h"

void CheckEnemyFacing()
{
    LevelOne::Session level;
    level.p = {48, 0};
    level.blocked[LevelOne::CellOf({})] = 1;
    level.shotTimer = 10;
    const LevelOne::Point start(-48, 0);
    LevelOne::SpawnEnemy(level, LevelOne::Archer, start);
    auto& enemy = level.enemies.front();
    enemy.spawnTime = 0;

    const auto idleFacing = LevelOne::EnemyFacing(level, enemy);
    assert(idleFacing.x == 1 && idleFacing.y == 0);

    LevelOne::Update(level, .01f, {}, false);
    assert(level.enemies.size() == 1 && enemy.p.x == start.x && enemy.p.y != start.y);
    const auto travel = LevelOne::Direction(start, enemy.p);
    const auto chaseFacing = LevelOne::EnemyFacing(level, enemy);
    assert(chaseFacing.x == travel.x && chaseFacing.y == travel.y);

    enemy.aim = {enemy.p.x - 48, enemy.p.y};
    enemy.windup = .5f;
    level.p = {48, 48};
    LevelOne::Update(level, .01f, {}, false);
    const auto attackFacing = LevelOne::EnemyFacing(level, enemy);
    assert(enemy.movementDirection.x == 0 && enemy.movementDirection.y == 0);
    assert(attackFacing.x == -1 && attackFacing.y == 0);
}

void CheckStationaryEnemyDoesNotTurn()
{
    LevelOne::Session level;
    level.p = {48, 0};
    level.shotTimer = level.spawnTimer = 10;
    level.blocked.fill(1);
    const LevelOne::Point center(-96, 0);
    level.blocked[LevelOne::CellOf(center)] = 0;
    level.blocked[LevelOne::CellOf(level.p)] = 0;
    LevelOne::SpawnEnemy(level, LevelOne::Raider, {center.x + .3, center.y});
    auto& enemy = level.enemies.front();
    enemy.spawnTime = 0;
    LevelOne::Update(level, .05f, {}, false);
    const auto heading = LevelOne::EnemyFacing(level, enemy);
    assert(LevelOne::Distance(enemy.p, center) < .0001);
    assert(heading.x == -1 && heading.y == 0);
    for (int i = 0; i < 10; ++i)
    {
        LevelOne::Update(level, .05f, {}, false);
        assert(LevelOne::Distance(enemy.p, center) < .0001);
        assert(LevelOne::Distance(LevelOne::EnemyFacing(level, enemy), heading) == 0);
    }
}

void CheckEnemyApproachesPlayerNearWall()
{
    LevelOne::Session level;
    level.p = {23, -13};
    level.blocked[LevelOne::CellOf({0, -48})] = 1;
    level.shotTimer = level.spawnTimer = 10;
    LevelOne::SpawnEnemy(level, LevelOne::Raider, {.2, 0});
    auto& enemy = level.enemies.front();
    enemy.spawnTime = 0;
    assert(LevelOne::Walkable(level, level.p, 10) && !LevelOne::Walkable(level, level.p, 12));
    for (int i = 0; i < 30; ++i)
    {
        LevelOne::Update(level, .05f, {}, false);
    }
    assert(LevelOne::Distance(enemy.p, level.p) < 23);
    assert(LevelOne::Walkable(level, enemy.p, 12) && level.health < 100);
}

int main()
{
    CheckEnemyFacing();
    CheckStationaryEnemyDoesNotTurn();
    CheckEnemyApproachesPlayerNearWall();
    for (int species = 0; species < 6; ++species)
    {
        Game::World w;
        w.wildlifeInitialized = true;
        w.player.p = {0, 0};
        Game::Animal animal;
        animal.species = species;
        animal.actor.id = 1;
        animal.actor.p = animal.actor.home = {40, 0};
        w.wildlife.push_back(animal);
        Wildlife::InitializeStats(w.wildlife[0],w.levelOne);
        const float initialHealth=w.wildlife[0].maxHealth;
        assert(Wildlife::Attack(w));
        assert(w.wildlife[0].health == initialHealth-LevelOne::Damage(w.levelOne));
        assert(w.wildlife[0].hitFlash == Society::HitFlashDuration);
        w.wildlife[0].hitFlash = .1f;
        assert(!Wildlife::Attack(w));
        assert(w.wildlife[0].hitFlash == .1f);
        Wildlife::Update(w, .4, false);
        assert(w.wildlife[0].hitFlash == 0);
        w.wildlife[0].actor.p = w.wildlife[0].actor.home = {40, 0};
        assert(WorldCombat::Fire(w, true));
        for (int i = 0; i < 20 && !w.worldShots.empty(); ++i)
            WorldCombat::Update(w, .01f, false);
        assert(w.wildlife[0].health < initialHealth-LevelOne::Damage(w.levelOne));
        assert(w.wildlife[0].hitFlash == Society::HitFlashDuration);
    }
    for (int kind = LevelOne::Raider; kind <= LevelOne::Boss; ++kind)
    {
        LevelOne::Session s;
        s.blocked.fill(0);
        s.spawnTimer = 999;
        s.shotTimer = 999;
        LevelOne::SpawnEnemy(s, kind, {60, 0});
        s.enemies[0].spawnTime = 0;
        const float health = s.enemies[0].health;
        LevelOne::Shoot(s, s.p, s.enemies[0].p, false, 1, 260, 430);
        for (int i = 0; i < 30 && !s.projectiles.empty(); ++i)
            LevelOne::Update(s, .01f, {}, false);
        assert(s.enemies.size() == 1 && s.enemies[0].health == health - 1);
        assert(s.enemies[0].flash == LevelOne::HitFlashDuration);
        std::stringstream plain, flashed;
        LevelOne::Write(flashed, s);
        s.enemies[0].flash = 0;
        LevelOne::Write(plain, s);
        assert(flashed.str() == plain.str());
        s.enemies[0].flash = LevelOne::HitFlashDuration;
        LevelOne::Update(s, .31f, {}, false);
        assert(s.enemies[0].flash == 0);
    }
    std::cout << "Monster damage feedback: all 6 wildlife melee/projectile paths and all 4 field enemy roles, expiry and unchanged save format passed\n";
}
