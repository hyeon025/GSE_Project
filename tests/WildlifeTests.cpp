#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <sstream>
#include <iostream>
#include "../SimpleGame/Wildlife.h"
#include "../SimpleGame/MonitorSnapshot.h"

static void TestNpcCombat()
{
    Game::World w;
    w.player.p={2000,0};
    w.wildlifeInitialized=true;
    w.wildlife.resize(2);
    auto& wolf=w.wildlife[0];
    auto& goat=w.wildlife[1];
    goat.species=4;
    w.npcs.resize(3);
    for(int i=0;i<3;++i)w.npcs[i].id=i+1;
    auto& dead=w.npcs[0];
    dead.life.alive=false;
    dead.p={5,0};
    auto& child=w.npcs[1];
    w.story.childId=child.id;
    child.p={10,0};
    auto& resident=w.npcs[2];
    resident.p={60,0};
    resident.life.health=10;

    Wildlife::Update(w,.1,false);
    assert(wolf.chasing && wolf.actor.life.target==resident.id && wolf.actor.p.x>0);
    assert(!goat.chasing);

    const auto house=Game::HousePosition(0,0);
    const Game::Vec corner={house.x+Game::BuildingHalfWidth,house.y+Game::BuildingHalfDepth};
    wolf.actor.p=wolf.actor.home={corner.x-12,corner.y+4};
    resident.p={corner.x+4,corner.y-12};
    assert(Game::Walkable(wolf.actor.p) && Game::Walkable(resident.p));
    assert(!Society::ClearSegment(wolf.actor.p,resident.p));
    Wildlife::Update(w,.1,false);
    assert(resident.life.health==10);

    wolf.actor.home={0,0};
    wolf.actor.p={40,0};
    resident.p={60,0};
    const int gold=w.society.gold;
    Wildlife::Update(w,.1,false);
    assert(resident.life.health==5 && resident.life.alive && w.player.health==100);
    Wildlife::Update(w,.1,false);
    assert(resident.life.health==5);
    Wildlife::Update(w,1.8,false);
    assert(!resident.life.alive && w.society.deaths==1 && w.society.gold==gold);
    assert(w.society.events.back().actor==Society::WildlifeKiller);
    std::stringstream saved;
    Society::Write(saved,w.society);
    Society::State restored;
    assert(Society::Read(saved,restored,(int)w.npcs.size()));
    assert(restored.rumors.back().actor==Society::WildlifeKiller);
}

static void TestResidentKnockbackAndRetreat()
{
    Game::World world;
    world.time = 60;
    world.player.p = {2000, 0};
    world.wildlifeInitialized = true;
    world.npcs.resize(1);
    auto& resident = world.npcs.front();
    resident.id = 1;
    resident.life.initialized = true;
    resident.p = resident.home = {60, 0};
    world.wildlife.resize(1);
    auto& wolf = world.wildlife.front();
    wolf.actor.id = 1;
    wolf.actor.p = wolf.actor.home = {40, 0};

    Wildlife::Update(world, .1, false);
    assert(resident.life.health == 95 && wolf.actor.life.target == resident.id);
    const auto hitPosition = resident.p;
    for (int step = 0; step < 3; ++step)
    {
        const auto before = resident.p;
        Society::TickNpc(world, resident, .1, false);
        assert(resident.p.x > before.x && NpcNavigation::Clear(before, resident.p));
    }
    assert(resident.p.x - hitPosition.x > 20);
    const auto afterKnockback = resident.p;
    for (int step = 0; step < 10; ++step)
    {
        const auto before = resident.p;
        Society::TickNpc(world, resident, .1, false);
        assert(Game::Walkable(resident.p) && NpcNavigation::Clear(before, resident.p));
    }
    assert(resident.p.x > afterKnockback.x + 30);
    Wildlife::Update(world, .1, false);
    assert(wolf.chasing && wolf.actor.life.target == resident.id);

    auto blocked = world;
    auto& blockedResident = blocked.npcs.front();
    auto& blockedWolf = blocked.wildlife.front();
    const auto market = Game::VillageBuilding(0, 2);
    blockedResident.p = {market.x - 28, market.y};
    blockedWolf.actor.p = blockedWolf.actor.home = {market.x - 47, market.y};
    blockedWolf.cooldown = 0;
    assert(NpcNavigation::Clear(blockedWolf.actor.p, blockedResident.p));
    Wildlife::Update(blocked, .1, false);
    assert(blockedResident.life.health == 90);
    const auto beforeWall = blockedResident.p;
    Society::TickNpc(blocked, blockedResident, .1, false);
    assert(blockedResident.p.x <= market.x - 25);
    assert(Game::Walkable(blockedResident.p) && NpcNavigation::Clear(beforeWall, blockedResident.p));
    for (int step = 0; step < 10; ++step)
    {
        const auto before = blockedResident.p;
        Society::TickNpc(blocked, blockedResident, .1, false);
        assert(Game::Walkable(blockedResident.p) && NpcNavigation::Clear(before, blockedResident.p));
    }
    assert(std::abs(blockedResident.p.y - beforeWall.y) > 20);
}

