#pragma once
#include <algorithm>
#include <string>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <random>
#include <set>
#include <vector>
#include <ShlObj.h>
#include "LevelOne.h"
#include "StoryState.h"
#include "SocietyState.h"
#include "CharacterMotion.h"
#include "IsometricView.h"
#include "PlayerProfile.h"
#include "PlayerSprint.h"
#include "Affinity.h"
#include "Weather.h"

namespace Game
{
    enum Ability
    {
        Body,
        Sense,
        Mind,
        Fate,
        Matter,
        Life,
        AbilityCount
    };

    enum SiteKind
    {
        Camp,
        Wounded,
        Herb,
        Cache,
        Relic,
        Shrine
    };

    enum Event
    {
        Awakened,
        Gathered,
        Salvaged,
        Repaired,
        Rested,
        Healed,
        Sacrificed,
        Robbed,
        Investigated,
        Offered,
        Born,
        Befriended,
        Learned,
        Remembered,
        FieldCleared
    };

    struct Vec
    {
        double x = 0, y = 0;

        Vec(double a = 0, double b = 0)
            : x(a),
              y(b)
        {
        }
    };

    inline double Distance(Vec a, Vec b)
    {
        return std::hypot(a.x - b.x, a.y - b.y);
    }

    inline unsigned Hash(int x, int y, int salt)
    {
        unsigned h = (2166136261u ^ (unsigned)x) * 16777619u;
        h = (h ^ (unsigned)y) * 16777619u;
        h = (h ^ (unsigned)salt) * 16777619u;
        h ^= h >> 13;
        return h * 1274126177u;
    }

    inline double SettlementRoad(Vec p);

    inline float Road(Vec p)
    {
        return (float)std::min(
            SettlementRoad(p),
            std::min(
                std::abs(p.x - p.y) * 0.7071,
                std::min(std::abs(p.x + p.y + 128) * 0.7071, std::abs(p.y - std::sin(p.x / 145) * 100 + 320) * 0.78)
            )
        );
    }

    typedef std::pair<int, int> Key;

    struct Site
    {
        Key key;
        Vec p;
        SiteKind kind;
        Ability ability;
    };

    struct SiteState
    {
        int stage = 0;
        double readyAt = 0;
        bool trained = false;
    };

    struct WildlifeReaction
    {
        Vec away, fleeGoal;
        double knockbackRemaining = 0, fleeRemaining = 0;

        bool Active() const { return knockbackRemaining > 0 || fleeRemaining > 0; }
    };

    struct Npc
    {
        Affinity::Memory affinity;
        unsigned artCatalogVersion = 0;
        std::vector<std::string> artParts;
        std::array<int, 3> artPalettes = {{0, 0, 0}};
        Society::Life life;
        CharacterMotion motion;
        Vec p, home;
        int id = 0, archetype = 0, trust = 0;
        Ability ability = Body;
        std::array<int, 7> echo = {};
        int originDeathId = 0, origin = 0, relationship = 0, power = 20;
        bool met = false, saved = false, changed = false, freeWill = false;
        bool followingPlayer = false;
        bool returningHome = false;
        WildlifeReaction wildlifeReaction; // Session-local, omitted from saves.
        // Session-local ranged combat state.
        float monsterShotCooldown = 0, monsterShotAnimation = 0;
        Vec monsterShotAim;

        std::wstring Name() const
        {
            return Society::PersonalName(id);
        }
    };

    struct Animal
    {
        Npc actor;
        int species = 0;
        float health = 60, maxHealth = 60;
        bool balanceInitialized = false;
        bool disasterBoss = false;
        double respawn = 0, cooldown = 0, wander = 0;
        float hitFlash = 0;
        Vec destination;
        bool chasing = false, moving = false;
        float yaw = 0;
        // Session-local pursuit state.
        Vec pursuitGoal, chaseProgressAnchor;
        double blockedChaseTime = 0, chaseRetry = 0;
    };

    constexpr int InventoryColumns = 4, InventoryRows = 3;
    constexpr int InventoryCapacity = InventoryColumns * InventoryRows;
    constexpr int BreadItem = 1;
    constexpr int FirstEquipmentItem = 5, LastEquipmentItem = 19;
    constexpr int EquipmentItemCount = LastEquipmentItem - FirstEquipmentItem + 1;
    constexpr int LegacyEquipmentItemCount = 4;
    constexpr int PotionItem = 20;
    constexpr int InventoryItemCount = PotionItem;
    constexpr int BagEquipmentCapacity = InventoryCapacity - (FirstEquipmentItem - BreadItem);

    enum class EquipmentSlot { Weapon, Helmet, Armor, Legs, Boots, Count };
    constexpr int EquipmentSlotCount = 5;
    static_assert(EquipmentSlotCount == static_cast<int>(EquipmentSlot::Count), "Equipment slot count must match enum");

    struct Equipment
    {
        int price;
        int bonusPercent;
        EquipmentSlot slot;
        const wchar_t* name;
        Art::ArmorFinish finish = Art::ArmorFinish::None;
    };

    inline const Equipment* EquipmentOffer(int item)
    {
        static constexpr Equipment offers[EquipmentItemCount] = {
            {12, 12, EquipmentSlot::Weapon, L"\uc0ac\ub0e5 \ud65c"},
            {28, 25, EquipmentSlot::Weapon, L"\uac15\ucca0 \uc11d\uad81"},
            {16, 8, EquipmentSlot::Armor, L"\uac00\uc8fd \uac11\uc637", Art::ArmorFinish::Leather},
            {32, 13, EquipmentSlot::Armor, L"\ucca0 \uac11\uc637", Art::ArmorFinish::Iron},
            {10, 3, EquipmentSlot::Helmet, L"\uac00\uc8fd \ud22c\uad6c", Art::ArmorFinish::Leather},
            {20, 5, EquipmentSlot::Helmet, L"\ucca0 \ud22c\uad6c", Art::ArmorFinish::Iron},
            {35, 7, EquipmentSlot::Helmet, L"\uac15\ucca0 \ud22c\uad6c", Art::ArmorFinish::Steel},
            {10, 2, EquipmentSlot::Legs, L"\ucc9c \ubc14\uc9c0", Art::ArmorFinish::Cloth},
            {18, 4, EquipmentSlot::Legs, L"\uac00\uc8fd \ubc14\uc9c0", Art::ArmorFinish::Leather},
            {30, 6, EquipmentSlot::Legs, L"\uac15\ucca0 \uac01\ubc18", Art::ArmorFinish::Steel},
            {10, 2, EquipmentSlot::Boots, L"\ucc9c \uc7a5\ud654", Art::ArmorFinish::Cloth},
            {16, 4, EquipmentSlot::Boots, L"\uac00\uc8fd \uc7a5\ud654", Art::ArmorFinish::Leather},
            {26, 5, EquipmentSlot::Boots, L"\uac15\ucca0 \uc7a5\ud654", Art::ArmorFinish::Steel},
            {48, 30, EquipmentSlot::Weapon, L"\uac15\ucca0 \uc7a5\uad81"},
            {52, 16, EquipmentSlot::Armor, L"\uac15\ucca0 \uac11\uc637", Art::ArmorFinish::Steel},
        };
        return item >= FirstEquipmentItem && item <= LastEquipmentItem ? &offers[item - FirstEquipmentItem] : nullptr;
    }

    struct Player
    {
        PlayerProfile profile;
        Vec p, checkpoint;
        float health = 100, stamina = 100;
        PlayerSprint sprint;
        int bread = 3, herbs = 1, wood = 0, fragments = 0;
        int potions = 0;
        int spouseId = 0;
        bool indoors = false;
        Vec roomPosition;
        int hallSeat = -1;
        std::array<int, InventoryCapacity> inventory = {};
        std::array<bool, EquipmentItemCount> ownedEquipment = {};
        std::array<int, EquipmentSlotCount> equipped = {};
        Ability ability = Fate;
        std::array<int, AbilityCount> training = {};
        std::array<int, AbilityCount> skills = {};
        std::array<int, 7> echo = {};
        double exploration = 0;
    };

    constexpr int SkillsPerTree = 3;

    inline bool HasSkill(const Player& player, Ability ability, int node)
    {
        return ability >= Body && ability < AbilityCount && node >= 0 && node < SkillsPerTree &&
               (player.skills[ability] & (1 << node)) != 0;
    }

    inline float SkillCooldown(const Player& player)
    {
        return HasSkill(player, Sense, 1) ? .90f : 1.f;
    }

    inline float SkillRange(const Player& player)
    {
        return HasSkill(player, Sense, 0) ? 35.f : 0.f;
    }

    inline bool OwnsEquipment(const Player& player, int item)
    {
        return EquipmentOffer(item) && player.ownedEquipment[item - FirstEquipmentItem];
    }

    inline int EquippedItem(const Player& player, EquipmentSlot slot)
    {
        const int index = static_cast<int>(slot);
        if (index < 0 || index >= EquipmentSlotCount)
        {
            return 0;
        }
        const int item = player.equipped[index];
        return OwnsEquipment(player, item) && EquipmentOffer(item)->slot == slot ? item : 0;
    }

    inline float EquipmentDamageMultiplier(const Player& player)
    {
        const auto* offer = EquipmentOffer(EquippedItem(player, EquipmentSlot::Weapon));
        const int attack = (offer ? offer->bonusPercent : 0) + (HasSkill(player, Body, 0) ? 8 : 0) +
                           (HasSkill(player, Body, 1) ? 10 : 0);
        return 1.f + attack / 100.f;
    }

    inline float EquipmentDamageTakenMultiplier(const Player& player)
    {
        int defense = 0;
        for (int i = 1; i < EquipmentSlotCount; ++i)
        {
            const auto* offer = EquipmentOffer(EquippedItem(player, static_cast<EquipmentSlot>(i)));
            if (offer) defense += offer->bonusPercent;
        }
        const int protection = (HasSkill(player, Body, 2) ? 8 : 0) + (HasSkill(player, Matter, 2) ? 6 : 0);
        return 1.f - (std::min(defense, 34) + protection) / 100.f;
    }

    inline void ApplyCombatBonuses(const Player& player, LevelOne::Session& level)
    {
        level.equipmentDamageMultiplier = EquipmentDamageMultiplier(player);
        level.equipmentDamageTakenMultiplier = EquipmentDamageTakenMultiplier(player);
        level.skillRange = SkillRange(player);
        level.skillCooldown = SkillCooldown(player);
        level.extraPickupRadius = HasSkill(player, Sense, 2) ? 40.f : 0.f;
        level.soulExperience = HasSkill(player, Fate, 0) ? 8 : 6;
        level.extraInvulnerability = HasSkill(player, Fate, 2) ? .15f : 0.f;
    }

