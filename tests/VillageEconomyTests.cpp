#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <sstream>
#include "../SimpleGame/WorldSimulation.h"

namespace
{
    void CheckHeadmenAndPlacement()
    {
        Game::World world;
        Society::Initialize(world);
        for (int index = 0; index < Society::VillageCount; ++index)
        {
            const auto& village = world.society.villages[index];
            const auto* headman = Society::Find(world, village.headmanId);
            assert(headman && headman->life.alive && headman->life.village == index);
            assert(headman->id == 1 + index * Society::ResidentsPerVillage && !headman->Name().empty());

            const auto chest = Society::VillageTreasuryPosition(index);
            assert(Game::VillageAt(chest) == index && Game::Walkable(chest));
            assert(NpcNavigation::Clear(Game::VillageCenter(index), chest));
            for (const double x : {-14., 0., 14.})
            {
                for (const double y : {-14., 0., 14.})
                {
                    assert(Game::Walkable({chest.x + x, chest.y + y}));
                }
            }
            const int cx = Game::Chunk(chest.x), cy = Game::Chunk(chest.y);
            for (int y = cy - 1; y <= cy + 1; ++y)
            {
                for (int x = cx - 1; x <= cx + 1; ++x)
                {
                    assert(Game::Distance(chest, Game::GetSite(x, y).p) > 40);
                }
            }
        }
        const int first = world.society.villages[0].headmanId;
        Society::Die(world, *Society::Find(world, first), Society::WildlifeKiller);
        assert(world.society.villages[0].headmanId == first + 1);
        Society::Initialize(world);
        assert(world.society.villages[0].headmanId == first + 1);
    }

    void CheckTaxBalances()
    {
        Game::World world;
        Society::Initialize(world);
        auto& v = world.society.villages[0];
        auto& other = world.society.villages[1];
        for (auto& npc : world.npcs) npc.life.gold = 0;
        auto& resident = world.npcs[0].life;
        auto& poorResident = world.npcs[1].life;
        resident.gold = 20;
        poorResident.gold = Society::ResidentTaxReserve + 1;
        world.npcs[Society::ResidentsPerVillage].life.gold = 20;
        world.player.p = Game::VillageCenter(0);
        Society::Update(world, .1, true);
        const int before = v.treasury, otherBefore = other.treasury, playerBefore = world.society.gold;
        v.nextTechAt = other.nextTechAt = 2000;
        world.time = Game::DayDurationSeconds - 1;
        Society::UpdateVillageEconomy(world, true);
        assert(resident.gold == 20 && world.society.gold == playerBefore);

        world.time = Game::DayDurationSeconds;
        Society::Update(world, .1, true);
        assert(resident.gold == 18 && poorResident.gold == Society::ResidentTaxReserve);
        assert(world.society.gold == playerBefore - Society::PlayerLevy);
        assert(v.treasury == before + 3 + Society::PlayerLevy && other.treasury == otherBefore + 2);
        Society::UpdateVillageEconomy(world, true);
        assert(resident.gold == 18);
        world.time += Game::DayDurationSeconds * 3;
        Society::UpdateVillageEconomy(world, false);
        assert(resident.gold == 16 && world.society.gold == playerBefore - Society::PlayerLevy);
        v.treasury = Society::SilverCap - 1;
        world.time += Game::DayDurationSeconds;
        Society::UpdateVillageEconomy(world, true);
        assert(v.treasury == Society::SilverCap && resident.gold == 15);
        assert(world.society.gold == playerBefore - Society::PlayerLevy);
    }

