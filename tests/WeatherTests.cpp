#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <sstream>
#include "../SimpleGame/Weather.h"
#include "../SimpleGame/RainField.h"
#include "../SimpleGame/GameStory.h"
#include "../SimpleGame/WorldSimulation.h"

namespace
{
    void CheckRain()
    {
        auto sample = [](double time, IsometricView::Point camera, float zoom)
        {
            std::vector<Rain::Drop> drops;
            Rain::Sample(time, camera, 1440, 900, zoom, [&](Rain::Drop drop)
            {
                assert(drop.alpha >= 0 && drop.alpha <= 1);
                assert(drop.splash < 0 ? drop.elevation > 0 : drop.elevation == 0);
                drops.push_back(drop);
            });
            return drops;
        };
        assert(sample(20, {}, 1).empty());
        assert(sample(160, {}, 1).empty());
        const auto rain = sample(90, {}, 1);
        assert(!rain.empty() && sample(250, {}, 1).size() > rain.size());
        const auto moved = sample(90, {13, -9}, 1.25f);
        int checked = 0, splashes = 0;
        for (const auto& drop : rain)
        {
            const float x = 720 + (drop.x - 720 - 13) * 1.25f;
            const float y = 468 + (drop.groundY - 468 + 9) * 1.25f;
            if (x < 120 || x > 1400 || y < 460 || y > 880) continue;
            assert(std::any_of(moved.begin(), moved.end(), [&](const Rain::Drop& other)
            {
                return std::abs(other.x - x) < .001 && std::abs(other.groundY - y) < .001 &&
                    other.splash == drop.splash;
            }));
            ++checked;
            if (drop.splash >= 0) ++splashes;
        }
        assert(checked > splashes && splashes > 0);
    }

    void CheckMarket(double time, int potion)
    {
        Game::World w;
        w.time = time;
        w.player.p = Game::VillageShopEntrance(0);
        const auto weather = Game::WeatherAt(time);
        constexpr int item = 5;
        const int price = Game::WeatherPrice(Game::EquipmentOffer(item)->price, weather);
        assert(Society::MarketEquipmentPrice(w, item) == price);
        w.society.gold = price - 1;
        assert(!Society::PlayerBuyMarketEquipment(w, 0, item));
        assert(w.society.gold == price - 1 && !Game::OwnsEquipment(w.player, item));
        ++w.society.gold;
        assert(Society::PlayerBuyMarketEquipment(w, 0, item));
        assert(w.society.gold == 0 && Game::OwnsEquipment(w.player, item));
        const int sale = Game::WeatherPrice(Game::EquipmentOffer(item)->price / 2, weather);
        assert(Society::PlayerSellMarketEquipment(w, 0, item));
        assert(w.society.gold == sale && !Game::OwnsEquipment(w.player, item));

        const int before = w.player.potions;
        const auto& treasury = w.society.villages[0].treasury;
        const int balance = treasury;
        w.society.gold = potion - 1;
        assert(!Society::PlayerBuyPotion(w, 0));
        ++w.society.gold;
        assert(!Society::PlayerBuyPotion(w, 1));
        assert(w.player.potions == before && treasury == balance);
        assert(Society::PlayerBuyPotion(w, 0));
        assert(w.society.gold == 0 && treasury == balance + potion && w.player.potions == before + 1);
        assert(Game::InventoryQuantity(w.player, Game::PotionItem) == before + 1);
    }

    void CheckMerchant(double time, int bread, int herb)
    {
        Game::World w;
        Society::Initialize(w);
        w.time = time;
        auto it = std::find_if(w.npcs.begin(), w.npcs.end(), [](const Game::Npc& n)
        {
            return n.life.job == Society::Merchant && n.life.village == 0;
        });
        assert(it != w.npcs.end());
        auto& n = *it;
        n.p = w.player.p = Game::VillageCenter(0);
        const int item = Society::MerchantEquipment(n).front();
        const int price = Game::WeatherPrice(Society::MerchantEquipmentPrice(item), Game::WeatherAt(time));
        w.society.gold = price;
        n.life.gold = Society::SilverCap - price + 1;
        assert(!Society::PlayerBuyEquipment(w, n, item));
        --n.life.gold;
        assert(Society::PlayerBuyEquipment(w, n, item));
        assert(w.society.gold == 0 && n.life.gold == Society::SilverCap);

        const int goods = n.life.goods;
        w.society.gold = bread;
        assert(!Society::PlayerTrade(w, n, true));
        n.life.gold = 10;
        assert(Society::PlayerTrade(w, n, true));
        assert(w.society.gold == 0 && n.life.gold == 10 + bread && n.life.goods == goods - 1);
        w.player.herbs = 1;
        assert(Society::PlayerTrade(w, n, false));
        assert(w.society.gold == herb && n.life.gold == 10 + bread - herb && n.life.goods == goods);
    }

    void CheckProduction(double time, int supply)
    {
        Game::World w;
        w.time = time;
        Society::Initialize(w);
        for (auto& n : w.npcs) n.life.gold = 0;
        auto& v = w.society.villages[0];
        v.tradeTech = 1;
        v.stock = 10;
        v.production = 19.95;
        Society::Update(w, .1, false);
        assert(v.stock == 10 + supply + 4);
        Society::Update(w, .1, false);
        assert(v.stock == 10 + supply + 4);
    }
}

int main()
{
    CheckRain();
    using W = Game::Weather;
    constexpr W states[] = {W::Clear, W::Rain, W::Fog, W::Storm};
    constexpr int supply[] = {20, 28, 16, 10};
    constexpr int potion[] = {9, 7, 10, 12};
    constexpr int bread[] = {4, 3, 5, 5};
    constexpr int herb[] = {3, 2, 3, 4};
    for (int i = 0; i < 4; ++i)
    {
        const double time = 75.0 * i;
        assert(Game::WeatherAt(time) == states[i]);
        assert(Game::WeatherAt(time + 74.999) == states[i]);
        assert(Game::WeatherAt(time + 900) == states[i]);
        CheckMarket(time, potion[i]);
        CheckMerchant(time, bread[i], herb[i]);
        CheckProduction(time, supply[i]);
    }
    assert(Game::WeatherAt(300) == W::Rain);
    assert(Game::WeatherAt(-1) == W::Clear);
    assert(Game::WeatherPrice(0, W::Storm) == 0);
    assert(Game::WeatherPrice(INT_MAX, W::Storm) == INT_MAX);
    assert(Game::WeatherPrice(1, W::Rain) == 1);
}
