#pragma once
#include "GameWorld.h"
#include "Weather.h"
#include "NpcNavigation.h"
#include <iostream>

namespace Society
{
    inline const wchar_t* JobName(int job)
    {
        static const wchar_t* names[] = {
            L"\uc0ac\ub0e5\uafbc",
            L"\uc0c1\uc778",
            L"\uc57d\ud0c8\uc790",
            L"\uad6c\ub3c4\uc790",
            L"\uc218\ud638\uc790",
            L"\uce58\uc720\uc0ac"
        };
        return names[job];
    }

    inline const wchar_t* ActivityName(int activity)
    {
        static const wchar_t* names[] = {
            L"\ud68c\ubcf5",
            L"\uc0ac\ub0e5",
            L"\uac70\ub798",
            L"\uc774\ub3d9",
            L"\uc57d\ud0c8",
            L"\uba85\uc0c1",
            L"\uc21c\ucc30",
            L"\uce58\ub8cc",
            L"\ubc29\uc5b4",
            L"\ud734\uc2dd",
            L"\uc0b0\ucc45"
        };
        return names[activity];
    }

    inline const wchar_t* GoalName(int goal)
    {
        static const wchar_t* names[] = {L"\uccb4\ub825", L"\uc7ac\uc0b0", L"\uae68\ub2ec\uc74c"};
        return names[goal];
    }

    inline int NearestVillage(Game::Vec p)
    {
        const int hall = Game::VillageHallAt(p);
        if (hall >= 0) return hall;
        int result = 0;
        for (int i = 1; i < VillageCount; ++i)
        {
            if (Game::Distance(p, Game::VillageCenter(i)) < Game::Distance(p, Game::VillageCenter(result)))
            {
                result = i;
            }
        }
        return result;
    }

    inline void Record(Game::World& w, int kind, int actor, int other = 0, int amount = 0)
    {
        auto& s = w.society;
        if (s.events.size() == 128)
        {
            s.events.pop_front();
        }
        s.events.push_back({s.elapsed, kind, actor, other, amount});
        if (kind == Killed && s.nextRumorId < 2147483647)
        {
            Rumor rumor;
            rumor.id = s.nextRumorId++;
            rumor.time = s.elapsed;
            rumor.actor = actor;
            rumor.victim = other;
            Game::Vec position = other > 0 && other <= (int)w.npcs.size() ? w.npcs[other - 1].p : w.player.p;
            rumor.x = position.x;
            rumor.y = position.y;
            rumor.village = NearestVillage(position);
            for (const auto& n : w.npcs)
            {
                if (n.life.alive && n.id != actor && n.id != other && Game::Distance(n.p, position) < 180)
                {
                    ++rumor.witnesses;
                }
            }
            if (s.rumors.size() == 64)
            {
                s.rumors.pop_front();
            }
            rumor.reachMask = 1 << rumor.village;
            s.rumors.push_back(rumor);
            for (int to = 0; to < VillageCount && s.letters.size() < 1024; ++to)
            {
                if (to == rumor.village)
                {
                    continue;
                }
                Letter letter;
                letter.from = letter.origin = rumor.village;
                letter.to = to;
                letter.rumorId = rumor.id;
                auto fromCenter = Game::VillageCenter(rumor.village), toCenter = Game::VillageCenter(to);
                letter.arrival =
                    s.elapsed + (std::abs(fromCenter.x - toCenter.x) + std::abs(fromCenter.y - toCenter.y)) / 48;
                letter.news = s.villages[rumor.village].news[rumor.village];
                s.letters.push_back(letter);
            }
        }
        w.dirty = true;
    }

    constexpr double TreasuryReach = 40;
    constexpr double TreasuryDetectionRange = 150;
    constexpr double TreasuryRaidCooldown = 90;
    constexpr int TreasuryReserve = 100;
    constexpr int ResidentTax = 2, ResidentTaxReserve = 8;
    constexpr int PlayerLevy = 2, PlayerLevyReserve = 10;

    inline Game::Vec VillageTreasuryPosition(int village)
    {
        if (village < 0 || village >= VillageCount)
        {
            return {};
        }
        return Game::VillageVaultCenter(village);
    }

    inline Game::Npc* Find(Game::World& w, int id)
    {
        return id > 0 && id <= (int)w.npcs.size() ? &w.npcs[id - 1] : nullptr;
    }

    inline bool IsHeadman(const Game::World& w, const Game::Npc& n)
    {
        return n.id > 0 && n.life.village >= 0 && n.life.village < w.society.settledVillages &&
            w.society.villages[n.life.village].headmanId == n.id;
    }

    inline void EnsureHeadman(Game::World& w, int village)
    {
        auto& id = w.society.villages[village].headmanId;
        const auto* incumbent = Find(w, id);
        if (incumbent && incumbent->life.alive && incumbent->life.village == village && incumbent->life.movingTo < 0)
        {
            return;
        }
        int successor = 0;
        for (const auto& resident : w.npcs)
        {
            if (resident.life.alive && resident.life.village == village && resident.life.movingTo < 0 &&
                resident.id > 0 && (!successor || resident.id < successor))
            {
                successor = resident.id;
            }
        }
        if (id != successor)
        {
            id = successor;
            w.dirty = true;
        }
    }

    inline int NpcRangedWeaponTier(const Game::World& w, const Game::Npc& n)
    {
        return w.society.villages[n.life.village].armsTech;
    }

    inline float NpcRangedDamageBonus(const Game::World& w, const Game::Npc& n)
    {
        return 1.5f * NpcRangedWeaponTier(w, n);
    }

    inline void ApplyDefenseChange(Life& life, int levels)
    {
        if (levels)
        {
            const float fraction = life.health / life.maxHealth;
            life.maxHealth += (float)(levels * DefenseHealthPerLevel);
            life.health = life.maxHealth * fraction;
        }
    }

    inline void InitializeNpc(Game::Npc& n, const State* society = nullptr)
    {
        if (n.life.initialized)
        {
            return;
        }
        static const int jobs[] = {Raider, Healer, Hunter, Seeker, Guardian, Merchant, Hunter};
        n.life.job = jobs[n.archetype];
        n.life.village = n.life.destination = NearestVillage(n.home);
        n.home = Game::VillageCenter(n.life.village);
        float aggression = (float)n.echo[0], greed = (float)n.echo[5], mercy = (float)n.echo[1];
        n.life.raidWeight = std::max(0.f, std::min(1.f, (aggression + greed) / (30.f + aggression + greed + mercy)));
        if (n.life.job == Raider)
        {
            n.life.raidWeight = std::max(.8f, n.life.raidWeight);
        }
        n.life.goal = n.life.job == Seeker ? Insight : Wealth;
        n.life.maxHealth = n.ability == Game::Body ? 120.f : 100.f;
        if (society)
        {
            n.life.maxHealth += (float)(society->villages[n.life.village].defenseTech * DefenseHealthPerLevel);
        }
        n.life.health = n.life.maxHealth;
        n.life.gold = n.life.job == Merchant ? 65 : 20;
        n.life.goods = n.life.job == Merchant ? 5 : 0;
        n.life.initialized = true;
        if (!Game::Walkable(n.p))
        {
            n.p = n.home;
        }
    }

    inline void Initialize(Game::World& w)
    {
        bool expanded = w.society.layoutVersion == 0;
        if (expanded)
        {
            static const int traits[VillageCount][8] = {
                {6, 2, 5, 5, 0, 3, 4, 1},
                {6, 2, 5, 5, 0, 3, 4, 1},
                {6, 2, 5, 5, 0, 3, 4, 1},
                {6, 2, 5, 3, 3, 3, 4, 1},
                {6, 2, 5, 0, 0, 0, 0, 1},
                {6, 2, 5, 4, 4, 1, 4, 1},
                {6, 2, 5, 3, 1, 3, 4, 1}
            };
            // Upgrade only once; dead residents remain dead and are not replenished on reload.
            for (auto& n : w.npcs)
            {
                InitializeNpc(n, &w.society);
                if (n.life.alive)
                {
                    n.p = Game::VillageCenter(n.life.village);
                }
                n.life.houseLot = -1;
            }
            for (int village = 0; village < VillageCount; ++village)
            {
                for (int i = w.society.seeded[village]; i < ResidentsPerVillage && w.npcs.size() < 200000; ++i)
                {
                    Game::Npc n;
                    n.id = (int)w.npcs.size() + 1;
                    n.origin = 2;
                    n.archetype = traits[village][i % 8];
                    n.echo[n.archetype] = 24;
                    n.ability = (Game::Ability)(Game::Hash(n.id, 73, 101) % Game::AbilityCount);
                    n.home = Game::VillageCenter(village);
                    n.p = Game::Vec(n.home.x + (i % 4 - 1.5) * 18, n.home.y + (i / 4 ? 18 : -18));
                    InitializeNpc(n, &w.society);
                    w.npcs.push_back(n);
                    w.society.seeded[village] = i + 1;
                }
                w.society.settledVillages = village + 1;
            }
            w.society.initialized = true;
            w.society.layoutVersion = 1;
            w.dirty = true;
            if (!Game::Walkable(w.player.p))
            {
                w.player.p = Game::VillageCenter(NearestVillage(w.player.p));
            }
            if (!Game::Walkable(w.player.checkpoint))
            {
                w.player.checkpoint = Game::VillageCenter(NearestVillage(w.player.checkpoint));
            }
            std::cout << "[World] villages=" << VillageCount << " settled=" << w.society.settledVillages
                      << " residentsPerVillage=" << ResidentsPerVillage << " npcRecords=" << w.npcs.size() << '\n';
        }
        if (w.society.layoutVersion < VillageLayoutVersion)
        {
            const int oldLayoutVersion = w.society.layoutVersion;
            const bool relocateResidents = oldLayoutVersion < 2;
            w.player.p = Game::RelocateFromPreviousHall(w.player.p, oldLayoutVersion);
            w.player.checkpoint = Game::RelocateFromPreviousHall(w.player.checkpoint, oldLayoutVersion);
            w.player.hallSeat = -1;
            if (w.disaster.Active(w.time) && !Game::Walkable(w.disaster.position))
            {
                w.disaster.position = Game::RelocateFromPreviousHall(w.disaster.position, 0);
            }
            for (auto& n : w.npcs)
            {
                if (n.life.houseLot >= 0)
                {
                    const auto previousHome = n.home;
                    n.home = Game::HouseEntrance(n.life.village, n.life.houseLot);
                    const bool atMovedHome = Game::Distance(previousHome, n.home) > 1 &&
                        Game::Distance(n.p, previousHome) <= 12;
                    if (n.life.alive && (relocateResidents || atMovedHome))
                    {
                        n.p = n.home;
                    }
                }
                if (n.life.alive && oldLayoutVersion >= 4)
                {
                    n.p = Game::RelocateFromPreviousHall(n.p, oldLayoutVersion);
                }
                n.life.navigation = Navigation();
                n.life.routine = Routine();
            }
            w.society.layoutVersion = VillageLayoutVersion;
            w.dirty = true;
        }
        // Build housing occupancy once, then preserve NPC order when assigning empty lots.
        std::array<std::array<bool, HousingCapacity>, VillageCount> occupied = {};
        for (auto& n : w.npcs)
        {
            InitializeNpc(n, &w.society);
            if (n.life.alive && n.life.houseLot >= 0 && n.life.houseLot < HousingCapacity)
            {
                occupied[n.life.village][n.life.houseLot] = true;
            }
        }
        for (auto& n : w.npcs)
        {
            if (n.life.houseLot < 0)
            {
                for (int lot = 0; lot < HousingCapacity; ++lot)
                {
                    if (!occupied[n.life.village][lot])
                    {
                        n.life.houseLot = lot;
                        if (n.life.alive) occupied[n.life.village][lot] = true;
                        break;
                    }
                }
                if (n.life.houseLot >= 0)
                {
                    n.home = Game::HouseEntrance(n.life.village, n.life.houseLot);
                    if (expanded || !Game::Walkable(n.p))
                    {
                        n.p = n.home;
                    }
                }
            }
            if (n.life.alive && (expanded || !n.life.navigation.checked))
            {
                n.life.navigation.checked=true;
                if(!Game::Walkable(n.p))
                {
                    n.p = Game::Walkable(n.home) ? n.home : Game::VillageCenter(n.life.village);
                    w.dirty=true;
                }
            }
        }
        for (int village = 0; village < w.society.settledVillages; ++village)
        {
            EnsureHeadman(w, village);
        }
    }

