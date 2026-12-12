#pragma once
#include "GameStory.h"
#include "WorldMonitor.h"
#include "WorldSimulation.h"
#include <locale>
#include <sstream>

namespace Monitoring
{
    struct VillageTotals
    {
        int residents = 0, present = 0, injured = 0, critical = 0, engaged = 0;
        long long gold = 0, goods = 0, insight = 0;
        double health = 0, maxHealth = 0;
        double raidWeight = 0;
        int raiders = 0, recentDeaths = 0, heardRumors = 0;
        std::array<int, Society::JobCount> jobs = {};
        std::array<int, Society::ActivityCount> activities = {};
    };

    inline void Number(std::ostream& out, double value)
    {
        if (std::isfinite(value))
        {
            out << value;
        }
        else
        {
            out << "null";
        }
    }

    inline int RumorReach(const Society::Rumor& r, double now)
    {
        return r.reachMask ? r.reachMask : 1 << r.village;
    }

    inline void String(std::ostream& out, const std::wstring& value)
    {
        // Encode Windows UTF-16 code units as JSON escapes, independent of the process locale.
        static const char hex[] = "0123456789abcdef";
        out << '"';
        for (wchar_t c : value)
        {
            unsigned unit = (unsigned short)c;
            out << "\\u" << hex[unit >> 12] << hex[(unit >> 8) & 15] << hex[(unit >> 4) & 15] << hex[unit & 15];
        }
        out << '"';
    }

    inline int Character(const VillageTotals& v)
    {
        if (!v.residents)
        {
            return 0;
        }
        if (v.raiders * 5 >= v.residents * 2)
        {
            return 1;
        }
        if ((v.jobs[Society::Guardian] + v.jobs[Society::Healer]) * 2 >= v.residents &&
            v.raidWeight / v.residents < .35)
        {
            return 2;
        }
        if (v.jobs[Society::Merchant] * 3 >= v.residents)
        {
            return 3;
        }
        if (v.jobs[Society::Seeker] * 3 >= v.residents)
        {
            return 4;
        }
        return 5;
    }

    inline int Mood(const VillageTotals& v, const Society::Village& market)
    {
        if (!v.residents)
        {
            return 0;
        }
        if (v.engaged || v.recentDeaths || v.critical * 4 >= v.residents)
        {
            return 1;
        }
        if (market.stock < 10 || market.treasury < 20)
        {
            return 2;
        }
        if (v.raiders * 4 >= v.residents || v.heardRumors)
        {
            return 3;
        }
        return 4;
    }

    template <size_t N> void Counts(std::ostream& out, const std::array<int, N>& values)
    {
        out << '[';
        for (size_t i = 0; i < N; ++i)
        {
            if (i)
            {
                out << ',';
            }
            out << values[i];
        }
        out << ']';
    }

    inline int AliveEnemies(const LevelOne::Session& session)
    {
        return (int)std::count_if(
            session.enemies.begin(),
            session.enemies.end(),
            [](const LevelOne::Enemy& enemy)
            {
                return enemy.health > 0;
            }
        );
    }

