#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <istream>
#include <ostream>
#include <queue>
#include <random>
#include <string>
#include <vector>
#include "AudioEvents.h"
#include "PlayerSprint.h"

namespace LevelOne
{
    constexpr int MapSize = 31;
    constexpr int CellCount = MapSize * MapSize;
    constexpr float CellSize = 48.0f;
    constexpr int Center = MapSize / 2;
    constexpr int KillGoal = 24;
    constexpr int SoulGoal = 12;
    constexpr float HitFlashDuration = .30f;
    constexpr float ShotAnimationDuration = .4f;
    constexpr float RaidBossWarningAt = 20;
    constexpr float RaidTimeLimit = 75;
    constexpr float BossWarningDuration = 3;
    constexpr float NextBossDelay = 3;
    constexpr float BossSlamRadius = 76;
    constexpr float BossGroundImpactDuration = .35f;
    constexpr float BossAreaRecoveryDuration = .55f;
    constexpr float BossSweepRadius = 128;
    constexpr double BossSweepHalfAngle = .8726646259971648;
    constexpr float BossQuakeInnerRadius = 64;
    constexpr float BossQuakeOuterRadius = 166;
    constexpr float BossCrossLength = 195;
    constexpr float BossCrossHalfWidth = 21;
    constexpr float BossTwinRadius = 57;

    struct Point
    {
        double x = 0;
        double y = 0;

        Point(double px = 0, double py = 0)
            : x(px),
              y(py)
        {
        }
    };

    inline double Distance(Point a, Point b)
    {
        return std::hypot(a.x - b.x, a.y - b.y);
    }

    inline Point Direction(Point from, Point to)
    {
        double length = Distance(from, to);
        return length > 0.0001 ? Point((to.x - from.x) / length, (to.y - from.y) / length) : Point();
    }

    inline Point CenterOf(int x, int y)
    {
        return Point((x - Center) * CellSize, (y - Center) * CellSize);
    }

    inline int CellOf(Point p)
    {
        int x = (int)std::floor(p.x / CellSize + Center + 0.5);
        int y = (int)std::floor(p.y / CellSize + Center + 0.5);
        return x >= 0 && x < MapSize && y >= 0 && y < MapSize ? y * MapSize + x : -1;
    }

    enum Phase
    {
        Fighting,
        Defeated,
        Cleared
    };

    enum DropKind
    {
        Soul,
        Weapon,
        Healing,
        Magnet
    };

    enum EnemyKind
    {
        Raider,
        Runner,
        Archer,
        Boss
    };

    struct Enemy
    {
        int id = 0;
        int kind = Raider;
        Point p;
        float health = 26;
        float maxHealth = 26;
        float attackTimer = 1;
        float windup = 0;
        float spawnTime = 0.8f;
        float flash = 0;
        int attack = 0;
        Point aim;
        Point movementDirection; // Derived from the last simulation step.
        Point facingDirection; // Last committed heading, even while standing still.
        double walkDistance = 0;
        float areaRecovery = 0;
    };

    enum class BossPattern
    {
        Slam,
        Volley,
        Shockwave,
        Sweep,
        Quake,
        Crossfire,
        TwinStrike
    };

    inline bool IsBossAreaPattern(BossPattern pattern)
    {
        return pattern != BossPattern::Volley && pattern != BossPattern::Shockwave;
    }

    inline BossPattern CurrentBossPattern(const Enemy& enemy, int encounter = 0, bool phaseTwo = false)
    {
        if (encounter == 3)
        {
            static constexpr BossPattern normal[] = {
                BossPattern::Slam, BossPattern::Shockwave, BossPattern::Crossfire, BossPattern::Volley,
                BossPattern::Quake, BossPattern::Shockwave, BossPattern::TwinStrike, BossPattern::Sweep
            };
            static constexpr BossPattern enraged[] = {
                BossPattern::TwinStrike, BossPattern::Volley, BossPattern::Crossfire, BossPattern::Shockwave,
                BossPattern::Sweep, BossPattern::Slam, BossPattern::Quake, BossPattern::Shockwave
            };
            return (phaseTwo ? enraged : normal)[enemy.attack % 8];
        }
        if (encounter == 2 && !phaseTwo)
        {
            static constexpr BossPattern attacks[] = {
                BossPattern::Crossfire, BossPattern::Volley, BossPattern::TwinStrike, BossPattern::Slam,
                BossPattern::Sweep, BossPattern::Shockwave, BossPattern::Quake, BossPattern::Volley
            };
            return attacks[enemy.attack % 8];
        }
        if (encounter == 1 && !phaseTwo && enemy.attack % 8 == 2)
        {
            return BossPattern::TwinStrike;
        }
        if (enemy.attack % 2 == 0)
        {
            if (phaseTwo && enemy.attack % 8 == 0) return BossPattern::TwinStrike;
            if (phaseTwo && enemy.attack % 8 == 2) return BossPattern::Crossfire;
            if (enemy.attack % 8 == 4) return BossPattern::Sweep;
            if (enemy.attack % 8 == 6) return BossPattern::Quake;
            return BossPattern::Slam;
        }
        return enemy.attack % 4 == 1 ? BossPattern::Volley : BossPattern::Shockwave;
    }

    inline bool BossEnraged(const Enemy& enemy, int encounter = 0)
    {
        return enemy.health <= enemy.maxHealth * (encounter == 2 ? .65f : .5f);
    }

    inline const wchar_t* BossPatternName(BossPattern pattern)
    {
        switch (pattern)
        {
            case BossPattern::Slam:
                return L"\uc9c0\uba74 \uac15\ud0c0";
            case BossPattern::Volley:
                return L"\ubd80\ucc44\uaf34 \uc0ac\uaca9";
            case BossPattern::Shockwave:
                return L"\ubc29\uc0ac \ucda9\uaca9\ud30c";
            case BossPattern::Sweep:
                return L"\uc804\ubc29 \ud729\uc4f8\uae30";
            case BossPattern::Quake:
                return L"\uace0\ub9ac \uc9c0\uc9c4";
            case BossPattern::Crossfire:
                return L"\uc2ed\uc790 \uade0\uc5f4";
            case BossPattern::TwinStrike:
                return L"\uc774\uc911 \ud3ed\ubc1c";
        }
        return L"";
    }

    inline float BossWindup(BossPattern pattern)
    {
        switch (pattern)
        {
            case BossPattern::Volley:
                return 1.f;
            case BossPattern::Shockwave:
                return 1.25f;
            case BossPattern::Quake:
                return 1.35f;
            case BossPattern::Crossfire:
            case BossPattern::TwinStrike:
                return 1.45f;
            default:
                return 1.2f;
        }
    }

    struct BossDifficulty
    {
        float reach, damage, recovery;
        float walkSpeed, enragedWalkSpeed;
    };

    inline BossDifficulty BossTuning(int encounter)
    {
        if (encounter == 3)
        {
            return {1.46f, 1.50f, .66f, 64.f, 82.f};
        }
        if (encounter == 2)
        {
            return {1.30f, 1.32f, .74f, 58.f, 75.f};
        }
        return {1.f, 1.f, 1.f, 50.f, 65.f};
    }

    inline float BossReachScale(int encounter)
    {
        return BossTuning(encounter).reach;
    }