    inline void Die(Game::World& w, Game::Npc& n, int killer)
    {
        if (!n.life.alive)
        {
            return;
        }
        n.wildlifeReaction = {};
        // Keep the unique story child available until its quest is complete.
        if (n.id == w.story.childId && !w.story.childComplete)
        {
            n.life.health = n.life.maxHealth;
            n.life.target = 0;
            n.p = n.home;
            return;
        }
        n.life.alive = false;
        if (w.player.spouseId == n.id)
        {
            w.player.spouseId = 0;
        }
        n.life.health = 0;
        n.life.target = 0;
        n.life.birthAt = w.society.elapsed + 20;
        if (w.society.villages[n.life.village].headmanId == n.id)
        {
            EnsureHeadman(w, n.life.village);
        }
        ++w.society.deaths;
        Record(w, Killed, killer, n.id, n.life.gold);
        if (killer == 0)
        {
            int loot = std::min(n.life.gold, 1000000 - w.society.gold);
            w.society.gold += loot;
            n.life.gold -= loot;
        }
        else if (auto* victor = Find(w, killer))
        {
            int loot = std::min(n.life.gold, 1000000 - victor->life.gold);
            victor->life.gold += loot;
            n.life.gold -= loot;
            int goods = std::min(n.life.goods, 1000 - victor->life.goods);
            victor->life.goods += goods;
            n.life.goods -= goods;
            victor->power = std::min(100, victor->power + 2);
        }
    }

    inline void Births(Game::World& w)
    {
        const size_t count = w.npcs.size();
        for (size_t i = 0; i < count; ++i)
        {
            auto& old = w.npcs[i];
            if (old.life.alive || old.life.successorId || old.life.birthAt > w.society.elapsed ||
                w.story.ending == Story::Destroy || w.npcs.size() >= 200000)
            {
                continue;
            }
            Game::Npc n;
            n.id = (int)w.npcs.size() + 1;
            n.origin = 1;
            n.echo = old.echo;
            n.freeWill = w.story.ending == Story::Freedom;
            if (n.freeWill)
            {
                n.echo.fill(0);
                n.echo[Game::Hash(n.id, 17, 9) % 7] = 12;
            }
            n.archetype = (int)(std::max_element(n.echo.begin(), n.echo.end()) - n.echo.begin());
            n.ability = (Game::Ability)(Game::Hash(n.id, 73, 101) % Game::AbilityCount);
            n.p = n.home = Game::VillageCenter((old.life.village + 1) % VillageCount);
            n.life.parentId = old.id;
            InitializeNpc(n, &w.society);
            auto& village = w.society.villages[n.life.village];
            auto& treasury = village.treasury;
            n.life.gold = std::min(20, treasury);
            n.life.goods = 0;
            treasury -= n.life.gold;
            old.life.successorId = n.id;
            Record(w, SuccessorBorn, n.id, old.id);
            w.npcs.push_back(n);
            if (!village.headmanId)
            {
                EnsureHeadman(w, n.life.village);
            }
        }
    }

    inline int Price(const Village& village)
    {
        return village.stock < 25 ? 5 : village.stock < 60 ? 4 : 3;
    }

    inline bool Secondary(const Game::Npc& n, Game::Ability ability)
    {
        return n.life.insight >= 10 && Game::Adjacent(n.ability, ability);
    }

    inline void Sell(Game::World& w, Game::Npc& n, int village)
    {
        auto& v = w.society.villages[village];
        const int price = Price(v) + v.tradeTech;
        int quantity = std::min({n.life.goods, v.treasury / price, 1000 - v.stock, (1000000 - n.life.gold) / price});
        if (quantity <= 0)
        {
            return;
        }
        v.treasury -= quantity * price;
        v.stock += quantity;
        n.life.gold += quantity * price;
        n.life.goods -= quantity;
        ++w.society.trades;
        n.echo[5] = std::min(1000000, n.echo[5] + 1);
        Record(w, GoodsSold, n.id, 0, quantity);
    }

    inline bool ClearSegment(Game::Vec a, Game::Vec b)
    {
        const int hall = Game::VillageHallAt(a);
        if (hall != Game::VillageHallAt(b) || (hall >= 0 && !NpcNavigation::Clear(a, b)))
        {
            return false;
        }
        int steps = std::max(1, (int)std::ceil(Game::Distance(a, b) / 8));
        for (int i = 1; i <= steps; ++i)
        {
            double t = (double)i / steps;
            if (!Game::Walkable(Game::Vec(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t)))
            {
                return false;
            }
        }
        return true;
    }

    inline bool WithinTreasuryReach(Game::Vec p, int village)
    {
        if (village < 0 || village >= VillageCount)
        {
            return false;
        }
        const auto approach = Game::VillageVaultApproach(village);
        return Game::Distance(p, approach) <= TreasuryReach && Game::VillageHallInterior(p, village) && Game::Walkable(p) &&
            NpcNavigation::Clear(p, approach);
    }

    inline bool HallResidentVisible(int observerHall, Game::Vec resident)
    {
        return observerHall == Game::VillageHallAt(resident);
    }

    inline bool TreasuryGuarded(const Game::World& w, int village)
    {
        if (village < 0 || village >= w.society.settledVillages)
        {
            return false;
        }
        const int id = w.society.villages[village].headmanId;
        if (id <= 0 || id > (int)w.npcs.size())
        {
            return false;
        }
        const auto& headman = w.npcs[id - 1];
        return headman.id == id && headman.life.alive && headman.life.village == village &&
            Game::VillageHallInterior(headman.p, village) && Game::Walkable(headman.p);
    }

    inline int NearbyTreasury(const Game::World& w)
    {
        if (w.player.indoors || w.player.health <= 0)
        {
            return -1;
        }
        for (int village = 0; village < w.society.settledVillages; ++village)
        {
            if (WithinTreasuryReach(w.player.p, village))
            {
                return village;
            }
        }
        return -1;
    }

    inline bool CanRaidTreasury(const Game::World& w, int village)
    {
        if (village < 0 || village >= w.society.settledVillages || w.player.indoors ||
            w.player.health <= 0 || w.society.gold >= SilverCap)
        {
            return false;
        }
        const auto& v = w.society.villages[village];
        return v.treasury / 2 > 0 && w.society.elapsed >= v.nextRaidAt && WithinTreasuryReach(w.player.p, village);
    }

    inline void TransferTreasuryLoot(Game::World& w, int village, int actor, int& wallet, int amount)
    {
        auto& v = w.society.villages[village];
        v.treasury -= amount;
        wallet += amount;
        v.nextRaidAt = w.society.elapsed + TreasuryRaidCooldown;
        v.treasuryRumorUntil = w.time + Game::DayDurationSeconds;
        ++w.society.raids;
        Record(w, TreasuryRaided, actor, village, amount);
    }

    enum class TreasuryRaidOutcome { Pending, Stopped, Caught, Looted };

    struct TreasuryRaidResult
    {
        TreasuryRaidOutcome outcome;
        int amount;
        int headmanId;
    };

    inline int TreasuryWitness(const Game::World& w, int village, Game::Vec raider)
    {
        if (!TreasuryGuarded(w, village))
        {
            return 0;
        }
        const int id = w.society.villages[village].headmanId;
        const auto& headman = w.npcs[id - 1];
        return Game::Distance(headman.p, raider) <= TreasuryDetectionRange && ClearSegment(headman.p, raider) ? id : 0;
    }

    inline int CollectTreasuryFine(Game::World& w, int village, int actor, int& wallet)
    {
        auto& v = w.society.villages[village];
        const int fine = std::min(TreasuryFineLimit, wallet);
        wallet -= fine;
        v.treasury = std::min(SilverCap, v.treasury + fine);
        v.nextRaidAt = w.society.elapsed + TreasuryRaidCooldown;
        Record(w, TreasuryFine, actor, village, fine);
        return fine;
    }

