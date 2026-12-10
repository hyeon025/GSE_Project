#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <iostream>
#include "../SimpleGame/WorldCombat.h"

namespace
{
    int BossCount(const Game::World& world)
    {
        return (int)std::count_if(world.wildlife.begin(), world.wildlife.end(), [](const Game::Animal& animal)
        {
            return animal.disasterBoss;
        });
    }

    void CheckSchedule()
    {
        Game::World world;
        world.levelOne.active = false;
        Wildlife::Update(world, 0, true);
        const auto regularCount = world.wildlife.size();
        const double firstAt = world.disaster.nextAt;
        assert(regularCount > 0 && firstAt >= 2 * Game::DayDurationSeconds);
        assert(firstAt <= 3 * Game::DayDurationSeconds && BossCount(world) == 0);
        assert(world.dirty);

        world.time = firstAt - .01;
        Wildlife::Update(world, 0, true);
        assert(BossCount(world) == 0 && world.disaster.nextAt == firstAt);
        world.time = firstAt;
        Wildlife::Update(world, 0, true);
        Wildlife::Update(world, 0, true);
        assert(BossCount(world) == 1 && world.wildlife.size() == regularCount + 1);
        const auto& state = world.disaster;
        const auto& boss = world.wildlife.back();
        assert(state.village >= 0 && state.village < Society::VillageCount);
        assert(state.expiresAt > world.time && Wildlife::IsHostile(boss));
        assert(Game::Walkable(boss.actor.p) && Game::Distance(boss.actor.p, world.player.p) >= 550);
        assert(Game::Distance(boss.actor.p, state.position) == 0);
        assert(state.health == state.maxHealth && boss.health == state.health);

        world.time = state.expiresAt;
        Wildlife::Update(world, 0, true);
        assert(BossCount(world) == 0 && world.wildlife.size() == regularCount);
        assert(state.village == -1 && state.expiresAt == 0 && state.health == 0);
        const auto wait = state.nextAt - world.time;
        assert(wait >= 2 * Game::DayDurationSeconds && wait <= 3 * Game::DayDurationSeconds);
        world.time = state.nextAt - .01;
        Wildlife::Update(world, 0, true);
        assert(BossCount(world) == 0);
        world.time = state.nextAt;
        Wildlife::Update(world, 0, true);
        assert(BossCount(world) == 1 && world.wildlife.size() == regularCount + 1);
    }

    Game::World LoadedDisaster(float health)
    {
        Game::World world;
        world.levelOne.active = false;
        world.wildlifeInitialized = true;
        world.time = 3 * Game::DayDurationSeconds + 60;
        world.disaster.village = 0;
        world.disaster.position = {120, 0};
        world.disaster.health = health;
        world.disaster.maxHealth = 14750;
        world.disaster.expiresAt = world.time + 120;
        return world;
    }

    void CheckSaveMigration()
    {
        wchar_t folder[MAX_PATH] = {};
        wchar_t path[MAX_PATH] = {};
        const auto length = GetTempPathW(MAX_PATH, folder);
        assert(length > 0 && length < MAX_PATH);
        assert(GetTempFileNameW(folder, L"gse", 0, path) != 0);
        auto original = LoadedDisaster(300);
        assert(Game::Save(original, path));

        Game::World loaded;
        bool damaged = false;
        assert(Game::Load(loaded, damaged, path) && !damaged && loaded.wildlife.empty());
        Wildlife::Update(loaded, 0, false);
        assert(BossCount(loaded) == 1 && loaded.wildlife.back().health == original.disaster.health);
        assert(loaded.wildlife.back().maxHealth == original.disaster.maxHealth);
        assert(Game::Distance(loaded.wildlife.back().actor.p, original.disaster.position) == 0);
        assert(loaded.disaster.expiresAt == original.disaster.expiresAt);

        std::ifstream input(path);
        std::string legacy((std::istreambuf_iterator<char>(input)), {});
        input.close();
        const auto section = legacy.find("\nDISASTER ");
        assert(section != std::string::npos);
        legacy.erase(section + 1);
        legacy.replace(0, legacy.find('\n'), "GSE_WORLD 14");
        {
            std::ofstream output(path);
            output << legacy;
            assert(output.good());
        }
        assert(Game::Load(loaded, damaged, path) && !damaged && loaded.wildlife.empty());
        assert(loaded.disaster.nextAt == 0 && loaded.disaster.expiresAt == 0 && loaded.disaster.village == -1);
        Wildlife::Update(loaded, 0, false);
        assert(BossCount(loaded) == 0 && loaded.disaster.nextAt > loaded.time);
        assert(DeleteFileW(path));
    }