    inline float BossAttackRange(BossPattern pattern, int encounter = 0)
    {
        const float range = pattern == BossPattern::Sweep       ? BossSweepRadius - 20
                            : pattern == BossPattern::Quake     ? BossQuakeOuterRadius - 20
                            : pattern == BossPattern::Crossfire ? BossCrossLength - 22
                                                                : 320.f;
        return range * BossReachScale(encounter);
    }

    inline double BossAimAngle(const Enemy& enemy)
    {
        return std::atan2(enemy.aim.y - enemy.p.y, enemy.aim.x - enemy.p.x);
    }

    inline Point BossTwinCenter(const Enemy& enemy, int index)
    {
        if (index == 0)
        {
            return enemy.aim;
        }
        const double angle = BossAimAngle(enemy);
        const double spacing = std::min(90.0, Distance(enemy.p, enemy.aim) * .65);
        return {enemy.aim.x - spacing * std::cos(angle), enemy.aim.y - spacing * std::sin(angle)};
    }

    inline bool BossAreaHits(const Enemy& enemy, BossPattern pattern, Point target, int encounter = 0)
    {
        const double scale = BossReachScale(encounter);
        if (pattern == BossPattern::Slam)
        {
            return Distance(target, enemy.aim) <= BossSlamRadius * scale;
        }
        const double distance = Distance(enemy.p, target);
        if (pattern == BossPattern::Quake)
        {
            return distance >= BossQuakeInnerRadius * scale && distance <= BossQuakeOuterRadius * scale;
        }

        const double heading = BossAimAngle(enemy);
        if (pattern == BossPattern::Crossfire)
        {
            const double x = target.x - enemy.p.x;
            const double y = target.y - enemy.p.y;
            const double along = std::abs(x * std::cos(heading) + y * std::sin(heading));
            const double across = std::abs(y * std::cos(heading) - x * std::sin(heading));
            return std::max(along, across) <= BossCrossLength * scale &&
                   std::min(along, across) <= BossCrossHalfWidth * scale;
        }
        if (pattern == BossPattern::TwinStrike)
        {
            return Distance(target, BossTwinCenter(enemy, 0)) <= BossTwinRadius * scale ||
                   Distance(target, BossTwinCenter(enemy, 1)) <= BossTwinRadius * scale;
        }
        const double forward = (target.x - enemy.p.x) * std::cos(heading) + (target.y - enemy.p.y) * std::sin(heading);
        return distance <= BossSweepRadius * scale && forward >= distance * std::cos(BossSweepHalfAngle);
    }

    inline int BossProjectileCount(BossPattern pattern, int encounter = 0)
    {
        const int extra = encounter == 3 ? 4 : encounter == 2 ? 2 : 0;
        return (pattern == BossPattern::Volley ? 5 : 10) + extra;
    }

    inline float BossProjectileRange(BossPattern pattern, int encounter = 0)
    {
        return (pattern == BossPattern::Volley ? 450.f : 300.f) * BossReachScale(encounter);
    }

    inline Point BossProjectileDirection(const Enemy& enemy, BossPattern pattern, int shot, int encounter = 0)
    {
        constexpr double turn = 6.283185307179586;
        const double heading = BossAimAngle(enemy);
        const int count = BossProjectileCount(pattern, encounter);
        const double offset =
            pattern == BossPattern::Volley ? (shot - (count - 1) * .5) * (turn / 24) : (shot + .5) * (turn / count);
        const double angle = heading + offset;
        return {std::cos(angle), std::sin(angle)};
    }

    struct Projectile
    {
        Point p;
        Point direction;
        float remaining = 0;
        float damage = 0;
        float speed = 0;
        bool hostile = false;
        std::int64_t actorId = 0;
    };

    struct Drop
    {
        Point p;
        int kind = Soul;
        int amount = 1;
        bool attracted = false;
        std::int64_t actorId = 0;
    };

    struct HitEffect
    {
        Point p;
        float time = 0.25f;
        bool healing = false;
        std::int64_t actorId = 0;
    };

    struct BossGroundImpact
    {
        BossPattern pattern = BossPattern::Slam;
        Point p, aim;
        float remaining = 0;
    };

    struct Session
    {
        unsigned seed = 0;
        std::mt19937 random;
        bool active = true;
        bool completedOnce = false;
        int phase = Fighting;
        int level = 1;
        int xp = 0;
        int weapon = 0;
        int kills = 0;
        int souls = 0;
        int upgrades = 0;
        int nextEnemyId = 1;
        int bossState = 0;
        float bossTimer = 0;
        float elapsed = 0;
        float health = 100;
        float stamina = 100;
        float shotTimer = 0;
        float invulnerable = 0;
        float spawnTimer = 2.5f;
        float magnetTimer = 0;
        Point p;
        std::vector<Enemy> enemies;
        std::vector<Projectile> projectiles;
        std::vector<Drop> drops;

        // Derived navigation and short visual feedback do not belong in the save file.
        PlayerSprint sprint;
        bool playerSprinting = false;
        float playerShotAnimation = 0;
        Point playerShotAim;
        std::array<unsigned char, CellCount> blocked = {};
        std::array<int, CellCount> flow = {};
        float flowTimer = 0;
        int targetId = -1;
        float levelFlash = 0;
        std::vector<HitEffect> effects;
        BossGroundImpact bossGroundImpact;
        std::wstring notice;
        float noticeTimer = 0;
        int encounter = 0;
        int dominantTrait = 6, allies = 0, opponents = 0;
        bool judgementPending = false, judgementSeen = false, revivalUsed = false;
        bool phaseTwo = false;
        float supportTimer = 0;
        std::vector<Point> memories;
        std::int64_t nextActorId = 0;
        std::uint64_t generation = 0;
        float equipmentDamageMultiplier = 1.f;
        float equipmentDamageTakenMultiplier = 1.f;
        float skillRange = 0, skillCooldown = 1.f, extraPickupRadius = 0, extraInvulnerability = 0;
        int soulExperience = 6;
    };

    inline Point EnemyFacing(const Session&, const Enemy& enemy)
    {
        if (enemy.windup > 0 || enemy.areaRecovery > 0)
        {
            const Point aim = Direction(enemy.p, enemy.aim);
            if (aim.x != 0 || aim.y != 0)
            {
                return aim;
            }
        }
        if (enemy.movementDirection.x != 0 || enemy.movementDirection.y != 0)
        {
            return enemy.movementDirection;
        }
        return enemy.facingDirection.x != 0 || enemy.facingDirection.y != 0 ?
            enemy.facingDirection : Point(0, 1);
    }

    inline float MaxHealth(const Session& s)
    {
        return 100.0f + (s.level - 1) * 12;
    }

    inline float BaseDamage(const Session& s)
    {
        float weapon = (float)s.weapon;
        if (s.encounter == 3 && s.dominantTrait == 5)
        {
            for (const auto& enemy : s.enemies)
            {
                if (enemy.kind == Boss && enemy.windup <= 0 && enemy.areaRecovery <= 0 &&
                    BossEnraged(enemy, s.encounter))
                {
                    weapon *= .25f;
                }
            }
        }
        float insight = s.encounter == 3 && s.phaseTwo && s.dominantTrait == 3 ? 1.25f : 1.f;
        return (12.0f + (s.level - 1) * 3 + weapon * 4) * (1 + s.allies * .05f) * insight;
    }