    // Model text is escaped; the wire format remains ASCII JSON with locale-independent numbers.
    inline std::string Snapshot(
        const Game::World& w,
        unsigned long long session,
        unsigned long long sequence,
        unsigned long long timestamp,
        bool paused,
        bool stopped = false,
        const Interaction& interaction = {}
    )
    {
        std::array<VillageTotals, Society::VillageCount> totals;
        size_t alive = 0;
        for (const auto& n : w.npcs)
        {
            if (!n.life.alive)
            {
                continue;
            }
            ++alive;
            auto& v = totals[n.life.village];
            ++v.residents;
            v.raidWeight += n.life.raidWeight;
            v.raiders += n.life.job == Society::Raider || n.life.raidWeight > .6f;
            v.health += n.life.health;
            v.maxHealth += n.life.maxHealth;
            v.gold += n.life.gold;
            v.goods += n.life.goods;
            v.insight += n.life.insight;
            v.injured += n.life.health < n.life.maxHealth;
            v.critical += n.life.health < n.life.maxHealth * .35f;
            v.engaged += n.life.target != 0;
            ++v.jobs[n.life.job];
            ++v.activities[n.life.activity];
            int present = Game::VillageAt(n.p);
            if (present >= 0)
            {
                ++totals[present].present;
            }
        }
        for (const auto& r : w.society.rumors)
        {
            double age = w.society.elapsed - r.time;
            if (age <= 120)
            {
                ++totals[r.village].recentDeaths;
            }
            if (age <= 300)
            {
                int reach = RumorReach(r, w.society.elapsed);
                for (int i = 0; i < Society::VillageCount; ++i)
                {
                    if (reach & (1 << i))
                    {
                        ++totals[i].heardRumors;
                    }
                }
            }
        }
        const LevelOne::Session* combat = w.storyBattle.active ? &w.storyBattle
                                          : w.levelOne.active  ? &w.levelOne
                                                               : nullptr;
        const bool seated = !combat && Game::ActiveHallSeat(w.player) >= 0;
        const int restVillage = seated ? Game::VillageHallAt(w.player.p) : -1;
        const bool recovering = !combat && !paused && !stopped && w.player.health > 0;
        const char* const windows[] = {"none", "dialogue", "inventory", "map", "appearance", "shop", "treasury", "other"};
        int mobs = combat ? AliveEnemies(*combat) : 0;
        int wildlife=0;
        for(const auto& a:w.wildlife)wildlife+=a.health>0;
        if(!combat)mobs=wildlife;
        int spawning = 0, bosses = 0;
        if (combat)
        {
            for (const auto& enemy : combat->enemies)
            {
                if (enemy.health > 0)
                {
                    spawning += enemy.spawnTime > 0;
                    bosses += enemy.kind == LevelOne::Boss;
                }
            }
        }
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << std::setprecision(12) << std::boolalpha;
        out << "{\"type\":\"world.snapshot\",\"schemaVersion\":1,\"session\":\"" << session
            << "\",\"sequence\":" << sequence << ",\"timestampMs\":" << timestamp << ",\"paused\":" << paused
            << ",\"stopped\":" << stopped << ",\"worldTime\":";
        Number(out, w.time);
        out << ",\"worldHour\":";
        Number(out, Game::WorldHour(w.time));
        const auto weather = Game::WeatherAt(w.time);
        constexpr double weatherInterval = Game::WeatherIntervalSeconds;
        out << ",\"weather\":{\"name\":";
        String(out, Game::WeatherName(weather));
        out << ",\"pricePercent\":" << Game::WeatherPricePercent(weather) << ",\"remainingSeconds\":";
        Number(out, weatherInterval - std::fmod(std::max(w.time, 0.0), weatherInterval));
        out << "},\"simulationTime\":";
        Number(out, w.society.elapsed);
        out << ",\"tick\":" << w.society.ticks << ",\"counts\":{\"npcAlive\":" << alive
            << ",\"npcDead\":" << w.npcs.size() - alive << ",\"npcTotal\":" << w.npcs.size() << ",\"mobs\":" << mobs
            << ",\"spawning\":" << spawning << ",\"bosses\":" << bosses
            << ",\"wildlifeEntities\":" << wildlife << "},\"player\":{\"health\":";
        Number(out, combat ? combat->health : w.player.health);
        out << ",\"maxHealth\":";
        Number(out, combat ? LevelOne::MaxHealth(*combat) : 100);
        out << ",\"stamina\":";
        Number(out, combat ? combat->stamina : w.player.stamina);
        out << ",\"seated\":" << seated << ",\"restVillage\":" << restVillage << ",\"healthRecoveryPerSecond\":";
        Number(out, recovering && seated && w.player.health < 100 ? Game::SeatRecovery(w.player) : 0);
        out << ",\"staminaRecoveryPerSecond\":";
        Number(out, recovering && w.player.stamina < 100 ?
                    Game::StaminaRecovery(w.player, seated) : 0);
        out << ",\"raidGraceSeconds\":";
        Number(out, w.society.playerRaidGrace);
        out << ",\"hitRecoverySeconds\":";
        Number(out, w.society.playerHitRecovery);
        out << ",\"gold\":" << w.society.gold << ",\"deaths\":" << w.deaths << ",\"x\":";
        const auto playerPosition = Game::HallWorldPosition(w.player.p);
        Number(out, combat ? combat->p.x : playerPosition.x);
        out << ",\"y\":";
        Number(out, combat ? combat->p.y : playerPosition.y);
        out << "},\"interaction\":{\"window\":\"" << windows[static_cast<int>(interaction.window)]
            << "\",\"treasuryVillage\":" << interaction.treasuryVillage << ",\"treasuryRaidRemainingSeconds\":";
        Number(out, interaction.treasuryRaidRemainingSeconds);
        out << ",\"treasuryRaidDurationSeconds\":";
        Number(out, interaction.treasuryRaidDurationSeconds);
        out << ",\"treasuryFine\":" << interaction.treasuryFine << ",\"treasuryHeadmanId\":" << interaction.treasuryHeadmanId;
        if (interaction.treasuryFine >= 0)
        {
            out << ",\"treasuryFineLine\":";
            String(out, Story::TreasuryFineLine);
        }
        out << "},\"combat\":{\"active\":" << (combat != nullptr) << ",\"story\":" << w.storyBattle.active
            << ",\"phase\":" << (combat ? combat->phase : -1) << ",\"encounter\":" << (combat ? combat->encounter : 0)
            << ",\"storedFieldAlive\":" << AliveEnemies(w.levelOne)
            << ",\"storedStoryAlive\":" << AliveEnemies(w.storyBattle)
            << "},\"disaster\":{\"active\":" << (w.disaster.Active(w.time) ? 1 : 0)
            << ",\"village\":" << w.disaster.village << ",\"x\":";
        Number(out, w.disaster.position.x);
        out << ",\"y\":";
        Number(out, w.disaster.position.y);
        out << ",\"health\":";
        Number(out, w.disaster.health);
        out << ",\"maxHealth\":";
        Number(out, w.disaster.maxHealth);
        out << ",\"remainingSeconds\":";
        Number(out, std::max(0.0, w.disaster.expiresAt - w.time));
        out << "},\"statistics\":{\"trades\":" << w.society.trades << ",\"raidHits\":" << w.society.raids
            << ",\"npcDeaths\":" << w.society.deaths << "},\"villages\":[";
        for (int i = 0; i < Society::VillageCount; ++i)
        {
            if (i)
            {
                out << ',';
            }
            const auto& v = totals[i];
            auto p = Game::VillageCenter(i);
            out << "{\"id\":" << i << ",\"name\":";
            String(out, Society::VillageName(i));
            const auto& economy = w.society.villages[i];
            out << ",\"x\":" << p.x << ",\"y\":" << p.y << ",\"treasury\":" << economy.treasury
                << ",\"headmanId\":" << economy.headmanId << ",\"treasuryGuarded\":" << Society::TreasuryGuarded(w, i)
                << ",\"treasuryRumorSeconds\":";
            Number(out, std::max(0.0, economy.treasuryRumorUntil - w.time));
            out << ",\"armsTech\":" << economy.armsTech
                << ",\"defenseTech\":" << economy.defenseTech << ",\"tradeTech\":" << economy.tradeTech
                << ",\"radius\":" << Society::VillageRadius << ",\"housingCapacity\":" << Society::HousingCapacity
                << ",\"stock\":" << w.society.villages[i].stock << ",\"residents\":" << v.residents
                << ",\"present\":" << v.present << ",\"injured\":" << v.injured << ",\"critical\":" << v.critical
                << ",\"engaged\":" << v.engaged << ",\"gold\":" << v.gold << ",\"goods\":" << v.goods
                << ",\"insight\":" << v.insight << ",\"health\":";
            Number(out, v.health);
            out << ",\"maxHealth\":";
            Number(out, v.maxHealth);
            out << ",\"jobs\":";
            Counts(out, v.jobs);
            out << ",\"activities\":";
            Counts(out, v.activities);
            out << ",\"character\":" << Character(v) << ",\"mood\":" << Mood(v, w.society.villages[i])
                << ",\"raiders\":" << v.raiders << ",\"recentDeaths\":" << v.recentDeaths
                << ",\"heardRumors\":" << v.heardRumors << ",\"averageRaidWeight\":";
            Number(out, v.residents ? v.raidWeight / v.residents : 0);
            out << '}';
        }
        out << "],\"npcs\":[";
        for (size_t i = 0; i < w.npcs.size(); ++i)
        {
            if (i)
            {
                out << ',';
            }
            const auto& n = w.npcs[i];
            const auto& l = n.life;
            out << "{\"id\":" << n.id << ",\"alive\":" << l.alive << ",\"name\":";
            String(out, n.Name());
            out << ",\"villageName\":";
            String(out, Society::VillageName(l.village));
            if (const auto* rumor = Story::TreasuryRumorLine(w, n))
            {
                out << ",\"treasuryRumorLine\":";
                String(out, rumor);
            }
            out << ",\"job\":" << l.job << ",\"goal\":" << l.goal << ",\"activity\":" << l.activity
                << ",\"village\":" << l.village << ",\"presentVillage\":" << Game::VillageAt(n.p)
                << ",\"destination\":" << l.destination << ",\"health\":";
            Number(out, l.health);
            out << ",\"maxHealth\":";
            Number(out, l.maxHealth);
            out << ",\"gold\":" << l.gold << ",\"goods\":" << l.goods << ",\"insight\":" << l.insight
                << ",\"raidWeight\":";
            Number(out, l.raidWeight);
            out << ",\"houseLot\":" << l.houseLot << ",\"homeX\":" << n.home.x << ",\"homeY\":" << n.home.y
                << ",\"movingTo\":" << l.movingTo << ",\"carriedRumor\":" << l.carriedRumor
                << ",\"target\":" << l.target << ",\"ability\":" << n.ability << ",\"power\":" << n.power
                << ",\"relationship\":" << n.relationship << ",\"met\":" << n.met << ",\"trust\":" << n.trust
                << ",\"affinity\":{\"tier\":";
            String(out, Affinity::Tier(n.relationship));
            out << ",\"lastChange\":";
            if (n.affinity.lastChange < 0) out << "null"; else Number(out, n.affinity.lastChange);
            out << ",\"lastDelta\":" << n.affinity.lastDelta << ",\"lastReason\":";
            if (n.affinity.lastReason < 0) out << "null"; else String(out, Affinity::ReasonName(n.affinity.lastReason));
            out << ",\"talkCooldown\":";
            Number(out, Affinity::Remaining(w.society.elapsed, n.affinity.lastTalk, Affinity::TalkCooldown));
            out << ",\"tradeCooldown\":";
            Number(out, Affinity::Remaining(w.society.elapsed, n.affinity.lastTrade, Affinity::TradeCooldown));
            out << "},\"origin\":" << n.origin
                << ",\"originDeathId\":" << n.originDeathId << ",\"parentId\":" << l.parentId
                << ",\"successorId\":" << l.successorId << ",\"x\":";
            const auto worldPosition = Game::HallWorldPosition(n.p);
            Number(out, worldPosition.x);
            out << ",\"y\":";
            Number(out, worldPosition.y);
            out << '}';
        }
        out << "],\"events\":[";
        bool first = true;
        for (const auto& e : w.society.events)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"time\":";
            Number(out, e.time);
            out << ",\"kind\":" << e.kind << ",\"actor\":" << e.actor << ",\"other\":" << e.other
                << ",\"amount\":" << e.amount << '}';
        }
        out << "],\"rumors\":[";
        first = true;
        for (const auto& r : w.society.rumors)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            double age = std::max(0.0, w.society.elapsed - r.time);
            out << "{\"id\":" << r.id << ",\"kind\":\"murder\",\"actor\":" << r.actor << ",\"victim\":" << r.victim
                << ",\"village\":" << r.village << ",\"witnesses\":" << r.witnesses
                << ",\"reachMask\":" << RumorReach(r, w.society.elapsed) << ",\"active\":" << (age <= 300)
                << ",\"time\":";
            Number(out, r.time);
            out << ",\"age\":";
            Number(out, age);
            out << ",\"x\":";
            Number(out, r.x);
            out << ",\"y\":";
            Number(out, r.y);
            out << '}';
        }
        out << "],\"letters\":[";
        first = true;
        for (const auto& letter : w.society.letters)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"from\":" << letter.from << ",\"to\":" << letter.to << ",\"origin\":" << letter.origin
                << ",\"rumorId\":" << letter.rumorId << ",\"arrival\":" << letter.arrival
                << ",\"remaining\":" << std::max(0.0, letter.arrival - w.society.elapsed) << '}';
        }
        out << "],\"affinity\":{\"min\":-100,\"max\":100,\"historyLimit\":" << Affinity::HistoryLimit
            << ",\"events\":[";
        first = true;
        for (const auto& e : w.affinity.events)
        {
            if (!first) out << ',';
            first = false;
            out << "{\"id\":" << e.id << ",\"npcId\":" << e.npcId << ",\"reason\":";
            String(out, Affinity::ReasonName(e.reason));
            out << ",\"reasonId\":" << e.reason << ",\"before\":" << e.before << ",\"after\":" << e.after
                << ",\"delta\":" << e.after - e.before << ",\"time\":";
            Number(out, e.time);
            out << '}';
        }
        out << "]}}";
        return out.str();
    }
}
