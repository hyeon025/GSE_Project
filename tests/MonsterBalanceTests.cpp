#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include "../SimpleGame/WorldCombat.h"

namespace
{
    bool Near(float a,float b) { return std::abs(a-b)<.001f; }

    int KillAnimal(int level,int weapon,int species)
    {
        Game::World world;
        world.levelOne.level=level;world.levelOne.weapon=weapon;
        world.wildlifeInitialized=true;
        Game::Animal animal;animal.species=species;animal.actor.id=1;
        animal.actor.p=animal.actor.home={40,0};world.wildlife.push_back(animal);
        int hits=0;
        do
        {
            world.worldShotTimer=0;
            assert(WorldCombat::Fire(world,true));
            for(int i=0;i<30 && !world.worldShots.empty();++i)WorldCombat::Update(world,.01f,false);
            assert(world.worldShots.empty());
            assert(world.wildlife[0].hitFlash==Society::HitFlashDuration);
            ++hits;
            assert(hits<50);
        }while(world.wildlife[0].health>0);
        return hits;
    }

    void CheckGrowthAndRespawn()
    {
        const int expectedCurrent[]={8,10,16,4,3,2};
        for(int species=0;species<6;++species)
        {
            assert(KillAnimal(1,0,species)>=2);
            const int hits=KillAnimal(17,20,species);
            assert(hits==expectedCurrent[species]);
            assert(KillAnimal(30,20,species)>=2);
            std::cout<<"species="<<species<<" current_saved_build_hits="<<hits<<'\n';
        }
        LevelOne::Session low,upgraded;
        low.level=upgraded.level=17;low.weapon=10;upgraded.weapon=20;
        assert(LevelOne::Damage(upgraded)/LevelOne::Damage(low)>
               LevelOne::EnemyStrength(upgraded)/LevelOne::EnemyStrength(low));
        const float strength=LevelOne::EnemyStrength(upgraded);
        upgraded.allies=8;upgraded.phaseTwo=true;upgraded.encounter=3;upgraded.dominantTrait=3;
        assert(LevelOne::EnemyStrength(upgraded)==strength);

        Game::World world;world.wildlifeInitialized=true;world.levelOne.level=17;world.levelOne.weapon=20;
        Game::Animal animal;animal.actor.id=1;animal.actor.p=animal.actor.home={0,0};
        Wildlife::InitializeStats(animal,world.levelOne);
        const float maximum=animal.maxHealth;
        animal.health*=.5f;world.wildlife.push_back(animal);
        world.levelOne.level=30;world.levelOne.weapon=10;world.player.p={2000,0};
        Wildlife::Update(world,.01,false);
        assert(world.wildlife[0].maxHealth==maximum && Near(Wildlife::HealthRatio(world.wildlife[0]),.5f));
        world.wildlife[0].health=0;world.wildlife[0].respawn=.01;
        Wildlife::Update(world,.02,false);
        const float respawnMaximum=Wildlife::MaxHealth(world.levelOne,0);
        assert(world.wildlife[0].health==respawnMaximum && world.wildlife[0].maxHealth==respawnMaximum);
        assert(Wildlife::HealthRatio(world.wildlife[0])==1);
        Game::Animal dead;dead.health=0;
        Wildlife::InitializeStats(dead,world.levelOne);
        assert(dead.health==0); // Stat initialization is not a resurrection.
        for(int species=0;species<3;++species)
        {
            Game::World encounter;encounter.wildlifeInitialized=true;
            Game::Animal danger;danger.species=species;danger.actor.id=1;
            danger.actor.p=danger.actor.home={20,0};encounter.wildlife.push_back(danger);
            Wildlife::Update(encounter,.01,true);
            const float expected[]={8,12,18};
            assert(encounter.player.health==100-expected[species]);
        }
    }