static void TestCloseTargetAcrossCorner()
{
    Game::World world;
    world.player.p = {2000, 0};
    world.wildlifeInitialized = true;
    const auto house = Game::HousePosition(0, 0);
    const Game::Vec corner(house.x + Game::BuildingHalfWidth, house.y + Game::BuildingHalfDepth);
    world.npcs.resize(1);
    auto& resident = world.npcs.front();
    resident.id = 1;
    resident.p = {corner.x + 3, corner.y - 4};
    world.wildlife.resize(1);
    auto& wolf = world.wildlife.front();
    wolf.actor.id = 1;
    const Game::Vec start(corner.x - 4, corner.y + 3);
    wolf.actor.home = wolf.actor.p = start;
    assert(Game::Distance(start, resident.p) < 12 && !NpcNavigation::Clear(start, resident.p));
    Wildlife::Update(world, .1, false);
    assert(wolf.chasing && wolf.moving && resident.life.health == 100);
    assert(NpcNavigation::Clear(start, wolf.actor.p));
}

static void TestPredatorPursuitSpeed()
{
    double previousSpeed = 91.2;
    for (int species = 0; species < 3; ++species)
    {
        Game::World world;
        world.wildlifeInitialized = true;
        world.player.p = {100, 0};
        world.wildlife.resize(1);
        auto& predator = world.wildlife.front();
        predator.species = species;
        predator.actor.id = 1;
        Wildlife::Update(world, .1, true);
        const double speed = predator.actor.p.x / .1;
        assert(predator.chasing && predator.moving && speed > 0 && speed < previousSpeed);
        previousSpeed = speed;
    }
}

int main()
{
    TestNpcCombat();
    TestResidentKnockbackAndRetreat();
    TestCloseTargetAcrossCorner();
    TestPredatorPursuitSpeed();
    Game::World w;w.levelOne.active=false;Society::Initialize(w);Wildlife::Initialize(w);
    assert(w.npcs.size()==168 && w.wildlife.size()==63);
    std::array<std::array<int, 6>, Society::VillageCount> population{};
    std::set<int> animalIds;
    for (const auto& animal : w.wildlife)
    {
        assert(Game::Walkable(animal.actor.p));
        assert(animalIds.insert(animal.actor.id).second);
        ++population[Society::NearestVillage(animal.actor.home)][animal.species];
        if (animal.species >= 3) continue;
        for (const auto& other : w.wildlife)
        {
            if (other.species < 3 && other.actor.id < animal.actor.id)
            {
                assert(Game::Distance(animal.actor.home, other.actor.home) >= 90);
            }
        }
    }
    const std::array<int, 6> expectedPopulation = {{2, 2, 2, 1, 1, 1}};
    for (const auto& village : population) assert(village == expectedPopulation);
    Wildlife::Initialize(w);
    assert(w.wildlife.size() == 63);
    for(const auto& n:w.npcs)assert(Game::Walkable(n.home));
    auto& wolf=w.wildlife[0];wolf.actor.p=wolf.actor.home={0,0};
    w.player.p={60,0};
    Wildlife::Update(w,.1,true);
    assert(wolf.chasing && wolf.actor.p.x>0);
    Game::Vec toward(w.player.p.x-wolf.actor.p.x,w.player.p.y-wolf.actor.p.y);
    double d=std::hypot(toward.x,toward.y);
    assert(std::sin(wolf.yaw)*toward.x/d-std::cos(wolf.yaw)*toward.y/d>.9999);
    for(Game::Vec dir: {Game::Vec(1,0),Game::Vec(-1,0),Game::Vec(0,1),Game::Vec(0,-1),Game::Vec(1,1)})
    {
        double len=std::hypot(dir.x,dir.y);float yaw=Wildlife::Yaw(dir);
        assert(std::sin(yaw)*dir.x/len-std::cos(yaw)*dir.y/len>.9999);
    }
    auto& goat=w.wildlife[4];goat.actor.p=goat.actor.home={0,0};
    Wildlife::Update(w,.1,true);
    assert(!goat.chasing && goat.actor.p.x<0);
    wolf.actor.p={58,0};wolf.cooldown=0;w.wildlifePlayerCooldown=0;
    float hp=w.player.health;Wildlife::Update(w,.1,true);assert(w.player.health<hp);
    w.wildlifePlayerCooldown=0;assert(Wildlife::Attack(w));assert(!Wildlife::Attack(w));
    for(int hits=0;hits<20 && wolf.health>0;++hits)
    {w.wildlifePlayerCooldown=0;Wildlife::Attack(w);}
    assert(wolf.health==0 && wolf.respawn>0);
    w.player.p={2000,0};Wildlife::Update(w,46,false);assert(wolf.health==wolf.maxHealth);
    assert(Monitoring::Snapshot(w,1,1,1,false).find("\"wildlifeEntities\":63")!=std::string::npos);
    // Old dense worlds keep their identities and migrate once, without adding residents.
    auto oldCount=w.npcs.size();w.society.layoutVersion=1;w.society.seeded.fill(50);
    Society::Initialize(w);assert(w.npcs.size()==oldCount && w.society.layoutVersion==Society::VillageLayoutVersion);
    auto& resident=w.npcs.front();
    w.society.layoutVersion=2;
    resident.home={-560,-598};
    resident.p=Game::HousePosition(0,resident.life.houseLot);
    Society::Initialize(w);
    assert(Game::Distance(resident.home,Game::HouseEntrance(0,resident.life.houseLot))==0);
    assert(Game::Distance(resident.p,resident.home)==0);
    assert(Game::VillageAt({900,0})==1 && Game::VillageAt({800,0})==0);
    std::stringstream state;Society::Write(state,w.society);Society::State restored;
    assert(Society::Read(state,restored,(int)w.npcs.size()));
    std::cout<<"Wildlife/density tests passed: 168 residents, 63 animals, spawn spacing, pursuit speed, damage, respawn, old density save\n";
}