    inline TreasuryRaidResult AdvancePlayerTreasuryRaid(Game::World& w, int village, bool completed)
    {
        if (!CanRaidTreasury(w, village))
        {
            return { TreasuryRaidOutcome::Stopped, 0, 0 };
        }
        if (const int witness = TreasuryWitness(w, village, w.player.p))
        {
            const int fine = CollectTreasuryFine(w, village, 0, w.society.gold);
            return { TreasuryRaidOutcome::Caught, fine, witness };
        }
        if (!completed)
        {
            return { TreasuryRaidOutcome::Pending, 0, 0 };
        }
        const int amount = std::min(w.society.villages[village].treasury / 2, SilverCap - w.society.gold);
        TransferTreasuryLoot(w, village, 0, w.society.gold, amount);
        return { TreasuryRaidOutcome::Looted, amount, 0 };
    }

    inline double TravelDistance(Game::Vec from, Game::Vec to)
    {
        const int fromHall = Game::VillageHallAt(from);
        const int toHall = Game::VillageHallAt(to);
        if (fromHall == toHall) return Game::Distance(from, to);
        const double exitDistance = fromHall < 0 ? 0 : Game::Distance(from, Game::VillageHallInsideDoor(fromHall));
        const double enterDistance = toHall < 0 ? 0 : Game::Distance(to, Game::VillageHallInsideDoor(toHall));
        return exitDistance + Game::Distance(Game::HallWorldPosition(from), Game::HallWorldPosition(to)) + enterDistance;
    }

    inline void UpdateTravelMotion(Game::Npc& n, Game::Vec previous, Game::Vec goal, bool running = false)
    {
        const int hall = Game::VillageHallAt(n.p);
        if (hall != Game::VillageHallAt(previous))
        {
            n.motion.Stop();
            return;
        }
        if (hall != Game::VillageHallAt(goal))
        {
            goal = hall < 0 ? Game::HallWorldPosition(goal) : Game::VillageHallInsideDoor(hall);
        }
        n.motion.Update(goal.x - n.p.x, goal.y - n.p.y, n.p.x - previous.x, n.p.y - previous.y, running);
    }

    inline bool Move(Game::Npc& n, Game::Vec goal, double dt, int* searchBudget = nullptr,
                     double speed = 0, bool useVillageRoute = true, double arrivalDistance = 12)
    {
        if (!std::isfinite(dt) || dt <= 0 || !Game::FinitePosition(goal)) return false;
        auto& nav = n.life.navigation;
        nav.retry = std::max(0.0, nav.retry-dt);
        const int fromHall = Game::VillageHallAt(n.p);
        const int toHall = Game::VillageHallAt(goal);
        if (fromHall == toHall && Game::Distance(n.p,goal) < arrivalDistance)
        {
            nav.points.clear();nav.next=0;nav.routeVillage=-1;
            return true;
        }
        if (!nav.valid || Game::Distance({nav.goalX,nav.goalY},goal)>4)
        {
            nav.valid=true;nav.goalX=goal.x;nav.goalY=goal.y;
            nav.points.clear();nav.next=0;nav.routeVillage=-1;nav.retry=0;nav.failures=0;
        }
        Game::Vec leg = goal;
        Game::Vec portalExit;
        bool usePortal = fromHall != toHall;
        if (usePortal)
        {
            const bool leaving = fromHall >= 0;
            const int hall = leaving ? fromHall : toHall;
            leg = leaving ? Game::VillageHallInsideDoor(hall) : Game::VillageHallEntrance(hall);
            portalExit = leaving ? Game::VillageHallEntrance(hall) : Game::VillageHallInsideDoor(hall);
        }
        const int destination = useVillageRoute && fromHall < 0 ? Game::VillageAt(leg) : -1;
        if (!n.life.target && destination>=0)
        {
            if (nav.routeVillage>=0 && Game::Distance(n.p,Game::VillageCenter(nav.routeVillage))<18)
            {
                nav.routeVillage=-1;nav.points.clear();nav.next=0;
            }
            const int source=NearestVillage(n.p);
            if (nav.routeVillage<0 && source!=destination)
            {
                if (Game::Distance(n.p,Game::VillageCenter(source))>24) nav.routeVillage=source;
                else
                {
                    std::array<int,VillageCount> parent;parent.fill(-1);
                    std::queue<int> pending;pending.push(source);parent[source]=source;
                    while(!pending.empty() && parent[destination]<0)
                    {
                        int from=pending.front();pending.pop();
                        for(int to=0;to<VillageCount;++to)
                            if(parent[to]<0 && Game::Distance(Game::VillageCenter(from),Game::VillageCenter(to))<=VillageSpacing*1.01)
                            {parent[to]=from;pending.push(to);}
                    }
                    int hop=destination;
                    while(parent[hop]>=0 && parent[hop]!=source && parent[hop]!=hop) hop=parent[hop];
                    nav.routeVillage=hop;
                }
            }
            if(nav.routeVillage>=0)
            {
                usePortal = false;
                leg=Game::VillageCenter(nav.routeVillage);
                // Individual road lanes, still inside the generation-cleared corridor.
                double lane=((int)(Game::Hash(n.id,17,631)%7)-3)*3.0;
                Game::Vec delta(leg.x-n.p.x,leg.y-n.p.y);
                if(std::abs(delta.x)>std::abs(delta.y)) leg.y+=lane; else leg.x+=lane;
            }
        }
        if (nav.next>=nav.points.size())
        {
            nav.points.clear();nav.next=0;
            if(nav.retry>0) return false;
            if(NpcNavigation::Clear(n.p,leg)) nav.points.push_back({{leg.x,leg.y}});
            else
            {
                if(searchBudget && *searchBudget<=0) return false;
                if(searchBudget) --*searchBudget;
                if(!NpcNavigation::Plan(n.p,leg,nav.points))
                {
                    ++nav.failures;nav.retry=1.0+(n.id%7)*.13;
                    return false;
                }
            }
        }
        // Consume short waypoints with the unused part of this tick's movement.
        const double travelSpeed = speed > 0 ? speed : (n.life.activity == Raiding ? 67 : 48);
        double remaining=std::min(dt,.25)*travelSpeed;
        while(remaining>1e-6 && nav.next<nav.points.size())
        {
            Game::Vec point(nav.points[nav.next][0],nav.points[nav.next][1]);
            double distance=Game::Distance(n.p,point);
            if(distance<.01) {++nav.next;continue;}
            double step=std::min(distance,remaining);
            Game::Vec next(n.p.x+(point.x-n.p.x)*step/distance,n.p.y+(point.y-n.p.y)*step/distance);
            if(!NpcNavigation::Clear(n.p,next))
            {
                nav.points.clear();nav.next=0;nav.retry=.3;++nav.failures;
                return false;
            }
            n.p=next;remaining-=step;
            if(step>=distance-1e-6) ++nav.next;
        }
        if (usePortal && nav.next == nav.points.size() && Game::Distance(n.p, leg) < .01)
        {
            n.p = portalExit;
            nav = {};
            // The next leg starts on the next tick, regardless of the remaining movement budget.
            return Game::VillageHallAt(n.p) == toHall && Game::Distance(n.p, goal) < arrivalDistance;
        }
        return fromHall == toHall && Game::Distance(n.p, goal) < arrivalDistance;
    }

    inline bool TickTreasuryRaid(Game::World& w, Game::Npc& n, double dt)
    {
        auto& life = n.life;
        if (life.job != Raider || life.target || life.activity == Recovering || life.gold >= SilverCap ||
            IsHeadman(w, n) || n.id == w.story.childId || n.id == w.player.spouseId)
        {
            return false;
        }
        const auto homeCenter = Game::VillageCenter(life.village);
        const int start = n.id % VillageCount;
        for (int i = 0; i < VillageCount; ++i)
        {
            const int target = (start + i) % VillageCount;
            if (target == life.village || target >= w.society.settledVillages ||
                Game::Distance(homeCenter, Game::VillageCenter(target)) > VillageSpacing * 1.01)
            {
                continue;
            }
            const auto& v = w.society.villages[target];
            if (w.society.elapsed < v.nextRaidAt || v.treasury <= TreasuryReserve)
            {
                continue;
            }
            const auto approach = Game::VillageVaultApproach(target);
            const auto previous = n.p;
            life.activity = Raiding;
            life.work = 0;
            if (!WithinTreasuryReach(n.p, target))
            {
                Move(n, approach, dt, &w.society.navigationBudget, 0, true, .5);
            }
            if (WithinTreasuryReach(n.p, target))
            {
                if (TreasuryWitness(w, target, n.p))
                {
                    CollectTreasuryFine(w, target, n.id, life.gold);
                }
                else
                {
                    const int amount = std::min(v.treasury / 2, SilverCap - life.gold);
                    TransferTreasuryLoot(w, target, n.id, life.gold, amount);
                }
            }
            UpdateTravelMotion(n, previous, approach);
            return true;
        }
        return false;
    }

    constexpr double WildlifeKnockbackDuration = .3;
    constexpr double WildlifeKnockbackSpeed = 120;
    constexpr double WildlifeKnockbackStep = 2;
    constexpr double WildlifeFleeDuration = 2;
    constexpr double WildlifeFleeSpeed = 84;

    inline bool IsWildlifeKnockbackActive(const Game::Npc& n)
    {
        return n.life.alive && n.wildlifeReaction.knockbackRemaining > 0;
    }

    inline void BeginWildlifeReaction(Game::Npc& n, Game::Vec attacker)
    {
        const double distance = Game::Distance(n.p, attacker);
        const auto away = distance > .001 ?
            Game::Vec{(n.p.x - attacker.x) / distance, (n.p.y - attacker.y) / distance} : Game::Vec{1, 0};
        n.wildlifeReaction = {away, {}, WildlifeKnockbackDuration, 0};
        n.life.navigation = {};
    }