    inline int InventoryQuantity(const Player& player, int item)
    {
        static const int Player::* quantities[] = {&Player::bread, &Player::herbs, &Player::wood, &Player::fragments};
        if (item >= BreadItem && item < FirstEquipmentItem)
        {
            return player.*quantities[item - BreadItem];
        }
        if (item == PotionItem) return player.potions;
        return OwnsEquipment(player, item) && EquippedItem(player, EquipmentOffer(item)->slot) != item;
    }

    inline std::array<int, InventoryCapacity> InventoryLayout(const Player& player)
    {
        auto slots = player.inventory;
        bool present[InventoryItemCount + 1] = {};
        for (int& item : slots)
        {
            if (InventoryQuantity(player, item) <= 0 || present[item])
            {
                item = 0;
            }
            else
            {
                present[item] = true;
            }
        }
        for (int item = 1; item <= InventoryItemCount; ++item)
        {
            if (!present[item] && InventoryQuantity(player, item) > 0)
            {
                auto free = std::find(slots.begin(), slots.end(), 0);
                if (free != slots.end()) *free = item;
            }
        }
        return slots;
    }

    inline int BagEquipmentCount(const Player& player)
    {
        int count = 0;
        for (int item = FirstEquipmentItem; item <= LastEquipmentItem; ++item)
        {
            count += InventoryQuantity(player, item);
        }
        return count;
    }

    inline int BagEquipmentLimit(const Player& player)
    {
        return BagEquipmentCapacity - (player.potions > 0 ? 1 : 0);
    }

    inline bool CanAddPotion(const Player& player)
    {
        if (player.potions > 0) return player.potions < (std::numeric_limits<int>::max)();
        if (BagEquipmentCount(player) >= BagEquipmentCapacity) return false;
        const auto slots = InventoryLayout(player);
        return std::find(slots.begin(), slots.end(), 0) != slots.end();
    }

    inline bool CanAddEquipment(const Player& player, int item)
    {
        if (!EquipmentOffer(item) || OwnsEquipment(player, item) || BagEquipmentCount(player) >= BagEquipmentLimit(player))
        {
            return false;
        }
        const auto slots = InventoryLayout(player);
        return std::find(slots.begin(), slots.end(), 0) != slots.end();
    }

    // Keep the calendar tied to the elapsed time already stored in world saves.
    constexpr double DayDurationSeconds = 300.0;
    constexpr double HomeReturnHour = 21.0, HomeDeadlineHour = 22.0;

    inline double WorldHour(double elapsed)
    {
        const double hoursPassed = std::fmod(elapsed, DayDurationSeconds) * 24.0 / DayDurationSeconds;
        return std::fmod(6.0 + hoursPassed, 24.0);
    }

    inline bool HomeHours(double elapsed)
    {
        const double hour = WorldHour(elapsed);
        return hour >= HomeReturnHour || hour < 7.0;
    }

    inline bool Bedtime(double elapsed)
    {
        const double hour = WorldHour(elapsed);
        return hour >= 20.0 || hour < 7.0;
    }

    inline bool MissedCurfew(double elapsed)
    {
        const double hour = WorldHour(elapsed);
        // The initial 06:00 spawn precedes the first curfew.
        return hour >= 23.0 || (hour < 7.0 && elapsed >= DayDurationSeconds);
    }

    constexpr float BreadHealing = 30.f;

    inline bool CanEatBread(const Player& player, float health, float maxHealth)
    {
        return player.bread > 0 && health > 0 && health < maxHealth;
    }

    inline float BreadPower(const Player& player)
    {
        return BreadHealing + (HasSkill(player, Life, 0) ? 10.f : 0.f);
    }

    inline float EatBread(Player& player, float& health, float maxHealth)
    {
        if (!CanEatBread(player, health, maxHealth))
        {
            return 0.f;
        }
        const float restored = std::min(BreadPower(player), maxHealth - health);
        --player.bread;
        health += restored;
        return restored;
    }

    constexpr float PotionHealing = 55.f;

    inline float PotionPower(const Player& player)
    {
        return PotionHealing + (HasSkill(player, Life, 1) ? 20.f : 0.f);
    }

    inline bool CanDrinkPotion(const Player& player, float health, float maxHealth)
    {
        return player.potions > 0 && std::isfinite(maxHealth) && health > 0 && health < maxHealth;
    }

    inline float DrinkPotion(Player& player, float& health, float maxHealth)
    {
        if (!CanDrinkPotion(player, health, maxHealth)) return 0.f;
        const float restored = std::min(PotionPower(player), maxHealth - health);
        health += restored;
        if (--player.potions == 0) player.inventory = InventoryLayout(player);
        return restored;
    }

    struct WorldProjectile : LevelOne::Projectile
    {
        int ownerNpcId = 0; // Zero identifies a player shot.
    };

    struct DisasterState
    {
        double nextAt = 0, expiresAt = 0;
        int village = -1;
        Vec position;
        float health = 0, maxHealth = 0;

        bool Active(double time) const { return village >= 0 && expiresAt > time && health > 0; }
    };

    struct World
    {
        Player player;
        LevelOne::Session levelOne;
        LevelOne::Session storyBattle;
        Story::State story;
        Society::State society;
        Affinity::State affinity;
        int deaths = 0;
        double time = 0;
        std::map<Key, SiteState> states;
        std::vector<Npc> npcs;
        std::vector<Animal> wildlife;
        DisasterState disaster;
        bool wildlifeInitialized = false;
        double wildlifePlayerCooldown = 0;
        std::vector<WorldProjectile> worldShots;
        float worldShotTimer = 0, worldAttackAnimation = 0;
        Vec worldAttackAim;
        std::vector<int> events;
        bool dirty = false;

        World()
        {
            storyBattle.active = false;
        }

        void Record(Event e)
        {
            events.push_back(e);
            if (story.stage == Story::Prologue)
            {
                if (e == Healed || e == Sacrificed)
                {
                    story.villageChoices |= Story::PrologueAid;
                }
                if (e == Robbed || e == Salvaged)
                {
                    story.villageChoices |= Story::PrologueSupplies;
                }
                if (e == Repaired || e == Rested)
                {
                    story.villageChoices |= Story::PrologueCamp;
                }
            }
            dirty = true;
        }
    };

    inline int SkillPoints(const World& w)
    {
        int training = 0, spent = 0;
        for (int i = 0; i < AbilityCount; ++i)
        {
            training += w.player.training[i];
            for (int node = 0; node < SkillsPerTree; ++node)
            {
                spent += HasSkill(w.player, static_cast<Ability>(i), node);
            }
        }
        return std::max(w.levelOne.level, w.storyBattle.level) + training / 5 - spent;
    }

    inline bool CanLearnSkill(const World& w, Ability ability, int node)
    {
        if (ability < Body || ability >= AbilityCount || node < 0 || node >= SkillsPerTree ||
            HasSkill(w.player, ability, node) || SkillPoints(w) <= 0)
        {
            return false;
        }
        return node == 0 ? ability == w.player.ability || w.player.training[ability] > 0 :
                           HasSkill(w.player, ability, 0);
    }

    inline bool LearnSkill(World& w, Ability ability, int node)
    {
        if (!CanLearnSkill(w, ability, node)) return false;
        w.player.skills[ability] |= 1 << node;
        w.dirty = true;
        return true;
    }

    inline bool MoveBagEquipment(World& w, int bagIndex, EquipmentSlot slot)
    {
        if (bagIndex < 0 || bagIndex >= InventoryCapacity)
        {
            return false;
        }
        auto& player = w.player;
        auto slots = InventoryLayout(player);
        const auto* offer = EquipmentOffer(slots[bagIndex]);
        if (!offer || offer->slot != slot)
        {
            return false;
        }
        int& equipped = player.equipped[static_cast<int>(slot)];
        std::swap(equipped, slots[bagIndex]);
        player.inventory = slots;
        w.dirty = true;
        return true;
    }

    inline bool MoveEquippedToBag(World& w, EquipmentSlot slot, int bagIndex)
    {
        auto& player = w.player;
        const int item = EquippedItem(player, slot);
        if (!item || bagIndex < 0 || bagIndex >= InventoryCapacity)
        {
            return false;
        }
        auto slots = InventoryLayout(player);
        if (slots[bagIndex])
        {
            return MoveBagEquipment(w, bagIndex, slot);
        }
        if (BagEquipmentCount(player) >= BagEquipmentLimit(player))
        {
            return false;
        }
        slots[bagIndex] = item;
        player.equipped[static_cast<int>(slot)] = 0;
        player.inventory = slots;
        w.dirty = true;
        return true;
    }

    inline const Npc* Spouse(const World& world)
    {
        const int id = world.player.spouseId;
        if (id <= 0 || id > (int)world.npcs.size())
        {
            return nullptr;
        }
        const auto& npc = world.npcs[id - 1];
        return npc.life.alive && npc.id == id && id != world.story.childId ? &npc : nullptr;
    }

    inline bool CanPropose(const World& world, const Npc& npc)
    {
        return npc.life.alive && npc.relationship == 100 && npc.id != world.story.childId &&
            npc.id > 0 && npc.id <= (int)world.npcs.size() && &world.npcs[npc.id - 1] == &npc &&
            !Spouse(world);
    }

    inline bool Marry(World& world, const Npc& npc)
    {
        if (!CanPropose(world, npc))
        {
            return false;
        }
        world.player.spouseId = npc.id;
        world.dirty = true;
        return true;
    }

    inline bool Divorce(World& world, Npc& npc)
    {
        if (Spouse(world) != &npc)
        {
            return false;
        }
        world.player.spouseId = 0;
        npc.followingPlayer = false;
        npc.life.navigation = {};
        world.dirty = true;
        return true;
    }

    constexpr double SpouseFollowDistance = 210.0, SpouseSettleDistance = 100.0, SpouseMaximumDistance = 320.0;

    inline Vec PlayerHouseCenter() { return {105, -78}; }
    inline Vec PlayerHouseEntrance() { return {105, -128}; }

    struct HomeLayout
    {
        bool married;
        double halfWidth, halfDepth;

        Vec Bed() const { return {-halfWidth + 52, halfDepth - 49}; }
        Vec BedApproach() const { auto p = Bed(); return {p.x, p.y - 47}; }
        Vec Desk() const { return {halfWidth - 38, halfDepth - 23}; }
        Vec Chair() const { auto p = Desk(); return {p.x, p.y - 35}; }
        Vec Door() const { return {0, -halfDepth + 14}; }