    void CheckWildlifeBlockedAtMarket()
    {
        const Game::Vec market = Game::VillageBuilding(0, 2);
        const Game::Vec start(market.x - 33, market.y);
        const Game::Vec player(market.x + 33, market.y + 5);
        assert(Game::Walkable(start) && Game::Walkable(player));
        assert(!NpcNavigation::Clear(start, player));

        Game::World world;
        world.wildlifeInitialized = true;
        world.player.p = player;
        Game::Animal wolf;
        wolf.actor.id = 1;
        wolf.actor.p = wolf.actor.home = wolf.destination = start;
        wolf.yaw = .38f;
        world.wildlife.push_back(wolf);

        auto blocked = world;
        blocked.society.navigationBudget = 0;
        Wildlife::Update(blocked, .1, true);
        assert(blocked.wildlife.front().chasing && !blocked.wildlife.front().moving);
        assert(Near(blocked.wildlife.front().yaw, wolf.yaw));
        for (int step = 0; step < 18; ++step)
        {
            Wildlife::Update(blocked, .1, true);
        }
        assert(!blocked.wildlife.front().chasing);
        assert(Game::Distance(blocked.wildlife.front().actor.p, start) > 1);
        assert(blocked.player.health == 100.f);

        // With a search available, a wolf faces the route around the stall.
        Wildlife::Update(world, .1, true);
        const auto& moving = world.wildlife.front();
        assert(moving.chasing && moving.moving);
        const Game::Vec travel(moving.actor.p.x - start.x, moving.actor.p.y - start.y);
        assert(Near(moving.yaw, Wildlife::Yaw(travel)));
        assert(NpcNavigation::Clear(start, moving.actor.p));
    }

    void CheckFieldGrowth()
    {
        for(int level:{1,17,30})for(int kind=LevelOne::Raider;kind<=LevelOne::Boss;++kind)
        {
            LevelOne::Session session;session.level=level;session.weapon=level==1?0:20;
            LevelOne::SpawnEnemy(session,kind,{60,0});
            const auto& enemy=session.enemies[0];
            assert(enemy.health==enemy.maxHealth && enemy.health>LevelOne::Damage(session));
            assert(enemy.maxHealth<=10000);
            const float maximum=enemy.maxHealth;
            session.level=30;session.weapon=20;
            assert(enemy.maxHealth==maximum); // Spawned actors retain their encounter snapshot.
        }
        LevelOne::Session special;
        LevelOne::Enemy boss;boss.kind=LevelOne::Boss;boss.maxHealth=9500;boss.health=4750;
        special.enemies.push_back(boss);
        special.level=30;special.weapon=20;
        LevelOne::RebalanceLegacyEnemies(special);
        assert(special.enemies[0].maxHealth==9500 && special.enemies[0].health==4750);
        special.enemies[0].maxHealth=10;special.enemies[0].health=0;
        LevelOne::RebalanceLegacyEnemies(special);
        assert(special.enemies[0].health==0);
    }