    inline float Damage(const Session& s)
    {
        return BaseDamage(s) * s.equipmentDamageMultiplier;
    }

    inline const wchar_t* AreaName(const Session& s)
    {
        return s.encounter == 1   ? L"\ubcc0\ubc29 \ub9c8\uc744 \u00b7 \uc2b5\uaca9"
               : s.encounter == 2 ? L"\uc131\uacc4\uad50\ub2e8 \u00b7 \ubd89\uc740 \uc608\ubc30\ub2f9"
               : s.encounter == 3 ? L"\ud0dc\ucd08\uc758 \ubb18\uc9c0"
                                  : L"\ub808\ubca8 1 \u00b7 \uc7bf\ube5b \uacbd\uc791\uc9c0";
    }

    inline const wchar_t* BossName(int encounter)
    {
        return encounter == 1   ? L"\uc2b5\uaca9\ub300\uc7a5"
               : encounter == 2 ? L"\ubd89\uc740 \uc131\uc790 \uc544\ubca8\ub860"
               : encounter == 3 ? L"\ucd5c\ucd08\uc758 \uacc4\uc2b9\uc790 \uc5d0\ub179"
                                  : L"\uace1\ucc3d\uc758 \ud30c\uc218\uafbc";
    }

    inline const wchar_t* BossName(const Session& s)
    {
        return BossName(s.encounter);
    }

    inline int ActiveStoryBoss(const Session& s)
    {
        return s.active && s.bossState == 2 && s.encounter >= 1 && s.encounter <= 3 ? s.encounter : 0;
    }

    inline bool StoryBossCleared(const Session& s)
    {
        return s.active && s.phase == Cleared && s.bossState == 3 && s.encounter >= 1 && s.encounter <= 3;
    }

    inline bool HasNextBoss(const Session& s)
    {
        return StoryBossCleared(s) && s.encounter < 3;
    }

    inline bool ReturningToVillage(const Session& s)
    {
        return StoryBossCleared(s) && s.encounter == 3;
    }

    inline float CooldownForLevel(int level)
    {
        return std::max(0.18f, 0.78f * std::pow(0.94f, (float)(level - 1)));
    }

    inline float Cooldown(const Session& s) { return CooldownForLevel(s.level) * s.skillCooldown; }

    inline float EnemyStrength(const Session& s)
    {
        const int level = std::max(1, std::min(30, s.level));
        const int weapon = std::max(0, std::min(20, s.weapon));
        // Half of weapon growth and part of attack-speed growth preserve upgrade value.
        return (12.f + 3.f * (level - 1) + 2.f * weapon) / 12.f *
               std::sqrt(.78f / CooldownForLevel(level));
    }

    inline float EnemyMaxHealth(const Session& s, int kind)
    {
        if (kind == Boss)
        {
            const float base = s.encounter == 1 ? 360.f : 450.f;
            return std::min(9500.f, base * EnemyStrength(s));
        }
        const float base = kind == Runner ? 36.f : kind == Archer ? 60.f : 48.f;
        return base * EnemyStrength(s) + std::min(20.f, s.elapsed * .08f);
    }

    inline void RebalanceLegacyEnemies(Session& s)
    {
        for (auto& enemy : s.enemies)
        {
            const float maximum = EnemyMaxHealth(s, enemy.kind);
            if (enemy.health <= 0 || enemy.maxHealth <= 0 || maximum <= enemy.maxHealth) continue;
            const float ratio = std::max(0.f, std::min(1.f, enemy.health / enemy.maxHealth));
            enemy.maxHealth = maximum;
            enemy.health = maximum * ratio;
        }
    }

    inline float BaseRange(const Session& s)
    {
        return 260.0f + std::min(80, (s.level - 1) * 5);
    }

    inline float Range(const Session& s) { return BaseRange(s) + s.skillRange; }

    inline float PickupRadius(const Session& s)
    {
        return s.magnetTimer > 0 ? 620.0f : 76.0f + (s.level - 1) * 3 + s.extraPickupRadius;
    }

    inline float MoveSpeed(const Session& s)
    {
        return 100.0f + std::min(20, s.level - 1);
    }

    inline int NextXp(const Session& s)
    {
        return 18 + (s.level - 1) * 9;
    }

    inline void Notice(Session& s, const std::wstring& text)
    {
        s.notice = text;
        s.noticeTimer = 4;
    }

    inline std::array<int, CellCount> Flood(const Session& s, int start)
    {
        std::array<int, CellCount> distance;
        distance.fill(-1);
        if (start < 0 || start >= CellCount || s.blocked[start])
        {
            return distance;
        }
        std::queue<int> queue;
        queue.push(start);
        distance[start] = 0;
        while (!queue.empty())
        {
            int at = queue.front();
            queue.pop();
            int x = at % MapSize;
            int y = at / MapSize;
            const int dx[] = {1, -1, 0, 0};
            const int dy[] = {0, 0, 1, -1};
            for (int i = 0; i < 4; ++i)
            {
                int nx = x + dx[i];
                int ny = y + dy[i];
                if (nx < 0 || ny < 0 || nx >= MapSize || ny >= MapSize)
                {
                    continue;
                }
                int next = ny * MapSize + nx;
                if (!s.blocked[next] && distance[next] < 0)
                {
                    distance[next] = distance[at] + 1;
                    queue.push(next);
                }
            }
        }
        return distance;
    }

    inline void GenerateMap(Session& s)
    {
        std::mt19937 generator(s.seed);
        for (int y = 0; y < MapSize; ++y)
        {
            for (int x = 0; x < MapSize; ++x)
            {
                int dx = std::abs(x - Center);
                int dy = std::abs(y - Center);
                bool boundary = x == 0 || y == 0 || x == MapSize - 1 || y == MapSize - 1;
                bool road = dx <= 1 || dy <= 1 || std::abs(std::max(dx, dy) - 9) <= 1;
                bool clearing = (dx <= 3 && dy <= 3) || (dx <= 4 && std::abs(y - (Center + 9)) <= 4);
                s.blocked[y * MapSize + x] = boundary || (!road && !clearing && generator() % 100 < 24);
            }
        }
        // Connect every floor island to the spawn. A 48-unit cell clears the largest actor diameter (40).
        auto reach = Flood(s, Center * MapSize + Center);
        for (int y = 1; y < MapSize - 1; ++y)
        {
            for (int x = 1; x < MapSize - 1; ++x)
            {
                int at = y * MapSize + x;
                if (!s.blocked[at] && reach[at] < 0)
                {
                    int cx = x;
                    int cy = y;
                    while (cx != Center)
                    {
                        s.blocked[cy * MapSize + cx] = 0;
                        cx += cx < Center ? 1 : -1;
                    }
                    while (cy != Center)
                    {
                        s.blocked[cy * MapSize + cx] = 0;
                        cy += cy < Center ? 1 : -1;
                    }
                    reach = Flood(s, Center * MapSize + Center);
                }
            }
        }
        s.flow = Flood(s, CellOf(s.p));
        s.flowTimer = 0;
    }