        bool Walkable(Vec p) const
        {
            const auto touches = [p](Vec at, double x, double y)
            {
                return std::abs(p.x - at.x) < x + 5 && std::abs(p.y - at.y) < y + 5;
            };
            return std::abs(p.x) <= halfWidth - 6 && std::abs(p.y) <= halfDepth - 6 &&
                !touches(Bed(), married ? 37 : 23, 32) && !touches(Desk(), 27, 12) && !touches(Chair(), 10, 10);
        }
    };

    inline HomeLayout PlayerHome(const World& world)
    {
        return Spouse(world) ? HomeLayout{true, 145, 109} : HomeLayout{false, 112, 85};
    }

    inline bool Walkable(Vec p);
    inline Vec VillageCenter(int index);

    inline Vec NightHome(const World& world, const Npc& npc)
    {
        const auto entrance = npc.id == world.player.spouseId ? PlayerHouseEntrance() : npc.home;
        return Walkable(entrance) ? entrance : VillageCenter(npc.life.village);
    }

    inline bool ResidentIndoors(const World& world, const Npc& npc)
    {
        return npc.life.alive && npc.life.activity == Society::Resting &&
            (HomeHours(world.time) || (npc.returningHome && WorldHour(world.time) >= 12)) &&
            Distance(npc.p, NightHome(world, npc)) < 12;
    }

    inline void WakeAtSeven(World& world)
    {
        const double morning = std::floor(world.time / DayDurationSeconds) * DayDurationSeconds + DayDurationSeconds / 24.0;
        world.time = morning > world.time ? morning : morning + DayDurationSeconds;
        world.player.health = world.player.stamina = 100.f;
        world.dirty = true;
    }

    constexpr double SiteChunkSize = 320;

    inline Site RawSite(int cx, int cy)
    {
        unsigned h = Hash(cx, cy, 91);
        Site s;
        s.key = Key(cx, cy);
        s.p = Vec(cx * SiteChunkSize + 80 + h % 160, cy * SiteChunkSize + 80 + (h / 173) % 160);
        s.kind = (SiteKind)(h % 6);
        s.ability = (Ability)((h / 13) % AbilityCount);
        if (cx == 0 && cy == 0)
        {
            s.p = Vec(55, 55);
            s.kind = Camp;
        }
        if (cx == -1 && cy == 0)
        {
            s.p = Vec(-56, -115);
            s.kind = Wounded;
            s.ability = Matter;
        }
        if (cx == 0 && cy == -1)
        {
            s.p = Vec(35, -100);
            s.kind = Relic;
        }
        if (cx == -1 && cy == -1)
        {
            s.p = Vec(-110, -80);
            s.kind = Herb;
        }
        if (cx == 1 && cy == 0)
        {
            s.p = Vec(190, 20);
            s.kind = Cache;
        }
        if (cx == 0 && cy == 1)
        {
            s.p = Vec(70, 230);
            s.kind = Shrine;
        }
        for (int i = 0; i < AbilityCount; ++i)
        {
            if (s.key == Story::RuinKeys()[i])
            {
                s.kind = Relic;
                s.ability = (Ability)i;
            }
        }
        return s;
    }

    inline int Chunk(double p)
    {
        return (int)std::floor(p / SiteChunkSize);
    }

    inline SiteState State(const World& w, Key key)
    {
        auto i = w.states.find(key);
        return i == w.states.end() ? SiteState() : i->second;
    }