    inline bool WildlifeReactionSegmentClear(Game::Vec from, Game::Vec to)
    {
        // Navigation sweeps buildings and terrain. Sweep the extra Walkable boxes as well.
        const auto hitsBox = [&](Game::Vec center, double halfWidth, double halfDepth)
        {
            double enter = 0, leave = 1;
            const auto clip = [&](double start, double end, double low, double high)
            {
                const double delta = end - start;
                if (std::abs(delta) < 1e-12) return start > low && start < high;
                const double first = (low - start) / delta, last = (high - start) / delta;
                enter = std::max(enter, std::min(first, last));
                leave = std::min(leave, std::max(first, last));
                return enter < leave;
            };
            return clip(from.x, to.x, center.x - halfWidth, center.x + halfWidth) &&
                clip(from.y, to.y, center.y - halfDepth, center.y + halfDepth);
        };
        if (!NpcNavigation::Clear(from, to) || hitsBox(Game::PlayerHouseCenter(), 39, 35)) return false;
        for (int village = 0; village < VillageCount; ++village)
        {
            if (!hitsBox(Game::VillageCenter(village), 275, 275)) continue;
            for (const auto& prop : Game::VillageProps(village))
                if (hitsBox(prop.position, prop.halfWidth, prop.halfDepth)) return false;
        }
        return true;
    }

    inline Game::Vec WildlifeFleeGoal(Game::Vec start, Game::Vec away)
    {
        constexpr double diagonal = .7071067811865476;
        const Game::Vec forward[] = {
            away,
            {(away.x - away.y) * diagonal, (away.y + away.x) * diagonal},
            {(away.x + away.y) * diagonal, (away.y - away.x) * diagonal}
        };
        const Game::Vec lateral[] = {{-away.y, away.x}, {away.y, -away.x}};
        const double reach = WildlifeFleeSpeed * WildlifeFleeDuration;
        const auto findGoal = [&](const auto& directions)
        {
            for (const double distance : {reach, reach / 2, reach / 4, reach / 8})
            {
                for (const auto direction : directions)
                {
                    const Game::Vec goal{start.x + direction.x * distance, start.y + direction.y * distance};
                    if (WildlifeReactionSegmentClear(start, goal)) return goal;
                }
            }
            return start;
        };
        const auto goal = findGoal(forward);
        // A perpendicular route still gains distance from the attacker when a wall blocks forward travel.
        return Game::Distance(start, goal) > 0 ? goal : findGoal(lateral);
    }

    inline bool TickWildlifeReaction(Game::World& w, Game::Npc& n, double dt)
    {
        auto& reaction = n.wildlifeReaction;
        if (!reaction.Active()) return false;

        const auto previous = n.p;
        const bool knockback = IsWildlifeKnockbackActive(n);
        if (knockback)
        {
            const double elapsed = std::min(reaction.knockbackRemaining, dt);
            reaction.knockbackRemaining -= elapsed;
            double remaining = elapsed * WildlifeKnockbackSpeed;
            while (remaining > 0)
            {
                const double step = std::min(remaining, WildlifeKnockbackStep);
                const Game::Vec next{n.p.x + reaction.away.x * step, n.p.y + reaction.away.y * step};
                if (!WildlifeReactionSegmentClear(n.p, next))
                {
                    reaction.knockbackRemaining = 0;
                    break;
                }
                n.p = next;
                remaining -= step;
            }
            if (reaction.knockbackRemaining <= 0)
            {
                reaction.fleeRemaining = WildlifeFleeDuration;
                reaction.fleeGoal = WildlifeFleeGoal(n.p, reaction.away);
                n.life.navigation = {};
            }
        }
        else
        {
            const double elapsed = std::min(reaction.fleeRemaining, dt);
            Move(n, reaction.fleeGoal, elapsed, &w.society.navigationBudget, WildlifeFleeSpeed, false);
            reaction.fleeRemaining -= elapsed;
            if (reaction.fleeRemaining <= 0)
            {
                reaction = {};
                n.life.navigation = {};
            }
        }
        const auto dx = n.p.x - previous.x, dy = n.p.y - previous.y;
        n.motion.Update(dx, dy, dx, dy, !knockback);
        return true;
    }

    inline void Attack(Game::World& w, Game::Npc& n, Game::Npc& victim)
    {
        if (n.life.cooldown > 0 || !victim.life.alive || Game::ResidentIndoors(w, victim))
        {
            return;
        }
        n.life.cooldown = 1.1;
        if (victim.life.target != n.id)
        {
            Record(w, Assault, n.id, victim.id);
        }
        float damage = 6.f + n.power * .13f + (n.ability == Game::Body ? 3 : Secondary(n, Game::Body) ? 1 : 0) +
                       NpcRangedDamageBonus(w, n);
        victim.life.health = std::max(0.f, victim.life.health - damage);
        GameAudio::Emit(GameAudio::Cue::ResidentHurt, victim.p.x, victim.p.y);
        victim.life.hitFlash = HitFlashDuration;
        victim.life.target = n.id;
        if (n.life.activity == Raiding)
        {
            ++w.society.raids;
        }
        if (victim.life.health <= 0)
        {
            Die(w, victim, n.id);
            n.life.target = 0;
        }
    }

    inline void Decide(Game::World& w, Game::Npc& n, bool playerPresent, bool allowRaiding = true)
    {
        auto& l = n.life;
        if (l.health < l.maxHealth * .35f || (l.goal == Vitality && l.health < l.maxHealth * .9f))
        {
            l.goal = Vitality;
            l.activity = Recovering;
            l.target = 0;
            return;
        }
        l.goal = (l.job == Seeker || (l.insight < 10 && n.echo[3] > n.echo[5])) ? Insight : Wealth;
        bool unsolicited = l.playerProvoked <= 0;
        if (l.target == -1 && (!playerPresent || Game::Distance(n.p, w.player.p) > 180 || l.playerChase >= 6 ||
                               TravelDistance(n.p, n.home) > VillageRadius + 360 ||
                               (unsolicited && (w.society.playerRaidGrace > 0 || Game::VillageAt(w.player.p) >= 0 ||
                                                w.society.gold <= 0))))
        {
            l.target = 0;
            l.playerChase = 0;
            l.playerRetry = 20;
            if (unsolicited)
            {
                w.society.playerRaidGrace = std::max(w.society.playerRaidGrace, 8.0);
            }
        }
        if (auto* target = Find(w, l.target))
        {
            if (!target->life.alive || Game::Distance(n.p, target->p) > 300 || Game::ResidentIndoors(w, *target))
            {
                l.target = 0;
            }
        }
        if (!l.target && ((allowRaiding && l.raidWeight > .6f) || l.job == Guardian))
        {
            double best = -1;
            for (const auto& target : w.npcs)
            {
                double d = Game::Distance(n.p, target.p);
                bool threat = target.life.activity == Raiding && target.life.target != 0;
                bool victim = target.life.gold > 5 && target.life.job != Raider && Game::VillageAt(target.p) < 0;
                if (target.id == n.id || !target.life.alive || target.id == w.story.childId || d > 230 ||
                    !(l.job == Guardian ? threat : victim) || Game::ResidentIndoors(w, target))
                {
                    continue;
                }
                double score = l.job == Guardian ? 230 - d : target.life.gold * l.raidWeight - d * .08;
                if (score > best)
                {
                    best = score;
                    l.target = target.id;
                }
            }
            if (!l.target && playerPresent && l.job != Guardian && l.raidWeight > .6f && n.relationship < 25 && l.playerRetry <= 0 &&
                w.society.playerRaidGrace <= 0 && Game::VillageAt(w.player.p) < 0 && Game::VillageAt(n.p) < 0 &&
                w.society.gold >= 15 && Game::Distance(n.p, w.player.p) < 85 &&
                Game::Distance(n.p, n.home) < VillageRadius + 280 && ClearSegment(n.p, w.player.p) &&
                std::none_of(
                    w.npcs.begin(),
                    w.npcs.end(),
                    [](const Game::Npc& other)
                    {
                        return other.life.alive && other.life.target == -1;
                    }
                ))
            {
                l.target = -1;
                l.playerChase = 0;
                l.cooldown = std::max(l.cooldown, 1.5);
            }
        }
        if (l.target)
        {
            l.activity = l.job == Guardian ? Patrolling : allowRaiding && l.raidWeight > .6f ? Raiding : Defending;
            return;
        }
        if (l.goods >= 6 && l.job != Merchant)
        {
            l.activity = Trading;
        }
        else if (l.job == Merchant)
        {
            l.activity = Travelling;
        }
        else if (l.job == Guardian || l.job == Raider)
        {
            l.activity = Patrolling;
        }
        else if (l.job == Healer)
        {
            l.activity = Healing;
        }
        else
        {
            l.activity = l.goal == Insight ? Studying : Hunting;
        }
    }

    inline Game::Vec NearbyPoint(const Game::Npc& n, Game::Vec center, double radius, unsigned sequence)
    {
        for (int attempt=0;attempt<16;++attempt)
        {
            unsigned h=Game::Hash(n.id,(int)sequence,701+attempt);
            double angle=(h%65536)*(6.283185307179586/65536);
            double distance=radius*(.3+((h>>16)%1000)/1428.0);
            Game::Vec p(center.x+std::cos(angle)*distance,center.y+std::sin(angle)*distance);
            if(Game::Walkable(p)) return p;
        }
        return Game::Walkable(center) ? center : n.home;
    }

    inline double HallVisitHour(int id)
    {
        return 8.5 + (id % 12) * .65;
    }

    inline void ScheduleHallVisit(const Game::World& w, Game::Npc& n)
    {
        auto& routine = n.life.routine;
        const double day = std::floor(w.time / Game::DayDurationSeconds);
        const double hour = Game::WorldHour(w.time);
        const double start = HallVisitHour(n.id);
        if (routine.leisureRemaining > 0 || routine.hallVisitDay == day || hour < start || hour >= start + 1.1)
        {
            return;
        }
        const int village = n.life.village;
        if (TravelDistance(n.p, Game::VillageHallEntrance(village)) > 700)
        {
            return;
        }
        constexpr int seatCount = Game::VillageHallSeatCount;
        for (int i = 0; i < seatCount; ++i)
        {
            const int index = (n.id + i) % seatCount;
            if (Game::ActiveHallSeat(w.player) == index && Game::VillageHallInterior(w.player.p, village))
            {
                continue;
            }
            const auto seat = Game::VillageHallRestSpot(village, index);
            const bool occupied = std::any_of(w.npcs.begin(), w.npcs.end(), [&](const Game::Npc& other)
            {
                if (other.id == n.id || !other.life.alive || other.life.village != village) return false;
                const auto& visit = other.life.routine;
                return visit.leisureRemaining > 0 && visit.leisureX == seat.x && visit.leisureY == seat.y;
            });
            if (occupied) continue;
            routine.hallVisitDay = day;
            // The shorter break timer starts once this resident reaches the bench.
            routine.leisureRemaining = 26;
            routine.leisureX = seat.x;
            routine.leisureY = seat.y;
            routine.strolling = true;
            ++routine.sequence;
            return;
        }
    }