    void CheckTreasuryRaids()
    {
        Game::World world;
        Society::Initialize(world);
        auto& raider = world.npcs.front();
        raider.life.job = Society::Raider;
        raider.p = Game::VillageCenter(0);
        const auto chest = Society::VillageTreasuryPosition(1);
        auto& v = world.society.villages[1];
        v.treasury = Society::TreasuryReserve + 10;
        const int raiderBefore = raider.life.gold, playerBefore = world.society.gold;
        world.player.p = Game::VillageCenter(1);
        assert(Society::NearbyTreasury(world) == -1 && !Society::PlayerRaidTreasury(world, 1));
        world.time = 25; // Morning, when NPCs can leave home normally.
        Society::TickNpc(world, raider, .1, false);
        assert(raider.life.gold == raiderBefore && Game::Distance(raider.p, chest) > Society::TreasuryReach);
        for (int step = 0; step < 1500 && raider.life.gold == raiderBefore; ++step)
        {
            world.society.navigationBudget = 4;
            Society::TickNpc(world, raider, .1, false);
            assert(Game::Walkable(raider.p));
        }
        assert(Society::WithinTreasuryReach(raider.p, 1));
        assert(raider.life.gold == raiderBefore + 10 && v.treasury == Society::TreasuryReserve);
        assert(world.society.gold == playerBefore);
        auto event = world.society.events.back();
        assert(event.kind == Society::TreasuryRaided && event.actor == raider.id && event.other == 1 &&
               event.amount == 10);
        world.player.p = chest;
        assert(Society::NearbyTreasury(world) == 1);
        assert(!Society::PlayerRaidTreasury(world, 1));
        world.society.elapsed = v.nextRaidAt;
        world.player.indoors = true;
        assert(Society::NearbyTreasury(world) == -1 && !Society::CanRaidTreasury(world, 1));
        world.player.indoors = false;
        assert(!Society::CanRaidTreasury(world, -1) && !Society::CanRaidTreasury(world, Society::VillageCount));
        assert(Society::PlayerRaidTreasury(world, 1));
        assert(v.treasury == Society::TreasuryReserve - Society::PlayerTreasuryLootCap);
        assert(world.society.gold == playerBefore + Society::PlayerTreasuryLootCap);
        event = world.society.events.back();
        assert(event.kind == Society::TreasuryRaided && event.actor == 0 && event.other == 1);
        assert(!Society::PlayerRaidTreasury(world, 1));

        world.society.elapsed = v.nextRaidAt;
        world.society.gold = Society::SilverCap;
        assert(!Society::PlayerRaidTreasury(world, 1));
        world.society.gold -= 1;
        assert(Society::PlayerRaidTreasury(world, 1) && world.society.gold == Society::SilverCap);
        assert(world.society.events.back().amount == 1);
    }

    void CheckResearch()
    {
        Game::World world;
        Society::Initialize(world);
        auto& v = world.society.villages[0];
        auto& attacker = world.npcs.front();
        auto& defender = world.npcs[1];
        v.nextTaxAt = 10000;
        Society::UpdateVillageEconomy(world, false);
        const double interval = v.nextTechAt;
        assert(interval == Game::DayDurationSeconds / 2);
        const float maxHealth = attacker.life.maxHealth;
        attacker.life.health = maxHealth / 2;
        const float defenderHealth = defender.life.health;
        Society::Attack(world, attacker, defender);
        const float baseDamage = defenderHealth - defender.life.health;
        attacker.life.cooldown = 0;
        defender.life.health = defenderHealth;

        world.time = interval;
        Society::UpdateVillageEconomy(world, false);
        assert(v.armsTech == 1 && v.treasury == 480);
        assert(Society::NpcRangedWeaponTier(world, attacker) == 1);
        assert(Society::NpcRangedDamageBonus(world, attacker) == 1.5f);
        Society::Attack(world, attacker, defender);
        assert(std::abs((defenderHealth - defender.life.health) - baseDamage - 1.5f) < .001f);
        world.time += interval;
        Society::UpdateVillageEconomy(world, false);
        assert(v.defenseTech == 1 && v.treasury == 360);
        assert(attacker.life.maxHealth == maxHealth + Society::DefenseHealthPerLevel);
        assert(attacker.life.health == attacker.life.maxHealth / 2);

        world.time += interval;
        Society::UpdateVillageEconomy(world, false);
        assert(v.tradeTech == 1 && v.treasury == 240);
        v.production = 19.95;
        const int stock = v.stock;
        for (auto& npc : world.npcs) npc.life.gold = 0;
        Society::Update(world, .1, false);
        assert(v.stock == stock + 24);
        world.time += interval;
        Society::UpdateVillageEconomy(world, false);
        assert(v.armsTech == 1 && v.treasury == 240); // Upgrade would breach the reserve.
        v.treasury = 10000;
        for (int i = 0; i < 20; ++i)
        {
            world.time += interval;
            Society::UpdateVillageEconomy(world, false);
        }
        assert(v.armsTech == Society::VillageTechCap && v.defenseTech == Society::VillageTechCap &&
               v.tradeTech == Society::VillageTechCap);
        assert(v.treasury == 6160);
        attacker.life.goods = 1;
        const int wallet = attacker.life.gold;
        const int payout = Society::Price(v) + v.tradeTech;
        Society::Sell(world, attacker, 0);
        assert(attacker.life.gold == wallet + payout && v.treasury == 6160 - payout);
    }

