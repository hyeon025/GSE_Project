#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include "../SimpleGame/GameWorld.h"

namespace
{
    using namespace Game;

    void CheckPointsAndPurchases()
    {
        World world;
        auto& player = world.player;
        player.ability = Body;
        world.levelOne.level = 2;
        world.storyBattle.level = 3;
        player.training[Sense] = 1;
        player.training[Life] = 3;
        assert(SkillPoints(world) == 3);
        ++player.training[Life];
        assert(SkillPoints(world) == 4);

        assert(!LearnSkill(world, Mind, 0));
        assert(!LearnSkill(world, Body, 1));
        assert(!LearnSkill(world, Body, 2));
        assert(!LearnSkill(world, Body, -1));
        assert(!LearnSkill(world, Body, 3));
        assert(!HasSkill(player, Mind, 0));
        assert(SkillPoints(world) == 4);

        const float damage = EquipmentDamageMultiplier(player);
        assert(LearnSkill(world, Body, 0));
        assert(HasSkill(player, Body, 0));
        assert(EquipmentDamageMultiplier(player) > damage);
        assert(!LearnSkill(world, Body, 0));
        assert(SkillPoints(world) == 3);

        // An opened tree stays available after the innate ability changes.
        player.ability = Fate;
        assert(LearnSkill(world, Body, 2));
        assert(!HasSkill(player, Body, 1));
        assert(!LearnSkill(world, Body, 2));
        assert(LearnSkill(world, Body, 1));
        assert(LearnSkill(world, Sense, 0));
        assert(SkillPoints(world) == 0);
        assert(!LearnSkill(world, Sense, 1));
        assert(!LearnSkill(world, Fate, 0));
        assert(!HasSkill(player, Sense, 1) && !HasSkill(player, Fate, 0));
        assert(SkillPoints(world) == 0);

        world.levelOne.level = 4;
        assert(SkillPoints(world) == 1);
        assert(LearnSkill(world, Sense, 1));
        assert(!HasSkill(player, Sense, 2));
        assert(SkillPoints(world) == 0);
    }

    void CheckSkillEffects()
    {
        World world;
        auto& player = world.player;
        world.levelOne.level = 18;
        for (int i = 0; i < AbilityCount; ++i)
        {
            player.training[i] = 1;
            for (int node = 0; node < SkillsPerTree; ++node)
            {
                assert(LearnSkill(world, static_cast<Ability>(i), node));
            }
        }
        auto& battle = world.storyBattle;
        const float cooldown = LevelOne::Cooldown(battle);
        const float range = LevelOne::Range(battle);
        const float pickup = LevelOne::PickupRadius(battle);
        ApplyCombatBonuses(player, battle);
        ApplyCombatBonuses(player, battle);
        assert(LevelOne::Cooldown(battle) == cooldown * .90f);
        assert(LevelOne::Range(battle) == range + 35);
        assert(LevelOne::PickupRadius(battle) == pickup + 40);
        assert(battle.soulExperience == 8 && battle.extraInvulnerability == .15f);
        assert(std::abs(battle.equipmentDamageTakenMultiplier - .86f) < .001f);
        assert(AbilityCost(player, false) == 20 && AbilityCost(player, true, 50) == 15);
        assert(StaminaRecovery(player, false) == 8 && SeatRecovery(player) == 5);
        assert(BreadPower(player) == 40 && PotionPower(player) == 75);
        assert(RepairWood(player) == 1 && CacheWood(world) == 3);
        world.time = 75;
        assert(HerbYield(world) == 2);
        world.time = 225;
        assert(HerbYield(world) == 1 && CacheWood(world) == 5);
    }

    std::string SaveText(World& world, const wchar_t* path)
    {
        assert(Save(world, path));
        std::ifstream input(path);
        assert(input);
        return std::string(std::istreambuf_iterator<char>(input), {});
    }