    inline bool Walkable(const Session& s, Point p, float radius)
    {
        int cell = CellOf(p);
        if (cell < 0)
        {
            return false;
        }
        int cx = cell % MapSize;
        int cy = cell / MapSize;
        for (int y = cy - 1; y <= cy + 1; ++y)
        {
            for (int x = cx - 1; x <= cx + 1; ++x)
            {
                if (x < 0 || y < 0 || x >= MapSize || y >= MapSize)
                {
                    return false;
                }
                if (!s.blocked[y * MapSize + x])
                {
                    continue;
                }
                Point center = CenterOf(x, y);
                double dx = std::max(std::abs(p.x - center.x) - CellSize * 0.5, 0.0);
                double dy = std::max(std::abs(p.y - center.y) - CellSize * 0.5, 0.0);
                if (dx * dx + dy * dy < radius * radius)
                {
                    return false;
                }
            }
        }
        return true;
    }

    inline bool ClearPath(const Session& s, Point a, Point b, float radius = 3)
    {
        int steps = std::max(1, (int)std::ceil(Distance(a, b) / 6));
        for (int i = 0; i <= steps; ++i)
        {
            double t = (double)i / steps;
            if (!Walkable(s, Point(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t), radius))
            {
                return false;
            }
        }
        return true;
    }

    inline void Move(const Session& s, Point& p, Point delta, float radius)
    {
        int steps = std::max(1, (int)std::ceil(std::hypot(delta.x, delta.y) / 6));
        for (int i = 0; i < steps; ++i)
        {
            Point next(p.x + delta.x / steps, p.y);
            if (Walkable(s, next, radius))
            {
                p = next;
            }
            next = Point(p.x, p.y + delta.y / steps);
            if (Walkable(s, next, radius))
            {
                p = next;
            }
        }
    }

    inline void MovePlayer(Session& s, float dt, Point input, bool sprint)
    {
        const double length = std::hypot(input.x, input.y);
        const bool sprintReady = s.sprint.Ready(s.stamina);
        s.playerSprinting = length > 0 && sprint && sprintReady;
        if (length > 0)
        {
            const float speed = MoveSpeed(s) * (s.playerSprinting ? 1.45f : 1.f);
            Move(s, s.p, Point(input.x / length * speed * dt, input.y / length * speed * dt), 10);
            s.stamina = std::max(0.f, std::min(100.f, s.stamina + dt * (s.playerSprinting ? -20 : 8)));
        }
        else
        {
            s.stamina = std::min(100.f, s.stamina + dt * 14);
        }
    }

    inline Point ChasePoint(const Session& s, Point p, float radius)
    {
        if (ClearPath(s, p, s.p, radius))
        {
            return s.p;
        }
        int at = CellOf(p);
        if (at < 0)
        {
            return p;
        }
        const int x = at % MapSize, y = at / MapSize;
        const int currentDistance = s.flow[at] >= 0 ? s.flow[at] : CellCount;
        int bestDistance = currentDistance;
        Point goal = CenterOf(x, y);
        const int dx[] = {-1, 1, 0, 0}, dy[] = {0, 0, -1, 1};
        for (int i = 0; i < 4; ++i)
        {
            const int nx = x + dx[i], ny = y + dy[i];
            if (nx < 0 || nx >= MapSize || ny < 0 || ny >= MapSize) continue;
            const int distance = s.flow[ny * MapSize + nx];
            if (distance < 0 || distance >= bestDistance) continue;
            const Point candidate = CenterOf(nx, ny);
            if (ClearPath(s, p, candidate, radius))
            {
                bestDistance = distance;
                goal = candidate;
            }
        }
        if (bestDistance == currentDistance && Distance(p, s.p) <= CellSize)
        {
            // The player's smaller collision radius can fit closer to a wall.
            // Find a nearby point with room for this enemy and a clear line to the player.
            double closest = CellSize * 2;
            for (int yOffset : {-12, 0, 12})
            {
                for (int xOffset : {-12, 0, 12})
                {
                    const Point approach(s.p.x + xOffset, s.p.y + yOffset);
                    const double distance = Distance(p, approach);
                    if (distance < closest && ClearPath(s, approach, s.p) && ClearPath(s, p, approach, radius))
                    {
                        closest = distance;
                        goal = approach;
                    }
                }
            }
        }
        return goal;
    }

    inline void AddXp(Session& s, int amount)
    {
        if (s.level >= 30)
        {
            return;
        }
        s.xp += amount;
        while (s.level < 30 && s.xp >= NextXp(s))
        {
            s.xp -= NextXp(s);
            ++s.level;
            s.health = std::min(MaxHealth(s), s.health + 28);
            s.levelFlash = 1.2f;
            Notice(
                s,
                L"\ub808\ubca8 \uc0c1\uc2b9 \u00b7 \uacf5\uaca9\ub825, \ubc1c\uc0ac \uc18d\ub3c4, \ucd5c\ub300 \uccb4\ub825\uc774 \uc99d\uac00\ud588\uc2b5\ub2c8\ub2e4."
            );
        }
        if (s.level == 30)
        {
            s.xp = 0;
        }
    }

    inline void AddDrop(Session& s, Point p, int kind, int amount = 1)
    {
        for (auto& drop : s.drops)
        {
            if (drop.kind == kind && Distance(drop.p, p) < 20)
            {
                drop.amount += amount;
                return;
            }
        }
        s.drops.push_back({p, kind, amount, false});
    }

    inline void SpawnEnemy(Session& s, int kind, Point p)
    {
        Enemy enemy;
        enemy.id = s.nextEnemyId++;
        enemy.kind = kind;
        enemy.p = p;
        enemy.facingDirection = Direction(p, s.p);
        enemy.maxHealth = EnemyMaxHealth(s, kind);
        enemy.health = enemy.maxHealth;
        enemy.attackTimer = kind == Boss ? 2.5f : 1.5f;
        s.enemies.push_back(enemy);
    }

    inline void Start(Session& s, unsigned seed, bool keepGrowth = true)
    {
        int level = keepGrowth ? s.level : 1;
        int xp = keepGrowth ? s.xp : 0;
        int weapon = keepGrowth ? s.weapon : 0;
        bool completed = s.completedOnce;
        auto generation = s.generation + 1;
        s = Session();
        s.generation = generation;
        s.seed = seed ? seed : 1;
        s.random.seed(s.seed ^ 0xa17e391u);
        s.level = level;
        s.xp = xp;
        s.weapon = weapon;
        s.completedOnce = completed;
        s.health = MaxHealth(s);
        GenerateMap(s);
        // The opening route guarantees a first pickup without depending on a random drop.
        AddDrop(s, Point(50, 50), Soul);
        AddDrop(s, Point(90, 90), Soul);
        SpawnEnemy(s, Raider, CenterOf(Center - 3, Center - 3));
        SpawnEnemy(s, Raider, CenterOf(Center + 3, Center + 3));
        Notice(s, L"\ub808\ubca8 1 \u00b7 \uc7bf\ube5b \uacbd\uc791\uc9c0");
    }

