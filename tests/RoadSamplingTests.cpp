#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <cmath>
#include <iostream>
#include "../SimpleGame/GameWorld.h"
#include "../SimpleGame/NpcNavigation.h"
#include "../SimpleGame/WorldActors.h"

// Keep the pre-optimization formula independent of the cached road graph.
double ReferenceSettlementRoad(Game::Vec p)
{
    double distance = 1e10;
    for (int v = 0; v < Society::VillageCount; ++v)
    {
        Game::Vec c = Game::VillageCenter(v);
        if (Game::Distance(p, c) < Society::VillageRadius)
        {
            distance = std::min(distance, std::min(std::abs(p.x - c.x), std::abs(p.y - c.y)));
            distance = std::min(distance,
                std::min(std::abs(std::remainder(p.x - c.x, Game::HouseSpacing)), std::abs(std::remainder(p.y - c.y, Game::HouseSpacing))));
        }
        for (int other = v + 1; other < Society::VillageCount; ++other)
            if (Game::Distance(c, Game::VillageCenter(other)) <= Society::VillageSpacing * 1.01)
                distance = std::min(distance, Game::SegmentDistance(p, c, Game::VillageCenter(other)));
    }
    return distance;
}

void Check(Game::Vec p)
{
    double expected = ReferenceSettlementRoad(p);
    double actual = Game::SettlementRoad(p);
    assert(actual == expected); // No tolerance: minimap, clearing and collision thresholds must agree exactly.
    float reference = (float)std::min(expected, std::min(std::abs(p.x - p.y) * .7071,
        std::min(std::abs(p.x + p.y + 128) * .7071, std::abs(p.y - std::sin(p.x / 145) * 100 + 320) * .78)));
    assert(Game::Road(p) == reference);
}

void CheckSitePlacement()
{
    const auto house = Game::HousePosition(0, 0);
    const auto roof = IsometricView::GroundFromScreen({0, -95 * IsometricView::HeightScale});
    const Game::Vec underRoof(house.x + roof.x, house.y + roof.y);
    assert(Game::Walkable(underRoof));
    assert(!Game::SiteHasClearance(underRoof));
    assert(Game::SiteHasClearance(Game::ResolveSitePosition(underRoof)));
    assert(!Game::SiteHasClearance(Game::PlayerHouseCenter()));
    assert(!Game::SiteHasClearance(Game::VillageBuilding(0, 2)));

    std::array<bool, 6> relocated{};
    // Cover every village and its outward-facing roofs, plus surrounding wilderness.
    for (int y = -9; y <= 9; ++y)
    {
        for (int x = -9; x <= 9; ++x)
        {
            const auto raw = Game::RawSite(x, y);
            const auto site = Game::GetSite(x, y);
            assert(site.key == raw.key && site.kind == raw.kind && site.ability == raw.ability);
            assert(Game::Walkable(site.p) && Game::SiteHasClearance(site.p));
            const double moved = Game::Distance(site.p, raw.p);
            assert(moved <= 256);
            if (Game::SiteHasClearance(raw.p))
            {
                assert(moved == 0);
            }
            else
            {
                assert(moved > 0);
                relocated[site.kind] = true;
            }
        }
    }
    assert(relocated[Game::Wounded] && relocated[Game::Herb]);

    // The starter camp is already clear, and enumeration uses the same positions as lookup.
    assert(Game::Distance(Game::GetSite(0, 0).p, {55, 55}) == 0);
    const auto wounded = Game::GetSite(-1, 0);
    assert(wounded.kind == Game::Wounded && Game::Distance(wounded.p, {-75, 30}) > 100);
    assert(Game::SiteHasClearance(wounded.p) && Game::Walkable(wounded.p));
    for (const auto& site : Game::Sites({}, 3))
    {
        assert(Game::Distance(site.p, Game::GetSite(site.key.first, site.key.second).p) == 0);
    }
}