    void CheckRestoreAndPlayerKill()
    {
        // A loaded World holds the disaster record but no transient Animal.
        auto world = LoadedDisaster(300);
        assert(BossCount(world) == 0);
        Wildlife::Update(world, 0, false);
        Wildlife::Update(world, 0, false);
        assert(BossCount(world) == 1);
        assert(world.wildlife.front().health == 300 && world.wildlife.front().maxHealth == 14750);
        assert(Game::Distance(world.wildlife.front().actor.p, {120, 0}) == 0);

        world.dirty = false;
        Wildlife::Update(world, .1, true);
        assert(world.wildlife.front().chasing && world.wildlife.front().moving);
        assert(world.disaster.position.x < 120 && world.dirty);
        assert(Game::Distance(world.wildlife.front().actor.p, world.disaster.position) == 0);
        const double expiresAt = world.disaster.expiresAt;

        assert(WorldCombat::Fire(world));
        for (int step = 0; step < 40 && !world.worldShots.empty(); ++step)
            WorldCombat::Update(world, .01f, false);
        assert(world.disaster.health == 300 - LevelOne::BaseDamage(world.levelOne));
        assert(world.disaster.health == world.wildlife.front().health && world.disaster.expiresAt == expiresAt);

        const int bread = world.player.bread;
        const int echo = world.player.echo[0];
        // Two lethal shots in the same frame must still grant the reward just once.
        for (int shot = 0; shot < 2; ++shot)
            WorldCombat::FireProjectile(world, world.disaster.position, world.player.p, 500, 0);
        WorldCombat::Update(world, .01f, false);
        assert(BossCount(world) == 0 && world.disaster.expiresAt == 0 && world.disaster.village == -1);
        assert(world.player.bread == bread + 12 && world.player.echo[0] == echo + 8);
        assert(world.disaster.nextAt > expiresAt);
        Wildlife::Update(world, 46, false);
        assert(BossCount(world) == 0);

        auto expired = LoadedDisaster(300);
        expired.time = expired.disaster.expiresAt;
        Wildlife::Update(expired, 0, false);
        assert(BossCount(expired) == 0 && expired.disaster.nextAt > expired.time);
    }

    void CheckMeleeBossKill()
    {
        auto world = LoadedDisaster(1);
        world.disaster.position = {50, 0};
        Wildlife::Update(world, 0, false);
        const int bread = world.player.bread;
        assert(Wildlife::Attack(world));
        assert(BossCount(world) == 0 && world.disaster.village == -1 && world.disaster.nextAt > world.time);
        assert(world.player.bread == bread + 12);
    }