    void CheckSaveMigration()
    {
        Game::World old;
        old.player.training[Game::Matter] = 1;
        LevelOne::Start(old.levelOne,123);
        old.levelOne.level=17;old.levelOne.weapon=20;
        old.levelOne.enemies.resize(1);
        old.levelOne.enemies[0].maxHealth=40;old.levelOne.enemies[0].health=10;
        LevelOne::Start(old.storyBattle,321);
        old.storyBattle.active=false;old.storyBattle.encounter=1;
        old.storyBattle.level=9;old.storyBattle.weapon=12;
        old.storyBattle.enemies.resize(1);
        old.storyBattle.enemies[0].maxHealth=31;old.storyBattle.enemies[0].health=15.5;
        assert(Game::Save(old,L"x64/balance/legacy-source.txt"));
        std::ifstream input("x64/balance/legacy-source.txt");
        std::string text((std::istreambuf_iterator<char>(input)),{});
        assert(text.find("GSE_WORLD 16\n")==0);
        const auto equipment = text.find("\nEQUIPMENT ");
        assert(equipment != std::string::npos);
        text.erase(equipment + 1);
        auto legacy12 = text;
        legacy12.replace(0, legacy12.find('\n'), "GSE_WORLD 12");
        const auto inventory = legacy12.find("INVENTORY 1");
        assert(inventory != std::string::npos);
        legacy12.replace(inventory, legacy12.find('\n', inventory) - inventory, "INVENTORY 1 1 2 5 7 0 0 0 0 0 0 0 0");
        { std::ofstream output("x64/balance/legacy12.txt"); output << legacy12 << "EQUIPMENT 1 1 0 1 0 5 7\n"; }
        Game::World previous;
        bool damaged = false;
        assert(Game::Load(previous, damaged, L"x64/balance/legacy12.txt") && !damaged);
        assert(Game::EquippedItem(previous.player, Game::EquipmentSlot::Armor) == 7);
        assert(Game::EquippedItem(previous.player, Game::EquipmentSlot::Weapon) == 5);
        assert(previous.player.inventory[2] == 0 && previous.player.inventory[3] == 0);

        text.replace(0, text.find('\n'), "GSE_WORLD 11");
        { std::ofstream output("x64/balance/legacy11.txt"); output << text; }
        assert(Game::Load(previous, damaged, L"x64/balance/legacy11.txt") && !damaged);
        assert(previous.player.inventory == Game::InventoryLayout(old.player));
        assert(Game::EquippedItem(previous.player, Game::EquipmentSlot::Armor) == 0);
        assert(Game::EquippedItem(previous.player, Game::EquipmentSlot::Weapon) == 0);

        text.replace(0,text.find('\n'),"GSE_WORLD 9");
        {std::ofstream output("x64/balance/legacy9.txt");output<<text;}
        Game::World migrated;
        assert(Game::Load(migrated,damaged,L"x64/balance/legacy9.txt") && !damaged);
        assert(migrated.player.training[Game::Matter] == Game::RelatedTrainingGain);
        assert(migrated.levelOne.enemies[0].maxHealth>40);
        assert(Near(migrated.levelOne.enemies[0].health/migrated.levelOne.enemies[0].maxHealth,.25f));
        assert(migrated.storyBattle.enemies[0].maxHealth>31);
        assert(Near(migrated.storyBattle.enemies[0].health/migrated.storyBattle.enemies[0].maxHealth,.5f));
        const float health=migrated.levelOne.enemies[0].health;
        const float maximum=migrated.levelOne.enemies[0].maxHealth;
        // Upgrading during an encounter must not refill or rescale surviving saved monsters.
        migrated.levelOne.level=30;
        migrated.player.training[Game::Life] = 43;
        for(int reload=0;reload<3;++reload)
        {
            assert(Game::Save(migrated,L"x64/balance/current14.txt"));
            assert(Game::Load(migrated,damaged,L"x64/balance/current14.txt") && !damaged);
            assert(migrated.player.training[Game::Matter] == Game::RelatedTrainingGain &&
                   migrated.player.training[Game::Life] == 43);
            assert(migrated.levelOne.enemies[0].health==health && migrated.levelOne.enemies[0].maxHealth==maximum);
        }
    }

    void CheckRebirthAbility()
    {
        Game::World world;
        assert(world.player.ability == Game::Fate);
        const std::array<int, Game::AbilityCount> training = {{5, 10, 20, 30, 40, 50}};
        world.player.training = training;
        // The sentinel verifies assignment without requiring the roll to differ from a valid ability.
        world.player.ability = Game::AbilityCount;
        Game::Die(world);

        const auto rolled = world.player.ability;
        assert(rolled >= Game::Body && rolled < Game::AbilityCount);
        assert(world.player.training == training);
        assert(world.story.deaths.size() == 1 && world.npcs.size() == 1);
        assert(world.story.deaths.front().successorId == world.npcs.front().id);

        const std::wstring path = L"x64/balance/rebirth13.txt";
        assert(Game::Save(world, path));
        Game::World loaded;
        bool damaged = false;
        assert(Game::Load(loaded, damaged, path) && !damaged);
        assert(loaded.player.ability == rolled && loaded.player.training == training);
    }