    inline Vec VillageCenter(int index)
    {
        static const int grid[Society::VillageCount][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}};
        return Vec(grid[index][0] * Society::VillageSpacing, grid[index][1] * Society::VillageSpacing);
    }

    constexpr double VillageHallHalfWidth = 160, VillageHallHalfDepth = 136;
    constexpr double VillageHallCutawayHeight = 43;
    constexpr double VillageHallDoorHalfWidth = 26;
    constexpr double VillageHallExteriorHalfWidth = 72, VillageHallExteriorHalfDepth = 42, VillageHallExteriorHeight = 112;
    constexpr double VillageHallRoomOriginY = 8000000, VillageHallRoomSpacing = 960;
    constexpr int VillageHallSeatCount = 3;
    constexpr double VillageVaultHalfWidth = 20, VillageVaultHalfDepth = 15, VillageVaultHeight = 22;

    inline Vec VillageHallExterior(int village)
    {
        // Occupy one side of the central square and leave the through roads open.
        const auto center = VillageCenter(village);
        return {center.x - 192, center.y + 192};
    }

    inline Vec VillageHallCenter(int village)
    {
        // Use disjoint coordinates for public rooms so the larger floor does not block outdoor movement.
        return {0, VillageHallRoomOriginY + village * VillageHallRoomSpacing};
    }

    inline Vec VillageHallPoint(int village, double x, double y)
    {
        const auto hall = VillageHallCenter(village);
        return {hall.x + x, hall.y + y};
    }

    inline Vec VillageHallEntrance(int village)
    {
        const auto center = VillageHallExterior(village);
        return {center.x, center.y - VillageHallExteriorHalfDepth - 19};
    }

    inline Vec VillageHallInsideDoor(int village)
    {
        return VillageHallPoint(village, 0, -VillageHallHalfDepth + 21);
    }

    inline bool VillageHallInterior(Vec p, int village)
    {
        const auto hall = VillageHallCenter(village);
        return std::abs(p.x - hall.x) < VillageHallHalfWidth && std::abs(p.y - hall.y) < VillageHallHalfDepth;
    }

    inline int VillageHallAt(Vec p)
    {
        if (std::abs(p.x) >= VillageHallHalfWidth || p.y <= VillageHallRoomOriginY - VillageHallHalfDepth ||
            p.y >= VillageHallRoomOriginY + (Society::VillageCount - 1) * VillageHallRoomSpacing + VillageHallHalfDepth)
        {
            return -1;
        }
        for (int village = 0; village < Society::VillageCount; ++village)
        {
            if (VillageHallInterior(p, village))
            {
                return village;
            }
        }
        return -1;
    }

    inline Vec HallWorldPosition(Vec p)
    {
        const int hall = VillageHallAt(p);
        return hall >= 0 ? VillageHallEntrance(hall) : p;
    }

    inline float VillageHallDefaultZoom(float width, float height)
    {
        const auto bounds = IsometricView::GroundHalfExtents({VillageHallHalfWidth, VillageHallHalfDepth});
        return (float)std::min(width / (bounds.x * 2 + 20),
            height / (bounds.y * 2 + VillageHallCutawayHeight * IsometricView::HeightScale + 20));
    }

    inline float VillageHallZoom(float width, float height, float requested)
    {
        const float fit = VillageHallDefaultZoom(width, height);
        const float close = std::max(width / 560.f, height / 330.f) * 1.32f;
        return std::max(fit, std::min(close, requested));
    }

    inline Vec VillageHallCamera(Vec player, int village, double screenWidth, double screenHeight, double zoom)
    {
        const auto center = VillageHallCenter(village);
        const auto bounds = IsometricView::GroundHalfExtents({VillageHallHalfWidth, VillageHallHalfDepth});
        const auto screen = IsometricView::Project({player.x - center.x, player.y - center.y, 0});
        const auto limit = [](double value, double low, double high)
        {
            return low <= high ? std::max(low, std::min(high, value)) : (low + high) * .5;
        };
        const double height = screenHeight / zoom;
        const double halfWidth = screenWidth / (2 * zoom);
        const auto offset = IsometricView::GroundFromScreen({
            limit(screen.x, -bounds.x - 10 + halfWidth, bounds.x + 10 - halfWidth),
            limit(screen.y, -bounds.y - VillageHallCutawayHeight * IsometricView::HeightScale - 10 +
                height * IsometricView::AnchorY, bounds.y + 10 - height * (1 - IsometricView::AnchorY))
        });
        return {center.x + offset.x, center.y + offset.y};
    }

    inline Vec RelocateFromPreviousHall(Vec position, int oldLayoutVersion)
    {
        if (oldLayoutVersion >= 4)
        {
            for (int hall = 0; hall < Society::VillageCount; ++hall)
            {
                const bool expanded = oldLayoutVersion >= 5;
                const auto village = VillageCenter(hall);
                const auto exterior = VillageHallExterior(hall);
                const double x = position.x - (expanded ? exterior.x : village.x - 120);
                const double y = position.y - (expanded ? exterior.y : village.y + 180);
                if (std::abs(x) < (expanded ? VillageHallHalfWidth : 104) &&
                    std::abs(y) < (expanded ? VillageHallHalfDepth : 80))
                {
                    const auto translated = VillageHallPoint(hall, x, y);
                    return Walkable(translated) ? translated : VillageHallInsideDoor(hall);
                }
            }
        }
        if (Walkable(position))
        {
            return position;
        }
        for (int ring = 1; ring <= 10; ++ring)
        {
            for (int y = -ring; y <= ring; ++y)
            {
                for (int x = -ring; x <= ring; ++x)
                {
                    if (std::max(std::abs(x), std::abs(y)) != ring) continue;
                    const Vec candidate(position.x + x * 16, position.y + y * 16);
                    if (VillageHallAt(candidate) < 0 && Walkable(candidate)) return candidate;
                }
            }
        }
        return position;
    }

    struct HallFixture { double x, y, halfWidth, halfDepth, height; };

    constexpr double VillageHallWall = 4;
    constexpr double VillageHallFrontSpan = (VillageHallHalfWidth - VillageHallDoorHalfWidth) * .5;
    constexpr double VillageHallFrontPost = VillageHallDoorHalfWidth + VillageHallFrontSpan;
    constexpr HallFixture VillageHallWalls[] = {
        {-VillageHallHalfWidth + VillageHallWall, 0, VillageHallWall, VillageHallHalfDepth, 22},
        {VillageHallHalfWidth - VillageHallWall, 0, VillageHallWall, VillageHallHalfDepth, 22},
        {0, VillageHallHalfDepth - VillageHallWall, VillageHallHalfWidth - 7, VillageHallWall, 22},
        {-VillageHallFrontPost, -VillageHallHalfDepth + VillageHallWall, VillageHallFrontSpan, VillageHallWall, 10},
        {VillageHallFrontPost, -VillageHallHalfDepth + VillageHallWall, VillageHallFrontSpan, VillageHallWall, 10}
    };
    constexpr HallFixture VillageHallVault{-104, 58, VillageVaultHalfWidth, VillageVaultHalfDepth, VillageVaultHeight};
    constexpr HallFixture VillageHallCounter{4, 51, 24, 7, 25};

    inline HallFixture VillageHallChair(int seat)
    {
        return {110, -46. + seat * 44, 9, 9, 14};
    }

    template<class Test>
    inline bool VillageHallBlocked(int village, Test test)
    {
        for (const auto& wall : VillageHallWalls)
        {
            if (test(VillageHallPoint(village, wall.x, wall.y), wall.halfWidth, wall.halfDepth))
            {
                return true;
            }
        }
        for (auto fixture : {VillageHallVault, VillageHallCounter})
        {
            if (test(VillageHallPoint(village, fixture.x, fixture.y), fixture.halfWidth, fixture.halfDepth))
            {
                return true;
            }
        }
        for (int seat = 0; seat < VillageHallSeatCount; ++seat)
        {
            const auto chair = VillageHallChair(seat);
            if (test(VillageHallPoint(village, chair.x, chair.y), chair.halfWidth, chair.halfDepth))
            {
                return true;
            }
        }
        return false;
    }

    inline Vec VillageVaultCenter(int village)
    {
        return VillageHallPoint(village, VillageHallVault.x, VillageHallVault.y);
    }

    inline Vec VillageVaultApproach(int village)
    {
        return VillageHallPoint(village, VillageHallVault.x, VillageHallVault.y - 27);
    }

    inline Vec VillageHeadmanDesk(int village)
    {
        return VillageHallPoint(village, VillageHallCounter.x, VillageHallCounter.y + 18);
    }

    inline Vec VillageHallRestSpot(int village, int seat)
    {
        const auto chair = VillageHallChair(seat);
        return VillageHallPoint(village, chair.x - 17, chair.y);
    }

    inline Vec VillageHallChairPosition(int village, int seat)
    {
        const auto chair = VillageHallChair(seat);
        return VillageHallPoint(village, chair.x, chair.y);
    }

    inline int ActiveHallSeat(const Player& p)
    {
        if (p.indoors || p.hallSeat < 0 || p.hallSeat >= VillageHallSeatCount)
        {
            return -1;
        }
        const int hall = VillageHallAt(p.p);
        return hall >= 0 && Distance(p.p, VillageHallRestSpot(hall, p.hallSeat)) < 2 ? p.hallSeat : -1;
    }

    constexpr float HallHealthRecoveryPerSecond = 2.f;
    constexpr float HallStaminaRecoveryPerSecond = 16.f;
    constexpr float WorldStaminaRecoveryPerSecond = 6.f;

    inline float StaminaRecovery(const Player& p, bool seated)
    {
        return (seated ? HallStaminaRecoveryPerSecond : WorldStaminaRecoveryPerSecond) +
               (HasSkill(p, Mind, 0) ? 2.f : 0.f);
    }

    inline float SeatRecovery(const Player& p)
    {
        return HallHealthRecoveryPerSecond + (HasSkill(p, Life, 2) ? 3.f : 0.f);
    }

    inline void RecoverPlayerVitals(World& w, float dt)
    {
        auto& p = w.player;
        if (dt <= 0 || p.health <= 0)
        {
            return;
        }
        const bool seated = ActiveHallSeat(p) >= 0;
        const float staminaRate = StaminaRecovery(p, seated);
        const float stamina = std::min(100.f, p.stamina + dt * staminaRate);
        const float health = seated ? std::min(100.f, p.health + dt * SeatRecovery(p)) : p.health;
        if (stamina != p.stamina || health != p.health)
        {
            p.stamina = stamina;
            p.health = health;
            w.dirty = true;
        }
    }

    inline int ResidentHallSeat(const Npc& npc, int village)
    {
        const auto& visit = npc.life.routine;
        if (village < 0 || npc.life.activity != Society::Resting || visit.strolling || visit.leisureRemaining <= 0)
        {
            return -1;
        }
        for (int seat = 0; seat < VillageHallSeatCount; ++seat)
        {
            const auto spot = VillageHallRestSpot(village, seat);
            if (visit.leisureX == spot.x && visit.leisureY == spot.y && Distance(npc.p, spot) < 4)
            {
                return seat;
            }
        }
        return -1;
    }

    inline int NearbyHallDoor(const World& w)
    {
        const auto& p = w.player;
        if (p.indoors)
        {
            return -1;
        }
        const int hall = VillageHallAt(p.p);
        if (hall >= 0)
        {
            return Distance(p.p, VillageHallInsideDoor(hall)) <= 24 ? hall : -1;
        }
        for (int v = 0; v < w.society.settledVillages; ++v)
        {
            if (Distance(p.p, VillageHallEntrance(v)) <= 26)
            {
                return v;
            }
        }
        return -1;
    }

    inline bool UseHallDoor(World& w)
    {
        const int hall = NearbyHallDoor(w);
        if (hall < 0)
        {
            return false;
        }
        auto& p = w.player;
        p.p = VillageHallInterior(p.p, hall) ? VillageHallEntrance(hall) : VillageHallInsideDoor(hall);
        p.hallSeat = -1;
        w.dirty = true;
        return true;
    }

    inline int NearbyHallChair(const World& w)
    {
        const int hall = VillageHallAt(w.player.p);
        if (w.player.indoors || hall < 0)
        {
            return -1;
        }
        int result = -1;
        double nearest = 17;
        for (int seat = 0; seat < VillageHallSeatCount; ++seat)
        {
            const auto spot = VillageHallRestSpot(hall, seat);
            const double distance = Distance(w.player.p, spot);
            if (distance >= nearest)
            {
                continue;
            }
            const bool taken = std::any_of(w.npcs.begin(), w.npcs.end(), [&](const Npc& npc)
            {
                const auto& visit = npc.life.routine;
                return npc.life.alive && visit.leisureRemaining > 0 && visit.leisureX == spot.x && visit.leisureY == spot.y;
            });
            if (!taken)
            {
                result = seat;
                nearest = distance;
            }
        }
        return result;
    }

    inline bool UseHallChair(World& w)
    {
        if (ActiveHallSeat(w.player) >= 0)
        {
            w.player.hallSeat = -1;
            return true;
        }
        const int seat = NearbyHallChair(w);
        if (seat < 0)
        {
            return false;
        }
        w.player.hallSeat = seat;
        w.player.p = VillageHallRestSpot(VillageHallAt(w.player.p), seat);
        w.dirty = true;
        return true;
    }

    inline Vec HuntingGround(int index)
    {
        Vec p = VillageCenter(index);
        return Vec(p.x + 760, p.y - 180);
    }

    inline Vec MeditationGround(int index)
    {
        Vec p = VillageCenter(index);
        return Vec(p.x - 760, p.y + 180);
    }

    inline Vec VillageBuilding(int village, int building)
    {
        static const Vec offsets[] = {Vec(-380, -112), Vec(145, 65), Vec(65, -145)};
        Vec p = VillageCenter(village);
        return Vec(p.x + offsets[building].x, p.y + offsets[building].y);
    }

    inline Vec VillageShopEntrance(int village)
    {
        Vec p = VillageBuilding(village, 2);
        return Vec(p.x, p.y - 38);
    }

    inline int NearbyVillageShop(const World& w)
    {
        if (w.player.indoors)
        {
            return -1;
        }
        for (int village = 0; village < Society::VillageCount; ++village)
        {
            if (Distance(w.player.p, VillageShopEntrance(village)) <= 48)
            {
                return village;
            }
        }
        return -1;
    }

    inline double SegmentDistance(Vec p, Vec a, Vec b)
    {
        double x = b.x - a.x, y = b.y - a.y;
        double t = std::max(0.0, std::min(1.0, ((p.x - a.x) * x + (p.y - a.y) * y) / (x * x + y * y)));
        return Distance(p, Vec(a.x + x * t, a.y + y * t));
    }

    constexpr double BuildingHalfWidth = 33, BuildingHalfDepth = 28;
    constexpr double HouseSpacing = 190;
    constexpr int HouseOuterRow = 8;
    constexpr double HouseOuterRowOffset = 805;
    constexpr double HouseExtent = HouseOuterRowOffset + BuildingHalfWidth + 4;

    struct HouseCell { int x, y; };

    // Keep the original lot IDs when clearing houses around the civic square.
    constexpr HouseCell CivicSquareHouseCells[] = {{2, 4}, {2, 5}, {3, 5}, {4, 5}, {2, 3}};

    inline bool HasHouseCell(int x, int y)
    {
        if (y == HouseOuterRow)
        {
            return x >= 2 && x <= 6;
        }
        if (x < 0 || x >= 8 || y < 0 || y >= 8 ||
            ((x == 3 || x == 4) && (y == 3 || y == 4)))
        {
            return false;
        }
        for (const auto& cell : CivicSquareHouseCells)
        {
            if (cell.x == x && cell.y == y)
            {
                return false;
            }
        }
        return true;
    }

    inline Vec HouseCellPosition(Vec center, int x, int y)
    {
        return {center.x + (x - 3.5) * HouseSpacing,
                center.y + (y == HouseOuterRow ? HouseOuterRowOffset : (y - 3.5) * HouseSpacing)};
    }

    inline Vec HousePosition(int village, int lot)
    {
        // Sixty private plots; the four central plots are reserved for the market.
        int cell = lot;
        if (cell >= 27)
        {
            cell += 2;
        }
        if (cell >= 35)
        {
            cell += 2;
        }
        const auto center = VillageCenter(village);
        const int x = cell % 8, y = cell / 8;
        int outerX = 2;
        for (const auto& moved : CivicSquareHouseCells)
        {
            if (moved.x == x && moved.y == y)
            {
                return HouseCellPosition(center, outerX, HouseOuterRow);
            }
            ++outerX;
        }
        return HouseCellPosition(center, x, y);
    }

    inline Vec HouseEntrance(int village, int lot)
    {
        Vec p = HousePosition(village, lot);
        return Vec(p.x, p.y - 38);
    }

    struct VillageRoads
    {
        Vec center;
        std::vector<Vec> destinations;
    };

    inline const std::array<VillageRoads, Society::VillageCount>& VillageRoadNetwork()
    {
        static const auto connections = []
        {
            std::array<VillageRoads, Society::VillageCount> result;
            for (int v = 0; v < Society::VillageCount; ++v)
            {
                auto& road = result[v];
                road.center = VillageCenter(v);
                for (int other = v + 1; other < Society::VillageCount; ++other)
                {
                    Vec destination = VillageCenter(other);
                    if (Distance(road.center, destination) <= Society::VillageSpacing * 1.01)
                        road.destinations.push_back(destination);
                }
            }
            return result;
        }();
        return connections;
    }

    constexpr int GroundTilesPerVillage = 17;
    constexpr int VillageGroundRadius = GroundTilesPerVillage / 2;
    constexpr double WorldGroundTileSize = Society::VillageSpacing / GroundTilesPerVillage;

    inline int WorldGroundIndex(double coordinate)
    {
        return (int)std::floor(coordinate / WorldGroundTileSize + .5);
    }

    struct WorldGroundCell
    {
        int roads;
        bool centralSquare;
        bool mainRoad;
    };

    inline bool HasVillageGround(int column, int row)
    {
        for (const auto& village : VillageRoadNetwork())
        {
            if (village.center.x == column * Society::VillageSpacing && village.center.y == row * Society::VillageSpacing)
            {
                return true;
            }
        }
        return false;
    }

    inline WorldGroundCell WorldGroundAt(int x, int y)
    {
        const int column = (int)std::floor((x + VillageGroundRadius) / (double)GroundTilesPerVillage);
        const int row = (int)std::floor((y + VillageGroundRadius) / (double)GroundTilesPerVillage);
        if (!HasVillageGround(column, row))
        {
            return {0, false, false};
        }

        const int localX = x - column * GroundTilesPerVillage;
        const int localY = y - row * GroundTilesPerVillage;
        int roads = 0;
        if (localX % 2 == 0)
        {
            if (localY < VillageGroundRadius || (localX == 0 && HasVillageGround(column, row + 1))) roads |= 1;
            if (localY > -VillageGroundRadius || (localX == 0 && HasVillageGround(column, row - 1))) roads |= 4;
        }
        if (localY % 2 == 0)
        {
            if (localX < VillageGroundRadius || (localY == 0 && HasVillageGround(column + 1, row))) roads |= 2;
            if (localX > -VillageGroundRadius || (localY == 0 && HasVillageGround(column - 1, row))) roads |= 8;
        }
        return {roads, std::abs(localX) == 1 && std::abs(localY) == 1, localX == 0 || localY == 0};
    }

    inline bool WorldGroundRoad(Vec p)
    {
        const int x = WorldGroundIndex(p.x), y = WorldGroundIndex(p.y);
        const int mask = WorldGroundAt(x, y).roads;
        constexpr double halfLane = WorldGroundTileSize * 1.65 / 8;
        const double dx = p.x - x * WorldGroundTileSize, dy = p.y - y * WorldGroundTileSize;
        return (std::abs(dx) <= halfLane && (mask & (dy >= 0 ? 1 : 4))) ||
               (std::abs(dy) <= halfLane && (mask & (dx >= 0 ? 2 : 8)));
    }

    inline double SettlementRoad(Vec p)
    {
        double distance = 1e10;
        for (const auto& road : VillageRoadNetwork())
        {
            Vec c = road.center;
            if (Distance(p, c) < Society::VillageRadius)
            {
                distance = std::min(distance, std::min(std::abs(p.x - c.x), std::abs(p.y - c.y)));
                distance = std::min(
                    distance,
                    std::min(std::abs(std::remainder(p.x - c.x, HouseSpacing)), std::abs(std::remainder(p.y - c.y, HouseSpacing)))
                );
            }
            for (const auto& destination : road.destinations)
            {
                distance = std::min(distance, SegmentDistance(p, c, destination));
            }
        }
        return distance;
    }

    inline bool SettlementClearing(Vec p)
    {
        for (int i = 0; i < Society::VillageCount; ++i)
        {
            Vec c = VillageCenter(i);
            if (Distance(p, c) < Society::VillageRadius || Distance(p, HuntingGround(i)) < 60 ||
                Distance(p, MeditationGround(i)) < 45 || SegmentDistance(p, c, HuntingGround(i)) < 36 ||
                SegmentDistance(p, c, MeditationGround(i)) < 36)
            {
                return true;
            }
        }
        return SettlementRoad(p) < 40;
    }

    inline int VillageAt(Vec p)
    {
        const int hall = VillageHallAt(p);
        if (hall >= 0)
        {
            return hall;
        }
        int village = -1;
        double closest = Society::VillageRadius;
        for (int i = 0; i < Society::VillageCount; ++i)
        {
            double distance = Distance(p, VillageCenter(i));
            if (distance < closest)
            {
                closest = distance;
                village = i;
            }
        }
        return village;
    }

    struct VillageProp
    {
        Vec position;
        int model;
        float halfWidth, halfDepth, height, unitsPerMeter;
    };

    inline const std::vector<VillageProp>& VillageProps(int village)
    {
        static const auto layouts = []
        {
            const VillageProp placements[] = {
                {{-240, -50}, 0, 11, 11, 22, 28},   // Barrel
                {{-50, -240}, 1, 18, 16, 27, 28},   // Boulder
                {{240, -50}, 2, 27, 10, 22, 18},    // Broken fence
                {{50, 240}, 3, 27, 12, 22, 18},     // Broken wall
                {{-50, 240}, 4, 11, 11, 19, 28},    // Crate
                {{240, -240}, 5, 21, 12, 16, 24},   // Timber
                {{-240, 240}, 6, 19, 15, 18, 26},   // Rock cluster
                {{-240, 50}, 7, 17, 17, 34, 15},    // Well
                {{50, -240}, 8, 8, 8, 25, 28}      // Stone lantern
            };
            std::array<std::vector<VillageProp>, Society::VillageCount> result;
            for (int v = 0; v < Society::VillageCount; ++v)
            {
                const auto center = VillageCenter(v);
                for (auto prop : placements)
                {
                    prop.position = Vec(center.x + prop.position.x, center.y + prop.position.y);
                    const auto hall = VillageHallExterior(v);
                    if (Road(prop.position) < 32 ||
                        (std::abs(prop.position.x - hall.x) < VillageHallExteriorHalfWidth + prop.halfWidth + 8 &&
                         prop.position.y > hall.y - 120 && prop.position.y < hall.y + VillageHallExteriorHalfDepth + prop.halfDepth + 8))
                    {
                        continue;
                    }
                    const int cx = Chunk(prop.position.x), cy = Chunk(prop.position.y);
                    bool clear = true;
                    for (int y = cy - 1; y <= cy + 1; ++y)
                    {
                        for (int x = cx - 1; x <= cx + 1; ++x)
                        {
                            clear = clear && Distance(RawSite(x, y).p, prop.position) >= 70;
                        }
                    }
                    if (clear)
                    {
                        result[v].push_back(prop);
                    }
                }
            }
            return result;
        }();
        return layouts[village];
    }

    inline bool SiteHasClearance(Vec p)
    {
        if (VillageHallAt(p) >= 0) return false;
        constexpr double margin = 12;
        // At the scene's 20 units/m, cottage and smithy roofs reach about 104 units.
        // Cover their overhangs and the legacy fallback roof at the market.
        constexpr double houseWidth = 44, houseDepth = 43, houseHeight = 104;
        const auto roofRay = IsometricView::GroundFromScreen({0, -IsometricView::HeightScale});
        const auto behindBuilding = [&](Vec center, double halfWidth, double halfDepth, double height)
        {
            const double dx = p.x - center.x, dy = p.y - center.y;
            halfWidth += margin;
            halfDepth += margin;
            // Sweep the padded footprint along the roof's ground projection.
            const double enter = std::max({0.0, (dx - halfWidth) / roofRay.x, (dy - halfDepth) / roofRay.y});
            const double exit = std::min({height, (dx + halfWidth) / roofRay.x, (dy + halfDepth) / roofRay.y});
            return enter <= exit;
        };
        if (behindBuilding(PlayerHouseCenter(), houseWidth, houseDepth, houseHeight))
        {
            return false;
        }

        const double villageExtent = HouseOuterRowOffset + houseWidth + margin + houseHeight * roofRay.y;
        for (int v = 0; v < Society::VillageCount; ++v)
        {
            const Vec center = VillageCenter(v);
            if (std::abs(p.x - center.x) > villageExtent || std::abs(p.y - center.y) > villageExtent)
            {
                continue;
            }
            if (behindBuilding(VillageHallExterior(v), VillageHallExteriorHalfWidth + 6,
                               VillageHallExteriorHalfDepth + 6, VillageHallExteriorHeight))
            {
                return false;
            }
            for (int lot = 0; lot < Society::HousingCapacity; ++lot)
            {
                if (behindBuilding(HousePosition(v, lot), houseWidth, houseDepth, houseHeight))
                {
                    return false;
                }
            }
            for (int b = 0; b < 3; ++b)
            {
                const auto building = VillageBuilding(v, b);
                if (b == 2 ? behindBuilding(building, 29, 27, 95)
                           : behindBuilding(building, houseWidth, houseDepth, houseHeight))
                {
                    return false;
                }
            }
            if (std::abs(p.x - center.x) < 280 && std::abs(p.y - center.y) < 280)
            {
                for (const auto& prop : VillageProps(v))
                {
                    if (std::abs(p.x - prop.position.x) < prop.halfWidth + margin &&
                        std::abs(p.y - prop.position.y) < prop.halfDepth + margin)
                    {
                        return false;
                    }
                }
            }
        }
        return true;
    }

    inline Vec ResolveSitePosition(Vec raw)
    {
        if (SiteHasClearance(raw))
        {
            return raw;
        }
        static const auto offsets = []
        {
            // The expanded hall can cover a site's entire original 128-unit search area.
            constexpr int radius = 16;
            std::vector<Key> result;
            for (int y = -radius; y <= radius; ++y)
            {
                for (int x = -radius; x <= radius; ++x)
                {
                    if ((x || y) && x * x + y * y <= radius * radius)
                    {
                        result.emplace_back(x, y);
                    }
                }
            }
            const auto squared = [](Key offset)
            {
                return offset.first * offset.first + offset.second * offset.second;
            };
            std::stable_sort(result.begin(), result.end(), [&](Key a, Key b) { return squared(a) < squared(b); });
            return result;
        }();
        for (const auto& offset : offsets)
        {
            const Vec candidate(raw.x + 16 * offset.first, raw.y + 16 * offset.second);
            if (SiteHasClearance(candidate))
            {
                return candidate;
            }
        }
        return raw;
    }

    inline Site GetSite(int cx, int cy)
    {
        // ObstacleUncached uses these positions to clear the surrounding wilderness scenery.
        // Resolve only against fixed scenery so that neither Walkable nor Obstacle is needed here.
        struct Entry
        {
            Site site{};
            bool valid = false;
        };
        static thread_local std::array<Entry, 1024> cache;
        auto& entry = cache[Hash(cx, cy, 173) % cache.size()];
        if (!entry.valid || entry.site.key != Key(cx, cy))
        {
            entry.site = RawSite(cx, cy);
            entry.site.p = ResolveSitePosition(entry.site.p);
            entry.valid = true;
        }
        return entry.site;
    }

    inline std::vector<Site> Sites(Vec p, int radius)
    {
        std::vector<Site> result;
        int cx = Chunk(p.x), cy = Chunk(p.y);
        for (int y = cy - radius; y <= cy + radius; ++y)
        {
            for (int x = cx - radius; x <= cx + radius; ++x)
            {
                result.push_back(GetSite(x, y));
            }
        }
        return result;
    }

    inline bool ObstacleUncached(int tx, int ty)
    {
        // Most tiles cannot contain scenery; reject them before expensive road/settlement tests.
        if (Hash(tx, ty, 37) % 100 >= 14)
        {
            return false;
        }
        Vec p(tx * 32.0 + 16, ty * 32.0 + 16);
        if (SettlementClearing(p) || Road(p) < 50)
        {
            return false;
        }
        // Clear generous approaches around deterministic interaction sites.
        int cx = Chunk(p.x), cy = Chunk(p.y);
        for (int y = cy - 1; y <= cy + 1; ++y)
        {
            for (int x = cx - 1; x <= cx + 1; ++x)
            {
                if (Distance(GetSite(x, y).p, p) < 66)
                {
                    return false;
                }
            }
        }
        return true;
    }

    inline bool Obstacle(int tx, int ty)
    {
        // Scenery is a pure function of tile coordinates. A bounded direct-mapped cache
        // avoids recalculating roads for every NPC steering probe and every frame.
        struct Entry
        {
            int x = 0, y = 0;
            bool value = false, valid = false;
        };
        static thread_local std::array<Entry, 8192> cache;
        auto& entry = cache[Hash(tx, ty, 37) % cache.size()];
        if (!entry.valid || entry.x != tx || entry.y != ty)
        {
            entry.x = tx;
            entry.y = ty;
            entry.value = ObstacleUncached(tx, ty);
            entry.valid = true;
        }
        return entry.value;
    }

    inline bool Walkable(Vec p)
    {
        const int room = VillageHallAt(p);
        if (room >= 0)
        {
            return !VillageHallBlocked(room, [&](Vec place, double w, double d)
                {
                    return std::abs(p.x - place.x) < w && std::abs(p.y - place.y) < d;
                });
        }
        const auto home = PlayerHouseCenter();
        if (std::abs(p.x - home.x) < 39 && std::abs(p.y - home.y) < 35)
        {
            return false;
        }
        for (int v = 0; v < Society::VillageCount; ++v)
        {
            const Vec center = VillageCenter(v);
            const Vec relative(p.x - center.x, p.y - center.y);
            const auto hall = VillageHallExterior(v);
            if (std::abs(p.x - hall.x) < VillageHallExteriorHalfWidth &&
                std::abs(p.y - hall.y) < VillageHallExteriorHalfDepth)
            {
                return false;
            }
            if (std::abs(relative.x) < 275 && std::abs(relative.y) < 275)
            {
                for (const auto& prop : VillageProps(v))
                {
                    if (std::abs(p.x - prop.position.x) < prop.halfWidth &&
                        std::abs(p.y - prop.position.y) < prop.halfDepth)
                    {
                        return false;
                    }
                }
            }
            if (std::abs(relative.x) < HouseExtent && std::abs(relative.y) < HouseExtent)
            {
                int cellX = (int)std::round(relative.x / HouseSpacing + 3.5);
                const double outerRowSeam = (3.5 * HouseSpacing + HouseOuterRowOffset) * .5;
                const int cellY = relative.y >= outerRowSeam ? HouseOuterRow :
                    (int)std::round(relative.y / HouseSpacing + 3.5);
                if (HasHouseCell(cellX, cellY))
                {
                    const auto house = HouseCellPosition(center, cellX, cellY);
                    if (std::abs(p.x - house.x) < BuildingHalfWidth && std::abs(p.y - house.y) < BuildingHalfDepth)
                    {
                        return false;
                    }
                }
            }
            for (int b = 0; b < 3; ++b)
            {
                Vec c = VillageBuilding(v, b);
                const double halfWidth = b == 2 ? 25 : BuildingHalfWidth;
                const double halfDepth = b == 2 ? 23 : BuildingHalfDepth;
                if (std::abs(p.x - c.x) < halfWidth && std::abs(p.y - c.y) < halfDepth)
                {
                    return false;
                }
            }
        }
        int tx = (int)std::floor(p.x / 32), ty = (int)std::floor(p.y / 32);
        for (int y = ty - 1; y <= ty + 1; ++y)
        {
            for (int x = tx - 1; x <= tx + 1; ++x)
            {
                if (Obstacle(x, y) && Distance(p, Vec(x * 32.0 + 16, y * 32.0 + 16)) < 20)
                {
                    return false;
                }
            }
        }
        return true;
    }

    inline bool Adjacent(Ability a, Ability b)
    {
        int d = std::abs((int)a - (int)b);
        return d == 1 || d == 5;
    }

    constexpr int MaxProficiency = 100;
    constexpr int RelatedTrainingGain = 5;
    constexpr int UnrelatedTrainingGain = 1;
    constexpr float PilgrimTrainingCost = 25.f;

    inline int TrainingGain(const Player& player, Ability ability)
    {
        if (ability < Body || ability >= AbilityCount || ability == player.ability) return 0;
        const int gain = Adjacent(player.ability, ability) ? RelatedTrainingGain : UnrelatedTrainingGain;
        return std::min(gain, MaxProficiency - player.training[ability]);
    }

    inline Ability PilgrimLesson(const Player& player, Ability preferred)
    {
        if (preferred != player.ability) return preferred;
        for (int i = 0; i < AbilityCount; ++i)
        {
            const auto ability = (Ability)i;
            if (Adjacent(player.ability, ability) && TrainingGain(player, ability))
            {
                return ability;
            }
        }
        return AbilityCount;
    }

    inline bool PilgrimDeparted(const World& world, const Site& site)
    {
        return site.kind == Wounded && State(world, site.key).trained;
    }

    inline int TrainWithPilgrim(World& world, const Site& site)
    {
        const auto state = State(world, site.key);
        auto& player = world.player;
        const auto ability = PilgrimLesson(player, site.ability);
        const int gain = TrainingGain(player, ability);
        if (site.kind != Wounded || state.stage != 1 || state.trained || gain <= 0 ||
            player.bread < 1 || player.stamina < PilgrimTrainingCost)
        {
            return 0;
        }
        --player.bread;
        player.stamina -= PilgrimTrainingCost;
        player.training[ability] += gain;
        world.states[site.key].trained = true;
        world.Record(Learned);
        return gain;
    }

    inline float LearnedAbilityCost(int proficiency) { return 25.f - proficiency / 10; }
    inline float AbilityCost(const Player& player, bool secondary, int proficiency = 0)
    {
        const float base = secondary ? LearnedAbilityCost(proficiency) : 25.f;
        return base - (HasSkill(player, Mind, secondary ? 2 : 1) ? 5.f : 0.f);
    }

    inline int HerbYield(const World& w)
    {
        return WeatherAt(w.time) == Weather::Rain ? 2 : 1;
    }

    inline int CacheWood(const World& w)
    {
        return 2 + (WeatherAt(w.time) == Weather::Storm ? 2 : 0) + (HasSkill(w.player, Matter, 0) ? 1 : 0);
    }

    inline int RepairWood(const Player& player)
    {
        return HasSkill(player, Matter, 1) ? 1 : 2;
    }
    inline float LearnedHealing(Ability ability, int proficiency)
    {
        return ability == Life ? 3.f + .37f * proficiency : 4.f + .2f * proficiency;
    }
    inline int LearnedKindlingCost(int proficiency) { return proficiency >= 50 ? 0 : proficiency >= 5 ? 1 : 2; }
    inline float LearnedStrikeBonus(int proficiency) { return .4f * proficiency; }

    inline const wchar_t* AbilityName(Ability a)
    {
        static const wchar_t* names[] =
            {L"\uc721\uccb4", L"\uac10\uac01", L"\uc815\uc2e0", L"\uc6b4\uba85", L"\ubb3c\uc9c8", L"\uc0dd\uba85"};
        return names[(int)a];
    }

    inline const wchar_t* Personality(int a)
    {
        static const wchar_t* names[] = {
            L"\uacbd\uacc4\ud558\ub294 \uc6a9\ubcd1",
            L"\uc790\ube44\ub85c\uc6b4 \uc21c\ub840\uc790",
            L"\ubd88\uc548\ud55c \uc740\ub454\uc790",
            L"\ub5a0\ub3c4\ub294 \ud0d0\uad6c\uc790",
            L"\ud5cc\uc2e0\ud558\ub294 \uc218\ud638\uc790",
            L"\uc695\uc2ec \ub9ce\uc740 \uc218\uc9d1\uac00",
            L"\ud76c\ub9dd\uc744 \ud488\uc740 \ubc29\ub791\uc790"
        };
        return names[a];
    }

    inline const wchar_t* EventText(int e)
    {
        static const wchar_t* text[] = {
            L"\uc7ac\uc758 \uae38\uc5d0\uc11c \ub2e4\uc2dc \ub208\uc744 \ub5b4\ub2e4.",
            L"\uc57d\ucd08\ub97c \ucc44\uc9d1\ud588\ub2e4. \ubfcc\ub9ac\ub294 \ub0a8\uaca8\ub450\uc5c8\ub2e4.",
            L"\ubc84\ub824\uc9c4 \uc218\ub808\uc5d0\uc11c \uc2dd\ub7c9\uacfc \ubaa9\uc7ac\ub97c \ucc3e\uc558\ub2e4.",
            L"\uaebc\uc9c4 \uc57c\uc601\uc9c0\uc5d0 \ub2e4\uc2dc \ubd88\uc774 \ub4e4\uc5b4\uc654\ub2e4.",
            L"\ubd88\uac00\uc5d0\uc11c \uc2dd\ub7c9\uc744 \ub098\ub204\uace0 \uc0c1\ucc98\ub97c \ub3cc\ubd24\ub2e4.",
            L"\ubd80\uc0c1\ub2f9\ud55c \ud589\uc778\uc744 \uce58\ub8cc\ud588\ub2e4.",
            L"\uc0c1\ucc98\ub97c \ubb34\ub985\uc4f0\uace0 \ud589\uc778\uc744 \uad6c\uc870\ud588\ub2e4.",
            L"\ud589\uc778\uc758 \uc2dd\ub7c9\uc744 \ube7c\uc557\uc558\ub2e4. \uadf8\ub294 \uc785\uc744 \ub2eb\uc558\ub2e4.",
            L"\ud3d0\ud5c8\uc5d0\uc11c \uc624\ub798\ub41c \uae30\uc5b5\uc758 \ud30c\ud3b8\uc744 \ucc3e\uc558\ub2e4.",
            L"\uc81c\ub2e8\uc5d0 \ud30c\ud3b8\uc744 \ubc14\uccd0 \uc791\uc740 \ucd1b\ubd88\uc744 \ub0a8\uacbc\ub2e4.",
            L"\ud558\ub098\uc758 \uc8fd\uc74c\uc774 \uc0c8\ub85c\uc6b4 \uc0dd\uba85\uc744 \ub0a8\uacbc\ub2e4.",
            L"\uacc4\uc2b9\uc790\uc640 \ube75\uc744 \ub098\ub234\ub2e4.",
            L"\uc778\uc811 \uacc4\uc5f4\uc758 \uc57d\ud55c \ub2a5\ub825\uc744 \ubc30\uc6e0\ub2e4.",
            L"\uacc4\uc2b9\uc790\uc758 \uc774\uc57c\uae30\uc5d0 \uadc0\ub97c \uae30\uc6b8\uc600\ub2e4."
        };
        if (e == FieldCleared)
        {
            return L"\uc7bf\ube5b \uacbd\uc791\uc9c0\uc758 \ud30c\uc218\uafbc\uc744 \uc4f0\ub7ec\ub728\ub838\ub2e4. \ub2e4\uc2dc \ubd88\ube5b\uc774 \ub3cc\uc544\uc654\ub2e4.";
        }
        return text[e];
    }

    inline void Die(World& w, int cause = Story::Offering)
    {
        static thread_local std::mt19937 rebirthRandom{std::random_device{}()};
        std::uniform_int_distribution<int> innateAbility(Body, AbilityCount - 1);
        const auto rebirthAbility = static_cast<Ability>(innateAbility(rebirthRandom));
        w.player.indoors = false;
        w.player.hallSeat = -1;
        Story::DeathRecord record;
        record.id = ++w.deaths;
        record.cause = cause;
        record.stage = w.story.stage;
        record.lastAction = w.events.empty() ? Awakened : w.events.back();
        record.traits = w.player.echo;
        Vec location = w.player.p;
        if (w.storyBattle.active)
        {
            location = Vec(w.storyBattle.p.x, w.storyBattle.p.y);
        }
        else if (w.levelOne.active)
        {
            location = Vec(w.levelOne.p.x, w.levelOne.p.y);
        }
        record.x = location.x;
        record.y = location.y;
        for (const auto& npc : w.npcs)
        {
            if (!w.levelOne.active && !w.storyBattle.active && Distance(npc.p, w.player.p) < 100)
            {
                record.nearbyNpc = npc.id;
                break;
            }
        }
        Npc n;
        n.id = (int)w.npcs.size() + 1;
        n.originDeathId = w.deaths;
        n.echo = w.player.echo;
        if (w.story.ending == Story::Freedom)
        {
            n.freeWill = true;
            n.echo.fill(0);
            n.echo[Hash(n.id, 27, 83) % 7] = 12;
        }
        else if (w.story.ending == Story::Successor)
        {
            n.echo[w.story.worldTrait] += 12;
        }
        n.archetype = 6;
        int best = 0;
        for (int i = 0; i < 7; ++i)
        {
            if (n.echo[i] > best)
            {
                best = n.echo[i];
                n.archetype = i;
            }
        }
        // Innate ability is fixed at birth, independently of inherited personality.
        n.ability = (Ability)(Hash(n.id, 73, 101) % AbilityCount);
        n.p = n.home = w.player.p;
        if (w.story.stage == Story::Child && w.story.childId == 0)
        {
            w.story.childId = n.id;
            n.p = n.home = Vec(35, 55);
        }
        n.power = std::min(100, 20 + best);
        if (w.story.ending != Story::Destroy)
        {
            w.npcs.push_back(n);
            record.successorId = n.id;
            w.Record(Born);
        }
        else
        {
            w.player.bread /= 2;
            w.player.fragments /= 2;
            w.levelOne.xp = 0;
            w.storyBattle.xp = 0;
        }
        w.story.deaths.push_back(record);
        if (w.story.stage == Story::Prologue)
        {
            w.story.stage = Story::Successors;
        }
        w.player.p = w.player.checkpoint;
        w.player.ability = rebirthAbility;
        w.player.health = w.player.stamina = 100;
        w.society.playerRaidGrace = 30;
        w.society.playerHitRecovery = 2;
        for (auto& npc : w.npcs)
        {
            if (npc.life.target == -1)
            {
                npc.life.target = 0;
                npc.life.playerChase = npc.life.playerProvoked = 0;
                npc.life.playerRetry = 20;
            }
        }
        if (w.story.ending == Story::Destroy)
        {
            w.player.health = 50;
        }
        w.player.echo.fill(0);
        w.player.exploration = 0;
        w.dirty = true;
    }

    inline std::wstring SavePath()
    {
        wchar_t path[MAX_PATH] = {};
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, path)))
        {
            return L"";
        }
        std::wstring root = std::wstring(path) + L"\\GSE_Project";
        if (!CreateDirectoryW(root.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        {
            return L"";
        }
        return root + L"\\world_v1.txt";
    }

    inline bool Save(World& w, const std::wstring& destinationPath = L"")
    {
        std::wstring path = destinationPath.empty() ? SavePath() : destinationPath;
        if (path.empty())
        {
            return false;
        }
        std::wstring temporary = path + L".tmp";
        std::ofstream f(temporary.c_str(), std::ios::trunc);
        if (!f)
        {
            return false;
        }
        const Player& p = w.player;
        f << std::setprecision(17) << "GSE_WORLD 16\n" << w.time << ' ' << w.deaths << '\n';
        f << p.p.x << ' ' << p.p.y << ' ' << p.checkpoint.x << ' ' << p.checkpoint.y << ' ' << p.health << ' '
          << p.stamina << ' ' << p.bread << ' ' << p.herbs << ' ' << p.wood << ' ' << p.fragments << ' '
          << (int)p.ability << ' ' << p.exploration << '\n';
        for (int x : p.echo)
        {
            f << x << ' ';
        }
        f << '\n';
        for (int x : p.training)
        {
            f << x << ' ';
        }
        f << '\n';
        f << w.states.size() << '\n';
        for (const auto& e : w.states)
        {
            f << e.first.first << ' ' << e.first.second << ' ' << e.second.stage << ' ' << e.second.readyAt << ' '
              << e.second.trained << '\n';
        }
        f << w.npcs.size() << '\n';
        for (const auto& n : w.npcs)
        {
            f << n.id << ' ' << n.p.x << ' ' << n.p.y << ' ' << n.home.x << ' ' << n.home.y << ' ' << n.archetype << ' '
              << (int)n.ability << ' ' << n.trust << ' ';
            for (int e : n.echo)
            {
                f << e << ' ';
            }
            f << n.originDeathId << ' ' << n.origin << ' ' << n.relationship << ' ' << n.power << ' ' << n.met << ' '
              << n.saved << ' ' << n.changed << ' ' << n.freeWill;
            f << '\n';
            Society::WriteLife(f, n.life, true);
            f << n.artCatalogVersion << ' ' << n.artParts.size();
            for (const auto& part : n.artParts)
            {
                f << ' ' << part;
            }
            for (int palette : n.artPalettes)
            {
                f << ' ' << palette;
            }
            f << '\n';
        }
        f << w.events.size() << '\n';
        for (int e : w.events)
        {
            f << e << ' ';
        }
        f << '\n';
        // Keep the original world fields in order so version-one saves remain readable.
        LevelOne::Write(f, w.levelOne, true);
        Story::Write(f, w.story);
        LevelOne::Write(f, w.storyBattle, true);
        Society::Write(f, w.society);
        WriteProfile(f, p.profile);
        Affinity::Write(f, w);
        f << "INVENTORY 1";
        for (int item : InventoryLayout(p)) f << ' ' << item;
        f << '\n';
        const auto* spouse = Spouse(w);
        f << "MARRIAGE 1 " << (spouse ? spouse->id : 0) << '\n';
        f << "HOME 1 " << p.indoors << ' ' << p.roomPosition.x << ' ' << p.roomPosition.y << '\n';
        f << "EQUIPMENT 2";
        for (bool owned : p.ownedEquipment) f << ' ' << owned;
        for (int item : p.equipped) f << ' ' << item;
        f << '\n';
        f << "POTIONS 1 " << p.potions << '\n';
        const auto& disaster = w.disaster;
        f << "DISASTER 1 " << disaster.nextAt << ' ' << disaster.expiresAt << ' ' << disaster.village << ' '
          << disaster.position.x << ' ' << disaster.position.y << ' ' << disaster.health << ' '
          << disaster.maxHealth << '\n';
        f << "SKILLS 1";
        for (int mask : p.skills) f << ' ' << mask;
        f << '\n';
        f.flush();
        bool ok = f.good();
        f.close();
        ok = ok && !f.fail();
        if (!ok || !MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            return false;
        }
        w.dirty = false;
        return true;
    }

    inline bool FinitePosition(Vec p)
    {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::abs(p.x) < 1e10 && std::abs(p.y) < 1e10;
    }

    inline bool ReadEquipment(std::istream& in, Player& player, int worldVersion)
    {
        const bool legacy = worldVersion == 12;
        std::string section;
        int sectionVersion = 0;
        if (!(in >> section >> sectionVersion) || section != "EQUIPMENT" || sectionVersion != (legacy ? 1 : 2))
        {
            return false;
        }
        const int itemCount = legacy ? LegacyEquipmentItemCount : EquipmentItemCount;
        for (int i = 0; i < itemCount; ++i)
        {
            int flag = 0;
            if (!(in >> flag) || (flag != 0 && flag != 1)) return false;
            player.ownedEquipment[i] = flag == 1;
        }
        if (legacy)
        {
            // Version 12 stored equipped items in the bag along with other owned gear.
            if (player.inventory != InventoryLayout(player) ||
                !(in >> player.equipped[static_cast<int>(EquipmentSlot::Weapon)]
                     >> player.equipped[static_cast<int>(EquipmentSlot::Armor)]))
            {
                return false;
            }
        }
        else
        {
            for (int& item : player.equipped)
            {
                if (!(in >> item)) return false;
            }
        }
        for (int i = 0; i < EquipmentSlotCount; ++i)
        {
            if (player.equipped[i] != EquippedItem(player, static_cast<EquipmentSlot>(i)))
            {
                return false;
            }
        }
        return true;
    }

    inline bool Load(World& w, bool& damaged, const std::wstring& sourcePath = L"")
    {
        damaged = false;
        std::wstring path = sourcePath.empty() ? SavePath() : sourcePath;
        if (path.empty())
        {
            return false;
        }
        std::ifstream f(path.c_str());
        if (!f)
        {
            damaged = GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
            return false;
        }
        damaged = true;
        World result;
        Player& p = result.player;
        std::string magic;
        int version = 0, ability = 0;
        if (!(f >> magic >> version) || magic != "GSE_WORLD" || version < 1 || version > 16)
        {
            return false;
        }
        f >> result.time >> result.deaths;
        f >> p.p.x >> p.p.y >> p.checkpoint.x >> p.checkpoint.y >> p.health >> p.stamina >> p.bread >> p.herbs >>
            p.wood >> p.fragments >> ability >> p.exploration;
        if (!f || !FinitePosition(p.p) || !FinitePosition(p.checkpoint) || !std::isfinite(result.time) ||
            result.time < 0 || result.deaths < 0 || result.deaths > 100000 || ability < 0 || ability >= AbilityCount ||
            !(p.health > 0 && p.health <= 100) || !(p.stamina >= 0 && p.stamina <= 100) ||
            !std::isfinite(p.exploration) || p.exploration < 0 || p.exploration >= 160 || p.bread < 0 || p.herbs < 0 ||
            p.wood < 0 || p.fragments < 0)
        {
            return false;
        }
        p.ability = (Ability)ability;
        for (int& e : p.echo)
        {
            f >> e;
            if (e < 0)
            {
                return false;
            }
        }
        for (int i = 0; i < AbilityCount; ++i)
        {
            int& proficiency = p.training[i];
            if (!(f >> proficiency) || proficiency < 0 || proficiency > (version < 11 ? 1 : MaxProficiency))
            {
                return false;
            }
            // Rebirth can make a previously trained ability innate in a current save.
            if (version < 13 && proficiency && (i == p.ability || (version < 11 && !Adjacent(p.ability, (Ability)i))))
            {
                return false;
            }
            if (version < 11) proficiency *= RelatedTrainingGain;
        }
        size_t count = 0;
        if (!(f >> count) || count > 1000000)
        {
            return false;
        }
        for (size_t i = 0; i < count; ++i)
        {
            Key k;
            SiteState s;
            f >> k.first >> k.second >> s.stage >> s.readyAt >> s.trained;
            if (!f || s.stage < 0 || s.stage > 2 || !std::isfinite(s.readyAt) || s.readyAt < 0)
            {
                return false;
            }
            if (!result.states.insert(std::make_pair(k, s)).second)
            {
                return false;
            }
        }
        if (!(f >> count) || count > 200000 || (version < 3 && count != (size_t)result.deaths))
        {
            return false;
        }
        std::set<int> originDeaths;
        for (size_t i = 0; i < count; ++i)
        {
            Npc n;
            f >> n.id >> n.p.x >> n.p.y >> n.home.x >> n.home.y >> n.archetype >> ability >> n.trust;
            if (!f || n.id != (int)i + 1 || !FinitePosition(n.p) || !FinitePosition(n.home) || n.archetype < 0 ||
                n.archetype > 6 || ability < 0 || ability >= AbilityCount || n.trust < 0 || n.trust > 3)
            {
                return false;
            }
            n.ability = (Ability)ability;
            for (int& e : n.echo)
            {
                f >> e;
                if (e < 0)
                {
                    return false;
                }
            }
            if (version >= 3)
            {
                f >> n.originDeathId >> n.origin >> n.relationship >> n.power >> n.met >> n.saved >> n.changed >>
                    n.freeWill;
                if (!f || n.originDeathId < 0 || n.originDeathId > result.deaths || n.origin < 0 || n.origin > 2 ||
                    n.relationship < -100 || n.relationship > 100 || n.power < 0 || n.power > 100 ||
                    (n.origin == 0) != (n.originDeathId > 0))
                {
                    return false;
                }
            }
            else
            {
                n.originDeathId = n.id;
                n.relationship = n.trust * 25;
            }
            if (n.origin == 0 && !originDeaths.insert(n.originDeathId).second)
            {
                return false;
            }
            if (version >= 4 && !Society::ReadLife(f, n.life, (int)count, version >= 5))
            {
                return false;
            }
            if (version >= 6)
            {
                size_t parts = 0;
                if (!(f >> n.artCatalogVersion >> parts) || parts > 16)
                {
                    return false;
                }
                for (size_t k = 0; k < parts; ++k)
                {
                    std::string part;
                    if (!(f >> part) || part.empty() || part.size() > 128 ||
                        part.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") !=
                            std::string::npos)
                    {
                        return false;
                    }
                    n.artParts.push_back(part);
                }
                for (int& palette : n.artPalettes)
                {
                    if (!(f >> palette) || palette < 0 || palette > 1024)
                    {
                        return false;
                    }
                }
            }
            result.npcs.push_back(n);
        }
        if (!(f >> count) || count > 1000000)
        {
            return false;
        }
        for (size_t i = 0; i < count; ++i)
        {
            int e = -1;
            f >> e;
            if (e < 0 || e > FieldCleared)
            {
                return false;
            }
            result.events.push_back(e);
        }
        if (!f)
        {
            return false;
        }
        if (version >= 2 && !LevelOne::Read(f, result.levelOne, version >= 3))
        {
            return false;
        }
        if (version >= 3)
        {
            if (!Story::Read(f, result.story) || !LevelOne::Read(f, result.storyBattle, true) ||
                (result.levelOne.active && result.storyBattle.active) || result.levelOne.encounter != 0 ||
                result.story.childId > (int)result.npcs.size())
            {
                return false;
            }
            if (result.story.childId && result.npcs[result.story.childId - 1].origin != 0)
            {
                return false;
            }
            for (const auto& death : result.story.deaths)
            {
                if (death.id > result.deaths || death.successorId > (int)result.npcs.size() ||
                    death.nearbyNpc > (int)result.npcs.size() ||
                    (death.successorId && result.npcs[death.successorId - 1].originDeathId != death.id))
                {
                    return false;
                }
            }
        }
        else
        {
            result.story.stage = result.deaths ? Story::Successors : Story::Prologue;
            result.story.villageChoices = result.levelOne.completedOnce ? Story::PrologueChoiceMask : 0;
            // Older saves have no death history; never invent missing memories.
        }
        if (version < 10)
        {
            LevelOne::RebalanceLegacyEnemies(result.levelOne);
            LevelOne::RebalanceLegacyEnemies(result.storyBattle);
        }
        if (version >= 4 && !Society::Read(f, result.society, (int)result.npcs.size()))
        {
            return false;
        }
        for (const auto& n : result.npcs)
        {
            if (n.life.parentId >= n.id ||
                (n.life.successorId && (n.life.alive || n.life.successorId <= n.id ||
                                        result.npcs[n.life.successorId - 1].life.parentId != n.id)))
            {
                return false;
            }
        }
        if (version >= 7 && !ReadProfile(f, p.profile))
        {
            return false;
        }
        if (version >= 8 && !Affinity::Read(f, result))
        {
            return false;
        }
        std::string section;
        if (version >= 10 && (f >> section) && section == "INVENTORY")
        {
            int layoutVersion = 0;
            if (!(f >> layoutVersion) || layoutVersion != 1) return false;
            const int maxItem = version >= 14 ? InventoryItemCount : version == 13 ? LastEquipmentItem :
                FirstEquipmentItem + (version == 12 ? LegacyEquipmentItemCount : 0) - 1;
            for (int& item : p.inventory)
            {
                if (!(f >> item) || item < 0 || item > maxItem) return false;
            }
            if ((f >> section) && section == "MARRIAGE")
            {
                int marriageVersion = 0;
                if (!(f >> marriageVersion >> p.spouseId) || marriageVersion != 1 ||
                    p.spouseId < 0 || p.spouseId > (int)result.npcs.size())
                {
                    return false;
                }
                if (!Spouse(result)) p.spouseId = 0;
                if ((f >> section) && section == "HOME")
                {
                    int homeVersion = 0;
                    if (!(f >> homeVersion >> p.indoors >> p.roomPosition.x >> p.roomPosition.y) ||
                        homeVersion != 1 || !FinitePosition(p.roomPosition))
                    {
                        return false;
                    }
                    if (p.indoors)
                    {
                        const auto home = PlayerHome(result);
                        if (!home.Walkable(p.roomPosition)) p.roomPosition = home.Door();
                        p.p = PlayerHouseEntrance();
                    }
                }
                else if (version >= 12) return false;
            }
            else if (version >= 12) return false;
        }
        else if (version >= 12) return false;
        if (version >= 12)
        {
            if (!ReadEquipment(f, p, version)) return false;
            if (version >= 14)
            {
                int potionVersion = 0;
                if (!(f >> section >> potionVersion >> p.potions) ||
                    section != "POTIONS" || potionVersion != 1 || p.potions < 0)
                {
                    return false;
                }
            }
            if (version >= 15)
            {
                auto& disaster = result.disaster;
                int disasterVersion = 0;
                if (!(f >> section >> disasterVersion >> disaster.nextAt >> disaster.expiresAt >>
                      disaster.village >> disaster.position.x >> disaster.position.y >> disaster.health >>
                      disaster.maxHealth) || section != "DISASTER" || disasterVersion != 1 ||
                    !std::isfinite(disaster.nextAt) || disaster.nextAt < 0 ||
                    !std::isfinite(disaster.expiresAt) || disaster.expiresAt < 0 ||
                    disaster.village < -1 || disaster.village >= Society::VillageCount ||
                    !FinitePosition(disaster.position) ||
                    !std::isfinite(disaster.health) || !std::isfinite(disaster.maxHealth))
                {
                    return false;
                }
                if (disaster.village < 0 ?
                    (disaster.expiresAt != 0 || disaster.health != 0 || disaster.maxHealth != 0) :
                    (disaster.expiresAt <= 0 || disaster.health <= 0 || disaster.health > disaster.maxHealth))
                {
                    return false;
                }
            }
            if (version >= 16)
            {
                int skillVersion = 0;
                if (!(f >> section >> skillVersion) || section != "SKILLS" || skillVersion != 1) return false;
                for (int& mask : p.skills)
                {
                    if (!(f >> mask) || mask < 0 || mask >= (1 << SkillsPerTree) ||
                        (mask != 0 && !(mask & 1))) return false;
                }
                if (SkillPoints(result) < 0) return false;
            }
            if (version >= 13 && (BagEquipmentCount(p) > BagEquipmentLimit(p) || p.inventory != InventoryLayout(p)))
            {
                return false;
            }
            f >> std::ws;
            if (!f.eof() || f.bad()) return false;
        }
        if (version < 13) p.inventory = InventoryLayout(p);
        // Older saves preserve the actual relationship; derived training trust must agree with it.
        for (auto& n : result.npcs) n.trust = std::min(3, std::max(0, n.relationship / 25));
        w = result;
        damaged = false;
        return true;
    }
}