    inline void Hurt(Session& s, float damage, bool audible = true)
    {
        if (s.invulnerable > 0 || s.phase != Fighting || damage <= 0)
        {
            return;
        }
        // The raid timer uses a silent, forced defeat that bypasses armor.
        s.health = std::max(0.0f, s.health - damage * (audible ? s.equipmentDamageTakenMultiplier : 1.f));
        if (audible)
        {
            GameAudio::Emit(GameAudio::Cue::PlayerHurt, s.p.x, s.p.y, GameAudio::Space::Encounter);
        }
        s.invulnerable = 0.85f + s.extraInvulnerability;
        s.effects.push_back({s.p, 0.3f, false});
        if (s.health <= 0)
        {
            if (s.encounter == 3 && !s.revivalUsed && s.allies > 0 && (s.dominantTrait == 6 || s.dominantTrait == 4))
            {
                s.revivalUsed = true;
                s.health = MaxHealth(s) * .4f;
                Notice(
                    s,
                    s.dominantTrait == 6
                        ? L"\uacc4\uc2b9\uc790\ub4e4\uc774 \ub2f9\uc2e0\uc744 \ub2e4\uc2dc \uc77c\uc73c\ud0a8\ub2e4."
                        : L"\uacc4\uc2b9\uc790\uac00 \ubab8\uc744 \ub358\uc838 \uce58\uba85\uc0c1\uc744 \ub9c9\uc558\ub2e4."
                );
                return;
            }
            s.phase = Defeated;
        }
    }

    inline void Shoot(Session& s, Point from, Point toward, bool hostile, float damage, float range, float speed)
    {
        Point direction = Direction(from, toward);
        if (std::hypot(direction.x, direction.y) < 0.5)
        {
            direction = Point(1, 0);
        }
        s.projectiles.push_back({from, direction, range, damage, speed, hostile});
        if (!hostile)
        {
            s.playerShotAnimation = ShotAnimationDuration;
            s.playerShotAim = direction;
            GameAudio::Emit(GameAudio::Cue::Attack, from.x, from.y, GameAudio::Space::Encounter);
        }
    }

    inline void ExecuteBossPattern(Session& s, Enemy& enemy)
    {
        const auto pattern = CurrentBossPattern(enemy, s.encounter, s.phaseTwo);
        const auto tuning = BossTuning(s.encounter);
        const float damageBase = MaxHealth(s) * tuning.damage;
        if (IsBossAreaPattern(pattern))
        {
            if (s.encounter >= 1 && s.encounter <= 3)
            {
                enemy.areaRecovery = BossAreaRecoveryDuration;
            }
            s.bossGroundImpact = {pattern, enemy.p, enemy.aim, BossGroundImpactDuration};
            const auto impact =
                pattern == BossPattern::Slam || pattern == BossPattern::TwinStrike ? enemy.aim : enemy.p;
            GameAudio::Emit(GameAudio::Cue::BossAreaImpact, impact.x, impact.y, GameAudio::Space::Encounter);
            if (pattern == BossPattern::Slam)
            {
                s.effects.push_back({enemy.aim, .4f, false});
            }
            if (BossAreaHits(enemy, pattern, s.p, s.encounter))
            {
                const float damage = pattern == BossPattern::Sweep ? .21f : pattern == BossPattern::Quake ? .22f : .24f;
                Hurt(s, damageBase * damage);
            }
            return;
        }

        const bool volley = pattern == BossPattern::Volley;
        GameAudio::Emit(GameAudio::Cue::BossProjectileAttack, enemy.p.x, enemy.p.y, GameAudio::Space::Encounter);
        const float damage = damageBase * (volley ? .13f : .17f);
        for (int shot = 0; shot < BossProjectileCount(pattern, s.encounter); ++shot)
        {
            const auto direction = BossProjectileDirection(enemy, pattern, shot, s.encounter);
            const Point target(enemy.p.x + direction.x, enemy.p.y + direction.y);
            Shoot(s, enemy.p, target, true, damage, BossProjectileRange(pattern, s.encounter), volley ? 315.f : 215.f);
        }
    }

    inline void Kill(Session& s, Enemy& enemy)
    {
        ++s.kills;
        AddDrop(s, enemy.p, Soul, enemy.kind == Boss ? 10 : 1);
        if (enemy.kind == Boss)
        {
            if (s.encounter != 1 || !s.completedOnce)
            {
                AddDrop(s, enemy.p, Weapon, 2);
            }
            s.bossState = 3;
            s.phase = Cleared;
            s.bossGroundImpact.remaining = 0;
            s.bossTimer = HasNextBoss(s) ? NextBossDelay : 0.f;
            s.completedOnce = true;
            s.magnetTimer = 30;
            AddDrop(s, enemy.p, Healing, 2);
            Notice(s, std::wstring(BossName(s)) + L"\uc744 \uc4f0\ub7ec\ub728\ub838\ub2e4.");
        }
        else
        {
            if (s.kills % 5 == 0)
            {
                AddDrop(s, Point(enemy.p.x + 8, enemy.p.y), Weapon);
            }
            if (s.kills % 6 == 0 || s.random() % 100 < 12)
            {
                AddDrop(s, enemy.p, Healing);
            }
            if (s.kills % 9 == 0)
            {
                AddDrop(s, enemy.p, Magnet);
            }
        }
        s.effects.push_back({enemy.p, 0.3f, false});
    }

    inline void CollectDrops(Session& s, float dt, bool collectAll = false, const Point* previousPosition = nullptr)
    {
        const int previousLevel = s.level;
        const int previousWeapon = s.weapon;
        bool collected = false;
        for (auto& drop : s.drops)
        {
            if (drop.amount <= 0)
            {
                continue;
            }
            if (drop.kind == Healing && s.health >= MaxHealth(s) && !collectAll)
            {
                continue;
            }
            const double d = Distance(s.p, drop.p);
            // Raid healing requires stepping onto the drop, even for a saved magnet pickup.
            if (s.encounter == 1 && drop.kind == Healing && !collectAll)
            {
                if (d > 14 || !previousPosition || Distance(*previousPosition, drop.p) <= 14)
                {
                    continue;
                }
            }
            if (d <= PickupRadius(s) || collectAll)
            {
                drop.attracted = true;
            }
            if (!drop.attracted)
            {
                continue;
            }
            if (d <= 14 || collectAll)
            {
                collected = true;
                switch (drop.kind)
                {
                    case Soul:
                        s.souls += drop.amount;
                        AddXp(s, drop.amount * s.soulExperience);
                        break;
                    case Weapon:
                        s.weapon = std::min(20, s.weapon + drop.amount);
                        s.upgrades += drop.amount;
                        Notice(
                            s,
                            L"\ubb34\uae30 \uac15\ud654 \u00b7 \ubc1c\uc0ac\uccb4 \ud53c\ud574\ub7c9\uc774 \uc99d\uac00\ud588\uc2b5\ub2c8\ub2e4."
                        );
                        break;
                    case Healing:
                        s.health = std::min(MaxHealth(s), s.health + drop.amount * 28);
                        s.effects.push_back({s.p, 0.35f, true});
                        Notice(s, L"\ud68c\ubcf5\uc57d\uc744 \ud761\uc218\ud588\uc2b5\ub2c8\ub2e4.");
                        break;
                    case Magnet:
                        s.magnetTimer = std::max(s.magnetTimer, 10.0f);
                        Notice(
                            s,
                            L"\ud761\uc778\uc11d \u00b7 \uba40\ub9ac \uc788\ub294 \uc544\uc774\ud15c\uc774 \ub04c\ub824\uc635\ub2c8\ub2e4."
                        );
                        break;
                }
                drop.amount = 0;
            }
            else
            {
                Point direction = Direction(drop.p, s.p);
                double step = std::min(d, (190 + d * 1.8) * dt);
                drop.p.x += direction.x * step;
                drop.p.y += direction.y * step;
            }
        }
        if (collected)
        {
            const bool upgraded = s.level > previousLevel || s.weapon > previousWeapon;
            GameAudio::Emit(upgraded ? GameAudio::Cue::Growth : GameAudio::Cue::Pickup,
                            s.p.x, s.p.y, GameAudio::Space::Encounter);
        }
        s.drops.erase(
            std::remove_if(
                s.drops.begin(),
                s.drops.end(),
                [](const Drop& d)
                {
                    return d.amount <= 0;
                }
            ),
            s.drops.end()
        );
    }