    inline void BeginLeisure(Game::Npc& n)
    {
        auto& r=n.life.routine;
        unsigned h=Game::Hash(n.id,(int)++r.sequence,719);
        r.leisureRemaining=4+h%9;
        r.workRemaining=12+(h/17)%25;
        r.strolling=h%100>=40;
        r.leisureX=n.p.x;r.leisureY=n.p.y;
        if(r.strolling)
        {
            // Only pick reachable local walks. A break never abandons a long journey.
            for(int attempt=0;attempt<12;++attempt)
            {
                auto p=NearbyPoint(n,n.p,70+(h/31)%90,r.sequence+attempt);
                if(Game::Distance(n.p,p)>=24 && NpcNavigation::Clear(n.p,p))
                {r.leisureX=p.x;r.leisureY=p.y;return;}
            }
            r.strolling=false;
        }
    }

    inline Game::Vec TaskPoint(Game::Npc& n)
    {
        auto& l=n.life;auto& r=l.routine;
        if(r.taskActivity!=l.activity || l.navigation.failures>=3)
        {
            Game::Vec center=n.home;
            double radius=18;
            if(l.activity==Hunting) {center=Game::HuntingGround(l.village);radius=44;}
            if(l.activity==Studying) {center=Game::MeditationGround(l.village);radius=32;}
            if(l.activity==Travelling) {center=Game::VillageCenter(l.destination);radius=26;}
            if(l.activity==Patrolling) radius=160;
            bool finishSavedWork=r.taskActivity<0 && l.work>0 && Game::Distance(n.p,center)<radius+12;
            Game::Vec p=l.activity==Recovering ? n.home : finishSavedWork ? n.p : NearbyPoint(n,center,radius,++r.sequence);
            r.taskX=p.x;r.taskY=p.y;r.taskActivity=l.activity;
            l.navigation.failures=0;
        }
        return {r.taskX,r.taskY};
    }

    inline void KeepSpouseNearby(Game::World& w)
    {
        if (!w.player.spouseId || Game::HomeHours(w.time) || w.player.indoors)
        {
            return;
        }
        auto* spouse = Find(w, w.player.spouseId);
        if (!spouse || !spouse->life.alive || spouse->returningHome || spouse->wildlifeReaction.Active() ||
            IsHeadman(w, *spouse))
        {
            return;
        }
        const auto player = w.player.p;
        if (Game::VillageHallAt(player) >= 0 || Game::VillageHallAt(spouse->p) >= 0)
        {
            return;
        }
        const double distance = Game::Distance(player, spouse->p);
        if (distance <= Game::SpouseMaximumDistance)
        {
            return;
        }
        const Game::Vec direction((spouse->p.x - player.x) / distance, (spouse->p.y - player.y) / distance);
        for (double radius = Game::SpouseMaximumDistance - 18; radius >= 0; radius -= 18)
        {
            const Game::Vec point(player.x + direction.x * radius, player.y + direction.y * radius);
            if (Game::Walkable(point) && Game::VillageHallAt(point) < 0)
            {
                spouse->p = point;
                spouse->life.navigation = {};
                spouse->motion.Stop();
                return;
            }
        }
        spouse->p = player;
        spouse->life.navigation = {};
        spouse->motion.Stop();
    }

    inline void FinishHomeReturn(Game::Npc& npc, Game::Vec home)
    {
        npc.p = home;
        npc.wildlifeReaction = {};
        npc.followingPlayer = false;
        npc.life.target = 0;
        npc.life.activity = Resting;
        npc.life.navigation = {};
        npc.motion.Stop();
    }

    inline void FinishOvernightReturns(Game::World& w)
    {
        for (auto& npc : w.npcs)
        {
            if (!npc.life.alive) continue;
            FinishHomeReturn(npc, Game::NightHome(w, npc));
            npc.returningHome = false;
        }
    }

    inline bool UpdateHomeReturn(Game::World& w, Game::Npc& npc, double dt)
    {
        const double hour = Game::WorldHour(w.time);
        const bool morning = hour >= 7 && hour < 12;
        if (morning)
        {
            npc.returningHome = false;
            return false;
        }

        constexpr double walkSpeed = 66, hurrySpeed = 140;
        const auto home = Game::NightHome(w, npc);
        const double distance = TravelDistance(npc.p, home);
        const bool atHome = Game::VillageHallAt(npc.p) == Game::VillageHallAt(home) && distance < 12;
        const double timeLeft = (Game::HomeDeadlineHour - hour) * Game::DayDurationSeconds / 24;
        // Allow for detours around buildings and time waiting for a path search.
        const double travelEstimate = distance * 1.5 / walkSpeed + 3;
        if (!npc.returningHome && !Game::HomeHours(w.time) && timeLeft > travelEstimate)
        {
            return false;
        }
        npc.returningHome = true;
        npc.followingPlayer = false;
        auto& life = npc.life;
        life.target = 0;
        const bool deadlinePassed = hour >= Game::HomeDeadlineHour ||
            (hour < 7 && w.time >= Game::DayDurationSeconds);
        if (atHome || deadlinePassed)
        {
            // Resolve unfinished routes at the deadline, including when loading a late save.
            if (life.activity != Resting || !atHome) FinishHomeReturn(npc, home);
            life.health = std::min(life.maxHealth, life.health + (float)(dt * 2));
            return true;
        }

        const auto previous = npc.p;
        const double speed = hour < 7 ? walkSpeed :
            std::min(hurrySpeed, std::max(walkSpeed, distance * 1.25 / std::max(1.0, timeLeft)));
        life.activity = Travelling;
        if (Move(npc, home, dt, &w.society.navigationBudget, speed))
        {
            FinishHomeReturn(npc, home);
        }
        else
        {
            UpdateTravelMotion(npc, previous, home, speed > walkSpeed * 1.25);
        }
        return true;
    }

    inline double HeadmanErrandHour(int village)
    {
        return 11.0 + village * .75;
    }

    inline void TickHeadmanDuty(Game::World& w, Game::Npc& n, double dt)
    {
        const int village = n.life.village;
        const double start = HeadmanErrandHour(village);
        const double hour = Game::WorldHour(w.time);
        const bool onErrand = hour >= start && hour < start + 2;
        const auto goal = onErrand ? Game::VillageShopEntrance(village) : Game::VillageHeadmanDesk(village);
        const auto previous = n.p;
        n.followingPlayer = false;
        n.life.work = 0;
        const bool arrived = Move(n, goal, dt, &w.society.navigationBudget, 48, true, 5);
        n.life.activity = arrived ? Patrolling : Travelling;
        const auto facingPoint = arrived && !onErrand ? Game::Vec(n.p.x, n.p.y - 1) : goal;
        UpdateTravelMotion(n, previous, facingPoint);
    }

