#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <sstream>
#include "../SimpleGame/GameStory.h"
#include "../SimpleGame/WorldSimulation.h"

namespace
{
    bool CheckHallStep(Game::Vec before, Game::Vec after, int village)
    {
        assert(Game::Walkable(after));
        const int fromHall = Game::VillageHallAt(before), toHall = Game::VillageHallAt(after);
        if (fromHall == toHall) return false;
        const bool entering = fromHall < 0;
        assert(entering ? toHall == village : fromHall == village && toHall < 0);
        const auto outside = Game::VillageHallEntrance(village);
        const auto inside = Game::VillageHallInsideDoor(village);
        assert(Game::Distance(before, entering ? outside : inside) <= 35);
        assert(Game::Distance(after, entering ? inside : outside) == 0);
        assert(!NpcNavigation::Clear(before, after));
        return true;
    }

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
            const auto approach = Game::VillageVaultApproach(index);
            const auto entrance = Game::VillageHallEntrance(index);
            const auto door = Game::VillageHallInsideDoor(index);
            const auto exterior = Game::VillageHallExterior(index);
            assert(Game::Distance(chest, Game::VillageVaultCenter(index)) == 0);
            assert(Game::VillageAt(chest) == index && !Game::Walkable(chest));
            assert(Game::Walkable(Game::VillageHeadmanDesk(index)) && Game::Walkable(approach));
            assert(Game::VillageHallInterior(approach, index));
            assert(Game::VillageHallInterior(Game::VillageHeadmanDesk(index), index));
            assert(Game::VillageHallAt(door) == index && Society::NearestVillage(door) == index);
            assert(Game::VillageAt(door) == index && Game::VillageAt(entrance) == index);
            assert(Game::VillageHallAt(entrance) == -1 && Game::Walkable(entrance) && Game::Walkable(door));
            assert(Game::VillageHallAt(exterior) == -1 && !Game::Walkable(exterior));
            assert(Game::Distance(entrance, door) > 1e6 && !NpcNavigation::Clear(entrance, door));
            for (int seat = 0; seat < Game::VillageHallSeatCount; ++seat)
            {
                const auto spot = Game::VillageHallRestSpot(index, seat);
                assert(Game::VillageHallInterior(spot, index) && Game::Walkable(spot));
            }
            assert(Society::WithinTreasuryReach(approach, index) && !Society::WithinTreasuryReach(chest, index));
        }
        const int first = world.society.villages[0].headmanId;
        Society::Die(world, *Society::Find(world, first), Society::WildlifeKiller);
        assert(world.society.villages[0].headmanId == first + 1);
        Society::Initialize(world);
        assert(world.society.villages[0].headmanId == first + 1);
        auto* departing = Society::Find(world, first + 1);
        departing->life.movingTo = 1;
        Society::EnsureHeadman(world, 0);
        assert(world.society.villages[0].headmanId == first + 2 && departing->life.movingTo == 1);
    }

    void CheckHallToHallRoute()
    {
        constexpr int origin = 0, destination = Society::VillageCount - 1;
        Game::Npc traveler;
        traveler.p = Game::VillageHeadmanDesk(origin);
        const auto goal = Game::VillageVaultApproach(destination);
        int crossings = 0;
        bool arrived = false;
        for (int tick = 0; tick < 1500 && !arrived; ++tick)
        {
            const auto before = traveler.p;
            int budget = 4;
            arrived = Society::Move(traveler, goal, .25, &budget, 120, true, .5);
            if (CheckHallStep(before, traveler.p, crossings == 0 ? origin : destination))
            {
                ++crossings;
                assert(!traveler.life.navigation.valid && traveler.life.navigation.points.empty());
            }
            else
            {
                assert(Game::Distance(before, traveler.p) <= 30.001);
            }
        }
        assert(arrived && crossings == 2);
    }

    void CheckHeadmanDuty()
    {
        Game::World world;
        Society::Initialize(world);
        const auto atHour = [](double hour) { return (hour - 6) * Game::DayDurationSeconds / 24; };
        for (int village = 0; village < Society::VillageCount; ++village)
        {
            auto& headman = *Society::Find(world, world.society.villages[village].headmanId);
            const auto desk = Game::VillageHeadmanDesk(village);
            const auto market = Game::VillageShopEntrance(village);
            headman.life.job = Society::Raider;
            headman.life.raidWeight = 1;
            int crossings = 0;
            const auto walkFor = [&](int ticks)
            {
                for (int step = 0; step < ticks; ++step)
                {
                    world.society.navigationBudget = 4;
                    const auto before = headman.p;
                    Society::TickNpc(world, headman, .1, false);
                    crossings += CheckHallStep(before, headman.p, village);
                    assert(headman.life.activity != Society::Raiding);
                    world.time += .1;
                }
            };
            world.time = atHour(8);
            walkFor(320);
            assert(Game::Distance(headman.p, desk) < 5 && Society::TreasuryGuarded(world, village));
            const auto stationed = headman.p;
            walkFor(20);
            assert(Game::Distance(headman.p, stationed) == 0);

            const double start = Society::HeadmanErrandHour(village);
            if (village > 0) assert(start > Society::HeadmanErrandHour(village - 1));
            world.time = atHour(start) + .1;
            Society::TickNpc(world, headman, .1, true, true);
            assert(Game::Distance(headman.p, stationed) == 0 && Society::TreasuryGuarded(world, village));
            walkFor(200);
            assert(Game::Distance(headman.p, market) < 5 && !Society::TreasuryGuarded(world, village));
            world.time = atHour(start + 2) + .1;
            walkFor(1);
            assert(!Society::TreasuryGuarded(world, village));
            walkFor(200);
            assert(Game::Distance(headman.p, desk) < 5 && Society::TreasuryGuarded(world, village));
            assert(crossings == 3);

            world.time = atHour(Game::HomeDeadlineHour) + .1;
            Society::TickNpc(world, headman, .1, true, true);
            assert(Game::ResidentIndoors(world, headman) && !Society::TreasuryGuarded(world, village));
        }
        assert(world.society.raids == 0);

        world.time = atHour(9);
        auto& headman = *Society::Find(world, world.society.villages[0].headmanId);
        auto& attacker = world.npcs[1];
        const auto desk = Game::VillageHeadmanDesk(0);
        headman.p = attacker.p = desk;
        headman.life.target = attacker.id;
        const float health = attacker.life.health;
        Society::TickNpc(world, headman, .1, false);
        assert(attacker.life.health < health && world.society.raids == 0);

        Society::BeginWildlifeReaction(headman, desk);
        Society::TickNpc(world, headman, .1, false);
        assert(headman.wildlifeReaction.Active() && Game::Walkable(headman.p));
        assert(Game::Distance(headman.p, desk) > 5);
    }

    void CheckResidentHallVisit()
    {
        Game::World world;
        Society::Initialize(world);
        const int village = 0;
        auto& resident = world.npcs[1];
        world.time = (Society::HallVisitHour(resident.id) - 6) * Game::DayDurationSeconds / 24 + .1;
        resident.life.job = Society::Healer;
        resident.life.raidWeight = 0;
        const auto entrance = Game::VillageHallEntrance(village);
        resident.p = entrance;
        auto& routine = resident.life.routine;
        routine.workRemaining = 0;
        routine.taskActivity = Society::Healing;
        routine.taskX = entrance.x;
        routine.taskY = entrance.y;

        int crossings = 0;
        const auto tick = [&]
        {
            world.society.navigationBudget = 4;
            const auto before = resident.p;
            Society::TickNpc(world, resident, .1, false);
            crossings += CheckHallStep(before, resident.p, village);
            world.time += .1;
        };
        tick();
        assert(routine.strolling);
        const Game::Vec seat(routine.leisureX, routine.leisureY);
        assert(Game::VillageHallInterior(seat, village));
        for (int i = 0; i < 150 && routine.strolling; ++i) tick();
        assert(crossings == 1 && Game::Distance(resident.p, seat) < 3 && resident.life.activity == Society::Resting);
        world.player.p = seat;
        assert(!Game::UseHallChair(world));
        const auto seated = resident.p;
        assert(!Society::UpdateHomeReturn(world, resident, .1) && !resident.returningHome);
        for (int i = 0; i < 20; ++i) tick();
        assert(Game::Distance(resident.p, seated) == 0 && resident.life.activity == Society::Resting);

        for (int i = 0; i < 200 && crossings < 2; ++i) tick();
        assert(crossings == 2 && !Game::VillageHallInterior(resident.p, village));
        assert(Game::UseHallChair(world) && Game::ActiveHallSeat(world.player) >= 0);
        assert(Game::UseHallChair(world));

        // At curfew, a resident already on a break must leave through the same door.
        resident.p = seat;
        routine.leisureRemaining = 8;
        resident.life.navigation = {};
        world.time = (Game::HomeReturnHour - 6) * Game::DayDurationSeconds / 24;
        for (int i = 0; i < 100 && crossings < 3; ++i) tick();
        assert(crossings == 3 && resident.returningHome && !Game::VillageHallInterior(resident.p, village));
    }

    void CheckMovedHomes()
    {
        Game::World world;
        Society::Initialize(world);
        auto& resident = world.npcs[1];
        constexpr int movedLot = 32;
        const auto previousHome = Game::HouseCellPosition(Game::VillageCenter(0), 2, 4);
        resident.life.houseLot = movedLot;
        resident.p = resident.home = {previousHome.x, previousHome.y - 38};
        world.society.layoutVersion = 3;
        Society::Initialize(world);
        const auto relocated = Game::HouseEntrance(0, movedLot);
        assert(Game::Distance(relocated, previousHome) > 500);
        assert(world.society.layoutVersion == Society::VillageLayoutVersion && resident.life.houseLot == movedLot);
        assert(Game::Distance(resident.home, relocated) == 0 && Game::Distance(resident.p, relocated) == 0);
    }

    void CheckHallInteractionsAtDoor()
    {
        Game::World world;
        Society::Initialize(world);
        world.time = 25;
        auto& resident = world.npcs[1];
        const auto inside = Game::VillageHallInsideDoor(0);
        const auto outside = Game::VillageHallEntrance(0);
        resident.p = inside;
        world.player.p = outside;
        assert(!Society::HallResidentVisible(-1, inside));
        assert(!Society::PlayerAttack(world, resident.id));
        assert(Society::HallResidentVisible(0, inside));
        assert(!Society::HallResidentVisible(0, outside));

        world.player.spouseId = resident.id;
        Society::KeepSpouseNearby(world);
        assert(Game::Distance(resident.p, inside) == 0);
        world.society.navigationBudget = 4;
        Society::TickNpc(world, resident, .1, true);
        assert(CheckHallStep(inside, resident.p, 0));
    }

    void CheckLegacyHallPosition()
    {
        Game::World world;
        Society::Initialize(world);
        auto& resident = world.npcs[1];
        const Game::Vec oldOutdoor(-100, 160);
        const auto exterior = Game::VillageHallExterior(0);
        world.society.layoutVersion = 3;
        world.player.p = resident.p = oldOutdoor;
        world.player.checkpoint = exterior;
        Society::Initialize(world);
        assert(Game::VillageHallAt(world.player.p) < 0 && Game::Walkable(world.player.p));
        assert(Game::Distance(world.player.p, oldOutdoor) == 0);
        assert(Game::VillageHallAt(world.player.checkpoint) < 0 && Game::Walkable(world.player.checkpoint));
        assert(Game::Distance(resident.p, oldOutdoor) == 0);

        world.society.layoutVersion = 4;
        world.player.p = oldOutdoor;
        world.player.checkpoint = {-318, 160};
        Society::Initialize(world);
        assert(Game::Distance(world.player.p, Game::VillageHallPoint(0, 20, -20)) == 0);
        assert(Game::Distance(world.player.checkpoint, {-318, 160}) == 0);

        const auto savedHome = resident.home;
        world.society.layoutVersion = 5;
        world.player.p = resident.p = {exterior.x + 20, exterior.y - 20};
        world.player.checkpoint = {exterior.x - 104, exterior.y + 58};
        Society::Initialize(world);
        assert(world.society.layoutVersion == 6);
        assert(Game::Distance(world.player.p, Game::VillageHallPoint(0, 20, -20)) == 0);
        assert(Game::Distance(world.player.checkpoint, Game::VillageHallInsideDoor(0)) == 0);
        assert(Game::Distance(resident.p, world.player.p) == 0);
        assert(Game::Distance(resident.home, savedHome) == 0);

        world.society.layoutVersion = 5;
        resident.life.houseLot = 26;
        resident.p = resident.home = {-285, -133};
        Society::Initialize(world);
        assert(Game::Distance(resident.home, Game::HouseEntrance(0, 26)) == 0);
        assert(Game::Distance(resident.p, resident.home) == 0);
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
        auto& raider = world.npcs[1];
        raider.life.job = Society::Raider;
        raider.p = Game::VillageCenter(0);
        const auto chest = Society::VillageTreasuryPosition(1);
        const auto approach = Game::VillageVaultApproach(1);
        for (auto& village : world.society.villages) village.treasury = Society::TreasuryReserve;
        auto& v = world.society.villages[1];
        v.treasury = Society::TreasuryReserve + 11;
        auto& headman = *Society::Find(world, v.headmanId);
        const int raiderBefore = raider.life.gold;
        world.time = 25;
        world.player.p = chest;
        assert(Society::NearbyTreasury(world) == -1 && !Society::CanRaidTreasury(world, 1));
        const auto entrance = Game::VillageHallEntrance(1);
        world.player.p = headman.p = entrance;
        assert(!Society::TreasuryGuarded(world, 1) && Society::NearbyTreasury(world) == -1);
        assert(!Society::CanRaidTreasury(world, 1));
        const Game::Vec obscured(chest.x + Game::VillageVaultHalfWidth + 2, chest.y + 4);
        assert(Game::Walkable(obscured) && Game::Distance(obscured, approach) < Society::TreasuryReach);
        assert(!Society::WithinTreasuryReach(obscured, 1));

        world.player.p = approach;
        headman.p = Game::VillageHeadmanDesk(1);
        assert(Society::TreasuryGuarded(world, 1) && Society::NearbyTreasury(world) == 1);
        assert(Society::CanRaidTreasury(world, 1));
        headman.p = Game::VillageHallRestSpot(1, 2);
        assert(Society::TreasuryGuarded(world, 1));
        headman.life.alive = false;
        assert(!Society::TreasuryGuarded(world, 1));
        headman.life.alive = true;

        headman.p = Game::VillageShopEntrance(1);
        assert(!Society::TreasuryGuarded(world, 1));
        raider.p = Game::VillageCenter(0);
        Society::TickNpc(world, raider, .1, false);
        assert(raider.life.gold == raiderBefore && Game::Distance(raider.p, approach) > Society::TreasuryReach);
        int crossings = 0;
        for (int step = 0; step < 1500 && raider.life.gold == raiderBefore; ++step)
        {
            world.society.navigationBudget = 4;
            const auto before = raider.p;
            Society::TickNpc(world, raider, .1, false);
            crossings += CheckHallStep(before, raider.p, 1);
        }
        assert(crossings == 1 && Society::WithinTreasuryReach(raider.p, 1));
        assert(raider.life.gold == raiderBefore + 55 && v.treasury == 56);
        const auto event = world.society.events.back();
        assert(event.kind == Society::TreasuryRaided && event.actor == raider.id && event.other == 1 &&
               event.amount == 55);
        assert(v.treasuryRumorUntil == world.time + Game::DayDurationSeconds);

        world.society.elapsed = v.nextRaidAt;
        v.treasury = Society::TreasuryReserve;
        assert(!Society::TickTreasuryRaid(world, raider, .1));
    }

    void CheckNpcTreasuryFines()
    {
        Game::World world;
        Society::Initialize(world);
        auto& raider = world.npcs[1];
        raider.life.job = Society::Raider;
        raider.life.activity = Society::Wandering;
        raider.life.gold = 30;
        for (auto& village : world.society.villages) village.treasury = Society::TreasuryReserve;
        auto& v = world.society.villages[1];
        v.treasury += 11;
        const int initialTreasury = v.treasury;
        auto& headman = *Society::Find(world, v.headmanId);
        headman.p = Game::VillageHeadmanDesk(1);
        const auto approach = Game::VillageVaultApproach(1);
        assert(Society::TreasuryGuarded(world, 1) && Society::ClearSegment(headman.p, approach) &&
               Game::Distance(headman.p, approach) <= Society::TreasuryDetectionRange);
        world.time = 25;
        const auto eventCount = world.society.events.size();
        const auto raids = world.society.raids;
        const int playerGold = world.society.gold;

        const auto doorway = Game::VillageHallInsideDoor(1);
        raider.p = doorway;
        assert(!Society::WithinTreasuryReach(raider.p, 1));
        assert(Society::TickTreasuryRaid(world, raider, .1));
        assert(Game::Distance(raider.p, doorway) > 0 && !Society::WithinTreasuryReach(raider.p, 1));
        assert(raider.life.gold == 30 && v.treasury == initialTreasury && world.society.events.size() == eventCount);

        raider.p = approach;
        assert(Society::WithinTreasuryReach(raider.p, 1));
        const int wallets[] = {30, 5, 0};
        const int fines[] = {12, 5, 0};
        for (int i = 0; i < 3; ++i)
        {
            world.society.elapsed = v.nextRaidAt;
            raider.life.gold = wallets[i];
            if (i == 1)
            {
                v.treasury = Society::SilverCap;
                v.treasuryRumorUntil = world.time + 10;
            }
            const int treasuryBefore = v.treasury;
            const double rumorBefore = v.treasuryRumorUntil;
            assert(Society::TickTreasuryRaid(world, raider, .1));
            assert(raider.life.gold == wallets[i] - fines[i] && world.society.gold == playerGold);
            assert(v.treasury == std::min(Society::SilverCap, treasuryBefore + fines[i]));
            assert(v.nextRaidAt == world.society.elapsed + Society::TreasuryRaidCooldown &&
                   v.treasuryRumorUntil == rumorBefore && world.society.raids == raids);
            assert(world.society.events.size() == eventCount + i + 1);
            const auto fine = world.society.events.back();
            assert(fine.kind == Society::TreasuryFine && fine.actor == raider.id && fine.other == 1 &&
                   fine.amount == fines[i]);
            assert(!Society::TickTreasuryRaid(world, raider, .1));
            assert(raider.life.gold == wallets[i] - fines[i] && world.society.events.size() == eventCount + i + 1);
        }

        std::stringstream save;
        Society::Write(save, world.society);
        Society::State restored;
        assert(Society::Read(save, restored, (int)world.npcs.size()));
        assert(restored.events.size() == eventCount + 3);
        for (int i = 0; i < 3; ++i)
        {
            const auto& fine = restored.events[eventCount + i];
            assert(fine.kind == Society::TreasuryFine && fine.actor == raider.id && fine.other == 1 &&
                   fine.amount == fines[i]);
        }

        headman.p = Game::VillageHallPoint(1, 30, 62);
        assert(Society::TreasuryGuarded(world, 1) && !Society::ClearSegment(headman.p, approach));
        world.society.elapsed = v.nextRaidAt;
        v.treasury = initialTreasury;
        assert(Society::TickTreasuryRaid(world, raider, .1));
        assert(raider.life.gold == 55 && v.treasury == 56 && world.society.raids == raids + 1 &&
               world.society.events.back().kind == Society::TreasuryRaided);
    }

    void CheckPlayerTreasuryRaid()
    {
        using Outcome = Society::TreasuryRaidOutcome;
        Game::World world;
        Society::Initialize(world);
        auto& v = world.society.villages[1];
        auto& headman = *Society::Find(world, v.headmanId);
        world.player.p = Game::VillageVaultApproach(1);
        world.society.gold = 30;
        world.time = 25;
        const auto advance = [&](bool completed) { return Society::AdvancePlayerTreasuryRaid(world, 1, completed); };
        const auto eventCount = world.society.events.size();
        const auto raids = world.society.raids;
        const int treasuryBefore = v.treasury;
        const auto cooldownBefore = v.nextRaidAt;

        world.player.indoors = true;
        assert(Society::NearbyTreasury(world) == -1 && !Society::CanRaidTreasury(world, 1));
        assert(advance(true).outcome == Outcome::Stopped);
        world.player.indoors = false;
        assert(!Society::CanRaidTreasury(world, -1) && !Society::CanRaidTreasury(world, Society::VillageCount));

        headman.p = Game::VillageHallRestSpot(1, 0);
        assert(Society::TreasuryGuarded(world, 1) &&
               Game::Distance(headman.p, world.player.p) > Society::TreasuryDetectionRange);
        assert(advance(false).outcome == Outcome::Pending);
        headman.p = Game::VillageHallPoint(1, 30, 62);
        assert(Society::TreasuryGuarded(world, 1) &&
               Game::Distance(headman.p, world.player.p) < Society::TreasuryDetectionRange);
        assert(!Society::ClearSegment(headman.p, world.player.p));
        const auto pending = advance(false);
        assert(pending.outcome == Outcome::Pending && pending.amount == 0 && pending.headmanId == 0);
        assert(v.treasury == treasuryBefore && v.nextRaidAt == cooldownBefore && v.treasuryRumorUntil == 0 &&
               world.society.gold == 30 && world.society.raids == raids && world.society.events.size() == eventCount);

        headman.p = Game::VillageHeadmanDesk(1);
        assert(Society::CanRaidTreasury(world, 1) && Society::ClearSegment(headman.p, world.player.p));
        const auto caught = advance(false);
        assert(caught.outcome == Outcome::Caught && caught.amount == 12 && caught.headmanId == headman.id);
        assert(world.society.gold == 18 && v.treasury == treasuryBefore + 12 &&
               v.treasuryRumorUntil == 0 && world.society.raids == raids &&
               v.nextRaidAt == world.society.elapsed + Society::TreasuryRaidCooldown);
        const auto fineEvent = world.society.events.back();
        assert(fineEvent.kind == Society::TreasuryFine && fineEvent.actor == 0 &&
               fineEvent.other == 1 && fineEvent.amount == 12);
        assert(Society::EventText(fineEvent).find(L"\ubc8c\uae08") != std::wstring::npos);
        assert(advance(false).outcome == Outcome::Stopped && advance(true).outcome == Outcome::Stopped);
        assert(world.society.gold == 18 && world.society.events.size() == eventCount + 1);

        world.society.elapsed = v.nextRaidAt;
        world.society.gold = 0;
        const auto noGold = advance(true);
        assert(noGold.outcome == Outcome::Caught && noGold.amount == 0 && noGold.headmanId == headman.id);
        assert(v.treasury == treasuryBefore + 12 && world.society.events.back().amount == 0);

        world.society.elapsed = v.nextRaidAt;
        world.society.gold = 5;
        v.treasury = Society::SilverCap;
        const auto fullTreasury = advance(true);
        assert(fullTreasury.outcome == Outcome::Caught && fullTreasury.amount == 5);
        assert(v.treasury == Society::SilverCap && world.society.gold == 0 &&
               world.society.events.back().amount == 5);

        world.society.elapsed = v.nextRaidAt;
        v.treasury = 0;
        assert(!Society::CanRaidTreasury(world, 1) && advance(true).outcome == Outcome::Stopped);
        v.treasury = 1;
        assert(!Society::CanRaidTreasury(world, 1) && advance(false).outcome == Outcome::Stopped);

        headman.life.alive = false;
        v.treasury = 301;
        assert(advance(false).outcome == Outcome::Pending);
        v.treasury = 603;
        const auto looted = advance(true);
        assert(looted.outcome == Outcome::Looted && looted.amount == 301 && looted.headmanId == 0);
        assert(v.treasury == 302 && world.society.gold == 301 && world.society.raids == raids + 1);
        const auto lootEvent = world.society.events.back();
        assert(lootEvent.kind == Society::TreasuryRaided && lootEvent.actor == 0 &&
               lootEvent.other == 1 && lootEvent.amount == 301);
        assert(advance(true).outcome == Outcome::Stopped);

        world.society.elapsed = v.nextRaidAt;
        world.society.gold = Society::SilverCap;
        assert(advance(true).outcome == Outcome::Stopped);
        world.society.gold -= 1;
        assert(advance(true).outcome == Outcome::Looted && world.society.gold == Society::SilverCap);
        assert(world.society.events.back().amount == 1);

        auto& local = world.npcs[Society::ResidentsPerVillage + 1];
        auto& neighbor = world.npcs[Society::ResidentsPerVillage + 2];
        auto& outsider = world.npcs[2];
        const auto knowsAboutTheft = [&](const Game::Npc& resident)
        {
            return Story::NpcLine(world, resident).find(L"\uae08\uace0") != std::wstring::npos;
        };
        assert(knowsAboutTheft(local) && !knowsAboutTheft(outsider));
        assert(knowsAboutTheft(neighbor));
        const auto localLine = Story::NpcLine(world, local);
        assert(localLine != Story::NpcLine(world, neighbor));
        local.life.alive = false;
        assert(!knowsAboutTheft(local));
        local.life.alive = true;
        world.time = v.treasuryRumorUntil - .1;
        assert(Story::NpcLine(world, local) == localLine);
        world.time = v.treasuryRumorUntil;
        assert(!knowsAboutTheft(local));
        world.time -= .1;
        Game::WakeAtSeven(world);
        assert(!knowsAboutTheft(local));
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
        world.time = 125;
        Society::Find(world, v.headmanId)->p = Game::VillageShopEntrance(6);
        world.player.p = Game::VillageVaultApproach(6);
        using Outcome = Society::TreasuryRaidOutcome;
        assert(Society::AdvancePlayerTreasuryRaid(world, 6, true).outcome == Outcome::Looted);
        const int loot = world.society.events.back().amount;
        world.society.elapsed = v.nextRaidAt;
        Society::Find(world, v.headmanId)->p = Game::VillageHeadmanDesk(6);
        assert(Society::AdvancePlayerTreasuryRaid(world, 6, false).outcome == Outcome::Caught);
        std::stringstream save;
        Society::Write(save, world.society);
        assert(save.str().find("SOCIETY 7 ") == 0);
        Society::State loaded;
        assert(Society::Read(save, loaded, (int)world.npcs.size()));
        const auto& restored = loaded.villages[6];
        assert(restored.treasury == v.treasury && restored.headmanId == v.headmanId &&
               restored.armsTech == v.armsTech && restored.defenseTech == v.defenseTech &&
               restored.tradeTech == v.tradeTech && restored.nextTaxAt == v.nextTaxAt &&
               restored.nextTechAt == v.nextTechAt && restored.nextRaidAt == v.nextRaidAt &&
               restored.treasuryRumorUntil == v.treasuryRumorUntil);
        assert(loaded.events.size() >= 2);
        const auto& fine = loaded.events.back();
        const auto& raid = loaded.events[loaded.events.size() - 2];
        assert(fine.kind == Society::TreasuryFine && fine.other == 6 && fine.amount == 12);
        assert(raid.kind == Society::TreasuryRaided && raid.other == 6 && raid.amount == loot && raid.amount > 45);

        Society::State legacyState = world.society;
        legacyState.events.pop_back();
        legacyState.events.back().amount = 45;
        std::stringstream version6;
        Society::Write(version6, legacyState);
        auto oldSave = version6.str();
        oldSave[8] = '6';
        version6.str(oldSave);
        assert(Society::Read(version6, loaded, (int)world.npcs.size()));
        assert(loaded.villages[6].treasuryRumorUntil == v.treasuryRumorUntil &&
               loaded.events.back().kind == Society::TreasuryRaided && loaded.events.back().amount == 45);

        std::stringstream version5;
        std::string line;
        version6.clear();
        version6.seekg(0);
        std::getline(version6, line);
        line[8] = '5';
        version5 << line << '\n';
        std::getline(version6, line);
        version5 << line << '\n';
        for (int i = 0; i < Society::VillageCount; ++i)
        {
            std::getline(version6, line);
            version5 << line.substr(0, line.rfind(' ')) << '\n';
        }
        version5 << version6.rdbuf();
        assert(Society::Read(version5, loaded, (int)world.npcs.size()));
        assert(loaded.villages[6].treasuryRumorUntil == 0 && loaded.villages[6].nextRaidAt == v.nextRaidAt);
        assert(loaded.events.back().kind == Society::TreasuryRaided);

        v.treasuryRumorUntil = -1;
        std::stringstream invalidRumor;
        Society::Write(invalidRumor, world.society);
        assert(!Society::Read(invalidRumor, loaded, (int)world.npcs.size()));
        v.treasuryRumorUntil = world.time + Game::DayDurationSeconds;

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
                   loaded.villages[0].nextTechAt == 0 && loaded.villages[0].nextRaidAt == 0 &&
                   loaded.villages[0].treasuryRumorUntil == 0);
        }
    }
}

int main()
{
    CheckHeadmenAndPlacement();
    CheckHallToHallRoute();
    CheckHeadmanDuty();
    CheckResidentHallVisit();
    CheckMovedHomes();
    CheckHallInteractionsAtDoor();
    CheckLegacyHallPosition();
    CheckTaxBalances();
    CheckTreasuryRaids();
    CheckNpcTreasuryFines();
    CheckPlayerTreasuryRaid();
    CheckResearch();
    CheckSaveCompatibility();
}