int main()
{
    CheckSitePlacement();
    const double frontageRatio = Game::VillageHallExteriorHalfWidth / Game::BuildingHalfWidth;
    assert(frontageRatio >= 2 && frontageRatio <= 3);
    for (const auto viewport : {Game::Vec{800, 600}, Game::Vec{1440, 900}, Game::Vec{3440, 1440}})
    {
        const float width = (float)viewport.x, height = (float)viewport.y;
        const float base = Game::VillageHallDefaultZoom(width, height);
        const float fit = Game::VillageHallZoom(width, height, 0);
        const float maximumZoom = Game::VillageHallZoom(width, height, base * 5);
        assert(fit == base && base < maximumZoom);
        const auto left = Game::VillageHallCamera(Game::VillageHallPoint(0, -140, -120), 0, width, height, fit);
        const auto right = Game::VillageHallCamera(Game::VillageHallPoint(0, 140, 120), 0, width, height, fit);
        assert(Game::Distance(left, right) < .001);
    }
    Game::World world;
    world.society.settledVillages = Society::VillageCount;
    CharacterMotion motion;
    WorldPlayerActor walker(world, motion, {});
    for (int v = 0; v < Society::VillageCount; ++v)
    {
        const auto hall = Game::VillageHallCenter(v);
        constexpr double screenWidth = 1280, screenHeight = 720, zoom = 2.8;
        const auto camera = [&](double x, double y)
        {
            const auto origin = Game::VillageHallCamera(Game::VillageHallPoint(v, x, y), v, screenWidth, screenHeight, zoom);
            return IsometricView::Project({origin.x - hall.x, origin.y - hall.y, 0});
        };
        const auto nearCenter = camera(12, 5);
        const auto expected = IsometricView::Project({12, 5, 0});
        assert(std::abs(nearCenter.x - expected.x) < .00001 && std::abs(nearCenter.y - expected.y) < .00001);
        assert(std::abs(camera(140, -120).x - camera(151, -128).x) < .00001);
        assert(std::abs(camera(140, 120).y - camera(151, 128).y) < .00001);
        assert(std::abs(camera(-140, -120).y - camera(-151, -128).y) < .00001);
        const auto vault = Game::VillageVaultCenter(v);
        const auto approach = Game::VillageVaultApproach(v);
        const auto desk = Game::VillageHeadmanDesk(v);
        assert(Game::Walkable(hall) && !Game::Walkable(vault));
        assert(!Game::SiteHasClearance(hall) && !Game::SiteHasClearance(vault));
        assert(Game::Walkable(approach) && Game::Walkable(desk));
        const auto entrance = Game::VillageHallEntrance(v);
        const auto door = Game::VillageHallInsideDoor(v);
        const auto exterior = Game::VillageHallExterior(v);
        assert(Game::Walkable(entrance) && Game::Walkable(door));
        assert(!NpcNavigation::Clear(entrance, hall) && !NpcNavigation::Clear(hall, entrance));
        assert(NpcNavigation::Clear(door, hall) && !Game::Walkable(exterior));
        assert(NpcNavigation::Clear({exterior.x - 100, exterior.y + 60}, {exterior.x + 100, exterior.y + 60}));
        assert(!NpcNavigation::Clear({hall.x, hall.y + Game::VillageHallHalfDepth + 17}, hall));
        assert(!NpcNavigation::Clear({hall.x - Game::VillageHallHalfWidth - 12, hall.y}, hall));
        assert(!NpcNavigation::Clear({exterior.x + 44, entrance.y}, {exterior.x + 44, exterior.y + 60}));
        assert(!NpcNavigation::Clear({vault.x - 22, vault.y}, {vault.x + 23, vault.y}));
        walker.sprinting = true;
        walker.movement = {0, 1};
        world.player.p = {exterior.x + 44, entrance.y};
        for (int step = 0; step < 12; ++step) walker.AdvanceMovement(.05f);
        assert(!Game::VillageHallInterior(world.player.p, v));
        world.player.p = entrance;
        for (int step = 0; step < 12; ++step) walker.AdvanceMovement(.05f);
        assert(!Game::VillageHallInterior(world.player.p, v));
        assert(Game::NearbyHallDoor(world) == v && Game::UseHallDoor(world));
        assert(Game::Distance(world.player.p, Game::VillageHallInsideDoor(v)) == 0);
        assert(Game::UseHallDoor(world) && Game::Distance(world.player.p, entrance) == 0);
        walker.movement = {};
        world.player.p = Game::VillageHallRestSpot(v, 0);
        assert(Game::UseHallChair(world) && Game::ActiveHallSeat(world.player) == 0);
        world.player.stamina = 20;
        world.player.health = 70;
        walker.AdvanceMovement(.05f);
        assert(world.player.stamina > 20.7f);
        assert(std::abs(world.player.health - 70.1f) < .001f);
        // Modal panels use the same recovery routine without advancing player movement.
        const auto resting = world.player.p;
        Game::RecoverPlayerVitals(world, 2);
        assert(std::abs(world.player.health - 74.1f) < .001f && Game::Distance(resting, world.player.p) == 0);
        assert(Game::UseHallChair(world) && Game::ActiveHallSeat(world.player) == -1);
        Game::RecoverPlayerVitals(world, 1);
        assert(std::abs(world.player.health - 74.1f) < .001f);
        assert(Game::UseHallChair(world));
        walker.movement = {-1, 0};
        walker.AdvanceMovement(.05f);
        assert(Game::ActiveHallSeat(world.player) == -1);
        for (const auto target : {approach, desk, Game::VillageHallRestSpot(v, 0), Game::VillageHallRestSpot(v, 2)})
        {
            std::vector<std::array<double, 2>> path;
            assert(Game::VillageHallAt(target) == v && Game::Walkable(target));
            const bool routed = NpcNavigation::Plan(door, target, path);
            if (!routed) std::cerr << "Hall " << v << " path to offset " << target.x - hall.x << ',' << target.y - hall.y << " failed\n";
            assert(routed);
        }
        const auto village = Game::VillageCenter(v);
        const Game::Vec formerFrontHouse(village.x - 145, village.y + 70);
        assert(Game::Walkable(formerFrontHouse));
        assert(NpcNavigation::Clear({formerFrontHouse.x - 50, formerFrontHouse.y},
                                    {formerFrontHouse.x + 25, formerFrontHouse.y}));
        for (const auto& cell : Game::CivicSquareHouseCells)
        {
            const auto formerHouse = Game::HouseCellPosition(village, cell.x, cell.y);
            assert(Game::Walkable(formerHouse));
        }
        int movedHouses = 0;
        for (int lot = 0; lot < Society::HousingCapacity; ++lot)
        {
            const auto house = Game::HousePosition(v, lot);
            assert(!Game::Walkable(house) && Game::Walkable(Game::HouseEntrance(v, lot)));
            assert(std::abs(house.x - exterior.x) > 130 || house.y > entrance.y || house.y < exterior.y - 325);
            if (house.y == village.y + Game::HouseOuterRowOffset)
            {
                ++movedHouses;
                assert(Game::VillageAt(house) == v);
                assert(!NpcNavigation::Clear({house.x - 42, house.y}, {house.x + 42, house.y}));
            }
        }
        assert(movedHouses == 5);
    }
    // Distant coordinates and dense settlement/link/minimap samples.
    for (int y = -3000; y <= 3000; y += 29)
        for (int x = -3000; x <= 3000; x += 31)
            Check({x + .1234567, y - .7654321});
    for (int v = 0; v < Society::VillageCount; ++v)
    {
        auto c = Game::VillageCenter(v);
        for (double side : {-1.0, 1.0})
        {
            // Preserve strict inequalities at the exact village boundary and adjacent floating-point values.
            double edge = c.x + side * Society::VillageRadius;
            Check({edge, c.y});
            Check({std::nextafter(edge, c.x), c.y});
            Check({std::nextafter(edge, side * 1e10), c.y});
        }
        for (int iy = 0; iy < 48; ++iy)
            for (int ix = 0; ix < 48; ++ix)
            {
                auto ground = IsometricView::GroundFromScreen({(ix - 24) * 12.0, (iy - 24) * 12.0});
                Check({c.x + ground.x, c.y + ground.y});
            }
        for (int other = v + 1; other < Society::VillageCount; ++other)
        {
            auto b = Game::VillageCenter(other);
            for (double alpha : {0., .1, .5, .9, 1.})
                for (double offset : {-55., -40., -33., -.00001, 0., .00001, 33., 40., 55.})
                    Check({c.x + (b.x - c.x) * alpha + offset, c.y + (b.y - c.y) * alpha});
        }
    }
    std::cout << "Road sampling and site placement tests passed\n";
}