    inline void TickNpc(Game::World& w, Game::Npc& n, double dt, bool playerPresent, bool talking = false)
    {
        InitializeNpc(n, &w.society);
        auto& l = n.life;
        if (!l.alive)
        {
            return;
        }
        l.cooldown = std::max(0.0, l.cooldown - dt);
        l.playerRetry = std::max(0.0, l.playerRetry - dt);
        l.playerProvoked = std::max(0.0, l.playerProvoked - dt);
        l.playerChase = l.target == -1 ? l.playerChase + dt : 0;
        if (TickWildlifeReaction(w, n, dt))
        {
            return;
        }
        const bool headman = IsHeadman(w, n);
        if (talking && n.id == w.player.spouseId && !headman)
        {
            n.motion.Update(w.player.p.x - n.p.x, w.player.p.y - n.p.y, 0, 0);
            return;
        }
        if (UpdateHomeReturn(w, n, dt))
        {
            return;
        }
        if (talking && !l.target)
        {
            n.motion.Update(w.player.p.x - n.p.x, w.player.p.y - n.p.y, 0, 0);
            return;
        }
        if (n.id == w.player.spouseId && !headman)
        {
            const int npcHall = Game::VillageHallAt(n.p);
            const int playerHall = Game::VillageHallAt(w.player.p);
            const double distance = TravelDistance(n.p, w.player.p);
            const double threshold = n.followingPlayer ? Game::SpouseSettleDistance : Game::SpouseFollowDistance;
            const bool shouldFollow = playerPresent && (npcHall != playerHall || distance > threshold);
            if (n.followingPlayer != shouldFollow) l.navigation = {};
            n.followingPlayer = shouldFollow;
            if (w.player.indoors || n.followingPlayer)
            {
                const auto previous = n.p;
                l.target = 0;
                l.activity = Travelling;
                const double catchUpSpeed = (distance - Game::SpouseFollowDistance) * .5;
                const double speed = 108 + std::min(40.0, std::max(0.0, catchUpSpeed));
                Move(n, w.player.p, dt, &w.society.navigationBudget, speed,
                     w.player.indoors || npcHall >= 0 || playerHall >= 0);
                UpdateTravelMotion(n, previous, w.player.p, speed >= 120);
                return;
            }
        }
        if (l.movingTo >= 0 && l.health >= l.maxHealth * .35f && !l.target)
        {
            l.activity = Travelling;
            Game::Vec goal = Game::VillageCenter(l.movingTo), previous = n.p;
            if (Move(n, goal, dt, &w.society.navigationBudget))
            {
                std::array<bool, HousingCapacity> occupied = {};
                for (const auto& other : w.npcs)
                {
                    if (other.life.alive && other.life.village == l.movingTo && other.life.houseLot >= 0)
                    {
                        occupied[other.life.houseLot] = true;
                    }
                }
                for (int lot = 0; lot < HousingCapacity; ++lot)
                {
                    if (occupied[lot])
                    {
                        continue;
                    }
                    const int origin = l.village;
                    l.village = l.destination = l.movingTo;
                    l.houseLot = lot;
                    n.home = Game::HouseEntrance(l.village, lot);
                    ApplyDefenseChange(l, w.society.villages[l.village].defenseTech -
                                          w.society.villages[origin].defenseTech);
                    if (w.society.villages[origin].headmanId == n.id) EnsureHeadman(w, origin);
                    if (!w.society.villages[l.village].headmanId) EnsureHeadman(w, l.village);
                    Record(w, MigrationCompleted, n.id, 0, l.village);
                    std::cout << "[Migration] npc=" << n.id << " arrivedVillage=" << l.village << " house=" << lot
                              << '\n';
                    break;
                }
                l.movingTo = -1;
                l.migrationCooldown = w.society.elapsed + 180;
            }
            UpdateTravelMotion(n, previous, goal);
            return;
        }
        Decide(w, n, playerPresent, !headman);
        if (headman && !l.target && l.activity != Recovering)
        {
            TickHeadmanDuty(w, n, dt);
            return;
        }
        if (TickTreasuryRaid(w, n, dt))
        {
            return;
        }
        Game::Vec previous = n.p;
        Game::Vec goal = n.home;
        auto& routine=l.routine;
        if(routine.workRemaining<0)
        {
            unsigned seed=Game::Hash(n.id,0,739);
            routine.workRemaining=l.work>0 ? 12 : seed%4==0 ? 0 : 8+seed%29;
        }
        if (l.target)
        {
            auto* victim = Find(w, l.target);
            goal = victim ? victim->p : w.player.p;
            if (Game::Distance(n.p, goal) > 25 || Game::VillageHallAt(n.p) != Game::VillageHallAt(goal) ||
                !ClearSegment(n.p, goal))
            {
                Move(n, goal, dt, &w.society.navigationBudget);
            }
            else if (victim)
            {
                Attack(w, n, *victim);
            }
            else if (playerPresent && l.cooldown <= 0 && w.society.playerHitRecovery <= 0)
            {
                l.cooldown = 2.5;
                w.society.playerHitRecovery = 1.5;
                float damage = (l.playerProvoked > 0 ? 6 + n.power * .1f : 3 + n.power * .03f) +
                               NpcRangedDamageBonus(w, n);
                damage *= Game::EquipmentDamageTakenMultiplier(w.player);
                w.player.health = std::max(0.f, w.player.health - damage);
                GameAudio::Emit(GameAudio::Cue::PlayerHurt, w.player.p.x, w.player.p.y);
                if (l.activity == Raiding)
                {
                    ++w.society.raids;
                }
                if (w.player.health <= 0)
                {
                    int stolen = std::min(w.society.gold, SilverCap - l.gold);
                    w.society.gold -= stolen;
                    l.gold += stolen;
                    Record(w, Killed, n.id, 0, stolen);
                    Game::Die(w, Story::VillageRaid);
                    // Game::Die may grow npcs: the caller must not keep this reference.
                    return;
                }
            }
        }
        else
        {
            goal=TaskPoint(n);
            bool urgent=l.activity==Recovering;
            if (!urgent) ScheduleHallVisit(w, n);
            bool journey=l.activity==Travelling && TravelDistance(n.p,goal)>80 && routine.leisureRemaining<=0;
            if(!urgent && !journey)
            {
                routine.workRemaining=std::max(0.0,routine.workRemaining-dt);
                bool settled=Game::Distance(n.p,goal)<12 || Game::Distance(n.p,n.home)<12;
                if(routine.leisureRemaining<=0 && routine.workRemaining<=0 && settled) BeginLeisure(n);
                if(routine.leisureRemaining>0)
                {
                    routine.leisureRemaining=std::max(0.0,routine.leisureRemaining-dt);
                    l.activity=routine.strolling ? Wandering : Resting;
                    goal={routine.leisureX,routine.leisureY};
                    const bool hallVisit = Game::VillageHallInterior(goal, l.village);
                    if (routine.strolling && Move(n, goal, dt, &w.society.navigationBudget, 0, true, hallVisit ? 3 : 12))
                    {
                        routine.strolling = false;
                        if (hallVisit)
                        {
                            routine.leisureRemaining = 4 + Game::Hash(n.id, (int)routine.sequence, 719) % 9;
                            l.activity = Resting;
                        }
                    }
                    l.work=0;
                    UpdateTravelMotion(n, previous, goal);
                    return;
                }
            }
            bool arrived = Move(n, goal, dt, &w.society.navigationBudget);
            if (arrived)
            {
                l.work = l.activity == Recovering ? 0 : l.work + dt;
                if (l.activity == Recovering)
                {
                    l.health = std::min(l.maxHealth, l.health + (float)dt * 5);
                    if (l.health > l.maxHealth * .9f)
                    {
                        l.goal = Wealth;
                    }
                }
                else if (l.work >= WorkInterval)
                {
                    l.work = 0;
                    if (l.activity == Hunting)
                    {
                        l.goods = std::min(1000, l.goods + (n.ability == Game::Sense ? 3 : 2));
                        l.health = std::max(1.f, l.health - 7);
                        const float cap = 200.f + w.society.villages[l.village].defenseTech * DefenseHealthPerLevel;
                        l.maxHealth = std::min(cap, l.maxHealth + .5f);
                        n.power = std::min(100, n.power + 1);
                        n.echo[0] = std::min(1000000, n.echo[0] + 1);
                        Record(w, HuntCompleted, n.id, 0, 2);
                        routine.workRemaining=0;routine.taskActivity=-1;
                    }
                    else if (l.activity == Trading)
                    {
                        Sell(w, n, l.village);
                        routine.workRemaining=0;
                    }
                    else if (l.activity == Travelling)
                    {
                        auto& market = w.society.villages[l.destination];
                        Sell(w, n, l.destination);
                        int quantity =
                            std::min({6, market.stock, l.gold / 2, 1000 - l.goods, (1000000 - market.treasury) / 2});
                        l.gold -= quantity * 2;
                        l.goods += quantity;
                        market.stock -= quantity;
                        market.treasury += quantity * 2;
                        if (quantity)
                        {
                            Record(w, GoodsBought, n.id, 0, quantity);
                        }
                        l.destination = (l.destination + 1) % VillageCount;
                        routine.taskActivity=-1;
                    }
                    else if (l.activity == Studying)
                    {
                        l.insight = std::min(10000, l.insight + 1);
                        n.echo[3] = std::min(1000000, n.echo[3] + 1);
                        if (l.insight % 5 == 0)
                        {
                            n.power = std::min(100, n.power + 3);
                            Record(w, Enlightened, n.id, 0, l.insight);
                        }
                        routine.workRemaining=0;routine.taskActivity=-1;
                    }
                    else if (l.activity == Healing)
                    {
                        for (auto& patient : w.npcs)
                        {
                            if (patient.life.alive && patient.life.health < patient.life.maxHealth &&
                                Game::Distance(n.p, patient.p) < 100)
                            {
                                float healing = n.ability == Game::Life ? 24.f : Secondary(n, Game::Life) ? 18.f : 16.f;
                                patient.life.health = std::min(patient.life.maxHealth, patient.life.health + healing);
                                n.echo[1] = std::min(1000000, n.echo[1] + 1);
                                l.insight = std::min(10000, l.insight + 1);
                                Record(w, AidGiven, n.id, patient.id, 16);
                                break;
                            }
                        }
                        routine.workRemaining=0;
                    }
                    else if(l.activity==Patrolling) {routine.workRemaining=0;routine.taskActivity=-1;}
                }
            }
            else
            {
                l.work = 0;
            }
        }
        UpdateTravelMotion(n, previous, goal);
    }