    inline void Update(Session& s, float dt, Point input, bool sprint)
    {
        s.playerSprinting = false;
        s.playerShotAnimation = std::max(0.f, s.playerShotAnimation - dt);
        s.bossGroundImpact.remaining = std::max(0.f, s.bossGroundImpact.remaining - dt);
        s.noticeTimer = std::max(0.0f, s.noticeTimer - dt);
        s.levelFlash = std::max(0.0f, s.levelFlash - dt);
        for (auto& effect : s.effects)
        {
            effect.time -= dt;
        }
        s.effects.erase(
            std::remove_if(
                s.effects.begin(),
                s.effects.end(),
                [](const HitEffect& e)
                {
                    return e.time <= 0;
                }
            ),
            s.effects.end()
        );
        if (HasNextBoss(s))
        {
            MovePlayer(s, dt, input, sprint);
            return;
        }
        if (s.phase != Fighting || s.judgementPending)
        {
            return;
        }
        s.elapsed += dt;
        if (s.encounter == 3 && !s.phaseTwo)
        {
            for (const auto& enemy : s.enemies)
            {
                if (enemy.kind == Boss && enemy.health <= enemy.maxHealth * .5f)
                {
                    s.phaseTwo = true;
                    break;
                }
            }
            if (s.phaseTwo)
            {
                Notice(
                    s,
                    L"\uc5d0\ub179\uc774 \ub2f9\uc2e0\uc774 \ub0a8\uae34 \uc0b6\uc758 \ubc29\ud5a5\uc744 \uc77d\ub294\ub2e4."
                );
                if (s.dominantTrait == 0)
                {
                    SpawnEnemy(s, Raider, Point(144, 0));
                    SpawnEnemy(s, Raider, Point(-144, 0));
                    SpawnEnemy(s, Raider, Point(0, -144));
                }
                else if (s.dominantTrait == 1)
                {
                    AddDrop(s, s.p, Healing, 3);
                }
            }
        }
        if (s.encounter == 1 && s.elapsed >= RaidTimeLimit)
        {
            s.invulnerable = 0;
            Hurt(s, MaxHealth(s), false);
            return;
        }
        s.supportTimer = std::max(0.f, s.supportTimer - dt);
        if (s.encounter == 3 && s.allies > 0 && s.supportTimer <= 0)
        {
            s.health = std::min(MaxHealth(s), s.health + s.allies * 2);
            s.supportTimer = 8;
            s.effects.push_back({s.p, .35f, true});
        }
        s.invulnerable = std::max(0.0f, s.invulnerable - dt);
        s.magnetTimer = std::max(0.0f, s.magnetTimer - dt);
        s.shotTimer = std::max(0.0f, s.shotTimer - dt);
        const Point previousPosition = s.p;
        MovePlayer(s, dt, input, sprint);

        s.flowTimer -= dt;
        if (s.flowTimer <= 0)
        {
            s.flow = Flood(s, CellOf(s.p));
            s.flowTimer = 0.2f;
        }

        s.spawnTimer -= dt;
        const bool bossActive = s.bossState == 2;
        if (s.spawnTimer <= 0 && s.enemies.size() < (bossActive ? 12u : 36u))
        {
            s.spawnTimer =
                bossActive ? std::max(2.5f, 5.f - s.opponents * .3f) : std::max(0.75f, 2.0f - s.elapsed * 0.009f);
            for (int tries = 0; tries < 80; ++tries)
            {
                int cell = 1 + s.random() % (CellCount - 2);
                Point p = CenterOf(cell % MapSize, cell / MapSize);
                double d = Distance(p, s.p);
                if (s.blocked[cell] || s.flow[cell] < 0 || d < 250 || d > 520 || !Walkable(s, p, 14))
                {
                    continue;
                }
                bool occupied = false;
                for (const auto& e : s.enemies)
                {
                    if (Distance(e.p, p) < 40)
                    {
                        occupied = true;
                    }
                }
                if (occupied)
                {
                    continue;
                }
                int roll = s.random() % 10;
                int kind = s.elapsed > 25 && roll < 2 ? Archer : roll < 4 ? Runner : Raider;
                SpawnEnemy(s, kind, p);
                break;
            }
        }

        const bool farmingReady =
            s.encounter == 0 && s.kills >= KillGoal && s.souls >= SoulGoal && s.upgrades > 0 && s.level >= 4;
        const bool raidReady = s.encounter == 1 && s.elapsed >= RaidBossWarningAt;
        if (s.bossState == 0 && (farmingReady || raidReady))
        {
            s.bossState = 1;
            s.bossTimer =
                raidReady
                    ? std::max(
                          0.f,
                          std::min(BossWarningDuration, RaidBossWarningAt + BossWarningDuration - (s.elapsed - dt))
                      )
                    : BossWarningDuration;
            Notice(s, std::wstring(BossName(s)) + L"\uc774 \uc811\uadfc\ud569\ub2c8\ub2e4.");
        }
        if (s.bossState == 1)
        {
            s.bossTimer -= dt;
            if (s.bossTimer <= 0)
            {
                s.bossState = 2;
                SpawnEnemy(s, Boss, CenterOf(Center, Center + 9));
            }
        }

        const auto bossTuning = BossTuning(s.encounter);
        for (auto& enemy : s.enemies)
        {
            enemy.flash = std::max(0.0f, enemy.flash - dt);
            enemy.spawnTime = std::max(0.0f, enemy.spawnTime - dt);
            enemy.areaRecovery = std::max(0.f, enemy.areaRecovery - dt);
            enemy.movementDirection = {};
            if (enemy.spawnTime > 0 || enemy.health <= 0)
            {
                continue;
            }
            double d = Distance(enemy.p, s.p);
            enemy.attackTimer -= dt;
            // Finish any telegraphed attack before switching to the phase-two pattern cycle.
            if (enemy.kind == Boss && s.encounter != 3 && !s.phaseTwo &&
                BossEnraged(enemy, s.encounter) && enemy.windup <= 0)
            {
                s.phaseTwo = true;
                enemy.attack = 0;
                enemy.attackTimer = .85f;
                Notice(
                    s,
                    L"\ubcf4\uc2a4 2\ub2e8\uacc4 \u00b7 \uc0c8\ub85c\uc6b4 \uacf5\uaca9\uc5d0 \ub300\ube44\ud558\uc138\uc694."
                );
            }
            if (enemy.windup > 0)
            {
                enemy.windup -= dt;
                if (enemy.windup <= 0)
                {
                    if (enemy.kind == Boss)
                    {
                        ExecuteBossPattern(s, enemy);
                    }
                    else
                    {
                        Shoot(s, enemy.p, enemy.aim, true, 10, 430, 165);
                    }
                    enemy.attackTimer = enemy.kind == Boss ? (s.phaseTwo ? 1.3f : 2.25f) * bossTuning.recovery : 2.7f;
                    ++enemy.attack;
                }
            }
            else if (enemy.areaRecovery == 0)
            {
                // Try to close the gap first, then use the next ranged pattern against a kiting player.
                if (enemy.kind == Boss && enemy.attackTimer <= -2 && d < 320 * bossTuning.reach &&
                    d >= BossAttackRange(CurrentBossPattern(enemy, s.encounter, s.phaseTwo), s.encounter))
                {
                    ++enemy.attack;
                }
                if (enemy.attackTimer <= 0 &&
                    ((enemy.kind == Boss &&
                      d < BossAttackRange(CurrentBossPattern(enemy, s.encounter, s.phaseTwo), s.encounter) &&
                      ClearPath(s, enemy.p, s.p)) ||
                     (enemy.kind == Archer && d < 320)))
                {
                    enemy.aim = s.p;
                    if (enemy.kind == Boss && s.encounter == 3)
                    {
                        enemy.aim.x += input.x * 24;
                        enemy.aim.y += input.y * 24;
                        if (s.phaseTwo && s.dominantTrait == 2 && !s.memories.empty() &&
                            IsBossAreaPattern(CurrentBossPattern(enemy, s.encounter, s.phaseTwo)))
                        {
                            enemy.aim = s.memories[(int)(s.elapsed / 4) % s.memories.size()];
                        }
                    }
                    const Point aimDirection = Direction(enemy.p, enemy.aim);
                    if (aimDirection.x != 0 || aimDirection.y != 0) enemy.facingDirection = aimDirection;
                    enemy.windup =
                        enemy.kind == Boss ? BossWindup(CurrentBossPattern(enemy, s.encounter, s.phaseTwo)) : .75f;
                }
                else if (enemy.kind != Archer || d > 190 || !ClearPath(s, enemy.p, s.p))
                {
                    float radius = enemy.kind == Boss ? 20.0f : 12.0f;
                    const Point goal = ChasePoint(s, enemy.p, radius);
                    const Point direction = Direction(enemy.p, goal);
                    float speed = enemy.kind == Boss     ? (s.phaseTwo ? bossTuning.enragedWalkSpeed : bossTuning.walkSpeed)
                                  : enemy.kind == Runner ? 66.0f
                                  : enemy.kind == Archer ? 35.0f
                                                         : 43.0f;
                    if (d > radius + 8)
                    {
                        const Point previous = enemy.p;
                        const double step = std::min((double)speed * dt, Distance(previous, goal));
                        Move(s, enemy.p, Point(direction.x * step, direction.y * step), radius);
                        enemy.movementDirection = Direction(previous, enemy.p);
                        if (enemy.movementDirection.x != 0 || enemy.movementDirection.y != 0)
                        {
                            enemy.facingDirection = enemy.movementDirection;
                        }
                        if (enemy.kind == Boss)
                        {
                            enemy.walkDistance += Distance(previous, enemy.p);
                        }
                    }
                }
            }
            if (Distance(enemy.p, s.p) < (enemy.kind == Boss ? 31 : 23))
            {
                Hurt(s, enemy.kind == Boss ? MaxHealth(s) * .18f * bossTuning.damage : 9.f);
            }
        }
        if (s.phase == Defeated)
        {
            return;
        }

        double nearest = Range(s);
        Enemy* target = nullptr;
        s.targetId = -1;
        for (auto& enemy : s.enemies)
        {
            double d = Distance(s.p, enemy.p);
            if (enemy.health > 0 && enemy.spawnTime <= 0 && d <= nearest && ClearPath(s, s.p, enemy.p))
            {
                nearest = d;
                target = &enemy;
            }
        }
        if (target)
        {
            s.targetId = target->id;
            if (s.shotTimer <= 0)
            {
                Shoot(s, s.p, target->p, false, Damage(s), Range(s), 430);
                s.shotTimer = Cooldown(s);
            }
        }

        for (auto& shot : s.projectiles)
        {
            double distance = std::min(shot.remaining, shot.speed * dt);
            int steps = std::max(1, (int)std::ceil(distance / 4));
            for (int i = 0; i < steps && shot.remaining > 0; ++i)
            {
                shot.p.x += shot.direction.x * distance / steps;
                shot.p.y += shot.direction.y * distance / steps;
                shot.remaining -= (float)(distance / steps);
                if (!Walkable(s, shot.p, 2))
                {
                    shot.remaining = 0;
                    break;
                }
                if (shot.hostile)
                {
                    if (Distance(shot.p, s.p) < 13)
                    {
                        Hurt(s, shot.damage);
                        shot.remaining = 0;
                    }
                }
                else
                {
                    for (auto& enemy : s.enemies)
                    {
                        if (enemy.health <= 0 || enemy.spawnTime > 0)
                        {
                            continue;
                        }
                        if (Distance(shot.p, enemy.p) < (enemy.kind == Boss ? 23 : 15))
                        {
                            enemy.health -= shot.damage;
                            GameAudio::Emit(
                                GameAudio::Cue::MonsterHit,
                                enemy.p.x,
                                enemy.p.y,
                                GameAudio::Space::Encounter
                            );
                            enemy.flash = HitFlashDuration;
                            shot.remaining = 0;
                            if (enemy.kind == Boss && s.encounter == 3 && !s.judgementSeen &&
                                enemy.health <= enemy.maxHealth * .1f)
                            {
                                enemy.health = enemy.maxHealth * .1f;
                                s.judgementPending = true;
                                s.invulnerable = .85f;
                            }
                            if (enemy.health <= 0)
                            {
                                Kill(s, enemy);
                            }
                            break;
                        }
                    }
                }
                if (s.phase != Fighting)
                {
                    break;
                }
            }
            if (s.phase != Fighting || s.judgementPending)
            {
                break;
            }
        }
        s.projectiles.erase(
            std::remove_if(
                s.projectiles.begin(),
                s.projectiles.end(),
                [](const Projectile& p)
                {
                    return p.remaining <= 0;
                }
            ),
            s.projectiles.end()
        );
        s.enemies.erase(
            std::remove_if(
                s.enemies.begin(),
                s.enemies.end(),
                [](const Enemy& e)
                {
                    return e.health <= 0;
                }
            ),
            s.enemies.end()
        );
        if (s.phase == Defeated)
        {
            return;
        }
        CollectDrops(s, dt, s.phase == Cleared, &previousPosition);
        if (s.phase == Cleared)
        {
            s.enemies.clear();
            s.projectiles.clear();
            s.health = MaxHealth(s);
        }
    }