    void CheckGrowth()
    {
        Game::World base;
        base.levelOne.active = false;
        base.wildlifeInitialized = true;
        Game::Animal bear;
        bear.species = 2;
        bear.actor.id = 1;
        bear.actor.p = bear.actor.home = {20, 0};
        base.wildlife.push_back(bear);
        Game::World late = base;
        late.time = 10 * Game::DayDurationSeconds;
        Wildlife::Update(base, .01, true);
        Wildlife::Update(late, .01, true);
        assert(base.player.health == 82 && late.player.health < base.player.health);
        const float lateHealth = late.wildlife.front().maxHealth;
        assert(lateHealth > base.wildlife.front().maxHealth);
        late.levelOne.level = 25;
        late.levelOne.weapon = 18;
        assert(Wildlife::MaxHealth(late.levelOne, 2, late.time) > lateHealth);
        assert(Wildlife::AttackDamage(late, bear, false) > 100 - late.player.health);
        assert(Wildlife::MaxHealth(late.levelOne, 4, late.time) == Wildlife::MaxHealth(late.levelOne, 4));

        late.wildlife.front().health *= .5f;
        Wildlife::Update(late, .01, false);
        assert(late.wildlife.front().maxHealth == lateHealth && Wildlife::HealthRatio(late.wildlife.front()) == .5f);
        late.wildlife.front().health = 0;
        late.player.p = {2000, 0};
        Wildlife::Update(late, .01, false);
        assert(late.wildlife.front().maxHealth > lateHealth && Wildlife::HealthRatio(late.wildlife.front()) == 1);

        auto disaster = LoadedDisaster(14750);
        Wildlife::Update(disaster, 0, false);
        assert(disaster.wildlife.front().maxHealth > late.wildlife.front().maxHealth);
        assert(Wildlife::AttackDamage(disaster, disaster.wildlife.front(), false) >
               Wildlife::AttackDamage(late, bear, false));
        const float earlyBossHealth = Wildlife::DisasterMaxHealth(disaster, 0);
        Game::Npc advanced;
        advanced.power = 100;
        advanced.life.village = 0;
        disaster.npcs.push_back(advanced);
        const float advancedBossHealth = Wildlife::DisasterMaxHealth(disaster, 0);
        assert(advancedBossHealth > earlyBossHealth);
        disaster.time += 20 * Game::DayDurationSeconds;
        assert(Wildlife::DisasterMaxHealth(disaster, 0) > advancedBossHealth);
    }

    void CheckResidentDefense()
    {
        Game::World world = LoadedDisaster(12000);
        Game::Animal goat;
        goat.species = 4;
        goat.actor.p = {75, 0};
        world.wildlife.push_back(goat);
        Wildlife::Update(world, 0, false);
        for (int i = 0; i < 4; ++i)
        {
            Game::Npc resident;
            resident.id = i + 1;
            resident.power = 100;
            resident.p = {35, (double)i};
            world.npcs.push_back(resident);
        }
        const float goatHealth = world.wildlife.front().health;
        const int bread = world.player.bread;
        // Exercise the shared projectile loop with stationary defenders.
        for (int i = 0; i < 400 && BossCount(world) != 0; ++i)
        {
            world.time += .1;
            WorldCombat::Update(world, .1f, false);
        }
        assert(BossCount(world) == 0 && world.disaster.village == -1);
        assert(world.wildlife.size() == 1 && world.wildlife.front().health == goatHealth);
        assert(world.player.bread == bread);
        int goods = 0;
        for (const auto& npc : world.npcs)
        {
            assert(npc.life.health == 100);
            goods += npc.life.goods;
        }
        assert(goods == 12);
    }

    void CheckUntrainedDamage()
    {
        Game::World world = LoadedDisaster(12000);
        Wildlife::Update(world, 0, false);
        world.npcs.resize(1);
        auto& resident = world.npcs.front();
        resident.id = 1;
        resident.p = {40, 0};
        auto& boss = world.wildlife.front();
        Game::WorldProjectile shot;
        shot.ownerNpcId = resident.id;
        shot.damage = 100;
        WorldCombat::HitAnimal(world, shot, boss);
        assert(boss.health == 11999); // A shot aimed at another enemy cannot bypass the boss's resistance.
        world.society.villages[0].armsTech = 3;
        resident.power = 100;
        const float upgraded = WorldCombat::NpcShotDamage(world, resident, boss);
        assert(upgraded > 65);
    }
}

int main()
{
    CheckSchedule();
    CheckSaveMigration();
    CheckRestoreAndPlayerKill();
    CheckMeleeBossKill();
    CheckGrowth();
    CheckResidentDefense();
    CheckUntrainedDamage();
    std::cout << "Field disaster schedule, restoration, combat, resident defense and predator growth passed\n";
}