    void CheckEquipment()
    {
        using Game::EquipmentSlot;
        using Finish = Art::ArmorFinish;
        for (int item : {7, 9, 13, 16}) assert(Game::EquipmentOffer(item)->finish == Finish::Leather);
        for (int item : {8, 10}) assert(Game::EquipmentOffer(item)->finish == Finish::Iron);
        for (int item : {11, 14, 17, 19}) assert(Game::EquipmentOffer(item)->finish == Finish::Steel);
        for (int item : {12, 15}) assert(Game::EquipmentOffer(item)->finish == Finish::Cloth);
        Game::World world;
        Society::Initialize(world);
        world.player.p = Game::VillageCenter(0);
        const auto merchant = std::find_if(world.npcs.begin(), world.npcs.end(), [](const Game::Npc& npc)
        {
            return npc.life.job == Society::Merchant && npc.life.village == 0;
        });
        assert(merchant != world.npcs.end());
        merchant->p = world.player.p;
        const int merchantSilver = merchant->life.gold;
        const auto stock = Society::MerchantEquipment(*merchant);
        auto sorted = stock;
        std::sort(sorted.begin(), sorted.end());
        assert(std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end());
        for (int item : stock) assert(Society::MerchantEquipmentPrice(item) < Game::EquipmentOffer(item)->price);
        auto otherMerchant = *merchant;
        ++otherMerchant.id;
        assert(stock != Society::MerchantEquipment(otherMerchant));
        world.society.gold = 200;
        const int discounted = stock.front();
        const int paid = Society::MerchantEquipmentPrice(discounted);
        assert(Society::PlayerBuyEquipment(world, *merchant, discounted));
        assert(!Society::PlayerBuyEquipment(world, *merchant, discounted));
        assert(world.society.gold == 200 - paid && merchant->life.gold == merchantSilver + paid);
        int unlisted = Game::FirstEquipmentItem;
        while (std::find(stock.begin(), stock.end(), unlisted) != stock.end()) ++unlisted;
        assert(!Society::PlayerBuyEquipment(world, *merchant, unlisted));
        assert(!Society::PlayerBuyMarketEquipment(world, 0, unlisted));
        world.player.p = Game::VillageShopEntrance(0);
        assert(Game::Walkable(world.player.p));
        const int gear[] = {5, 9, 7, 12, 15};
        const auto bagIndex = [](const Game::Player& player, int item)
        {
            return (int)(std::find(player.inventory.begin(), player.inventory.end(), item) - player.inventory.begin());
        };
        int spent = paid;
        for (int i = 0; i < Game::EquipmentSlotCount; ++i)
        {
            const int item = gear[i];
            if (!Game::OwnsEquipment(world.player, item))
            {
                assert(Society::PlayerBuyMarketEquipment(world, 0, item));
                spent += Game::EquipmentOffer(item)->price;
            }
            assert(!Game::MoveBagEquipment(world, bagIndex(world.player, item), (EquipmentSlot)((i + 1) % 5)));
            assert(Game::MoveBagEquipment(world, bagIndex(world.player, item), (EquipmentSlot)i));
            assert(bagIndex(world.player, item) == Game::InventoryCapacity);
        }
        assert(world.society.gold == 200 - spent);
        assert(Near(Game::EquipmentDamageMultiplier(world.player), 1.12f));
        assert(Near(Game::EquipmentDamageTakenMultiplier(world.player), .85f));
        if (!Game::OwnsEquipment(world.player, 6))
        {
            assert(Society::PlayerBuyMarketEquipment(world, 0, 6));
            spent += Game::EquipmentOffer(6)->price;
        }
        assert(Game::MoveBagEquipment(world, bagIndex(world.player, 6), EquipmentSlot::Weapon));
        assert(Near(Game::EquipmentDamageMultiplier(world.player), 1.25f));
        assert(Game::MoveEquippedToBag(world, EquipmentSlot::Weapon, bagIndex(world.player, 5)));
        assert(Near(Game::EquipmentDamageMultiplier(world.player), 1.12f));

        LevelOne::Session battle;
        battle.equipmentDamageMultiplier = Game::EquipmentDamageMultiplier(world.player);
        battle.equipmentDamageTakenMultiplier = Game::EquipmentDamageTakenMultiplier(world.player);
        assert(Near(LevelOne::Damage(battle), 12.f * 1.12f));
        LevelOne::Hurt(battle, 20.f);
        assert(Near(battle.health, 83.f));
        battle.invulnerable = 0;
        LevelOne::Hurt(battle, 100.f, false);
        assert(battle.phase == LevelOne::Defeated);

        world.player.p = Game::VillageCenter(0);
        world.wildlifeInitialized = true;
        Game::Animal animal;
        animal.actor.id = 1;
        animal.actor.p = animal.actor.home = {20, 0};
        world.wildlife.push_back(animal);
        assert(WorldCombat::Fire(world, true));
        assert(Near(world.worldShots.back().damage, 12.f * 1.12f));
        Wildlife::Update(world, .01, true);
        assert(Near(world.player.health, 100.f - 8.f * .85f));

        assert(Game::Save(world, L"x64/balance/equipment14.txt"));
        Game::World loaded;
        bool damaged = false;
        assert(Game::Load(loaded, damaged, L"x64/balance/equipment14.txt") && !damaged);
        assert(loaded.player.inventory == world.player.inventory && loaded.society.gold == 200 - spent);
        assert(loaded.player.equipped == world.player.equipped);
        assert(Game::MoveEquippedToBag(loaded, EquipmentSlot::Armor, bagIndex(loaded.player, 0)));
        assert(Game::EquippedItem(loaded.player, EquipmentSlot::Armor) == 0);
        assert(Game::OwnsEquipment(loaded.player, 7));
        assert(!Society::PlayerSellMarketEquipment(loaded, 0, 7));
        loaded.player.p = Game::VillageShopEntrance(0);
        assert(!Society::PlayerSellMarketEquipment(loaded, 0, 5));
        assert(Society::PlayerSellMarketEquipment(loaded, 0, 7));
        assert(loaded.society.gold == 200 - spent + Society::MarketEquipmentSalePrice(7));
        assert(!Game::OwnsEquipment(loaded.player, 7));
        assert(!Society::PlayerSellMarketEquipment(loaded, 0, 7));
    }