    inline void Write(std::ostream& out, const Session& s, bool extended = false)
    {
        out << s.seed << ' ' << s.active << ' ' << s.completedOnce << ' ' << s.phase << ' ' << s.level << ' ' << s.xp
            << ' ' << s.weapon << ' ' << s.kills << ' ' << s.souls << ' ' << s.upgrades << ' ' << s.nextEnemyId << ' '
            << s.bossState << ' ' << s.bossTimer << ' ' << s.elapsed << ' ' << s.health << ' ' << s.stamina << ' '
            << s.shotTimer << ' ' << s.invulnerable << ' ' << s.spawnTimer << ' ' << s.magnetTimer << ' ' << s.p.x
            << ' ' << s.p.y << '\n';
        out << s.random << '\n';
        out << s.enemies.size() << '\n';
        for (const auto& e : s.enemies)
        {
            out << e.id << ' ' << e.kind << ' ' << e.p.x << ' ' << e.p.y << ' ' << e.health << ' ' << e.maxHealth << ' '
                << e.attackTimer << ' ' << e.windup << ' ' << e.spawnTime << ' ' << e.attack << ' ' << e.aim.x << ' '
                << e.aim.y << '\n';
        }
        out << s.projectiles.size() << '\n';
        for (const auto& p : s.projectiles)
        {
            out << p.p.x << ' ' << p.p.y << ' ' << p.direction.x << ' ' << p.direction.y << ' ' << p.remaining << ' '
                << p.damage << ' ' << p.speed << ' ' << p.hostile << '\n';
        }
        out << s.drops.size() << '\n';
        for (const auto& d : s.drops)
        {
            out << d.p.x << ' ' << d.p.y << ' ' << d.kind << ' ' << d.amount << ' ' << d.attracted << '\n';
        }
        if (extended)
        {
            out << s.encounter << ' ' << s.dominantTrait << ' ' << s.allies << ' ' << s.opponents << ' '
                << s.judgementPending << ' ' << s.judgementSeen << ' ' << s.revivalUsed << ' ' << s.supportTimer << ' '
                << s.phaseTwo << '\n';
        }
    }