    inline void ExchangeNews(Game::World& w)
    {
        auto& s = w.society;
        for (auto it = s.letters.begin(); it != s.letters.end();)
        {
            if (it->arrival > s.elapsed)
            {
                ++it;
                continue;
            }
            auto& destination = s.villages[it->to].news[it->origin];
            if (it->news.time > destination.time)
            {
                destination = it->news;
            }
            for (auto& rumor : s.rumors)
            {
                if (rumor.id == it->rumorId)
                {
                    rumor.reachMask |= 1 << it->to;
                }
            }
            Record(w, LetterDelivered, 0, 0, it->to);
            std::cout << "[Mail] from=" << it->from << " to=" << it->to << " origin=" << it->origin
                      << " rumor=" << it->rumorId << '\n';
            it = s.letters.erase(it);
        }
        if (s.elapsed >= s.nextNews)
        {
            s.nextNews = s.elapsed + 30;
            for (int v = 0; v < VillageCount; ++v)
            {
                News local;
                local.time = s.elapsed;
                local.stock = s.villages[v].stock;
                int raiders = 0;
                for (const auto& npc : w.npcs)
                {
                    if (npc.life.alive && npc.life.village == v)
                    {
                        ++local.residents;
                        raiders += npc.life.raidWeight > .6f;
                    }
                }
                local.danger = local.residents ? (float)raiders / local.residents : 0;
                s.villages[v].news[v] = local;
                for (int to = 0; to < VillageCount; ++to)
                {
                    double distance = Game::Distance(Game::VillageCenter(v), Game::VillageCenter(to));
                    if (to == v || distance > VillageSpacing * 1.01)
                    {
                        continue;
                    }
                    for (int origin = 0; origin < VillageCount && s.letters.size() < 1024; ++origin)
                    {
                        const auto& news = s.villages[v].news[origin];
                        if (news.time < 0 || news.time <= s.villages[to].news[origin].time)
                        {
                            continue;
                        }
                        Letter letter;
                        letter.from = v;
                        letter.to = to;
                        letter.origin = origin;
                        letter.arrival = s.elapsed + distance / 48;
                        letter.news = news;
                        s.letters.push_back(letter);
                    }
                }
            }
        }
        // Positions do not change during news exchange. Use spatial buckets, retaining
        // original vector order so same-tick propagation remains deterministic.
        using NewsCell = std::pair<std::int64_t, std::int64_t>;
        std::map<NewsCell, std::vector<size_t>> nearby;
        const auto cellOf = [](Game::Vec p) -> NewsCell
        {
            return {(std::int64_t)std::floor(p.x / 65), (std::int64_t)std::floor(p.y / 65)};
        };
        for (size_t i = 0; i < w.npcs.size(); ++i)
        {
            if (w.npcs[i].life.alive) nearby[cellOf(w.npcs[i].p)].push_back(i);
        }
        std::vector<size_t> visitors;
        for (auto& npc : w.npcs)
        {
            auto& life = npc.life;
            if (!life.alive)
            {
                continue;
            }
            life.known[life.village] = s.villages[life.village].news[life.village];
            visitors.clear();
            const auto cell = cellOf(npc.p);
            for (int dy = -1; dy <= 1; ++dy)
            {
                for (int dx = -1; dx <= 1; ++dx)
                {
                    auto found = nearby.find({cell.first + dx, cell.second + dy});
                    if (found != nearby.end())
                        visitors.insert(visitors.end(), found->second.begin(), found->second.end());
                }
            }
            std::sort(visitors.begin(), visitors.end());
            for (size_t index : visitors)
            {
                const auto& visitor = w.npcs[index];
                if (!visitor.life.alive || Game::Distance(npc.p, visitor.p) > 65)
                {
                    continue;
                }
                for (int origin = 0; origin < VillageCount; ++origin)
                {
                    if (visitor.life.known[origin].time > life.known[origin].time)
                    {
                        life.known[origin] = visitor.life.known[origin];
                    }
                }
            }
            int here = Game::VillageAt(npc.p);
            if (here >= 0 && Game::Distance(npc.p, Game::VillageCenter(here)) < 140)
            {
                for (int origin = 0; origin < VillageCount; ++origin)
                {
                    auto& bulletin = s.villages[here].news[origin];
                    if (life.known[origin].time > bulletin.time)
                    {
                        bulletin = life.known[origin];
                    }
                    else
                    {
                        life.known[origin] = bulletin;
                    }
                }
                for (auto& rumor : s.rumors)
                {
                    if (rumor.id == life.carriedRumor)
                    {
                        rumor.reachMask |= 1 << here;
                    }
                    if (rumor.reachMask & (1 << here))
                    {
                        life.carriedRumor = std::max(life.carriedRumor, rumor.id);
                    }
                }
            }
            if (life.movingTo >= 0 || life.target || life.migrationCooldown > s.elapsed ||
                npc.id == w.story.childId || IsHeadman(w, npc))
            {
                continue;
            }
            life.migrationCooldown = s.elapsed + 60 + npc.id % 30;
            auto score = [&](int v)
            {
                const auto& news = life.known[v];
                if (news.time < 0 || s.elapsed - news.time > 180)
                {
                    return -100.0;
                }
                double affinity = life.raidWeight > .6f ? news.danger : -news.danger;
                double opportunity = (double)news.stock / std::max(1, news.residents) / 20;
                if (life.job == Seeker && (v == 3 || v == 6))
                {
                    affinity += .5;
                }
                for (const auto& rumor : s.rumors)
                {
                    if (((here >= 0 && (rumor.reachMask & (1 << here))) || rumor.id == life.carriedRumor) &&
                        rumor.village == v && s.elapsed - rumor.time < 180)
                    {
                        affinity -= life.raidWeight > .6f ? 0 : .3;
                    }
                }
                return affinity + std::min(1.0, opportunity);
            };
            // Only settlements described by delivered news can be considered.
            int best = life.village;
            double threshold = score(best) + .35;
            if (life.known[best].time < 0)
            {
                continue;
            }
            for (int v = 0; v < VillageCount; ++v)
            {
                double value = score(v);
                if (value <= threshold)
                {
                    continue;
                }
                int reserved = 0;
                for (const auto& other : w.npcs)
                {
                    reserved += other.life.alive && (other.life.village == v || other.life.movingTo == v);
                }
                if (reserved >= HousingCapacity)
                {
                    continue;
                }
                best = v;
                threshold = value;
            }
            if (best != life.village)
            {
                life.movingTo = life.destination = best;
                Record(w, MigrationStarted, npc.id, 0, best);
                std::cout << "[Migration] npc=" << npc.id << " from=" << life.village << " to=" << best
                          << " newsTime=" << life.known[best].time << '\n';
            }
        }
    }

    inline void UpdateVillageEconomy(Game::World& w, bool playerPresent)
    {
        constexpr double techInterval = Game::DayDurationSeconds / 2;
        const int playerVillage = playerPresent && w.player.health > 0 ? Game::VillageAt(w.player.p) : -1;
        for (int index = 0; index < w.society.settledVillages; ++index)
        {
            auto& v = w.society.villages[index];
            // Start a fresh interval on legacy loads. Time jumps never back-bill.
            if (v.nextTaxAt == 0 || w.time >= v.nextTaxAt)
            {
                const bool due = v.nextTaxAt > 0;
                v.nextTaxAt = w.time + Game::DayDurationSeconds;
                if (due)
                {
                    const int before = v.treasury;
                    for (auto& npc : w.npcs)
                    {
                        auto& life = npc.life;
                        if (life.alive && life.village == index && life.gold > ResidentTaxReserve)
                        {
                            const int tax = std::min({ResidentTax, life.gold - ResidentTaxReserve,
                                                      SilverCap - v.treasury});
                            life.gold -= tax;
                            v.treasury += tax;
                        }
                    }
                    if (index == playerVillage && w.society.gold > PlayerLevyReserve)
                    {
                        const int levy = std::min({PlayerLevy, w.society.gold - PlayerLevyReserve,
                                                   SilverCap - v.treasury});
                        w.society.gold -= levy;
                        v.treasury += levy;
                    }
                    if (v.treasury > before)
                    {
                        Record(w, TaxesCollected, v.headmanId, index, v.treasury - before);
                    }
                }
            }
            if (v.nextTechAt == 0 || w.time >= v.nextTechAt)
            {
                const bool due = v.nextTechAt > 0;
                v.nextTechAt = w.time + techInterval;
                // Raise the least-developed branch first, with a stable tie order.
                const auto branches = {&v.armsTech, &v.defenseTech, &v.tradeTech};
                auto* branch = *std::min_element(branches.begin(), branches.end(),
                                                 [](const int* a, const int* b) { return *a < *b; });
                const int cost = 120 + *branch * 80;
                if (due && v.headmanId && *branch < VillageTechCap && v.treasury >= TreasuryReserve + cost)
                {
                    v.treasury -= cost;
                    ++*branch;
                    if (branch == &v.defenseTech)
                    {
                        for (auto& resident : w.npcs)
                        {
                            if (resident.life.alive && resident.life.village == index)
                            {
                                ApplyDefenseChange(resident.life, 1);
                            }
                        }
                    }
                    Record(w, VillageTechUpgraded, v.headmanId, index, cost);
                }
            }
        }
    }

    inline void Update(Game::World& w, double dt, bool playerPresent, int conversationNpc = 0)
    {
        if (!std::isfinite(dt) || dt <= 0)
        {
            return;
        }
        Initialize(w);
        // Advance feedback once per frame, independently of NPC tick order and AI cadence.
        for (auto& n : w.npcs)
            n.life.hitFlash = std::max(0.f, n.life.hitFlash - (float)dt);
        auto& s = w.society;
        s.accumulator += std::min(dt, .25);
        while (s.accumulator + 1e-9 >= .1)
        {
            s.accumulator = std::max(0.0, s.accumulator - .1);
            s.elapsed += .1;
            ++s.ticks;
            UpdateVillageEconomy(w, playerPresent);
            s.navigationBudget = 4;
            if (s.ticks % 10 == 0)
            {
                ExchangeNews(w);
            }
            s.playerCooldown = std::max(0.0, s.playerCooldown - .1);
            if (playerPresent)
            {
                s.playerRaidGrace = std::max(0.0, s.playerRaidGrace - .1);
                s.playerHitRecovery = std::max(0.0, s.playerHitRecovery - .1);
            }
            for (auto& village : s.villages)
            {
                village.production += .1;
                if (village.production >= 20)
                {
                    village.production -= 20;
                    const int supply = Game::WeatherRestock(Game::WeatherAt(w.time)) + 4 * village.tradeTech;
                    village.stock = std::min(1000, village.stock + supply);
                    int index = (int)(&village - s.villages.data());
                    for (auto& n : w.npcs)
                    {
                        if (n.life.alive && n.life.village == index && n.life.gold >= 4 && village.stock > 0 &&
                            village.treasury <= 999996)
                        {
                            n.life.gold -= 4;
                            village.treasury += 4;
                            --village.stock;
                            n.life.health = std::min(n.life.maxHealth, n.life.health + 5);
                        }
                    }
                }
            }
            // Index iteration is deliberate: a player death can append a successor during this tick.
            const size_t count = w.npcs.size();
            for (size_t i = 0; i < count; ++i)
            {
                const bool talking = playerPresent && conversationNpc > 0 && w.npcs[i].id == conversationNpc;
                TickNpc(w, w.npcs[i], .1, playerPresent, talking);
            }
            Births(w);
            w.dirty = true;
        }
        if (s.elapsed >= s.logAt)
        {
            s.logAt = s.elapsed + 10;
            size_t alive = 0;
            size_t playerPursuers = 0;
            long long gold = s.gold;
            std::array<int, ActivityCount> activities = {};
            for (const auto& n : w.npcs)
            {
                gold += n.life.gold;
                if (n.life.alive)
                {
                    ++alive;
                    playerPursuers += n.life.target == -1;
                    ++activities[n.life.activity];
                }
            }
            for (const auto& village : s.villages)
            {
                gold += village.treasury;
            }
            std::cout << "[World] tick=" << s.ticks << " alive=" << alive << " records=" << w.npcs.size()
                      << " hunting=" << activities[Hunting]
                      << " trading=" << activities[Trading] + activities[Travelling]
                      << " fighting=" << activities[Raiding] << " studying=" << activities[Studying]
                      << " trades=" << s.trades << " raidHits=" << s.raids << " deaths=" << s.deaths
                      << " totalGold=" << gold << " playerPursuers=" << playerPursuers
                      << " playerRaidGrace=" << s.playerRaidGrace << " simulationHz=10\n";
        }
    }

    inline bool CanTrade(const Game::World& w, const Game::Npc& n)
    {
        return n.life.alive && n.life.job == Merchant && n.life.target == 0 && n.relationship >= 0 &&
               Game::Distance(n.p, w.player.p) < 70 && Game::VillageAt(n.p) >= 0 &&
               Game::VillageAt(n.p) == Game::VillageAt(w.player.p);
    }

    inline std::array<int, 4> MerchantEquipment(const Game::Npc& n)
    {
        const int start = static_cast<unsigned>(n.id) % Game::EquipmentItemCount;
        std::array<int, 4> stock = {};
        for (int i = 0; i < static_cast<int>(stock.size()); ++i)
        {
            stock[i] = Game::FirstEquipmentItem + (start + i * 4) % Game::EquipmentItemCount;
        }
        return stock;
    }