    void CheckPotions()
    {
        using namespace Game;
        static_assert(InventoryCapacity == 12 && LastEquipmentItem == 19 &&
                      PotionItem == 20 && InventoryItemCount == PotionItem);
        assert(EquipmentOffer(LastEquipmentItem));
        assert(!EquipmentOffer(PotionItem) && !EquipmentOffer(-1) && !EquipmentOffer(PotionItem + 1));

        World world;
        Player& player = world.player;
        player.wood = player.fragments = 1;
        for (int i = 0; i < BagEquipmentCapacity; ++i) player.ownedEquipment[i] = true;
        player.inventory = InventoryLayout(player);
        const auto oldSlots = player.inventory;
        assert(player.potions == 0 && !CanAddPotion(player));
        assert(InventoryQuantity(player, -1) == 0 && InventoryQuantity(player, PotionItem + 1) == 0);

        const auto path = L"x64/balance/potions14.txt";
        assert(Save(world, path));
        std::string legacy;
        {
            std::ifstream input(path);
            legacy.assign(std::istreambuf_iterator<char>(input), {});
        }
        const auto potionSection = legacy.find("\nPOTIONS 1 0\n");
        assert(potionSection != std::string::npos);
        legacy.erase(potionSection + 1);
        legacy.replace(0, legacy.find('\n'), "GSE_WORLD 13");
        const auto legacyPath = L"x64/balance/potions-legacy13.txt";
        { std::ofstream output(legacyPath); output << legacy; }

        bool damaged = false;
        assert(Load(world, damaged, legacyPath) && !damaged);
        assert(player.potions == 0 && player.inventory == oldSlots);
        assert(BagEquipmentCount(player) == 8 && !CanAddPotion(player));
        player.wood = 0;
        player.inventory = InventoryLayout(player);
        assert(player.inventory[2] == 0 && !CanAddPotion(player));

        assert(MoveBagEquipment(world, 4, EquipmentSlot::Weapon));
        assert(CanAddPotion(player));
        ++player.potions;
        player.inventory = InventoryLayout(player);
        assert(player.inventory[2] == PotionItem && player.inventory[4] == 0);
        player.wood = 1;
        player.inventory = InventoryLayout(player);
        assert(std::find(player.inventory.begin(), player.inventory.end(), 0) == player.inventory.end());
        assert(CanAddPotion(player));
        ++player.potions;
        assert(BagEquipmentCount(player) == 7 && InventoryQuantity(player, PotionItem) == 2);
        assert(std::count(player.inventory.begin(), player.inventory.end(), PotionItem) == 1);
        player.wood = 0;
        player.inventory = InventoryLayout(player);
        constexpr int freeSlot = 4;
        assert(player.inventory[freeSlot] == 0);
        assert(!CanAddEquipment(player, LastEquipmentItem));
        const auto savedSlots = player.inventory;
        assert(Save(world, path));
        assert(Load(world, damaged, path) && !damaged);
        assert(player.potions == 2 && player.inventory == savedSlots);
        assert(EquippedItem(player, EquipmentSlot::Weapon) == FirstEquipmentItem);

        float health = 100.f;
        assert(!CanDrinkPotion(player, health, 100.f));
        assert(DrinkPotion(player, health, 100.f) == 0.f && player.potions == 2);
        health = 0.f;
        assert(!CanDrinkPotion(player, health, 100.f));
        assert(DrinkPotion(player, health, 100.f) == 0.f && player.potions == 2);
        health = 10.f;
        assert(CanDrinkPotion(player, health, 100.f));
        assert(DrinkPotion(player, health, 100.f) == PotionHealing && health == 65.f);
        assert(player.potions == 1 && player.inventory == savedSlots && player.health == 100.f);
        assert(!MoveEquippedToBag(world, EquipmentSlot::Weapon, freeSlot));
        assert(DrinkPotion(player, health, 100.f) == 35.f && health == 100.f);
        assert(player.potions == 0 && player.inventory[2] == 0 && !world.dirty);
        assert(!CanDrinkPotion(player, 50.f, 100.f));
        assert(CanAddEquipment(player, LastEquipmentItem));
        assert(MoveEquippedToBag(world, EquipmentSlot::Weapon, freeSlot));
        assert(BagEquipmentCount(player) == 8 && !CanAddPotion(player));
    }
}

int main(int argc,char** argv)
{
    CheckGrowthAndRespawn();CheckWildlifeBlockedAtMarket();CheckFieldGrowth();CheckSaveMigration();CheckEquipment();
    CheckRebirthAbility();
    CheckPotions();
    if(argc>1)
    {
        Game::World actual;bool damaged=false;
        const std::string source=argv[1];
        assert(Game::Load(actual,damaged,std::wstring(source.begin(),source.end())) && !damaged);
        std::cout<<"read_only_actual_save level="<<actual.levelOne.level<<" weapon="<<actual.levelOne.weapon
                 <<" damage="<<LevelOne::Damage(actual.levelOne)<<'\n';
        for(int species=0;species<6;++species)
            assert(Wildlife::MaxHealth(actual.levelOne,species)>LevelOne::Damage(actual.levelOne));
        for(const auto& enemy:actual.storyBattle.enemies)
            std::cout<<"migrated_story_enemy hp="<<enemy.health<<" max="<<enemy.maxHealth<<'\n';
    }
    std::cout<<"Monster balance: initial/current/max growth, real hit counts, upgrade value, spawn snapshots, respawn, damage tiers, save migration, rebirth ability and potions passed\n";
}