    inline bool Valid(float value, float low, float high)
    {
        return std::isfinite(value) && value >= low && value <= high;
    }

    inline bool ValidPoint(Point p)
    {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::abs(p.x) < MapSize * CellSize &&
               std::abs(p.y) < MapSize * CellSize;
    }

    inline bool Read(std::istream& in, Session& s, bool extended = false)
    {
        Session loaded;
        in >> loaded.seed >> loaded.active >> loaded.completedOnce >> loaded.phase >> loaded.level >> loaded.xp >>
            loaded.weapon >> loaded.kills >> loaded.souls >> loaded.upgrades >> loaded.nextEnemyId >>
            loaded.bossState >> loaded.bossTimer >> loaded.elapsed >> loaded.health >> loaded.stamina >>
            loaded.shotTimer >> loaded.invulnerable >> loaded.spawnTimer >> loaded.magnetTimer >> loaded.p.x >>
            loaded.p.y;
        if (!in || loaded.phase < Fighting || loaded.phase > Cleared || loaded.level < 1 || loaded.level > 30 ||
            loaded.xp < 0 || loaded.xp >= NextXp(loaded) || loaded.weapon < 0 || loaded.weapon > 20 ||
            loaded.kills < 0 || loaded.souls < 0 || loaded.upgrades < 0 || loaded.nextEnemyId < 1 ||
            loaded.bossState < 0 || loaded.bossState > 3 || !Valid(loaded.bossTimer, -1, 4) ||
            !Valid(loaded.elapsed, 0, 1e8f) || !Valid(loaded.health, 0, MaxHealth(loaded)) ||
            !Valid(loaded.stamina, 0, 100) || !Valid(loaded.shotTimer, 0, 1) || !Valid(loaded.invulnerable, 0, 1) ||
            !Valid(loaded.spawnTimer, -1e8f, 5) || !Valid(loaded.magnetTimer, 0, 30) || !ValidPoint(loaded.p))
        {
            return false;
        }
        if (loaded.phase != Defeated && loaded.health <= 0)
        {
            return false;
        }
        in >> loaded.random;
        GenerateMap(loaded);
        if (!Walkable(loaded, loaded.p, 10))
        {
            return false;
        }
        size_t count = 0;
        if (!(in >> count) || count > 64)
        {
            return false;
        }
        int bosses = 0;
        for (size_t i = 0; i < count; ++i)
        {
            Enemy e;
            in >> e.id >> e.kind >> e.p.x >> e.p.y >> e.health >> e.maxHealth >> e.attackTimer >> e.windup >>
                e.spawnTime >> e.attack >> e.aim.x >> e.aim.y;
            if (!in || e.id < 1 || e.id >= loaded.nextEnemyId || e.kind < Raider || e.kind > Boss || !ValidPoint(e.p) ||
                !ValidPoint(e.aim) || !Valid(e.maxHealth, 1, 10000) || !Valid(e.health, 0, e.maxHealth) ||
                e.health <= 0 || !Valid(e.attackTimer, -1e8f, 5) || !Valid(e.windup, -1, 2) ||
                !Valid(e.spawnTime, 0, 1) || e.attack < 0 || !Walkable(loaded, e.p, e.kind == Boss ? 20.0f : 12.0f))
            {
                return false;
            }
            for (const auto& previous : loaded.enemies)
            {
                if (previous.id == e.id)
                {
                    return false;
                }
            }
            if (e.kind == Boss)
            {
                ++bosses;
            }
            e.facingDirection = Direction(e.p, e.windup > 0 ? e.aim : loaded.p);
            loaded.enemies.push_back(e);
        }
        if (bosses != (loaded.bossState == 2 ? 1 : 0))
        {
            return false;
        }
        if (!(in >> count) || count > 4096)
        {
            return false;
        }
        for (size_t i = 0; i < count; ++i)
        {
            Projectile p;
            in >> p.p.x >> p.p.y >> p.direction.x >> p.direction.y >> p.remaining >> p.damage >> p.speed >> p.hostile;
            if (!in || !ValidPoint(p.p) || !ValidPoint(p.direction) ||
                std::abs(std::hypot(p.direction.x, p.direction.y) - 1) > 0.001 || !Valid(p.remaining, 0, 700) ||
                !Valid(p.damage, 0, 1000) || !Valid(p.speed, 1, 1000))
            {
                return false;
            }
            loaded.projectiles.push_back(p);
        }
        if (!(in >> count) || count > 100000)
        {
            return false;
        }
        for (size_t i = 0; i < count; ++i)
        {
            Drop d;
            in >> d.p.x >> d.p.y >> d.kind >> d.amount >> d.attracted;
            if (!in || !ValidPoint(d.p) || d.kind < Soul || d.kind > Magnet || d.amount < 1 || d.amount > 100000)
            {
                return false;
            }
            loaded.drops.push_back(d);
        }
        if (extended)
        {
            in >> loaded.encounter >> loaded.dominantTrait >> loaded.allies >> loaded.opponents >>
                loaded.judgementPending >> loaded.judgementSeen >> loaded.revivalUsed >> loaded.supportTimer >>
                loaded.phaseTwo;
            if (!in || loaded.encounter < 0 || loaded.encounter > 3 || loaded.dominantTrait < 0 ||
                loaded.dominantTrait > 6 || loaded.allies < 0 || loaded.allies > 8 || loaded.opponents < 0 ||
                loaded.opponents > 8 || !Valid(loaded.supportTimer, 0, 8) ||
                (loaded.judgementPending &&
                 (loaded.encounter != 3 || loaded.judgementSeen || loaded.phase != Fighting || loaded.bossState != 2)))
            {
                return false;
            }
        }
        loaded.generation = s.generation + 1;
        s = loaded;
        return true;
    }
}
