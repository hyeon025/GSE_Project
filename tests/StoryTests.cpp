#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <sstream>
#include "../SimpleGame/GameStory.h"
#include "../SimpleGame/WorldActors.h"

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

void CheckLocationQuestTargets()
{
    Game::World world;
    Game::Vec target;
    Game::Site prologue{};
    assert(Story::FindQuestTarget(world, target, &prologue));
    assert(Game::Distance(target, prologue.p) == 0);
    world.story.villageChoices = Story::PrologueChoiceMask;
    assert(Story::AvailableBattle(world) && !Story::FindQuestTarget(world, target));

    world.story.stage = Story::Church;
    const auto camp = Game::GetSite(0, 0);
    world.player.p = camp.p;
    assert(Story::FindQuestTarget(world, target) && Game::Distance(target, camp.p) == 0);
    Story::Investigate(world, camp);
    assert(Story::FindQuestTarget(world, target) && Game::Distance(target, camp.p) > 0);

    world.story.stage = Story::Successors;
    world.npcs.resize(2);
    world.npcs[0].p = {world.player.p.x + 20, world.player.p.y};
    world.npcs[1].p = {world.player.p.x + 40, world.player.p.y};
    assert(Story::FindQuestTarget(world, target) && Game::Distance(target, world.npcs[0].p) == 0);
    world.npcs[0].met = true;
    assert(Story::FindQuestTarget(world, target) && Game::Distance(target, world.npcs[1].p) == 0);

    world.time = 200;
    for (int i = 0; i < 2; ++i)
    {
        auto& successor = world.npcs[i];
        successor.id = i + 1;
        successor.met = false;
        successor.life.village = i;
        successor.home = Game::HouseEntrance(i, 0);
        successor.p = {successor.home.x, successor.home.y - 5};
        successor.life.activity = Society::Resting;
        assert(Game::ResidentIndoors(world, successor));
    }
    const auto firstHome = Game::NightHome(world, world.npcs[0]);
    world.player.p = {firstHome.x + 50, firstHome.y};
    assert(Story::FindQuestTarget(world, target) && Game::Distance(target, firstHome) == 0);
    world.npcs[1].life.activity = Society::Wandering;
    assert(Story::FindQuestTarget(world, target) && Game::Distance(target, world.npcs[1].p) == 0);
    world.npcs[0].met = true;
    world.npcs[1].life.alive = false;
    assert(!Story::FindQuestTarget(world, target));

    for (auto stage : {Story::Abelon, Story::FirstGrave, Story::Enoch, Story::Keeper, Story::EndingChoice})
    {
        world.story.stage = stage;
        assert(!Story::FindQuestTarget(world, target));
    }

    world.story.stage = Story::Child;
    assert(!Story::AvailableBattle(world) && !Story::FindQuestTarget(world, target));
    Story::BeginBattle(world, 456);
    assert(world.storyBattle.active && world.storyBattle.encounter == 1);
    assert(world.story.stage == Story::Child && world.story.childId == 0);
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
    Game::Vec questTarget;
    assert(!Story::FindQuestTarget(world, questTarget));
    size_t before = world.npcs.size();
    Story::FinishBattle(world);
    assert(world.npcs.size() == before);

    world.storyBattle.active = false;
    Game::Die(world);
    assert(world.npcs.size() == before + 1);
    assert(world.story.childId == world.npcs.back().id);
    auto& child = world.npcs.back();
    assert(Story::FindQuestTarget(world, questTarget) && Game::Distance(child.p, questTarget) == 0);
    child.p = Game::VillageCenter(1);
    assert(Story::FindQuestTarget(world, questTarget) && Game::Distance(questTarget, child.p) == 0);
    child.life.village = 1;
    child.home = Game::HouseEntrance(1, 0);
    const auto home = Game::NightHome(world, child);
    child.p = {home.x, home.y - 5};
    child.life.activity = Society::Resting;
    world.time = 200;
    assert(Game::ResidentIndoors(world, child));
    assert(Story::FindQuestTarget(world, questTarget) && Game::Distance(questTarget, home) == 0);
    world.time = 0;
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

void CheckRaidHealing()
{
    Game::World world;
    Story::BeginBattle(world, 123, 1);
    auto& raid = world.storyBattle;
    raid.enemies.clear();
    raid.elapsed = 30;
    raid.spawnTimer = raid.shotTimer = 10;
    LevelOne::Update(raid, .01f, {}, false);
    assert(raid.bossState == 2 && raid.drops.size() == 1);

    // Older saves can have a second, already attracted heal at the player's feet.
    LevelOne::AddDrop(raid, raid.p, LevelOne::Healing);
    raid.drops.back().attracted = true;
    raid.magnetTimer = 10;
    LevelOne::Hurt(raid, 18);
    for (int i = 0; i < 30; ++i)
    {
        LevelOne::Update(raid, .01f, {}, false);
    }
    assert(raid.health == 82 && raid.drops.size() == 2);
    for (int i = 0; i < 4; ++i)
    {
        LevelOne::Update(raid, .1f, {1, 0}, false);
    }
    assert(raid.health == 100 && raid.drops.size() == 1);
}

void CheckArenaBossPatterns()
{
    Game::World world;
    Story::BeginBattle(world, 123);
    auto& raid = world.storyBattle;
    raid.elapsed = LevelOne::RaidBossWarningAt - .05f;
    raid.spawnTimer = 5;
    raid.shotTimer = 1;
    LevelOne::Update(raid, .1f, {}, false);
    assert(raid.bossState == 1);
    for (int i = 0; i < 31; ++i)
    {
        LevelOne::Update(raid, .1f, {}, false);
    }
    assert(raid.bossState == 2);
    const auto boss = std::find_if(
        raid.enemies.begin(),
        raid.enemies.end(),
        [](const LevelOne::Enemy& enemy)
        {
            return enemy.kind == LevelOne::Boss;
        }
    );
    assert(boss != raid.enemies.end() && boss->maxHealth >= 288);

    Game::World resumedWorld;
    Story::BeginBattle(resumedWorld, 456);
    auto& resumedRaid = resumedWorld.storyBattle;
    resumedRaid.elapsed = 30;
    LevelOne::Update(resumedRaid, .01f, {}, false);
    assert(resumedRaid.bossState == 2);
    assert(
        std::count_if(
            resumedRaid.enemies.begin(),
            resumedRaid.enemies.end(),
            [](const LevelOne::Enemy& enemy)
            {
                return enemy.kind == LevelOne::Boss;
            }
        ) == 1
    );

    LevelOne::Session arena;
    LevelOne::Enemy attacker;
    attacker.kind = LevelOne::Boss;
    attacker.attack = 1;
    assert(LevelOne::CurrentBossPattern(attacker, 3) == LevelOne::BossPattern::Shockwave);
    attacker.attack = 0;
    attacker.aim = {120, 0};
    arena.p = {120, LevelOne::BossSlamRadius + 1};
    LevelOne::ExecuteBossPattern(arena, attacker);
    assert(arena.health == LevelOne::MaxHealth(arena));
    arena.p = attacker.aim;
    LevelOne::ExecuteBossPattern(arena, attacker);
    assert(arena.health < LevelOne::MaxHealth(arena));

    for (int attack : {1, 3})
    {
        attacker.attack = attack;
        arena.projectiles.clear();
        const auto pattern = LevelOne::CurrentBossPattern(attacker);
        LevelOne::ExecuteBossPattern(arena, attacker);
        assert(arena.projectiles.size() == (attack == 1 ? 5u : 10u));
        for (size_t i = 0; i < arena.projectiles.size(); ++i)
        {
            const auto aim = LevelOne::BossProjectileDirection(attacker, pattern, (int)i);
            const auto& projectile = arena.projectiles[i];
            assert(LevelOne::Distance(aim, projectile.direction) < .0001);
            assert(projectile.remaining == LevelOne::BossProjectileRange(pattern));
        }
    }

    attacker.attack = 4;
    assert(LevelOne::CurrentBossPattern(attacker) == LevelOne::BossPattern::Sweep);
    assert(LevelOne::BossAreaHits(attacker, LevelOne::BossPattern::Sweep, {90, 0}));
    assert(!LevelOne::BossAreaHits(attacker, LevelOne::BossPattern::Sweep, {-90, 0}));
    assert(!LevelOne::BossAreaHits(attacker, LevelOne::BossPattern::Sweep, {0, 90}));
    assert(!LevelOne::BossAreaHits(attacker, LevelOne::BossPattern::Sweep, {LevelOne::BossSweepRadius + 1, 0}));

    attacker.attack = 6;
    assert(LevelOne::CurrentBossPattern(attacker) == LevelOne::BossPattern::Quake);
    assert(LevelOne::BossAreaHits(attacker, LevelOne::BossPattern::Quake, {0, 90}));
    assert(!LevelOne::BossAreaHits(attacker, LevelOne::BossPattern::Quake, {0, LevelOne::BossQuakeInnerRadius - 1}));
    assert(!LevelOne::BossAreaHits(attacker, LevelOne::BossPattern::Quake, {0, LevelOne::BossQuakeOuterRadius + 1}));
}

void CheckBossPhaseTwo()
{
    using namespace LevelOne;
    Session arena;
    arena.p = {200, 0};
    arena.shotTimer = 1;
    SpawnEnemy(arena, Boss, {});
    auto& boss = arena.enemies.front();
    boss.spawnTime = 0;
    boss.windup = .20f;
    boss.health = boss.maxHealth * .5f;

    Update(arena, .1f, {}, false);
    assert(!arena.phaseTwo && CurrentBossPattern(boss, arena.encounter, arena.phaseTwo) == BossPattern::Slam);
    Update(arena, .15f, {}, false);
    assert(!arena.phaseTwo && boss.windup <= 0);
    Update(arena, .01f, {}, false);
    assert(arena.phaseTwo && CurrentBossPattern(boss, arena.encounter, arena.phaseTwo) == BossPattern::TwinStrike);
    assert(boss.health == boss.maxHealth * .5f);

    boss.aim = {200, 0};
    assert(BossAreaHits(boss, BossPattern::TwinStrike, BossTwinCenter(boss, 0)));
    assert(BossAreaHits(boss, BossPattern::TwinStrike, BossTwinCenter(boss, 1)));
    assert(!BossAreaHits(boss, BossPattern::TwinStrike, {200, BossTwinRadius + 1}));

    boss.attack = 2;
    boss.p = {};
    assert(CurrentBossPattern(boss, 0, true) == BossPattern::Crossfire);
    assert(CurrentBossPattern(boss, 3, true) == BossPattern::Crossfire);
    assert(BossAreaHits(boss, BossPattern::Crossfire, {100, 0}));
    assert(BossAreaHits(boss, BossPattern::Crossfire, {0, -100}));
    assert(!BossAreaHits(boss, BossPattern::Crossfire, {100, 100}));
    assert(!BossAreaHits(boss, BossPattern::Crossfire, {BossCrossLength + 1, 0}));

    arena.bossState = 2;
    boss.windup = .8f;
    std::stringstream save;
    Write(save, arena, true);
    Session restored;
    assert(Read(save, restored, true));
    assert(restored.phaseTwo && restored.enemies.front().windup > 0);
    assert(
        CurrentBossPattern(restored.enemies.front(), restored.encounter, restored.phaseTwo) == BossPattern::Crossfire
    );
}

void CheckBossRanks()
{
    using namespace LevelOne;
    Enemy boss;
    boss.kind = Boss;
    boss.aim = {100, 0};
    float previousSlamDamage = 0;
    int previousProjectiles = 0;
    float previousRange = 0;
    for (int encounter : {1, 2, 3})
    {
        std::set<BossPattern> normal;
        std::set<BossPattern> enraged;
        for (int i = 0; i < 8; ++i)
        {
            boss.attack = i;
            normal.insert(CurrentBossPattern(boss, encounter));
            enraged.insert(CurrentBossPattern(boss, encounter, true));
        }
        assert(normal.size() == (encounter == 1 ? 6 : 7));
        assert(enraged.size() == (encounter == 3 ? 7 : 6));
        boss.attack = 0;
        Session arena;
        arena.encounter = encounter;
        arena.p = boss.aim;
        ExecuteBossPattern(arena, boss);
        const float damage = MaxHealth(arena) - arena.health;
        assert(damage > previousSlamDamage);
        previousSlamDamage = damage;

        const int count = BossProjectileCount(BossPattern::Shockwave, encounter);
        const float range = BossProjectileRange(BossPattern::Shockwave, encounter);
        assert(count > previousProjectiles && range > previousRange);
        previousProjectiles = count;
        previousRange = range;
    }

    const Point nearEdge(BossSweepRadius + 5, 0);
    assert(!BossAreaHits(boss, BossPattern::Sweep, nearEdge, 1));
    assert(BossAreaHits(boss, BossPattern::Sweep, nearEdge, 2));
    assert(BossAreaHits(boss, BossPattern::Sweep, nearEdge, 3));

    boss.health = boss.maxHealth * .60f;
    assert(!BossEnraged(boss, 1) && BossEnraged(boss, 2));
    assert(BossTuning(1).recovery > BossTuning(2).recovery);
    assert(BossTuning(2).recovery > BossTuning(3).recovery);
    assert(BossTuning(1).walkSpeed < BossTuning(2).walkSpeed);
    assert(BossTuning(2).walkSpeed < BossTuning(3).walkSpeed);
}

void CheckBossGroundImpact()
{
    using namespace LevelOne;
    Session arena;
    arena.encounter = 1;
    arena.p = {500, 0};
    Enemy boss;
    boss.kind = Boss;
    boss.p = {10, 12};
    boss.aim = {90, 40};

    for (const int attack : {0, 4, 6, 8, 10})
    {
        arena.phaseTwo = attack >= 8;
        boss.attack = attack;
        ExecuteBossPattern(arena, boss);
        const auto& impact = arena.bossGroundImpact;
        assert(impact.remaining == BossGroundImpactDuration);
        assert(boss.areaRecovery == BossAreaRecoveryDuration);
        assert(Distance(EnemyFacing(arena, boss), Direction(boss.p, boss.aim)) == 0);
        assert(impact.pattern == CurrentBossPattern(boss, arena.encounter, arena.phaseTwo));
        assert(Distance(impact.p, boss.p) == 0 && Distance(impact.aim, boss.aim) == 0);
        assert(arena.health == MaxHealth(arena));
        Update(arena, BossGroundImpactDuration + .01f, {}, false);
        assert(arena.bossGroundImpact.remaining == 0);
    }

    for (const int attack : {1, 3})
    {
        boss.attack = attack;
        boss.areaRecovery = 0.f;
        arena.projectiles.clear();
        ExecuteBossPattern(arena, boss);
        assert(!arena.projectiles.empty() && arena.bossGroundImpact.remaining == 0);
        assert(boss.areaRecovery == 0.f);
    }
}

void CheckBossChain()
{
    using namespace LevelOne;
    Game::World world;
    Story::BeginBattle(world, 123);
    auto& arena = world.storyBattle;
    arena.p = {48, 0};
    arena.weapon = 4;
    const auto map = arena.blocked;
    const auto generation = arena.generation;
    Enemy defeated;
    defeated.kind = Boss;
    assert(ActiveStoryBoss(arena) == 0 && !StoryBossCleared(arena));

    for (int encounter : {1, 2})
    {
        assert(arena.encounter == encounter);
        Kill(arena, defeated);
        arena.enemies.clear();
        CollectDrops(arena, 0, true);
        assert(HasNextBoss(arena) && arena.bossTimer == NextBossDelay);
        assert(Story::ClaimBossClearSilver(world) == 0 && arena.active);
        assert(StoryBossCleared(arena) && ActiveStoryBoss(arena) == 0);
        const auto before = arena.p;
        const float stamina = arena.stamina;
        Update(arena, .1f, {1, 0}, true);
        assert(arena.p.x > before.x && arena.p.y == before.y && arena.stamina < stamina);
        assert(arena.phase == Cleared && arena.projectiles.empty() && arena.bossTimer == NextBossDelay);
        assert(!Story::AdvanceBossChain(world, 1));
        assert(arena.encounter == encounter);
        const int weapon = arena.weapon;
        const auto position = arena.p;
        assert(Story::AdvanceBossChain(world, NextBossDelay));
        assert(arena.encounter == encounter + 1 && arena.phase == Fighting);
        assert(arena.bossState == 2 && arena.enemies.size() == 1 && arena.enemies.front().kind == Boss);
        if (arena.encounter == 2)
        {
            assert(CurrentBossPattern(arena.enemies.front(), arena.encounter) == BossPattern::TwinStrike);
            assert(arena.enemies.front().maxHealth >= 1150.f);
        }
        assert(ActiveStoryBoss(arena) == encounter + 1 && !StoryBossCleared(arena));
        assert(arena.blocked == map && arena.generation == generation && Distance(arena.p, position) == 0);
        assert(arena.weapon == weapon);
        assert(world.story.stage == Story::Prologue);
    }
    assert(arena.judgementSeen);
    Kill(arena, defeated);
    assert(arena.phase == Cleared && !HasNextBoss(arena) && !Story::AdvanceBossChain(world, NextBossDelay));
    assert(StoryBossCleared(arena) && ActiveStoryBoss(arena) == 0);
    assert(ReturningToVillage(arena) && arena.bossTimer == 0.f);
    const int previousSilver = world.society.gold;
    assert(Story::ClaimBossClearSilver(world) == Story::BossClearSilverReward);
    assert(!ReturningToVillage(arena));
    assert(Story::ClaimBossClearSilver(world) == 0);
    assert(world.society.gold == previousSilver + Story::BossClearSilverReward);
}

void CheckShootingMotion()
{
    LevelOne::Session arena;
    CharacterMotion motion;
    assert(std::string(motion.Clip()) == "Idle");
    LevelOne::Shoot(arena, {}, {10, 0}, true, 10, 100, 100);
    assert(arena.playerShotAnimation == 0);
    LevelOne::Shoot(arena, {}, {0, 10}, false, 10, 100, 100);
    assert(arena.playerShotAnimation == LevelOne::ShotAnimationDuration);
    assert(arena.playerShotAim.x == 0 && arena.playerShotAim.y == 1);
    assert(std::string(motion.Clip(arena.playerShotAnimation > 0)) == "Attack");
    motion.Update(1, 0, 2, 0);
    assert(std::string(motion.Clip(true)) == "Walk");
    motion.Update(1, 0, 3, 0, true);
    assert(std::string(motion.Clip(true)) == "Run");
    assert(motion.ClipPhase() > 0);
}

void CheckSprintRecovery()
{
    Game::World world;
    CharacterMotion motion;
    WorldPlayerActor player(world, motion, {});
    player.movement = {1, 0};
    player.sprinting = true;

    auto& stamina = world.player.stamina;
    stamina = 3.f;
    player.AdvanceMovement(.1f);
    assert(motion.sprinting && stamina < 2.f);
    for (int frame = 0; frame < 12; ++frame)
    {
        player.AdvanceMovement(.1f);
        assert(motion.moving && !motion.sprinting);
    }
    assert(stamina > 2.f);
    stamina = 20.f;
    player.AdvanceMovement(.1f);
    assert(motion.sprinting);

    LevelOne::Session arena;
    arena.stamina = 3.f;
    LevelOne::MovePlayer(arena, .1f, {1, 0}, true);
    assert(arena.playerSprinting && arena.stamina < 2.f);
    for (int frame = 0; frame < 12; ++frame)
    {
        LevelOne::MovePlayer(arena, .1f, {1, 0}, true);
        assert(!arena.playerSprinting);
    }
    assert(arena.stamina > 2.f);
    arena.stamina = 20.f;
    LevelOne::MovePlayer(arena, .1f, {1, 0}, true);
    assert(arena.playerSprinting);
}

void CheckPilgrimTraining()
{
    using namespace Game;
    World world;
    auto related = GetSite(-1, 0);
    assert(related.kind == Wounded && related.ability == Matter);
    auto unrelated = related;
    unrelated.key = {5, 5};
    unrelated.ability = Body;
    auto nextPilgrim = unrelated;
    nextPilgrim.key = {6, 5};
    assert(TrainWithPilgrim(world, related) == 0);
    world.states[related.key].stage = 1;
    world.states[unrelated.key].stage = 1;
    world.states[nextPilgrim.key].stage = 1;
    assert(TrainWithPilgrim(world, related) == 5);
    assert(PilgrimDeparted(world, related) && !Story::SiteAvailable(world, related));
    assert(TrainWithPilgrim(world, related) == 0);
    world.story.stage = Story::Church;
    assert(Story::SiteAvailable(world, related) && Story::CanInvestigate(world, related));
    Story::Investigate(world, related);
    assert(!Story::SiteAvailable(world, related));

    assert(TrainWithPilgrim(world, unrelated) == 1);
    assert(TrainWithPilgrim(world, unrelated) == 0);
    assert(TrainWithPilgrim(world, nextPilgrim) == 1);
    assert(world.player.training[Matter] == 5 && world.player.training[Body] == 2);
    assert(world.player.bread == 0 && world.player.stamina == 25.f);
    assert(TrainWithPilgrim(world, related) == 0);

    world.player.training[Body] = MaxProficiency - 1;
    world.player.bread = 2;
    world.player.stamina = 100.f;
    nextPilgrim.key = {7, 5};
    world.states[nextPilgrim.key].stage = 1;
    assert(TrainWithPilgrim(world, nextPilgrim) == 1);
    assert(TrainWithPilgrim(world, nextPilgrim) == 0);
    assert(world.player.bread == 1 && world.player.stamina == 75.f);
    assert(LearnedStrikeBonus(world.player.training[Body]) > LearnedStrikeBonus(1));
    assert(LearnedHealing(Life, 100) > LearnedHealing(Life, 1));
    assert(LearnedKindlingCost(50) < LearnedKindlingCost(5));
}

void CheckBreadHealing()
{
    Game::World world;
    auto& player = world.player;
    player.bread = 2;
    assert(Game::EatBread(player, player.health, 100.f) == 0.f && player.bread == 2);
    player.health = 90.f;
    assert(Game::EatBread(player, player.health, 100.f) == 10.f);
    assert(player.health == 100.f && player.bread == 1);

    auto& arena = world.storyBattle;
    arena.level = 2;
    arena.health = 0.f;
    assert(Game::EatBread(player, arena.health, LevelOne::MaxHealth(arena)) == 0.f && player.bread == 1);
    arena.health = 70.f;
    assert(Game::EatBread(player, arena.health, LevelOne::MaxHealth(arena)) == 30.f);
    assert(arena.health == 100.f && player.health == 100.f && player.bread == 0);
    assert(Game::EatBread(player, arena.health, LevelOne::MaxHealth(arena)) == 0.f);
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
    CheckLocationQuestTargets();
    CheckSuccessionAndStory();
    CheckRaidHealing();
    CheckArenaBossPatterns();
    CheckBossPhaseTwo();
    CheckBossRanks();
    CheckBossGroundImpact();
    CheckBossChain();
    CheckShootingMotion();
    CheckSprintRecovery();
    CheckPilgrimTraining();
    CheckBreadHealing();
    CheckEndings();
}