    inline int MerchantEquipmentPrice(int item)
    {
        const auto* offer = Game::EquipmentOffer(item);
        return offer ? std::max(1, (offer->price * 83 + 50) / 100) : 0;
    }

    inline int MerchantEquipmentPrice(const Game::World& w, int item)
    {
        return Game::WeatherPrice(MerchantEquipmentPrice(item), Game::WeatherAt(w.time));
    }

    inline bool CanBuyEquipment(const Game::World& w, const Game::Npc& n, int item)
    {
        const int price = MerchantEquipmentPrice(w, item);
        if (!price || w.player.indoors || !CanTrade(w, n) || !Game::CanAddEquipment(w.player, item) ||
            w.society.gold < price || n.life.gold > 1000000 - price)
        {
            return false;
        }
        const auto stock = MerchantEquipment(n);
        return std::find(stock.begin(), stock.end(), item) != stock.end();
    }

    inline bool PlayerBuyEquipment(Game::World& w, Game::Npc& n, int item)
    {
        if (!CanBuyEquipment(w, n, item))
        {
            return false;
        }
        const int price = MerchantEquipmentPrice(w, item);
        w.society.gold -= price;
        n.life.gold += price;
        w.player.ownedEquipment[item - Game::FirstEquipmentItem] = true;
        w.player.inventory = Game::InventoryLayout(w.player);
        ++w.society.trades;
        Record(w, GoodsBought, 0, n.id, 1);
        Affinity::Apply(w, n, Affinity::Trade);
        return true;
    }

    inline int PotionPrice(const Game::World& w)
    {
        return Game::WeatherPrice(9, Game::WeatherAt(w.time));
    }

    inline bool CanBuyPotion(const Game::World& w, int village)
    {
        return village >= 0 && village < VillageCount && Game::NearbyVillageShop(w) == village &&
            w.society.gold >= PotionPrice(w) && Game::CanAddPotion(w.player);
    }

    inline bool PlayerBuyPotion(Game::World& w, int village)
    {
        if (!CanBuyPotion(w, village)) return false;
        const int price = PotionPrice(w);
        w.society.gold -= price;
        auto& treasury = w.society.villages[village].treasury;
        treasury = std::min(SilverCap, treasury + price);
        ++w.player.potions;
        w.player.inventory = Game::InventoryLayout(w.player);
        w.dirty = true;
        return true;
    }

    inline int MarketEquipmentPrice(const Game::World& w, int item)
    {
        const auto* offer = Game::EquipmentOffer(item);
        return offer ? Game::WeatherPrice(offer->price, Game::WeatherAt(w.time)) : 0;
    }

    inline bool CanBuyMarketEquipment(const Game::World& w, int village, int item)
    {
        const int price = MarketEquipmentPrice(w, item);
        return price > 0 && village >= 0 && village < VillageCount && Game::NearbyVillageShop(w) == village &&
            w.society.gold >= price && Game::CanAddEquipment(w.player, item);
    }

    inline bool PlayerBuyMarketEquipment(Game::World& w, int village, int item)
    {
        if (!CanBuyMarketEquipment(w, village, item))
        {
            return false;
        }
        w.society.gold -= MarketEquipmentPrice(w, item);
        w.player.ownedEquipment[item - Game::FirstEquipmentItem] = true;
        w.player.inventory = Game::InventoryLayout(w.player);
        ++w.society.trades;
        Record(w, GoodsBought, 0, 0, 1);
        return true;
    }

    inline int MarketEquipmentSalePrice(int item)
    {
        const auto* offer = Game::EquipmentOffer(item);
        return offer ? offer->price / 2 : 0;
    }

    inline int MarketEquipmentSalePrice(const Game::World& w, int item)
    {
        return Game::WeatherPrice(MarketEquipmentSalePrice(item), Game::WeatherAt(w.time));
    }

    inline bool CanSellMarketEquipment(const Game::World& w, int village, int item)
    {
        const int price = MarketEquipmentSalePrice(w, item);
        return price > 0 && village >= 0 && village < VillageCount && Game::NearbyVillageShop(w) == village &&
            w.society.gold <= 1000000 - price && Game::InventoryQuantity(w.player, item) > 0;
    }

    inline bool PlayerSellMarketEquipment(Game::World& w, int village, int item)
    {
        if (!CanSellMarketEquipment(w, village, item))
        {
            return false;
        }
        w.society.gold += MarketEquipmentSalePrice(w, item);
        w.player.ownedEquipment[item - Game::FirstEquipmentItem] = false;
        w.player.inventory = Game::InventoryLayout(w.player);
        ++w.society.trades;
        Record(w, GoodsSold, 0, 0, 1);
        return true;
    }

    inline int BreadPrice(const Game::World& w)
    {
        return Game::WeatherPrice(4, Game::WeatherAt(w.time));
    }

    inline int HerbSalePrice(const Game::World& w)
    {
        return Game::WeatherPrice(3, Game::WeatherAt(w.time));
    }

    inline bool CanPlayerTrade(const Game::World& w, const Game::Npc& n, bool buy)
    {
        if (!CanTrade(w, n)) return false;
        const int price = buy ? BreadPrice(w) : HerbSalePrice(w);
        return buy ? n.life.goods > 0 && w.society.gold >= price && n.life.gold <= SilverCap - price &&
                         w.player.bread < 1000 :
                     w.player.herbs > 0 && n.life.gold >= price && n.life.goods < 1000 &&
                         w.society.gold <= SilverCap - price;
    }

    inline bool PlayerTrade(Game::World& w, Game::Npc& n, bool buy)
    {
        if (!CanPlayerTrade(w, n, buy)) return false;
        if (buy)
        {
            const int price = BreadPrice(w);
            --n.life.goods;
            ++w.player.bread;
            w.society.gold -= price;
            n.life.gold += price;
        }
        else
        {
            const int price = HerbSalePrice(w);
            --w.player.herbs;
            ++n.life.goods;
            w.society.gold += price;
            n.life.gold -= price;
        }
        ++w.society.trades;
        Record(w, buy ? GoodsBought : GoodsSold, 0, n.id, 1);
        Affinity::Apply(w, n, Affinity::Trade);
        return true;
    }

    inline bool PlayerAttack(Game::World& w, int id)
    {
        auto* n = Find(w, id);
        if (!n || !n->life.alive || w.society.playerCooldown > 0 || Game::Distance(n->p, w.player.p) > 65 ||
            Game::ResidentIndoors(w, *n) ||
            !HallResidentVisible(Game::VillageHallAt(w.player.p), n->p) ||
            !ClearSegment(w.player.p, n->p) || (id == w.story.childId && !w.story.childComplete))
        {
            return false;
        }
        w.society.playerCooldown = .65;
        Affinity::Apply(w, *n, Affinity::Attack);
        n->life.target = -1;
        n->life.playerProvoked = 12;
        n->life.playerChase = 0;
        n->life.cooldown = std::max(n->life.cooldown, .8);
        const float damage = 22.f * Game::EquipmentDamageMultiplier(w.player);
        n->life.health = std::max(0.f, n->life.health - damage);
        GameAudio::Emit(GameAudio::Cue::Attack, w.player.p.x, w.player.p.y);
        GameAudio::Emit(GameAudio::Cue::ResidentHurt, n->p.x, n->p.y);
        n->life.hitFlash = HitFlashDuration;
        w.player.echo[0] += 2;
        ++w.player.echo[5];
        Record(w, Assault, 0, id, (int)std::lround(damage));
        for (auto& guard : w.npcs)
        {
            if (guard.life.alive && guard.life.job == Guardian && Game::Distance(guard.p, w.player.p) < 200)
            {
                guard.life.target = -1;
                guard.life.playerProvoked = 12;
                guard.life.playerChase = 0;
                guard.life.cooldown = std::max(guard.life.cooldown, .8);
            }
        }
        if (n->life.health <= 0)
        {
            Die(w, *n, 0);
        }
        return true;
    }

    inline std::wstring Status(const Game::Npc& n)
    {
        const auto& l = n.life;
        return std::wstring(JobName(l.job)) + L" / " + ActivityName(l.activity) + L" / " + GoalName(l.goal) +
               L"\n\uccb4\ub825 " + std::to_wstring((int)l.health) + L"/" + std::to_wstring((int)l.maxHealth) +
               L"  \uc740\ud654 " + std::to_wstring(l.gold) + L"  \ubb3c\ud488 " + std::to_wstring(l.goods) +
               L"  \uae68\ub2ec\uc74c " + std::to_wstring(l.insight);
    }

    inline std::wstring EventText(const Event& e)
    {
        static const wchar_t* names[] = {
            L"\uc0ac\ub0e5 \uc218\ud655",
            L"\ubb3c\ud488 \ud310\ub9e4",
            L"\ubb3c\ud488 \uad6c\ub9e4",
            L"\uacf5\uaca9",
            L"\uc0ac\ub9dd",
            L"\uc0c8\ub85c\uc6b4 \uacc4\uc2b9\uc790",
            L"\uae68\ub2ec\uc74c",
            L"\uce58\ub8cc",
            L"\ud3b8\uc9c0 \ub3c4\ucc29",
            L"\uc774\uc8fc \ucd9c\ubc1c",
            L"\uc774\uc8fc \uc644\ub8cc",
            L"\uc138\uae08 \uc9d5\uc218",
            L"\uae30\uc220 \uc5f0\uad6c",
            L"\uae08\uace0 \uc2b5\uaca9",
            L"\uae08\uace0 \uc2b5\uaca9 \ubc8c\uae08"
        };
        const std::wstring actor = e.actor == WildlifeKiller ? L"\uc57c\uc0dd\ub3d9\ubb3c"
                                                            : e.actor ? L"#" + std::to_wstring(e.actor) : L"\ub2f9\uc2e0";
        if (e.kind >= TaxesCollected && e.kind <= TreasuryFine)
        {
            return std::wstring(VillageName(e.other)) + L"  " + names[e.kind] + L"  " + std::to_wstring(e.amount);
        }
        return actor + L"  " + names[e.kind] +
               (e.other ? L"  #" + std::to_wstring(e.other) : L"");
    }
}