    void CheckSaveCompatibility()
    {
        Game::World world;
        Society::Initialize(world);
        auto& v = world.society.villages[6];
        v.armsTech = 2;
        v.defenseTech = 5;
        v.tradeTech = 3;
        v.nextTaxAt = 900;
        v.nextTechAt = 750;
        world.player.p = Society::VillageTreasuryPosition(6);
        assert(Society::PlayerRaidTreasury(world, 6));
        std::stringstream save;
        Society::Write(save, world.society);
        assert(save.str().find("SOCIETY 5 ") == 0);
        Society::State loaded;
        assert(Society::Read(save, loaded, (int)world.npcs.size()));
        const auto& restored = loaded.villages[6];
        assert(restored.treasury == v.treasury && restored.headmanId == v.headmanId &&
               restored.armsTech == v.armsTech && restored.defenseTech == v.defenseTech &&
               restored.tradeTech == v.tradeTech && restored.nextTaxAt == v.nextTaxAt &&
               restored.nextTechAt == v.nextTechAt && restored.nextRaidAt == v.nextRaidAt);
        assert(loaded.events.back().kind == Society::TreasuryRaided && loaded.events.back().other == 6);
        v.tradeTech = Society::VillageTechCap + 1;
        std::stringstream invalid;
        Society::Write(invalid, world.society);
        assert(!Society::Read(invalid, loaded, (int)world.npcs.size()));

        Society::Life life;
        life.maxHealth = 200;
        Society::ApplyDefenseChange(life, Society::VillageTechCap);
        std::stringstream resident;
        Society::WriteLife(resident, life, true);
        Society::Life restoredLife;
        assert(Society::ReadLife(resident, restoredLife, (int)world.npcs.size(), true));
        assert(restoredLife.maxHealth == life.maxHealth && restoredLife.health == life.health);

        for (int version = 1; version <= 4; ++version)
        {
            std::stringstream legacy;
            legacy << "SOCIETY " << version << " 1 30 0 0 0 0 0 0 0\n";
            if (version >= 3) legacy << "3 3\n";
            legacy << "601 80 0\n600 80 0\n600 80 0\n0\n";
            if (version >= 2) legacy << "1 0\n";
            if (version >= 4)
            {
                legacy << "3 0\n24 24 24 0 0 0 0\n";
                for (int i = 0; i < Society::VillageCount * Society::VillageCount; ++i)
                {
                    Society::WriteNews(legacy, {});
                }
                legacy << "\n0\n";
            }
            assert(Society::Read(legacy, loaded, (int)world.npcs.size()));
            assert(loaded.villages[0].treasury == 601 && loaded.villages[0].headmanId == 0 &&
                   loaded.villages[0].armsTech == 0 && loaded.villages[0].defenseTech == 0 &&
                   loaded.villages[0].tradeTech == 0 && loaded.villages[0].nextTaxAt == 0 &&
                   loaded.villages[0].nextTechAt == 0 && loaded.villages[0].nextRaidAt == 0);
        }
    }
}

int main()
{
    CheckHeadmenAndPlacement();
    CheckTaxBalances();
    CheckTreasuryRaids();
    CheckResearch();
    CheckSaveCompatibility();
}
