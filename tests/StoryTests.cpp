#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <sstream>
#include "../SimpleGame/GameStory.h"

void CheckPrologueChoices()
{
    const std::pair<Game::Event, int> choices[] = {
        {Game::Healed, Story::PrologueAid},
        {Game::Sacrificed, Story::PrologueAid},
        {Game::Salvaged, Story::PrologueSupplies},
        {Game::Robbed, Story::PrologueSupplies},
        {Game::Repaired, Story::PrologueCamp},
        {Game::Rested, Story::PrologueCamp}
    };
    for (const auto& choice : choices)
    {
        Game::World world;
        world.Record(choice.first);
        assert(world.story.villageChoices == choice.second);
    }

    const auto& goals = Story::PrologueGoals();
    assert(goals[0].choice == Story::PrologueAid);
    assert(goals[1].choice == Story::PrologueSupplies);
    assert(goals[2].choice == Story::PrologueCamp);

    Game::World world;
    assert(Story::AvailableBattle(world) == 1);
    Story::BeginBattle(world, 123);
    assert(world.storyBattle.active && world.storyBattle.encounter == 1 && !world.levelOne.active);
    assert(world.story.villageChoices == 0);

    world.Record(Game::Healed);
    world.Record(Game::Sacrificed);
    assert(world.story.villageChoices == Story::PrologueAid);
    world.Record(Game::Salvaged);
    assert(world.story.villageChoices == (Story::PrologueAid | Story::PrologueSupplies));
    Game::Site target{};
    assert(Story::FindPrologueSite(world, target));
    world.Record(Game::Repaired);
    assert(world.story.villageChoices == Story::PrologueChoiceMask);
    assert(!Story::FindPrologueSite(world, target));

    world.story.stage = Story::Successors;
    world.storyBattle.phase = LevelOne::Defeated;
    world.storyBattle.active = false;
    assert(Story::AvailableBattle(world) == 1);
    Story::BeginBattle(world, 456);
    assert(world.story.stage == Story::Successors && world.storyBattle.active);
    assert(world.storyBattle.encounter == 1 && world.storyBattle.phase == LevelOne::Fighting);
    world.story.villageChoices = 0;
    world.Record(Game::Repaired);
    assert(world.story.villageChoices == 0);
    assert(!Story::FindPrologueSite(world, target));
}

void CheckPrologueGuidance()
{
    Game::World world;
    const auto wounded = Game::GetSite(-1, 0);
    const auto cache = Game::GetSite(1, 0);
    const auto camp = Game::GetSite(0, 0);
    const auto herb = Game::GetSite(-1, -1);
    auto& player = world.player;

    Game::Site target{};
    assert(Story::FindPrologueSite(world, target) && target.key == wounded.key);
    player.p = cache.p;
    assert(Story::FindPrologueSite(world, target) && target.key == cache.key);

    player.health = 18;
    assert(Story::PrologueSiteChoice(world, wounded) == Story::PrologueAid);
    player.herbs = 0;
    assert(Story::PrologueSiteChoice(world, wounded) == Story::PrologueSupplies);
    assert(Story::PrologueSiteChoice(world, herb) == Story::PrologueAid);
    world.states[herb.key].readyAt = 10;
    assert(!Story::PrologueSiteChoice(world, herb));
    player.health = 19;
    assert(Story::PrologueSiteChoice(world, wounded) == Story::PrologueAid);
    world.states[wounded.key].stage = 1;
    assert(!Story::PrologueSiteChoice(world, wounded));
    world.states[cache.key].stage = 1;
    assert(!Story::PrologueSiteChoice(world, cache));

    world.Record(Game::Robbed);
    world.states[cache.key].stage = 0;
    player.wood = 1;
    assert(Story::PrologueSiteChoice(world, cache) == Story::PrologueCamp);
    assert(!Story::PrologueSiteChoice(world, camp));
    player.wood = 2;
    assert(Story::PrologueSiteChoice(world, camp) == Story::PrologueCamp);
    assert(!Story::PrologueSiteChoice(world, cache));

    world.states[camp.key].stage = 1;
    player.bread = 0;
    assert(!Story::PrologueSiteChoice(world, camp));
    player.wood = 0;
    player.bread = 1;
    assert(Story::PrologueSiteChoice(world, camp) == Story::PrologueCamp);
    world.Record(Game::Rested);
    assert(!Story::PrologueSiteChoice(world, cache));
    assert(!Story::PrologueSiteChoice(world, camp));

    player.p = {};
    for (const auto& site : Game::Sites(player.p, 3))
    {
        if (site.kind == Game::Wounded)
        {
            world.states[site.key].stage = 1;
        }
        assert(!Story::PrologueSiteChoice(world, site));
    }
    assert(Story::FindPrologueSite(world, target));
    assert(std::abs(target.key.first) > 3 || std::abs(target.key.second) > 3);
    assert(Story::PrologueSiteChoice(world, target) == Story::PrologueAid);
    const double distance = Game::Distance(player.p, target.p);
    for (const auto& site : Game::Sites(player.p, 8))
    {
        assert(!Story::PrologueSiteChoice(world, site) || distance <= Game::Distance(player.p, site.p));
    }
}