    void WriteText(const wchar_t* path, const std::string& text)
    {
        std::ofstream output(path);
        output << text;
        output.close();
        assert(output.good());
    }

    void CheckPersistence()
    {
        wchar_t folder[MAX_PATH] = {}, path[MAX_PATH] = {};
        const auto length = GetTempPathW(MAX_PATH, folder);
        assert(length > 0 && length < MAX_PATH);
        assert(GetTempFileNameW(folder, L"gse", 0, path) != 0);

        World world;
        world.player.ability = Body;
        world.player.training[Life] = 5;
        world.levelOne.level = 3;
        world.disaster.nextAt = 1234;
        assert(LearnSkill(world, Body, 0));
        assert(LearnSkill(world, Body, 2));
        assert(LearnSkill(world, Life, 0));
        world.player.ability = Fate;
        const auto text = SaveText(world, path);
        assert(text.find("GSE_WORLD 16\n") == 0);
        const auto disaster = text.find("\nDISASTER 1 ");
        assert(disaster != std::string::npos);
        const auto skills = text.find("\nSKILLS 1 ");
        assert(skills != std::string::npos && skills == text.find('\n', disaster + 1));
        assert(text.find('\n', skills + 1) == text.size() - 1);

        World loaded;
        bool damaged = false;
        assert(Load(loaded, damaged, path) && !damaged);
        assert(SkillPoints(loaded) == 1);
        assert(HasSkill(loaded.player, Body, 0) && HasSkill(loaded.player, Body, 2));
        assert(!HasSkill(loaded.player, Body, 1) && HasSkill(loaded.player, Life, 0));
        assert(EquipmentDamageMultiplier(loaded.player) == EquipmentDamageMultiplier(world.player));
        assert(LearnSkill(loaded, Body, 1));

        const auto prefix = text.substr(0, skills + 1);
        const auto row = text.substr(skills + 1);
        auto reject = [&](const std::string& invalid)
        {
            WriteText(path, invalid);
            damaged = false;
            assert(!Load(loaded, damaged, path) && damaged);
            assert(HasSkill(loaded.player, Body, 1) && SkillPoints(loaded) == 0);
        };
        reject(prefix);
        reject(prefix + "SKILLS 1\n");
        assert(row == "SKILLS 1 5 0 0 0 0 1\n");
        reject(prefix + "SKILLS 2 5 0 0 0 0 1\n");
        reject(prefix + "SKILLS 1 2 0 0 0 0 1\n"); // Branch without root.
        reject(prefix + "SKILLS 1 9 0 0 0 0 1\n"); // Unknown node.
        reject(prefix + "SKILLS 1 -1 0 0 0 0 1\n");
        reject(prefix + "SKILLS 1 invalid\n");
        reject(text + row);

        // Reuse the valid three-skill payload with only two earned points.
        World poor;
        poor.player.ability = world.player.ability;
        poor.player.training = world.player.training;
        assert(SkillPoints(poor) == 2);
        const auto lowBudget = SaveText(poor, path);
        const auto boundary = lowBudget.find("\nSKILLS 1 ");
        assert(boundary != std::string::npos);
        reject(lowBudget.substr(0, boundary + 1) + row);

        auto legacy = prefix;
        legacy.replace(0, legacy.find('\n'), "GSE_WORLD 15");
        WriteText(path, legacy);
        assert(Load(loaded, damaged, path) && !damaged);
        assert(loaded.disaster.nextAt == 1234 && SkillPoints(loaded) == 4);
        for (int i = 0; i < AbilityCount; ++i)
            for (int node = 0; node < 3; ++node)
                assert(!HasSkill(loaded.player, static_cast<Ability>(i), node));
        assert(DeleteFileW(path));
    }
}

int main()
{
    CheckPointsAndPurchases();
    CheckSkillEffects();
    CheckPersistence();
    std::cout << "Skill purchases, damage, save validation and v15 migration passed\n";
}