void CheckSuccessionAndStory()
{
    Game::World world;
    world.levelOne.active = false;
    world.player.echo[1] = 12;
    Game::Die(world, Story::VillageRaid);
    assert(world.npcs.size() == 1);
    assert(world.story.deaths.size() == 1);
    assert(world.npcs[0].originDeathId == 1);
    assert(world.story.deaths[0].successorId == world.npcs[0].id);
    assert(world.npcs[0].echo[1] == 12);
    assert(world.player.echo[1] == 0);
    assert(world.story.stage == Story::Successors);

    Story::Talk(world, world.npcs[0]);
    Story::Talk(world, world.npcs[0]);
    assert(Story::Count(world, 1) == 1);
    for (int i = 0; i < 2; ++i)
    {
        Game::Die(world);
        Story::Talk(world, world.npcs.back());
    }
    assert(world.story.stage == Story::Church);
    Story::Investigate(world, Game::GetSite(0, 0));
    Story::Investigate(world, Game::GetSite(-1, 0));
    Story::Investigate(world, Game::GetSite(0, -1));
    assert(world.story.stage == Story::Abelon);

    Story::BeginBattle(world, 123);
    assert(world.storyBattle.encounter == 2);
    assert(!world.levelOne.active);
    world.storyBattle.phase = LevelOne::Cleared;
    Story::FinishBattle(world);
    assert(world.story.stage == Story::Child);
    assert(world.npcs.back().origin == 1);
    assert(world.story.childId == 0);
    size_t before = world.npcs.size();
    Story::FinishBattle(world);
    assert(world.npcs.size() == before);

    world.storyBattle.active = false;
    Game::Die(world);
    assert(world.npcs.size() == before + 1);
    assert(world.story.childId == world.npcs.back().id);
    Story::Talk(world, world.npcs.back());
    assert(world.story.stage == Story::Ruins);
    for (const auto& key : Story::RuinKeys())
    {
        auto site = Game::GetSite(key.first, key.second);
        world.states[key].stage = 1;
        assert(Story::CanInvestigate(world, site));
        Story::Investigate(world, site);
        assert(!Story::CanInvestigate(world, site));
    }
    assert(world.story.relics == 63 && world.story.stage == Story::Truth);
    Story::Talk(world, world.npcs.back());
    assert(world.story.childComplete);
    Story::Advance(world);
    Story::Advance(world);
    Story::Advance(world);
    assert(world.story.stage == Story::FirstGrave);
    Story::BeginBattle(world, 456);
    assert(world.storyBattle.encounter == 3 && world.story.stage == Story::Enoch);

    auto& battle = world.storyBattle;
    battle.phaseTwo = true;
    battle.judgementPending = true;
    std::stringstream combat;
    combat << std::setprecision(17);
    LevelOne::Write(combat, battle, true);
    LevelOne::Session restored;
    assert(LevelOne::Read(combat, restored, true));
    assert(restored.judgementPending && !restored.judgementSeen && restored.phaseTwo);
    assert(restored.encounter == 3);

    std::stringstream legacy;
    LevelOne::Write(legacy, world.levelOne);
    assert(LevelOne::Read(legacy, restored));
    assert(restored.encounter == 0 && !restored.judgementPending);

    std::stringstream story;
    Story::Write(story, world.story);
    Story::State loaded;
    assert(Story::Read(story, loaded));
    assert(loaded.childId == world.story.childId && loaded.relics == 63);
    assert(loaded.deaths.size() == world.story.deaths.size());
}

void CheckEndings()
{
    Game::World world;
    world.levelOne.active = false;
    world.story.stage = Story::EndingChoice;
    Story::ChooseEnding(world, Story::Freedom);
    assert(world.story.ending == Story::None);
    for (int i = 0; i < 10; ++i)
    {
        world.player.echo.fill(1);
        Game::Die(world);
        world.npcs.back().saved = i < 5;
        world.npcs.back().changed = i < 3;
    }
    world.story.childComplete = true;
    world.story.childId = 1;
    world.story.relics = 63;
    assert(Story::FreedomReady(world));
    Story::ChooseEnding(world, Story::Freedom);
    assert(world.story.stage == Story::Aftermath);
    Game::Die(world);
    assert(world.npcs.back().freeWill && world.npcs.size() == 11);

    Game::World mortal;
    mortal.levelOne.active = false;
    mortal.story.stage = Story::EndingChoice;
    Story::ChooseEnding(mortal, Story::Destroy);
    mortal.player.bread = 8;
    mortal.player.fragments = 6;
    Game::Die(mortal);
    assert(mortal.npcs.empty() && mortal.story.deaths.back().successorId == 0);
    assert(mortal.player.bread == 4 && mortal.player.fragments == 3 && mortal.player.health == 50);
    mortal.time = 180;
    Story::UpdateWorld(mortal);
    assert(mortal.npcs.size() == 1 && mortal.npcs.back().origin == 2);
    assert(mortal.npcs.back().originDeathId == 0);

    Story::State invalid;
    invalid.stage = Story::Aftermath;
    std::stringstream corrupt;
    Story::Write(corrupt, invalid);
    Story::State rejected;
    assert(!Story::Read(corrupt, rejected));
}

int main()
{
    CheckPrologueChoices();
    CheckPrologueGuidance();
    CheckSuccessionAndStory();
    CheckEndings();
}
