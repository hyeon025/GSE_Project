#pragma once
#include "GameWorld.h"
#include "GameStory.h"
#include "SceneGraph.h"
#include "WorldActors.h"
#include "CharacterMesh.h"
#include "WorldSimulation.h"
#include "IsometricView.h"
#include "ArtPresentation.h"
#include "Wildlife.h"
#include "WorldCombat.h"
#include "PixelUi.h"
#include "RainField.h"
#include "RainDrawing.h"

class GameScene
{
public:
    Renderer& r;
    Game::World& world;
    int width = 1440, height = 900;
    float zoom = IsometricView::DefaultZoom;
    CharacterMotion playerMotion;
    bool cameraOverride = false;
    bool playerCollapsed = false;
    Game::Vec camera;

    GameScene(Renderer& renderer, Game::World& w)
        : r(renderer),
          world(w)
    {
    }

    void SetPlayerArt(Art::DrawRequest& request) const
    {
        using Game::EquipmentSlot;
        const auto& player = world.player;
        const auto& assets = Art::Assets();
        request.style = player.profile.style;
        request.armor = {};
        auto& recipe = request.assets;
        recipe = assets.PlayerRecipe(player.profile.hairShape, player.profile.outfit);
        if (recipe.empty()) return;

        using Art::ArmorFinish;
        const auto finish = [&](EquipmentSlot slot)
        {
            const auto* offer = Game::EquipmentOffer(Game::EquippedItem(player, slot));
            return offer ? offer->finish : ArmorFinish::None;
        };
        auto& armor = request.armor;
        armor.helmet = finish(EquipmentSlot::Helmet);
        armor.torso = finish(EquipmentSlot::Armor);
        armor.legs = finish(EquipmentSlot::Legs);
        armor.boots = finish(EquipmentSlot::Boots);
        const int weapon = Game::EquippedItem(player, EquipmentSlot::Weapon);
        const auto metal = [](ArmorFinish material)
        {
            return material == ArmorFinish::Iron || material == ArmorFinish::Steel;
        };
        const int torsoIndex = armor.torso == ArmorFinish::Leather ? 3 : metal(armor.torso) ? 2 : 0;
        const auto* torso = assets.Part("Torso", torsoIndex);
        const auto* arms = assets.Part("Arms", torsoIndex);
        if (!torso || !arms) armor.torso = ArmorFinish::None;
        const auto* belt = metal(armor.torso) ? assets.Part("Belt", 1) : nullptr;
        const auto* headgear = assets.Part("Headgear", armor.helmet == ArmorFinish::Leather ? 1 : metal(armor.helmet) ? 2 : 0);
        const auto* trousers = assets.Part("Legs", armor.legs == ArmorFinish::Cloth ? 1 :
            armor.legs == ArmorFinish::Leather ? 2 : metal(armor.legs) ? 3 : 0);
        const auto* feet = assets.Part("Feet", armor.boots == ArmorFinish::Cloth ? 2 : armor.boots != ArmorFinish::None ? 1 : 0);
        if (!headgear) armor.helmet = ArmorFinish::None;
        if (!trousers) armor.legs = ArmorFinish::None;
        if (!feet) armor.boots = ArmorFinish::None;

        for (auto& id : recipe)
        {
            const auto* part = assets.Find(id);
            if (!part) continue;
            // The rig's assembly contract hides hair whenever headgear is present.
            if (part->slot == "Hair" && headgear) id = headgear->id;
            else if (part->slot == "Torso" && torso && arms) id = torso->id;
            else if (part->slot == "Arms" && torso && arms) id = arms->id;
            else if (part->slot == "Belt" && belt) id = belt->id;
            else if (part->slot == "Legs" && trousers) id = trousers->id;
            else if (part->slot == "Feet" && feet) id = feet->id;
        }

        // Both bows share the rigged hand mesh. The catalog has no rigged crossbow.
        if (weapon == 5 || weapon == 18)
        {
            if (const auto* bow = assets.Part("Mainhand", 2)) recipe.push_back(bow->id);
        }
    }

    SceneGraph graph;
    SceneGraph interfaceGraph;
    SceneGraph simulationGraph;

    enum NodeKind
    {
        Root = 1,
        Scenery,
        Characters,
        PlayerNode,
        NpcNode,
        ObstacleNode,
        SiteNode,
        TargetNode,
        HudNode,
        VillageNode,
        BuildingNode,
        WorksiteNode,
        SimulationNode,
        HouseNode,
        AnimalNode,
        PlayerRangeNode,
        WorldShotNode,
        WorldGroundNode,
        WorldStoneNode,
        VillagePropNode,
        WorldGrassNode,
        PlayerHomeNode,
        VillageTreasuryNode,
        VillageHallNode,
        VillageHallCourtNode,
        HeadmanBadgeNode,
        VillageHallInteriorNode,
        VillageHallFurnitureNode,
        RainBandNode
    };

    Game::Vec Project(Game::Vec p) const
    {
        float projectionZoom = zoom;
        double elevation = 0;
        if (m_ActorTransform)
        {
            auto point = ActorTransform::Compose(*m_ActorTransform, {p.x, p.y});
            p = Game::Vec(point.x, point.y);
            elevation = point.height;
            projectionZoom = m_ProjectionZoom;
        }
        const Game::Vec& origin = cameraOverride ? camera : world.player.p;
        auto projected = IsometricView::Project({p.x - origin.x, p.y - origin.y, elevation});
        return Game::Vec(
            width * .5 + projected.x * projectionZoom,
            height * IsometricView::AnchorY + projected.y * projectionZoom
        );
    }

    float SceneryOpacity(Game::Vec ground, float halfWidth, float above, float below = 0) const
    {
        return IsometricView::OccluderOpacity(
            {(ground.x - width * .5) / zoom, (ground.y - height * IsometricView::AnchorY) / zoom},
            halfWidth,
            above,
            below
        );
    }

    void Surface(IsometricView::Vertex a, IsometricView::Vertex b, IsometricView::Vertex c, Color color)
    {
        auto pa = IsometricView::Project(a), pb = IsometricView::Project(b), pc = IsometricView::Project(c);
        Tri(0, 0, (float)pa.x, (float)pa.y, (float)pb.x, (float)pb.y, (float)pc.x, (float)pc.y, color, color, color);
    }

    void Surface(
        IsometricView::Vertex a,
        IsometricView::Vertex b,
        IsometricView::Vertex c,
        IsometricView::Vertex d,
        Color color
    )
    {
        Surface(a, b, c, color);
        Surface(a, c, d, color);
    }

    void Edge(IsometricView::Vertex a, IsometricView::Vertex b, float thickness, Color color)
    {
        auto pa = IsometricView::Project(a), pb = IsometricView::Project(b);
        Stroke(0, 0, (float)pa.x, (float)pa.y, (float)pb.x, (float)pb.y, thickness, color);
    }

    void Prism(float halfX, float halfY, float height, Color left, Color right, Color top)
    {
        Surface({-halfX, halfY, 0}, {-halfX, -halfY, 0}, {-halfX, -halfY, height}, {-halfX, halfY, height}, left);
        Surface({-halfX, -halfY, 0}, {halfX, -halfY, 0}, {halfX, -halfY, height}, {-halfX, -halfY, height}, right);
        Surface(
            {-halfX, -halfY, height},
            {halfX, -halfY, height},
            {halfX, halfY, height},
            {-halfX, halfY, height},
            top
        );
    }

    template <class Draw> void DrawAt(const ActorTransform& transform, Draw draw)
    {
        struct Scope
        {
            GameScene& scene;
            float zoom, projectionZoom;
            const ActorTransform* transform;

            ~Scope()
            {
                scene.zoom = zoom;
                scene.m_ProjectionZoom = projectionZoom;
                scene.m_ActorTransform = transform;
            }
        } scope{*this, zoom, m_ProjectionZoom, m_ActorTransform};

        m_ProjectionZoom = zoom;
        m_ActorTransform = &transform;
        zoom *= (float)transform.scale;
        draw();
    }

    template <class Data, class Draw>
    VisualActor<Data>& Place(
        SceneGraph& nodes,
        ActorKey key,
        ActorId parent,
        Game::Vec position,
        const Data& data,
        Draw draw,
        ActorLayer layer = ActorLayer::Objects
    )
    {
        auto& actor = nodes.GetOrCreate<VisualActor<Data>>(
            key,
            parent,
            [this, draw](const Data& snapshot, const ActorTransform& transform)
            {
                DrawAt(
                    transform,
                    [&]
                    {
                        draw(snapshot);
                    }
                );
            }
        );
        actor.data = data;
        auto pose = actor.LocalTransform();
        pose.x = position.x;
        pose.y = position.y;
        actor.SetLocalTransform(pose);
        actor.layer = layer;
        actor.streamed = true;
        return actor;
    }

    void RenderGraph(SceneGraph& nodes)
    {
        nodes.Render(
            [this](const ActorTransform& transform)
            {
                // Sort at the ground contact point even when a billboard is elevated.
                return Project(Game::Vec(transform.x, transform.y)).y;
            }
        );
        r.Flush();
    }

    void DrawOverlay(const std::function<void()>& draw)
    {
        auto& hud = interfaceGraph.GetOrCreate<CallbackActor>({HudNode}, 0);
        hud.layer = ActorLayer::Interface;
        hud.draw = [draw](const ActorTransform&)
        {
            draw();
        };
        interfaceGraph.Render();
        r.Flush();
    }

    float HomeZoom() const
    {
        return std::min(2.0f, std::min(width / 520.f, height / 325.f));
    }

    float HallZoom() const
    {
        return Game::VillageHallZoom((float)width, (float)height,
                                     Game::VillageHallDefaultZoom((float)width, (float)height) * m_HallZoomFactor);
    }

    void AdjustHallZoom(int direction)
    {
        if (width <= 0 || height <= 0)
        {
            return;
        }
        const float base = Game::VillageHallDefaultZoom((float)width, (float)height);
        m_HallZoomFactor = Game::VillageHallZoom((float)width, (float)height,
            HallZoom() * std::pow(1.12f, (float)direction)) / base;
    }

    void ResetHallZoom()
    {
        m_HallZoomFactor = 1;
    }

    Game::Vec ProjectHall(Game::Vec p, int village) const
    {
        const float scale = HallZoom();
        const auto origin = Game::VillageHallCamera(world.player.p, village, width, height, scale);
        const auto screen = IsometricView::Project({p.x - origin.x, p.y - origin.y, 0});
        return {width * .5 + screen.x * scale, height * IsometricView::AnchorY + screen.y * scale};
    }

    void DrawQuestArrow(Game::Vec target, float uiScale)
    {
        const bool indoors = world.player.indoors;
        const auto player = indoors ? world.player.roomPosition : world.player.p;
        if (indoors) target = Game::PlayerHome(world).Door();
        const auto direction = IsometricView::Project({target.x - player.x, target.y - player.y, 0});
        const double length = std::hypot(direction.x, direction.y);
        if (!std::isfinite(length)) return;

        const bool arrived = length < 8;
        const Game::Vec heading = arrived ? Game::Vec(0, 1) : Game::Vec(direction.x / length, direction.y / length);
        auto feet = Project(player);
        if (indoors)
        {
            const auto position = IsometricView::Project({player.x, player.y, 0});
            feet = {width * .5 + position.x * HomeZoom(), height * IsometricView::AnchorY + position.y * HomeZoom()};
        }
        // A ground-space circle projects to an ellipse centered at the player's feet.
        const double radius = 30 / std::hypot(heading.x, heading.y / IsometricView::GroundDepth);
        const double offset = (arrived ? -28 : radius + 9) * uiScale;
        const Game::Vec center(feet.x + heading.x * offset, feet.y + heading.y * offset);

        const auto point = [&](float forward, float side)
        {
            return Game::Vec(
                center.x + (heading.x * forward - heading.y * side) * uiScale,
                center.y + (heading.y * forward + heading.x * side) * uiScale
            );
        };
        const auto triangle = [&](Game::Vec a, Game::Vec b, Game::Vec c, Color ca, Color cb, Color cc)
        {
            r.Triangle((float)a.x, (float)a.y, (float)b.x, (float)b.y, (float)c.x, (float)c.y, ca, cb, cc);
        };
        const Color outline(.13f, .10f, .08f, .96f);
        const Color bronze(.73f, .49f, .31f, .94f), shade(.49f, .29f, .20f, .92f);
        const Color ridge(.89f, .72f, .52f, .96f);
        // Two faces and an inset tail give the ground marker a forged arrowhead silhouette.
        triangle(point(16, 0), point(-10, -10), point(-4, 0), outline, outline, outline);
        triangle(point(16, 0), point(-4, 0), point(-10, 10), outline, outline, outline);
        triangle(point(12, 0), point(-7, -6), point(-2, 0), ridge, bronze, ridge);
        triangle(point(12, 0), point(-2, 0), point(-7, 6), bronze, ridge, shade);
    }

    WorldPlayerActor& SyncPlayer()
    {
        auto root = graph.Group({Root}).Id();
        auto parent = graph.Group({Characters}, root).Id();
        auto& player = graph.GetOrCreate<WorldPlayerActor>(
            {PlayerNode}, parent, world, playerMotion,
            [this](const Game::Player& p, const ActorTransform& transform)
            {
                DrawAt(transform, [&]
                {
                    const int seat = Game::ActiveHallSeat(p);
                    const auto chair = seat >= 0 ? Game::VillageHallChairPosition(Game::VillageHallAt(p.p), seat) : p.p;
                    Person({chair.x - p.p.x, chair.y - p.p.y}, p.ability, true,
                           6, 0, false, false, nullptr, 0, nullptr, seat >= 0);
                });
            });
        player.data = world.player;
        auto pose = player.LocalTransform();
        pose.x = world.player.p.x;
        pose.y = world.player.p.y;
        player.SetLocalTransform(pose);
        return player;
    }

    WorldPlayerActor& SyncCharacters()
    {
        for (auto& npc : world.npcs)
        {
            if(npc.artParts.empty())
            {
                auto parts=Art::Assets().Recipe((unsigned)npc.id);
                if(!parts.empty()) {npc.artParts=std::move(parts);world.dirty=true;}
            }
            if(npc.artCatalogVersion<2 && !npc.artParts.empty())
            {
                auto style=Art::Styles::Npc((unsigned)npc.id);
                npc.artPalettes={{(int)style.skin,(int)style.hair,(int)style.cloth}};
                npc.artCatalogVersion=2;world.dirty=true;
            }
        }
        m_InspectedNpc = 0;
        const int playerHall = Game::VillageHallAt(world.player.p);
        double nearest = 90;
        for (const auto& n : world.npcs)
        {
            double distance = Game::Distance(n.p, world.player.p);
            if (n.life.alive && !Game::ResidentIndoors(world, n) && distance < nearest &&
                Society::HallResidentVisible(playerHall, n.p))
            {
                nearest = distance;
                m_InspectedNpc = n.id;
            }
        }
        auto& player = SyncPlayer();
        auto parent = player.Parent();
        for (size_t i = 0; i < world.npcs.size(); ++i)
        {
            const auto& n = world.npcs[i];
            if (!n.life.alive || Game::Distance(n.p, world.player.p) >= 1400 || Game::ResidentIndoors(world, n))
            {
                continue;
            }
            if (!Society::HallResidentVisible(playerHall, n.p))
            {
                continue;
            }
            auto& npc = graph.GetOrCreate<WorldNpcActor>(
                {NpcNode, n.id},
                parent,
                world,
                [this](const Game::Npc& data, const ActorTransform& transform)
                {
                    DrawAt(
                        transform,
                        [&]
                        {
                            const int hall = Game::VillageHallAt(data.p);
                            const int seat = Game::ResidentHallSeat(data, hall);
                            const auto chair = seat >= 0 ? Game::VillageHallChairPosition(hall, seat) : data.p;
                            const Game::Vec visualPosition(chair.x - data.p.x, chair.y - data.p.y);
                            Person(
                                visualPosition,
                                data.ability,
                                false,
                                data.archetype,
                                data.id,
                                data.life.job == Society::Hunter,
                                data.id == world.story.childId,
                                &data.motion,
                                data.life.hitFlash / Society::HitFlashDuration,
                                nullptr,
                                seat >= 0
                            );
                            const auto p = Project(visualPosition);
                            const Color color = data.life.target ? PixelUi::Health() : PixelUi::Positive();
                            bool inspected = data.id == m_InspectedNpc;
                            if (inspected || data.life.health < data.life.maxHealth)
                            {
                                r.Rect(
                                    (float)p.x - 17 * zoom,
                                    (float)p.y - 72 * zoom,
                                    34 * zoom,
                                    3 * zoom,
                                    PixelUi::Inset()
                                );
                                r.Rect(
                                    (float)p.x - 17 * zoom,
                                    (float)p.y - 72 * zoom,
                                    34 * zoom * data.life.health / data.life.maxHealth,
                                    3 * zoom,
                                    color
                                );
                            }
                            if (inspected)
                            {
                                const auto name = data.Name();
                                const auto job = std::wstring(Society::VillageName(data.life.village)) + L" / " +
                                    (Society::IsHeadman(world, data) ? L"\uc774\uc7a5" : Society::JobName(data.life.job));
                                const float labelWidth = 12.f * std::max(job.size(), name.size()) + 18;
                                const float labelX = (float)p.x - labelWidth * .5f;
                                const float labelY = (float)p.y - 118 * zoom;
                                PixelUi::Panel(r, 1, labelX, labelY, labelWidth, 38);
                                r.Text(labelX + 9, labelY + 4, name, color, 12);
                                r.Text(labelX + 9, labelY + 21, job, PixelUi::Muted(), 12);
                            }
                        }
                    );
                }
            );
            npc.data.id = n.id;
            npc.visible = true;
            npc.modelIndex = i;
            npc.Synchronize();
            const auto pose = npc.LocalTransform();
            const int hall = Game::VillageHallAt(n.p);
            npc.depthOffset = CharacterSceneryDepth({pose.x, pose.y}, hall, Game::ResidentHallSeat(n, hall));
            npc.streamed = true;
            if (Society::IsHeadman(world, n))
            {
                Place(graph, {HeadmanBadgeNode, n.id}, npc.Id(), {}, n.id == m_InspectedNpc,
                    [this](bool inspected)
                    {
                        const auto feet = Project({});
                        const float x = (float)feet.x - 36;
                        const float y = (float)feet.y - (inspected ? 118.f : 79.f) * zoom - 29;
                        const Color gold = PixelUi::Gold();
                        PixelUi::Panel(r, 1, x, y, 72, 24, PixelUi::Inset(), gold, 5);
                        r.Triangle(x + 8, y + 12, x + 13, y + 7, x + 18, y + 12, gold, gold, gold);
                        r.Triangle(x + 8, y + 12, x + 18, y + 12, x + 13, y + 17, gold, gold, gold);
                        r.Text(x + 24, y + 3, L"\uc774\uc7a5", gold, 16);
                    }, ActorLayer::Effects);
            }
        }
        return player;
    }

    void Update(float dt, Game::Vec movement, bool sprinting)
    {
        auto& player = SyncPlayer();
        player.movement = movement;
        player.sprinting = sprinting;
        // Only player movement is a presentation actor update. NPC simulation
        // runs separately; copy/interpolate visible NPCs once in Render().
        player.AdvanceMovement(dt);
    }

    void DrawVillageBuilding(int kind, bool residence = false)
    {
        auto p = Project({});
        const char* ids[] = {"SM_ENV_Building_01_Cottage", "SM_ENV_Building_02_Smithy", "SM_ENV_Building_03_Market"};
        const char* homes[] = {"SM_ENV_Building_01_Cottage", "SM_ENV_Building_06_TimberHouse"};
        const char* asset = residence ? homes[kind % 2] : ids[kind % 3];
        if (Art::Environment(r, asset, (float)p.x, (float)p.y, zoom, 20, SceneryOpacity(p, 76, 140, 42), true))
        {
            return;
        }
        r.CachedMesh(
            Renderer::MeshKind::VillageBuilding,
            (std::uint64_t(IsometricView::MeshRevision) << 32) | (kind + 1),
            (float)p.x,
            (float)p.y,
            zoom,
            SceneryOpacity(p, 56, 130, (float)IsometricView::GroundHalfExtents({25, 23}).y),
            [this, kind]
            {
                GameScene mesh(r, world);
                mesh.zoom = 1;
                Color stone(.48f, .49f, .44f), shade(.28f, .33f, .32f), mortar(.20f, .24f, .23f);
                Color roof = kind == 2 ? Color(.29f, .43f, .38f) : Color(.37f, .32f, .31f);
                mesh.Oval(0, 0, 18, 9, 65, 32, Color(.02f, .03f, .03f, .42f), Color(.02f, .03f, .03f, 0));
                // Compact legacy fallback when the shared building GLB is unavailable.
                mesh.Prism(25, 23, 72, stone, shade, stone);
                for (int z = 12; z < 72; z += 12)
                {
                    mesh.Edge({-25, -23, (double)z}, {25, -23, (double)z}, .65f, mortar);
                    mesh.Edge({-25, -23, (double)z}, {-25, 23, (double)z}, .65f, mesh.Shade(stone, .7f));
                    for (int x = -20 + (z / 12 % 2) * 7; x < 25; x += 14)
                    {
                        mesh.Edge({(double)x, -23, (double)z - 12}, {(double)x, -23, (double)z}, .55f, mortar);
                    }
                }
                Color timber(.16f, .18f, .16f), glow(.83f, .67f, .36f);
                mesh.Surface({-9, -23, 0}, {9, -23, 0}, {9, -23, 54}, {-9, -23, 54}, timber);
                mesh.Edge({-9, -23, 54}, {9, -23, 54}, 2, mesh.Shade(stone, 1.2f));
                mesh.Edge({-9, -23, 0}, {-9, -23, 54}, 1.5f, stone);
                mesh.Edge({9, -23, 0}, {9, -23, 54}, 1.5f, stone);
                mesh.Edge({0, -23, 1}, {0, -23, 53}, .8f, mesh.Shade(timber, .6f));
                mesh.Surface({-25, -10, 33}, {-25, 5, 33}, {-25, 5, 51}, {-25, -10, 51}, glow);
                mesh.Edge({-25, -2.5, 33}, {-25, -2.5, 51}, 1.7f, timber);
                mesh.Edge({-25, -10, 42}, {-25, 5, 42}, 1.7f, timber);
                mesh.Surface({-25, -23, 72}, {-25, 23, 72}, {-25, 0, 95}, mesh.Shade(stone, .9f));
                mesh.Surface({-29, 27, 68}, {29, 27, 68}, {29, 0, 95}, {-29, 0, 95}, mesh.Shade(roof, 1.15f));
                mesh.Surface({-29, -27, 68}, {29, -27, 68}, {29, 0, 95}, {-29, 0, 95}, mesh.Shade(roof, .78f));
                for (int x = -22; x < 29; x += 8)
                {
                    mesh.Edge({(double)x, -27, 68}, {(double)x, 0, 95}, .6f, mesh.Shade(roof, .58f));
                    mesh.Edge({(double)x, 27, 68}, {(double)x, 0, 95}, .6f, mesh.Shade(roof, .85f));
                }
                for (int y = 7; y < 27; y += 7)
                {
                    mesh.Edge({-29, (double)-y, (double)95 - y}, {29, (double)-y, (double)95 - y}, .65f, roof);
                    mesh.Edge(
                        {-29, (double)y, (double)95 - y},
                        {29, (double)y, (double)95 - y},
                        .65f,
                        mesh.Shade(roof, 1.3f)
                    );
                }
                mesh.Edge({-29, 0, 95}, {29, 0, 95}, 1.7f, mesh.Shade(roof, 1.35f));
                mesh.Edge({-29, -27, 68}, {29, -27, 68}, 2, timber);
            }
        );
    }

    void DrawPlayerHouse()
    {
        DrawVillageBuilding(0, true);

        // Hang the house sign over the path on the entrance side of the building.
        const auto post = Project({-29, -47});
        const float x = (float)post.x, y = (float)post.y;
        const Color wood(.30f, .21f, .14f), brass(.92f, .75f, .43f), cloth(.16f, .51f, .53f);
        Stroke(x, y, 0, 0, 0, -94, 4, wood);
        Stroke(x, y, -2, -91, 31, -91, 3, brass);
        Tri(x, y, 4, -89, 29, -89, 29, -54, cloth, cloth, Shade(cloth, .67f));
        Tri(x, y, 4, -89, 29, -54, 4, -54, cloth, Shade(cloth, .67f), Shade(cloth, .67f));
        Tri(x, y, 4, -54, 29, -54, 16.5f, -46, Shade(cloth, .67f), Shade(cloth, .67f), cloth);
        Stroke(x, y, 9, -70, 16.5f, -77, 2, brass);
        Stroke(x, y, 16.5f, -77, 24, -70, 2, brass);
        Stroke(x, y, 11, -70, 11, -61, 2, brass);
        Stroke(x, y, 22, -70, 22, -61, 2, brass);
        Stroke(x, y, 11, -61, 22, -61, 2, brass);

        if (Game::Distance(world.player.p, Game::PlayerHouseEntrance()) < 190)
        {
            const auto p = Project({});
            const float labelX = (float)p.x - 37;
            const float labelY = (float)p.y - 120 * zoom;
            PixelUi::Panel(r, 1, labelX, labelY, 74, 23, PixelUi::Paper(), PixelUi::Edge(), 5);
            r.Text(labelX + 29, labelY + 2, L"\uc9d1", PixelUi::Gold(), 15);
        }
    }

    static int RoadTileVariant(int openings)
    {
        // North, east, south, west use bits 1, 2, 4, 8. A quarter turn rotates the mask right.
        constexpr int roadMasks[] = {5, 6, 7, 15};
        for (int kind = 0; kind < 4; ++kind)
        {
            int mask = roadMasks[kind];
            for (int turn = 0; turn < 4; ++turn)
            {
                if (mask == openings)
                {
                    return kind * 4 + turn;
                }
                mask = (mask >> 1) | ((mask & 1) << 3);
            }
        }
        return -1;
    }

    bool DrawGroundAsset(const char* asset, float units, int turns = 0)
    {
        const auto p = Project({});
        Art::DrawRequest request;
        request.assets = {asset};
        request.x = (float)p.x;
        request.y = (float)p.y;
        request.unitsPerMeter = units;
        request.scale = zoom;
        request.yaw = turns * 1.57079632679f;
        return Art::Draw(r, request);
    }

    void SyncWorldGround(ActorId scenery)
    {
        constexpr double tileSize = Game::WorldGroundTileSize;
        static constexpr float units = (float)(tileSize / 4);
        const auto bounds = IsometricView::GroundHalfExtents({tileSize * .5, tileSize * .5});
        const double padX = bounds.x * zoom, padY = (bounds.y + 8) * zoom;

        static const char* tiles[] = {
            "SM_ENV_VR_Ground_Meadow", "SM_ENV_VR_Ground_PackedEarth", "SM_ENV_VR_Road_Straight",
            "SM_ENV_VR_Road_Curve", "SM_ENV_VR_Road_TJunction", "SM_ENV_VR_Road_Crossroads", "SM_ENV_VR_Road_StonePath"
        };
        const auto right = IsometricView::GroundFromScreen({width * .5 / zoom, 0});
        const auto down = IsometricView::GroundFromScreen({0, height * IsometricView::AnchorY / zoom});
        const double coverX = std::abs(right.x) + std::abs(down.x);
        const double coverY = std::abs(right.y) + std::abs(down.y);
        const auto& origin = cameraOverride ? camera : world.player.p;
        const int left = Game::WorldGroundIndex(origin.x - coverX) - 1;
        const int rightmost = Game::WorldGroundIndex(origin.x + coverX) + 1;
        const int bottom = Game::WorldGroundIndex(origin.y - coverY) - 1;
        const int top = Game::WorldGroundIndex(origin.y + coverY) + 1;

        for (int iy = bottom; iy <= top; ++iy)
        {
            for (int ix = left; ix <= rightmost; ++ix)
            {
                const Game::Vec position(ix * tileSize, iy * tileSize);
                const auto screen = Project(position);
                if (screen.x < -padX || screen.x > width + padX || screen.y < -padY || screen.y > height + padY)
                {
                    continue;
                }
                const auto cell = Game::WorldGroundAt(ix, iy);
                const int road = cell.roads ? RoadTileVariant(cell.roads) : -1;
                const bool straight = road >= 0 && road < 4;
                const bool stonePath = straight && cell.mainRoad;
                const int type = stonePath ? 24 + road % 4 : road >= 0 ? 8 + road : cell.centralSquare ? 4 : 0;
                auto& ground = Place(graph, {WorldGroundNode, ix, iy}, scenery, position, type,
                    [this](int kind)
                    {
                        DrawGroundAsset(tiles[kind / 4], units, kind % 4);
                    }, ActorLayer::Ground);
                // Group adjacent draws of the same mesh without changing the ground/prop layer order.
                ground.order = type - 30;

                const unsigned seed = Game::Hash(ix, iy, 100);
                if (type >= 8 && !stonePath && seed % 9 == 0)
                {
                    auto& stones = Place(graph, {WorldStoneNode, ix, iy}, scenery, position, 0,
                        [this](int)
                        {
                            DrawGroundAsset("SM_ENV_VR_Road_StonePatch", units);
                        }, ActorLayer::Ground);
                    stones.order = -1;
                }

                if ((straight || type == 0) && (cell.mainRoad || seed % 3 == 0))
                {
                    auto tuft = position;
                    const double side = seed & 1u ? 33.0 : -33.0;
                    if (straight && road % 2 != 0) tuft.y += side;
                    else tuft.x += side;
                    Place(graph, {WorldGrassNode, ix, iy}, scenery, tuft, straight ? 1 + road % 2 : 0,
                        [this](int kind)
                        {
                            DrawGroundAsset(kind ? "SM_ENV_VR_Grass_RoadEdge" : "SM_ENV_VR_Grass_Short",
                                            24.f, kind == 1 ? 1 : 0);
                        }, ActorLayer::Ground);
                }
            }
        }
    }

    void SyncVillageProps(ActorId scenery, int village)
    {
        static const char* models[] = {
            "SM_ENV_VR_Barrel", "SM_ENV_VR_Boulder", "SM_ENV_VR_BrokenFence", "SM_ENV_VR_BrokenWall",
            "SM_ENV_VR_Crate", "SM_ENV_VR_RoadsideTimber", "SM_ENV_VR_RockCluster",
            "SM_ENV_VR_VillageWell", "SM_ENV_VR_StoneLantern"
        };
        for (const auto& prop : Game::VillageProps(village))
        {
            const auto screen = Project(prop.position);
            if (screen.x < -90 || screen.x > width + 90 || screen.y < -50 || screen.y > height + 100)
            {
                continue;
            }
            auto& actor = Place(graph, {VillagePropNode, village, prop.model}, scenery, prop.position, prop,
                [this](const Game::VillageProp& data)
                {
                    const auto p = Project({});
                    const auto bounds = IsometricView::GroundHalfExtents({data.halfWidth, data.halfDepth});
                    const float opacity = SceneryOpacity(p, (float)bounds.x, data.height + (float)bounds.y, (float)bounds.y);
                    if (!Art::Environment(r, models[data.model], (float)p.x, (float)p.y, zoom, data.unitsPerMeter, opacity, true))
                    {
                        Rock((float)p.x, (float)p.y, .7f, data.model + 19, opacity);
                    }
                });
            actor.depthOffset = RegisterBuildingFootprint(screen, {prop.halfWidth, prop.halfDepth});
        }
    }

    void DrawVillageHall()
    {
        const auto point = Project({});
        const auto bounds = IsometricView::GroundHalfExtents({Game::VillageHallExteriorHalfWidth + 4, Game::VillageHallExteriorHalfDepth + 4});
        const IsometricView::Point footprint{Game::VillageHallExteriorHalfWidth, Game::VillageHallExteriorHalfDepth};
        const double feetX = (width * .5 - point.x) / zoom;
        const double feetY = (height * IsometricView::AnchorY - point.y) / zoom;
        const float opacity = feetY >= IsometricView::GroundFrontEdge(feetX, footprint) ? 1.f :
            SceneryOpacity(point, (float)bounds.x,
                Game::VillageHallExteriorHeight * IsometricView::HeightScale + (float)bounds.y, (float)bounds.y);
        r.CachedMesh(Renderer::MeshKind::VillageBuilding, 1030, (float)point.x, (float)point.y,
            zoom, opacity, [this]
            {
                GameScene mesh(r, world);
                mesh.zoom = 1.f;
                constexpr float x = Game::VillageHallExteriorHalfWidth;
                constexpr float y = Game::VillageHallExteriorHalfDepth;
                constexpr float wallHeight = 78;
                constexpr float ridge = Game::VillageHallExteriorHeight;
                const Color darkStone(.36f, .36f, .33f), stone(.62f, .59f, .51f);
                const Color timber(.23f, .16f, .12f), gold(.86f, .67f, .34f), roofTrim(.23f, .34f, .38f);

                constexpr float door = 19;
                auto front = [&](float left, float bottom, float right, float top, Color color)
                {
                    mesh.Surface({left, -y, bottom}, {right, -y, bottom}, {right, -y, top}, {left, -y, top}, color);
                };
                mesh.Surface({-x, y, 0}, {-x, -y, 0}, {-x, -y, wallHeight}, {-x, y, wallHeight}, darkStone);
                front(-x, 0, -door, wallHeight, stone);
                front(door, 0, x, wallHeight, stone);
                front(-door, 52, door, wallHeight, stone);
                front(-door, 0, door, 52, Color(.095f, .10f, .095f));
                mesh.Surface({-x, -y, wallHeight}, {-x, y, wallHeight}, {-x, 0, ridge}, darkStone);
                mesh.Surface({-x - 4, -y - 4, wallHeight}, {x + 4, -y - 4, wallHeight},
                             {x + 4, 0, ridge}, {-x - 4, 0, ridge}, Color(.25f, .39f, .44f));
                mesh.Surface({-x - 4, 0, ridge}, {x + 4, 0, ridge},
                             {x + 4, y + 4, wallHeight}, {-x - 4, y + 4, wallHeight}, Color(.16f, .28f, .32f));
                mesh.Edge({-x - 4, -y - 4, wallHeight}, {x + 4, -y - 4, wallHeight}, 5, timber);
                mesh.Edge({-x - 4, -y - 4, wallHeight}, {-x - 4, 0, ridge}, 4, roofTrim);
                mesh.Edge({-x - 4, 0, ridge}, {-x - 4, y + 4, wallHeight}, 4, roofTrim);
                mesh.Edge({-x - 4, 0, ridge}, {x + 4, 0, ridge}, 4, roofTrim);
                for (float z : {10.f, 24.f, 75.f})
                {
                    mesh.Edge({-x, y, z}, {-x, -y, z}, 3, timber);
                    const float edge = z < 52 ? door : 0;
                    mesh.Edge({-x, -y, z}, {-edge, -y, z}, 3, timber);
                    mesh.Edge({edge, -y, z}, {x, -y, z}, 3, timber);
                }
                for (float column : {-x + 3, -30.f, 30.f, x - 3})
                {
                    mesh.Edge({column, -y, 3}, {column, -y, 81}, 7, timber);
                }

                mesh.Edge({-door, -y, 0}, {-door, -y, 52}, 5, timber);
                mesh.Edge({door, -y, 0}, {door, -y, 52}, 5, timber);
                mesh.Edge({-door, -y, 52}, {door, -y, 52}, 5, timber);
                front(-25, 56, 25, 72, timber);
                for (float window : {-50.f, 50.f})
                {
                    front(window - 13, 31, window + 13, 65, timber);
                    front(window - 10, 34, window + 10, 62, gold);
                    mesh.Edge({window - 11, -y, 48}, {window + 11, -y, 48}, 3, timber);
                    mesh.Edge({window, -y, 33}, {window, -y, 63}, 3, timber);
                }
            });
        const auto plaque = IsometricView::Project({0, -Game::VillageHallExteriorHalfDepth, 63});
        if (opacity > .6f)
        {
            r.Text((float)(point.x + plaque.x * zoom - 28), (float)(point.y + plaque.y * zoom - 10),
                   L"\uc8fc\ubbfc\uc13c\ud130", PixelUi::Gold(), 14);
        }
    }

    bool DrawHallAsset(const char* asset, Game::Vec point)
    {
        Art::DrawRequest request;
        request.assets = {asset};
        request.x = (float)point.x;
        request.y = (float)point.y;
        request.scale = zoom;
        request.unitsPerMeter = 20;
        // A large floor triangle can intersect the projected trim and rugs.
        // Resolve each fragment against the mesh's real depth instead of sorting whole triangles.
        request.pixelDepth = true;
        return Art::Draw(r, request);
    }

    void SyncHallInterior(ActorId scenery, int village)
    {
        const auto hall = Game::VillageHallCenter(village);
        auto& floor = Place(graph, {VillageHallInteriorNode, village}, scenery, hall, 0,
            [this](int)
            {
                const auto p = Project({});
                if (DrawHallAsset("SM_ENV_Hall_Interior", p))
                {
                    return;
                }
                r.CachedMesh(Renderer::MeshKind::VillageBuilding, 1021, (float)p.x, (float)p.y, zoom, 1.f, [this]
                    {
                        GameScene mesh(r, world);
                        mesh.zoom = 1.f;
                        constexpr double w = Game::VillageHallHalfWidth, d = Game::VillageHallHalfDepth;
                        const Color wood(.42f, .30f, .21f), stone(.61f, .56f, .46f);
                        auto plane = [&](double x1, double y1, double x2, double y2, double z, Color color)
                        {
                            mesh.Surface({x1, y1, z}, {x2, y1, z}, {x2, y2, z}, {x1, y2, z}, color);
                        };
                        plane(-w, -d, w, d, 0, wood);
                        for (double x = -w + 8; x < w; x += 12)
                        {
                            mesh.Edge({x, -d, 0}, {x, d, 0}, 1, Color(.30f, .22f, .16f));
                        }
                        plane(-26, -d, 26, 41, .5, Color(.30f, .38f, .42f));
                        plane(76, -66, 136, 64, .5, Color(.39f, .32f, .25f));
                        mesh.Edge({77, -65, 1}, {77, 63, 1}, 2, Color(.65f, .51f, .32f));
                        mesh.Edge({135, -65, 1}, {135, 63, 1}, 2, Color(.65f, .51f, .32f));
                        for (const auto& wall : Game::VillageHallWalls)
                        {
                            const double l = wall.x - wall.halfWidth, r = wall.x + wall.halfWidth;
                            const double f = wall.y - wall.halfDepth, b = wall.y + wall.halfDepth;
                            const double h = wall.height;
                            plane(l, f, r, b, h, stone);
                            mesh.Surface({l, f, 0}, {r, f, 0}, {r, f, h}, {l, f, h}, Color(.43f, .38f, .32f));
                            mesh.Surface({l, b, 0}, {l, f, 0}, {l, f, h}, {l, b, h}, Color(.37f, .33f, .28f));
                        }
                    });
            }, ActorLayer::Ground);
        floor.order = 2;

        for (int i = 0; i <= Game::VillageHallSeatCount; ++i)
        {
            const auto fixture = i == 0 ? Game::VillageHallCounter : Game::VillageHallChair(i - 1);
            const auto at = Game::VillageHallPoint(village, fixture.x, fixture.y);
            auto& furniture = Place(graph, {VillageHallFurnitureNode, village, i}, scenery, at, i,
                [this](int kind)
                {
                    const auto p = Project({});
                    const char* asset = kind == 0 ? "SM_ENV_Hall_Counter" : "SM_ENV_Hall_Chair";
                    if (!DrawHallAsset(asset, p))
                    {
                        r.CachedMesh(Renderer::MeshKind::VillageBuilding, kind == 0 ? 1012 : 1013, (float)p.x, (float)p.y,
                        zoom, 1.f, [this, kind]
                        {
                            GameScene mesh(r, world);
                            mesh.zoom = 1.f;
                            if (kind == 0)
                            {
                                const auto prop = Game::VillageHallCounter;
                                mesh.Prism((float)prop.halfWidth, (float)prop.halfDepth, (float)prop.height,
                                           Color(.32f, .22f, .15f), Color(.46f, .32f, .22f), Color(.64f, .46f, .29f));
                                mesh.Surface({-9, -3, 25}, {7, -3, 25}, {7, 4, 25}, {-9, 4, 25}, Color(.86f, .80f, .65f));
                            }
                            else
                            {
                                const auto chair = Game::VillageHallChair(0);
                                const double x = chair.halfWidth, y = chair.halfDepth, seat = chair.height;
                                const Color timber(.50f, .33f, .20f), cushion(.47f, .30f, .24f);
                                for (const double side : {-y + 1, y - 1})
                                {
                                    mesh.Edge({-x + 1, side, 0}, {-x + 1, side, seat}, 3, timber);
                                    mesh.Edge({x - 1, side, 0}, {x - 1, side, seat + 13}, 3, timber);
                                }
                                mesh.Surface({-x, -y, seat}, {x, -y, seat}, {x, y, seat}, {-x, y, seat}, cushion);
                                mesh.Surface({x - 1, -y, seat + 6}, {x - 1, y, seat + 6},
                                             {x - 1, y, seat + 13}, {x - 1, -y, seat + 13}, timber);
                            }
                        });
                    }
                    if (kind == 0 || kind == 2)
                    {
                        r.Text((float)p.x - 27, (float)p.y - (kind == 0 ? 46 : 43) * zoom,
                               kind == 0 ? L"\uc548\ub0b4\ub370\uc2a4\ud06c" : L"\ud734\uac8c\uacf5\uac04", PixelUi::Gold(), 13);
                    }
                });
            furniture.depthOffset = RegisterBuildingFootprint(Project(at), {fixture.halfWidth, fixture.halfDepth});
        }
    }

    void SyncVillageHall(ActorId scenery, int village)
    {
        const auto hall = Game::VillageHallExterior(village);
        const auto screen = Project(hall);
        const auto bounds = IsometricView::GroundHalfExtents({Game::VillageHallExteriorHalfWidth + 5, Game::VillageHallExteriorHalfDepth + 67});
        if (screen.x < -bounds.x * zoom || screen.x > width + bounds.x * zoom ||
            screen.y < -bounds.y * zoom || screen.y > height + (bounds.y + Game::VillageHallExteriorHeight * IsometricView::HeightScale) * zoom)
        {
            return;
        }

        auto& court = Place(graph, {VillageHallCourtNode, village}, scenery,
            {hall.x, hall.y - Game::VillageHallExteriorHalfDepth - 31}, 0,
            [this](int)
            {
                const auto point = Project({});
                r.CachedMesh(Renderer::MeshKind::VillageBuilding, 1034, (float)point.x, (float)point.y, zoom, 1.f, [this]
                    {
                        GameScene mesh(r, world);
                        mesh.zoom = 1.f;
                        mesh.Surface({-72, -31, 0}, {72, -31, 0}, {72, 31, 0}, {-72, 31, 0}, Color(.42f, .40f, .33f));
                        for (int y = -28; y < 28; y += 14)
                        {
                            for (int x = -72; x < 72; x += 24)
                            {
                                const float tone = .49f + .018f * (Game::Hash(x, y, 101) % 5);
                                mesh.Surface({(double)x, (double)y, 0}, {x + 23., (double)y, 0},
                                             {x + 23., y + 13., 0}, {(double)x, y + 13., 0},
                                             Color(tone, tone - .025f, tone - .075f));
                            }
                        }
                    });
            }, ActorLayer::Ground);
        court.order = 1;

        auto& actor = Place(graph, {VillageHallNode, village}, scenery, hall, 0,
            [this](int) { DrawVillageHall(); });
        actor.depthOffset = RegisterBuildingFootprint(screen, {Game::VillageHallExteriorHalfWidth, Game::VillageHallExteriorHalfDepth});
    }

    void SyncHallVault(ActorId scenery, int village)
    {
        const auto vault = Game::VillageVaultCenter(village);
        auto& chest = Place(graph, {VillageTreasuryNode, village}, scenery, vault, village,
            [this](int index)
            {
                const auto point = Project({});
                if (!DrawHallAsset("SM_ENV_Hall_Vault", point))
                {
                    r.CachedMesh(Renderer::MeshKind::VillageBuilding, 1000, (float)point.x, (float)point.y,
                    zoom, 1.f, [this]
                    {
                        GameScene mesh(r, world);
                        mesh.zoom = 1.f;
                        const Color iron(.24f, .28f, .31f), gold(.77f, .57f, .25f);
                        mesh.Prism(Game::VillageVaultHalfWidth, Game::VillageVaultHalfDepth, Game::VillageVaultHeight,
                                   Color(.33f, .20f, .12f), Color(.46f, .29f, .16f), iron);
                        mesh.Edge({-20, -15, 13}, {20, -15, 13}, 2.5f, gold);
                        mesh.Edge({-20, 15, 13}, {-20, -15, 13}, 2.5f, gold);
                        mesh.Edge({-20, -15, 22}, {20, -15, 22}, 2.f, gold);
                        mesh.Edge({0, -15, 10}, {0, -15, 19}, 4.f, gold);
                    });
                }
                if (Game::Distance(world.player.p, Game::VillageVaultCenter(index)) <= 110)
                {
                    r.Text((float)point.x - 26 * zoom, (float)point.y - 44 * zoom,
                           L"\ub9c8\uc744 \uae08\uace0", PixelUi::Gold(), 13);
                }
            });
        chest.depthOffset = RegisterBuildingFootprint(Project(vault), {Game::VillageVaultHalfWidth, Game::VillageVaultHalfDepth});
    }

    void SyncVillages(ActorId scenery)
    {
        m_BuildingFootprints.clear();
        for (int village = 0; village < Society::VillageCount; ++village)
        {
            auto center = Game::VillageCenter(village);
            if (Game::Distance(center, world.player.p) > 2400)
            {
                continue;
            }
            SyncVillageProps(scenery, village);
            if (village < world.society.settledVillages)
            {
                SyncVillageHall(scenery, village);
            }
            Place(
                graph,
                {VillageNode, village},
                scenery,
                center,
                village,
                [this](int v)
                {
                    auto p = Project({});
                    r.Text(
                        (float)p.x - 38 * zoom,
                        (float)p.y + 35 * zoom,
                        Society::VillageName(v),
                        Color(.85f, .83f, .70f),
                        15
                    );
                },
                ActorLayer::Ground
            );
            for (int lot = 0; lot < Society::HousingCapacity; ++lot)
            {
                auto position = Game::HousePosition(village, lot);
                auto screen = Project(position);
                if (screen.x < -120 || screen.x > width + 120 || screen.y < -100 || screen.y > height + 160)
                {
                    continue;
                }
                auto& house = Place(
                    graph,
                    {HouseNode, village, lot},
                    scenery,
                    position,
                    lot,
                    [this, village](int plot)
                    {
                        DrawVillageBuilding(plot % 2, true);
                        if (Game::Distance(world.player.p, Game::HouseEntrance(village, plot)) < 90)
                        {
                            for (const auto& owner : world.npcs)
                            {
                                if (!owner.life.alive || owner.life.village != village || owner.life.houseLot != plot)
                                {
                                    continue;
                                }
                                auto p = Project({});
                                r.Text(
                                    (float)p.x - 35 * zoom,
                                    (float)p.y - 145 * zoom,
                                    owner.Name(),
                                    Color(.9f, .86f, .7f),
                                    12
                                );
                                break;
                            }
                        }
                    }
                );
                house.depthOffset = RegisterBuildingFootprint(screen, {Game::BuildingHalfWidth, Game::BuildingHalfDepth});
            }
            for (int building = 0; building < 3; ++building)
            {
                const auto position = Game::VillageBuilding(village, building);
                auto& actor = Place(
                    graph,
                    {BuildingNode, village, building},
                    scenery,
                    position,
                    building,
                    [this](int b)
                    {
                        DrawVillageBuilding(b);
                    }
                );
                actor.depthOffset = RegisterBuildingFootprint(
                    Project(position),
                    {building == 2 ? 25 : Game::BuildingHalfWidth, building == 2 ? 23 : Game::BuildingHalfDepth}
                );
            }
            for (int type = 0; type < 2; ++type)
            {
                Place(
                    graph,
                    {WorksiteNode, village, type},
                    scenery,
                    type == 0 ? Game::HuntingGround(village) : Game::MeditationGround(village),
                    type,
                    [this](int kind)
                    {
                        auto p = Project({});
                        float x = (float)p.x, y = (float)p.y;
                        Oval(x, y, 0, 0, 45, 21, Color(.33f, .37f, .29f, .65f), Color(.25f, .29f, .25f, 0));
                        if (kind == 0)
                        {
                            Stroke(x, y, -16, 0, -16, -32, 3, Color(.37f, .31f, .24f));
                            Stroke(x, y, 16, 0, 16, -32, 3, Color(.37f, .31f, .24f));
                            Stroke(x, y, -20, -30, 20, -30, 3, Color(.45f, .37f, .28f));
                            Tri(x,
                                y,
                                -12,
                                -29,
                                12,
                                -29,
                                0,
                                -7,
                                Color(.47f, .40f, .33f),
                                Color(.40f, .33f, .27f),
                                Color(.30f, .27f, .24f));
                        }
                        else if (Art::Environment(r, "SM_ENV_VR_AncientAltar", x, y, zoom, 24, 1, true))
                        {
                            DrawAltarFlame(24.f);
                        }
                        else
                        {
                            Oval(x, y, 0, -5, 15, 8, Color(.53f, .56f, .51f), Color(.31f, .36f, .34f));
                            Fire(x, y - 8 * zoom, true);
                        }
                        r.Text(
                            x - 24 * zoom,
                            y + 12 * zoom,
                            kind == 0 ? L"\uc0ac\ub0e5\ud130" : L"\uba85\uc0c1\ud130",
                            Color(.72f, .76f, .66f),
                            12
                        );
                    }
                );
            }
        }
    }

    void UpdateSociety(float dt, bool playerPresent, int conversationNpc = 0, bool playerAutoFire = false)
    {
        auto& simulation = simulationGraph.GetOrCreate<CallbackActor>({SimulationNode}, 0);
        simulation.renderable = false;
        simulation.update = [this, playerPresent, conversationNpc](float step)
        {
            Society::Update(world, step, playerPresent, conversationNpc);
        };
        simulationGraph.Update(dt);
        Wildlife::Update(world,dt,playerPresent);
        WorldCombat::Update(world, dt, playerPresent && playerAutoFire, conversationNpc);
    }

    Color Shade(Color c, float light, float alpha = 1)
    {
        return Color(c.r * light, c.g * light, c.b * light, c.a * alpha);
    }

    void Tri(float x, float y, float ax, float ay, float bx, float by, float cx, float cy, Color a, Color b, Color c)
    {
        r.Triangle(x + ax * zoom, y + ay * zoom, x + bx * zoom, y + by * zoom, x + cx * zoom, y + cy * zoom, a, b, c);
    }

    void Oval(float x, float y, float ax, float ay, float rx, float ry, Color a, Color b)
    {
        r.Ellipse(x + ax * zoom, y + ay * zoom, rx * zoom, ry * zoom, a, b);
    }

    void Stroke(float x, float y, float ax, float ay, float bx, float by, float size, Color c)
    {
        r.Line(x + ax * zoom, y + ay * zoom, x + bx * zoom, y + by * zoom, size * zoom, c);
    }

    void Shadow(float x, float y, float rx = 22, float ry = 9)
    {
        Oval(x, y, 10, 1, rx, ry, Color(0.025f, 0.028f, 0.025f, 0.42f), Color(0.025f, 0.028f, 0.025f, 0));
    }

    Color AbilityColor(Game::Ability a)
    {
        const Color colors[] = {
            Color(.65f, .29f, .25f),
            Color(.33f, .59f, .64f),
            Color(.59f, .48f, .63f),
            Color(.80f, .70f, .43f),
            Color(.57f, .61f, .61f),
            Color(.39f, .61f, .40f)
        };
        return colors[(int)a];
    }

    void Grass(unsigned seed)
    {
        auto p = Project({});
        unsigned variant = seed % 16;
        r.CachedMesh(
            Renderer::MeshKind::Grass,
            (std::uint64_t(IsometricView::MeshRevision) << 32) | variant,
            (float)p.x,
            (float)p.y,
            zoom,
            .85f,
            [this, variant]
            {
                // Five tapered, bent blades per cached tuft, with shaded roots and lighter tips.
                for (int blade = 0; blade < 5; ++blade)
                {
                    unsigned h = Game::Hash(variant, blade, 137);
                    double bx = (int)(h % 17) - 8;
                    double by = (int)((h / 17) % 13) - 6;
                    float height = 3.5f + (h / 221 % 7) * .65f;
                    float lean = ((int)(h / 1547 % 11) - 5) * .55f;
                    auto base = IsometricView::Project({bx, by, 0});
                    float x = (float)base.x, y = (float)base.y;
                    float midX = x + lean * .35f, midY = y - height * .6f;
                    Color root(.10f, .24f, .075f), middle(.20f, .37f, .11f);
                    Color tip(.32f + (variant % 3) * .015f, .49f, .18f);
                    r.Triangle(x - .7f, y, x + .7f, y, midX + .45f, midY, root, root, middle);
                    r.Triangle(x - .7f, y, midX + .45f, midY, midX - .45f, midY, root, middle, middle);
                    r.Triangle(midX - .45f, midY, midX + .45f, midY, x + lean, y - height, middle, middle, tip);
                }
            }
        );
    }

    void Rock(float x, float y, float scale, unsigned seed, float opacity = 1)
    {
        if (Art::Environment(r, "SM_ENV_Rock_02_Medium", x, y, zoom * scale, 20, opacity))
        {
            return;
        }
        r.CachedMesh(
            Renderer::MeshKind::Rock,
            seed % 9,
            x,
            y,
            zoom * scale,
            opacity,
            [this, seed]
            {
                GameScene mesh(r, world);
                mesh.zoom = 1;
                mesh.BuildRock(0, 0, 1, seed);
            }
        );
    }

    void BuildRock(float x, float y, float scale, unsigned seed, float opacity = 1)
    {
        float z = zoom;
        zoom *= scale;
        Color top(.49f, .50f, .46f, opacity), left(.32f, .35f, .33f, opacity), right(.23f, .26f, .25f, opacity);
        float peak = 12 + (seed % 9);
        Tri(x, y, -14, 0, -11, -12, 0, -peak, left, top, top);
        Tri(x, y, -14, 0, 0, -peak, 6, -3, left, top, left);
        Tri(x, y, 0, -peak, 13, -9, 6, -3, top, right, left);
        Tri(x, y, 6, -3, 13, -9, 15, 2, left, right, right);
        Stroke(x, y, -8, -10, -1, -12, 0.65f, Shade(top, 1.25f));
        Stroke(x, y, 1, -11, 4, -7, 0.7f, Shade(right, .7f));
        zoom = z;
    }

    void Tree(float x, float y, unsigned seed, float alpha)
    {
        const char* ids[] =
            {"SM_ENV_Tree_01_Oak", "SM_ENV_Tree_02_Pine", "SM_ENV_Tree_03_Dead", "SM_ENV_Tree_04_Young"};
        if (Art::Environment(r, ids[seed % 4], x, y, zoom, 26, alpha))
        {
            return;
        }
        Shadow(x, y, 40, 10);
        r.CachedMesh(
            Renderer::MeshKind::Tree,
            seed,
            x,
            y,
            zoom,
            alpha,
            [this, seed]
            {
                GameScene mesh(r, world);
                mesh.zoom = 1;
                mesh.BuildTree(0, 0, seed, 1);
            }
        );
    }

    void BuildTree(float x, float y, unsigned seed, float alpha)
    {
        float h = 64 + (seed % 38);
        Color bark(.25f, .255f, .22f, alpha), light(.38f, .38f, .30f, alpha);
        Tri(x, y, -6, 2, -3, -h, 6, 0, bark, light, Shade(bark, .6f));
        Stroke(x, y, -1, -10, 1, -h + 8, 1.2f, light);
        for (int i = 0; i < 6; ++i)
        {
            float sign = (i % 2) ? 1.f : -1.f, base = -h * (.3f + i * .10f);
            float end = sign * (15 + (Game::Hash(seed, i, 6) % 15));
            Stroke(x, y, 0, base, end, base - 17, 3.4f - i * .35f, bark);
            Stroke(x, y, end, base - 17, end + sign * 8, base - 34, 1.2f, light);
            Stroke(x, y, end * .6f, base - 10, end * .6f - sign * 6, base - 26, .8f, bark);
        }
        for (int i = 0; i < 4; ++i)
        {
            Stroke(x, y, -4 + i * 3, 0, -16 + i * 11, 4 + (i % 2) * 2, 1.7f, bark);
        }
    }

    void Wall(float x, float y, unsigned seed, float alpha = 1)
    {
        if (Art::Environment(r, "SM_ENV_Ruin_02_WallBroken", x, y, zoom, 16, alpha))
        {
            return;
        }
        Shadow(x, y, 34, 11);
        r.CachedMesh(
            Renderer::MeshKind::Wall,
            (std::uint64_t(IsometricView::MeshRevision) << 32) | (seed % 9),
            x,
            y,
            zoom,
            alpha,
            [this, seed]
            {
                GameScene mesh(r, world);
                mesh.zoom = 1;
                mesh.BuildWall(seed, 1);
            }
        );
    }

    void BuildWall(unsigned seed, float alpha)
    {
        float height = 28 + seed % 3 * 5.f;
        Color front(.37f, .39f, .36f, alpha), top(.54f, .54f, .49f, alpha), side(.24f, .27f, .26f, alpha);
        Prism(20, 6, height, front, side, top);
        for (int row = 1; row <= 3; ++row)
        {
            double z = row * 8;
            Edge({-20, -6, z}, {20, -6, z}, .7f, Shade(side, .6f));
            Edge({-20, -6, z}, {-20, 6, z}, .7f, Shade(front, .6f));
            for (int col = 0; col < 3; ++col)
            {
                double x = -14 + col * 13 + row % 2 * 4;
                Edge({x, -6, z - 8}, {x, -6, z}, .6f, Shade(side, .6f));
            }
        }
        Edge({-20, -6, height}, {20, -6, height}, .9f, Shade(top, 1.15f));
        BuildRock(-22 * zoom, 4 * zoom, .6f, seed, alpha);
    }

    void SetNpcArt(Art::DrawRequest& request, const Game::Npc& npc) const
    {
        request.assets = npc.artParts.empty() ? Art::Assets().Recipe((unsigned)npc.id) : npc.artParts;
        request.style = Art::Styles::Npc((unsigned)npc.id);
        if (!npc.artParts.empty())
        {
            request.style.skin = (unsigned)npc.artPalettes[0];
            request.style.hair = (unsigned)npc.artPalettes[1];
            request.style.cloth = (unsigned)npc.artPalettes[2];
        }
        const auto* bow = Art::Assets().Part("Mainhand", 2);
        if (bow && Society::NpcRangedWeaponTier(world, npc) > 0)
        {
            const auto hand = std::find_if(request.assets.begin(), request.assets.end(), [](const std::string& id)
            {
                const auto* part = Art::Assets().Find(id);
                return part && part->slot == "Mainhand";
            });
            if (hand != request.assets.end()) *hand = bow->id;
            else request.assets.push_back(bow->id);
        }
    }

    void DrawNpcPortrait(const Game::Npc& npc, float x, float y, float scale, double time)
    {
        Art::DrawRequest portrait;
        SetNpcArt(portrait, npc);
        portrait.x = x;
        portrait.y = y;
        portrait.scale = scale;
        portrait.yaw = Art::FacingYaw(CharacterFacing::Front);
        portrait.clip = "Idle";
        portrait.seconds = time;
        portrait.pixelDepth = true;
        portrait.preciseDepth = true;
        portrait.deferAnimation = true;
        portrait.priorityAnimation = true;
        portrait.animationStream = (std::uint64_t(1) << 62) | (unsigned)npc.id;
        if (!Art::Draw(r, portrait))
        {
            CharacterMesh::Appearance appearance;
            appearance.facing = CharacterFacing::Front;
            appearance.pose = CharacterMotion::IdlePose;
            appearance.ability = (unsigned)npc.ability;
            appearance.armed = npc.archetype == 0;
            DrawPersonFallback(x, y, scale, appearance, 0);
        }
    }

    void Person(
        Game::Vec p,
        Game::Ability ability,
        bool player,
        int archetype = 6,
        int id = 0,
        bool crossbow = false,
        bool child = false,
        const CharacterMotion* motion = nullptr,
        float hitFlash = 0,
        const LevelOne::Session* encounter = nullptr,
        bool seated = false
    )
    {
        Game::Vec screen = Project(p);
        float scale = zoom * (child ? .65f : 1.f);
        const float margin = 180 * scale;
        if (!r.VisibleRect((float)screen.x-margin, (float)screen.y-margin,
                           (float)screen.x+margin, (float)screen.y+margin)) return;
        CharacterMesh::Appearance appearance;
        appearance.facing = player ? playerMotion.facing : CharacterFacing::Front;
        appearance.pose = player ? playerMotion.Pose() : CharacterMotion::IdlePose;
        if (motion && !player)
        {
            appearance.facing = motion->facing;
            appearance.pose = motion->Pose();
        }
        appearance.ability = (unsigned)ability;
        appearance.player = player;
        appearance.crossbow = crossbow;
        appearance.armed = !player && archetype == 0;
        float x = (float)screen.x, y = (float)screen.y;
        Art::DrawRequest imported;
        const auto* resident = !player && (!cameraOverride || m_HallView) && id > 0 && id <= (int)world.npcs.size()
            ? &world.npcs[id - 1] : nullptr;
        if (resident)
        {
            SetNpcArt(imported, *resident);
        }
        else if (player)
        {
            SetPlayerArt(imported);
        }
        else
        {
            imported.assets = Art::Assets().Recipe((unsigned)id);
            imported.style = Art::Styles::Npc((unsigned)id);
        }
        imported.hitFlash = hitFlash;
        imported.x = x;
        imported.y = y;
        imported.scale = scale;
        imported.yaw = Art::FacingYaw(appearance.facing);
        const auto* locomotion = player ? &playerMotion : motion;
        const bool moving = locomotion && locomotion->moving;
        const bool collapsed = player && playerCollapsed && (!cameraOverride || m_HallView);
        const float shotTime = resident ? resident->monsterShotAnimation :
            !player ? 0.f : encounter ? encounter->playerShotAnimation :
            cameraOverride && !m_HallView ? 0.f : world.worldAttackAnimation;
        const bool shooting = shotTime > 0 && !collapsed && !seated;
        imported.clip = locomotion ? locomotion->Clip(shooting) : "Idle";
        imported.normalizedTime = moving;
        imported.seconds = moving ? locomotion->ClipPhase() : world.time;
        if (seated)
        {
            CharacterMotion chairFacing;
            chairFacing.Update(-1, 0, 0, 0);
            imported.yaw = Wildlife::Yaw({-1, 0});
            imported.seated = true;
            imported.clip = "Idle";
            imported.seconds = 0;
            appearance.facing = chairFacing.facing;
            appearance.pose = CharacterMotion::SeatedPose;
        }
        if (collapsed)
        {
            imported.lyingDown = true;
            imported.seconds = 0;
        }
        else if (resident && Society::IsWildlifeKnockbackActive(*resident))
        {
            imported.clip = "Hit";
            imported.loop = false;
            imported.normalizedTime = true;
            imported.seconds = 1.f - hitFlash;
        }
        else if (shooting && !moving)
        {
            const auto aim = resident ? resident->monsterShotAim :
                encounter ? Game::Vec(encounter->playerShotAim.x, encounter->playerShotAim.y) : world.worldAttackAim;
            imported.loop = false;
            imported.normalizedTime = true;
            imported.seconds = 1 - shotTime / LevelOne::ShotAnimationDuration;
            imported.yaw = Wildlife::Yaw(aim);
        }
        // Cache geometry by pose, but retain asynchronous fallback poses per actor.
        imported.animationStream = player ? 1 : 2 + (std::uint64_t)(unsigned)id;
        imported.deferAnimation = !imported.lyingDown && !seated;
        imported.priorityAnimation = player;
        imported.pixelDepth = true;
        imported.preciseDepth = true;
        if (Art::Draw(r, imported))
        {
            return;
        }
        DrawPersonFallback(x, y, scale, appearance, hitFlash);
    }

    void DrawPersonFallback(float x, float y, float scale, const CharacterMesh::Appearance& appearance, float hitFlash)
    {
        r.Ellipse(
            x + 12 * scale,
            y + 5 * scale,
            25 * scale,
            8 * scale,
            Color(.02f, .025f, .025f, .23f),
            Color(.02f, .025f, .025f, 0)
        );
        r.Ellipse(
            x,
            y + scale,
            8 * scale,
            3.5f * scale,
            Color(.015f, .019f, .019f, .48f),
            Color(.02f, .025f, .025f, 0)
        );
        r.CachedMesh(
            Renderer::MeshKind::Character,
            CharacterMesh::Key(appearance),
            x,
            y,
            scale,
            1,
            [this, appearance]
            {
                const auto vertices = CharacterMesh::Build(appearance);
                for (size_t i = 0; i < vertices.size(); i += 3)
                {
                    const auto& a = vertices[i];
                    const auto& b = vertices[i + 1];
                    const auto& c = vertices[i + 2];
                    r.Triangle(
                        a.x,
                        a.y,
                        b.x,
                        b.y,
                        c.x,
                        c.y,
                        Color(a.r, a.g, a.b, a.a),
                        Color(b.r, b.g, b.b, b.a),
                        Color(c.r, c.g, c.b, c.a)
                    );
                }
            },
            true, nullptr, false, hitFlash
        );
    }

    void Fire(float x, float y, bool burning)
    {
        Shadow(x, y, 26, 9);
        Stroke(x, y, -12, 2, 12, -4, 4, Color(.25f, .20f, .14f));
        Stroke(x, y, -10, -5, 13, 3, 4, Color(.32f, .27f, .17f));
        for (int i = 0; i < 7; ++i)
        {
            float a = i * 6.283f / 7;
            Rock(x + std::cos(a) * 17 * zoom, y + std::sin(a) * 7 * zoom, .3f, i + 11);
        }
        if (!burning)
        {
            return;
        }
        FireFlame(x, y);
    }

    void FireFlame(float x, float y, float size = 1)
    {
        Oval(x, y, 0, 0, 55 * size, 22 * size, Color(.90f, .46f, .15f, .18f), Color(.8f, .4f, .1f, 0));
        for (int i = 0; i < 5; ++i)
        {
            float flicker = (float)std::sin(world.time * 7 + i * 2) * 3;
            float dx = (i - 2) * 3.f;
            Oval(x, y, dx * size, (-9 - flicker) * size, 5 * size, (12 + flicker) * size,
                 Color(5.0f, 2.8f, .65f, .9f), Color(.9f, .24f, .04f, 0));
        }
    }

    void DrawAltarFlame(float unitsPerMeter)
    {
        // EmberBowl center and ember surface in the altar GLB are (0, .86, .05).
        const auto bowl = Project({0, -.05 * unitsPerMeter});
        const float height = .86f * unitsPerMeter * IsometricView::HeightScale * zoom;
        FireFlame((float)bowl.x, (float)bowl.y - height, unitsPerMeter / 56.f);
    }

    void DrawSite(const Game::Site& site)
    {
        auto p = Project(site.p);
        float x = (float)p.x, y = (float)p.y;
        auto state = Game::State(world, site.key);
        if (Game::PilgrimDeparted(world, site))
        {
            const Color parchment(.73f, .62f, .43f);
            Oval(x, y, 0, 0, 13, 6, Color(.15f, .11f, .08f, .48f), Color(.15f, .11f, .08f, 0));
            Prism(9, 5, 2, Shade(parchment, .65f), Shade(parchment, .78f), parchment);
            Stroke(x, y, -3, -3, 3, -3, 2, Color(.38f, .19f, .18f));
            return;
        }
        Shadow(x, y, 36, 11);
        switch (site.kind)
        {
            case Game::Camp:
                if (Art::Environment(r, "SM_ENV_VR_RoadsideCamp", x, y, zoom, 32, 1, true))
                {
                    if (state.stage > 0)
                    {
                        const auto hearth = Project({.76 * 32, -.275 * 32});
                        FireFlame((float)hearth.x, (float)hearth.y);
                    }
                    break;
                }
                Tri(x,
                    y,
                    18,
                    -5,
                    37,
                    -47,
                    66,
                    -9,
                    Color(.34f, .36f, .32f),
                    Color(.52f, .53f, .45f),
                    Color(.25f, .28f, .26f));
                Tri(x,
                    y,
                    37,
                    -47,
                    66,
                    -9,
                    46,
                    -3,
                    Color(.47f, .47f, .39f),
                    Color(.25f, .27f, .23f),
                    Color(.17f, .19f, .17f));
                Stroke(x, y, 37, -49, 37, -5, 1.5f, Color(.31f, .27f, .21f));
                Stroke(x, y, 37, -47, 15, 4, 1, Color(.58f, .56f, .44f));
                Fire(x, y, state.stage > 0);
                break;
            case Game::Wounded:
                if (state.stage == 1)
                {
                    Person(site.p, site.ability, false, 1);
                }
                else if (!Art::Environment(r, "SM_NPC_VR_WoundedTraveler", x, y, zoom, 30, 1, true))
                {
                    Oval(x, y, 0, -3, 18, 6, Color(.24f, .29f, .28f), Color(.14f, .18f, .17f));
                    Oval(x, y, -12, -8, 5, 6, Color(.62f, .48f, .38f), Color(.31f, .30f, .25f));
                    Stroke(x, y, -4, -5, 8, -3, 4, Color(.39f, .19f, .16f));
                    Stroke(x, y, 12, -3, 25, 0, 4, Color(.19f, .21f, .20f));
                }
                break;
            case Game::Herb:
                if (world.time >= state.readyAt && Art::Environment(r, "SM_ENV_VR_Herbs", x, y, zoom, 45))
                {
                    break;
                }
                for (int i = 0; i < 11; ++i)
                {
                    float dx = (i - 5) * 2.4f, h = 5 + (i * 7 % 13);
                    Color leaf = world.time >= state.readyAt ? Color(.42f, .54f, .34f) : Color(.26f, .33f, .25f);
                    Stroke(x, y, dx, 1, dx - 3, -h, .8f, leaf);
                    if (world.time >= state.readyAt)
                    {
                        Oval(x, y, dx - 3, -h, 2.8f, 1.7f, Color(.65f, .65f, .52f), leaf);
                    }
                }
                break;
            case Game::Cache:
                if (Art::Environment(r, "SM_ENV_VR_SupplyCart", x, y, zoom, 32, 1, true))
                {
                    if (state.stage == 0)
                    {
                        Oval(x, y, 0, -32, 5, 4, Color(1.1f, .94f, .57f, .9f), Color(.54f, .51f, .40f, 0));
                    }
                    break;
                }
                Oval(x, y, -17, -9, 9, 11, Color(.14f, .16f, .15f), Color(.37f, .34f, .27f));
                Oval(x, y, -17, -9, 6, 8, Color(.20f, .24f, .21f), Color(.22f, .24f, .20f));
                Stroke(x, y, -17, -18, -17, 0, 1.4f, Color(.47f, .43f, .32f));
                Stroke(x, y, -24, -9, -10, -9, 1.4f, Color(.47f, .43f, .32f));
                for (int i = 0; i < 4; ++i)
                {
                    Stroke(x, y, -10, -7 - i * 4, 22, -13 - i * 4, 3, Color(.34f + i * .025f, .30f + i * .02f, .23f));
                }
                Stroke(x, y, 22, -13, 42, -7, 2, Color(.37f, .33f, .25f));
                if (state.stage == 0)
                {
                    Oval(x, y, 3, -26, 10, 6, Color(.54f, .51f, .40f), Color(.30f, .31f, .27f));
                }
                break;
            case Game::Relic:
                if (Art::Environment(r, "SM_ENV_VR_RelicPedestal", x, y, zoom, 28, 1, true))
                {
                    if (state.stage == 0)
                    {
                        const float top = y - .75f * 28 * IsometricView::HeightScale * zoom;
                        if (!Art::Environment(r, "SM_ENV_VR_RelicShard", x, top, zoom, 30, 1, true))
                        {
                            Oval(x, top, 0, -4, 3, 5, Color(1.4f, 1.7f, 1.2f, .9f), Color(.5f, .6f, .5f, 0));
                        }
                    }
                    break;
                }
                Wall(x - 10 * zoom, y, 21);
                Rock(x + 24 * zoom, y + 8 * zoom, .8f, 71);
                Stroke(x, y, -6, -26, 0, -18, 1, Color(.64f, .65f, .57f));
                Stroke(x, y, 0, -18, 6, -27, 1, Color(.64f, .65f, .57f));
                if (state.stage == 0)
                {
                    Oval(x, y, 0, -19, 3, 5, Color(1.4f, 1.7f, 1.2f, .9f), Color(.5f, .6f, .5f, 0));
                }
                break;
            case Game::Shrine:
                if (Art::Environment(r, "SM_ENV_VR_AncientAltar", x, y, zoom, 28, 1, true))
                {
                    if (state.stage > 0)
                    {
                        DrawAltarFlame(28.f);
                    }
                    break;
                }
                Wall(x - 22 * zoom, y, 7);
                Wall(x + 22 * zoom, y, 9);
                Tri(x,
                    y,
                    -46,
                    -35,
                    0,
                    -68,
                    46,
                    -35,
                    Color(.29f, .33f, .32f),
                    Color(.56f, .56f, .50f),
                    Color(.31f, .35f, .33f));
                Tri(x,
                    y,
                    -30,
                    -36,
                    0,
                    -56,
                    30,
                    -36,
                    Color(.20f, .25f, .23f),
                    Color(.25f, .29f, .26f),
                    Color(.20f, .25f, .23f));
                Rock(x, y + 3 * zoom, 1.1f, 19);
                if (state.stage > 0)
                {
                    Fire(x, y - 12 * zoom, true);
                }
                break;
        }
    }

    void RenderHome(bool playerSleeping)
    {
        const auto home = Game::PlayerHome(world);
        const float oldZoom = zoom;
        const bool oldOverride = cameraOverride;
        const auto oldCamera = camera;
        zoom = HomeZoom();
        cameraOverride = true;
        camera = {};
        r.SetTerrainProfile(0, 0, zoom, false, 0);
        r.Rect(0, 0, (float)width, (float)height, Color(.09f, .073f, .063f));

        const auto screen = [this](IsometricView::Vertex v)
        {
            auto p = Project({v.x, v.y});
            p.y -= v.z * IsometricView::HeightScale * zoom;
            return p;
        };
        const auto quad = [&](IsometricView::Vertex a, IsometricView::Vertex b, IsometricView::Vertex c,
                              IsometricView::Vertex d, Color color)
        {
            auto p = screen(a), q = screen(b), s = screen(c), t = screen(d);
            r.Triangle((float)p.x, (float)p.y, (float)q.x, (float)q.y, (float)s.x, (float)s.y, color, color, color);
            r.Triangle((float)p.x, (float)p.y, (float)s.x, (float)s.y, (float)t.x, (float)t.y, color, color, color);
        };
        const auto block = [&](Game::Vec p, double w, double d, double base, double height, Color color)
        {
            const double l = p.x - w, rgt = p.x + w, front = p.y - d, back = p.y + d, z = base + height;
            quad({l, front, base}, {rgt, front, base}, {rgt, front, z}, {l, front, z}, Shade(color, .68f));
            quad({l, back, base}, {l, front, base}, {l, front, z}, {l, back, z}, Shade(color, .82f));
            quad({l, front, z}, {rgt, front, z}, {rgt, back, z}, {l, back, z}, color);
        };
        const Color oak(.40f, .267f, .167f), wood(.47f, .32f, .21f), iron(.32f, .26f, .19f);
        const double w = home.halfWidth, d = home.halfDepth;
        quad({-w, -d, 0}, {w, -d, 0}, {w, d, 0}, {-w, d, 0}, oak);
        for (double yy = -d + 10; yy < d; yy += 18)
        {
            const auto a = screen({-w, yy, 0}), b = screen({w, yy, 0});
            r.Line((float)a.x, (float)a.y, (float)b.x, (float)b.y, 1, Shade(oak, .64f));
        }
        quad({-w, d, 0}, {w, d, 0}, {w, d, 57}, {-w, d, 57}, Color(.48f, .411f, .330f));
        quad({w, d, 0}, {w, -d, 0}, {w, -d, 57}, {w, d, 57}, Color(.35f, .295f, .237f));
        quad({-w, d, 45}, {w, d, 45}, {w, d, 51}, {-w, d, 51}, Shade(wood, .60f));
        quad({w, d, 45}, {w, -d, 45}, {w, -d, 51}, {w, d, 51}, Shade(wood, .51f));
        block({0, -d + 13}, 25, 12, 0, 1, Color(.32f, .215f, .15f));

        const auto* spouse = Game::Spouse(world);
        const bool spousePresent = spouse && Game::Distance(spouse->p, Game::PlayerHouseEntrance()) <= 13;
        const bool spouseSleeping = spousePresent && (playerSleeping || Game::ResidentIndoors(world, *spouse));
        const auto sleeper = [&](double offset, const Game::Npc* npc)
        {
            Art::DrawRequest art;
            if (npc) SetNpcArt(art, *npc);
            else
            {
                SetPlayerArt(art);
            }
            const auto bed = home.Bed();
            const auto p = screen({bed.x + offset, bed.y - 24, 16});
            art.x = (float)p.x;
            art.y = (float)p.y;
            art.scale = zoom;
            art.unitsPerMeter = 27;
            art.clip = "Idle";
            art.lyingDown = true;
            art.pixelDepth = true;
            Art::Draw(r, art);
        };
        struct Object
        {
            Game::Vec position;
            int kind;
        };
        Object objects[] = {{home.Bed(),0}, {home.Desk(),1}, {home.Chair(),2},
                            {world.player.roomPosition,3}, {{26, -11},4}};
        std::sort(std::begin(objects), std::end(objects), [&](const Object& a, const Object& b)
        {
            return Project(a.position).y < Project(b.position).y;
        });
        for (const auto& object : objects)
        {
            const auto p = object.position;
            switch (object.kind)
            {
                case 0:
                {
                    const double half = home.married ? 37 : 23;
                    block(p, half, 32, 0, 11, wood);
                    block({p.x, p.y + 28}, half, 4, 11, 16, oak);
                    block(p, half - 2, 29, 11, 6, Color(.77f, .68f, .52f));
                    block({p.x, p.y - 9}, half - 2, 20, 17, 3, Color(.37f, .25f, .23f));
                    const double split = home.married ? 16 : 0;
                    block({p.x - split, p.y + 19}, 11, 7, 17, 2, Color(.85f, .76f, .61f));
                    if (home.married)
                    {
                        block({p.x + split, p.y + 19}, 11, 7, 17, 2, Color(.85f, .76f, .61f));
                    }
                    if (playerSleeping) sleeper(-split, nullptr);
                    if (spouseSleeping) sleeper(split, spouse);
                    break;
                }
                case 1:
                    block({p.x - 21, p.y}, 3, 10, 0, 23, wood);
                    block({p.x + 21, p.y}, 3, 10, 0, 23, wood);
                    block(p, 27, 12, 23, 5, wood);
                    block({p.x + 12, p.y + 2}, 6, 5, 28, 2, Color(.64f, .53f, .37f));
                    break;
                case 2:
                    block(p, 8, 8, 0, 12, oak);
                    block(p, 10, 10, 12, 3, wood);
                    block({p.x, p.y - 8}, 9, 2, 15, 15, iron);
                    break;
                case 3:
                    if (!playerSleeping) Person(p, world.player.ability, true);
                    break;
                case 4:
                    if (spousePresent && !spouseSleeping)
                    {
                        const auto at = Project(p);
                        DrawNpcPortrait(*spouse, (float)at.x, (float)at.y, zoom, world.time);
                    }
                    break;
            }
        }
        r.Flush();
        zoom = oldZoom;
        cameraOverride = oldOverride;
        camera = oldCamera;
    }

    void RenderHall(int village)
    {
        const auto oldCamera = camera;
        const auto oldZoom = zoom;
        const bool oldOverride = cameraOverride;
        zoom = HallZoom();
        camera = Game::VillageHallCamera(world.player.p, village, width, height, zoom);
        cameraOverride = true;
        m_HallView = true;
        r.Rect(0, 0, (float)width, (float)height, Color(.047f, .040f, .036f));
        Render(-1, -1, {});
        m_HallView = false;
        cameraOverride = oldOverride;
        zoom = oldZoom;
        camera = oldCamera;
    }

    void Render(int targetKind, int targetIndex, const std::vector<Game::Site>& sites)
    {
        graph.BeginSync();
        auto root = graph.Group({Root}).Id();
        auto scenery = graph.Group({Scenery}, root).Id();
        const int hall = Game::VillageHallAt(world.player.p);
        r.SetTerrainProfile((float)world.player.p.x, (float)world.player.p.y, zoom, false, 0.f);
        if (m_HallView)
        {
            m_BuildingFootprints.clear();
            SyncHallInterior(scenery, hall);
            SyncHallVault(scenery, hall);
        }
        else
        {
            SyncWorldGround(scenery);
            SyncVillages(scenery);
            const auto home = Game::PlayerHouseCenter();
            if (Game::Distance(home, world.player.p) < 1400)
            {
                auto& actor = Place(graph, {PlayerHomeNode}, scenery, home, 0,
                    [this](int) { DrawPlayerHouse(); });
                actor.depthOffset = RegisterBuildingFootprint(Project(home), {39, 35});
            }
        }
        auto& player = SyncCharacters();
        player.depthOffset = CharacterSceneryDepth(world.player.p, hall, Game::ActiveHallSeat(world.player));
        if (!m_HallView) Place(graph,{PlayerRangeNode},root,world.player.p,WorldCombat::Range(world),
            [this](float radius)
            {
                auto previous=Project({radius,0});
                for(int i=1;i<=64;++i)
                {
                    double angle=i*6.283185307179586/64;
                    auto next=Project({std::cos(angle)*radius,std::sin(angle)*radius});
                    r.Line((float)previous.x,(float)previous.y,(float)next.x,(float)next.y,1.2f,
                           Color(.73f,.79f,.63f,.36f));
                    previous=next;
                }
            },ActorLayer::Ground);
        for(size_t i=0;i<world.worldShots.size();++i)
        {
            const auto& shot=world.worldShots[i];
            if (Game::VillageHallAt({shot.p.x, shot.p.y}) != hall) continue;
            Place(graph,{WorldShotNode,(std::int64_t)i},root,{shot.p.x,shot.p.y},shot,
                [this](const Game::WorldProjectile& p)
                {
                    const auto head = Project({});
                    const auto tail = Project({-p.direction.x * 16, -p.direction.y * 16});
                    const float height = 26 * zoom;
                    const auto* shooter = Society::Find(world, p.ownerNpcId);
                    const bool upgraded = shooter && Society::NpcRangedWeaponTier(world, *shooter) >= 3;
                    r.ProjectileGlow((float)tail.x, (float)tail.y - height, (float)head.x, (float)head.y - height,
                                     8 * zoom, upgraded ? Color(.44f, .83f, 1.f) : Color(1.f, .66f, .22f));
                },ActorLayer::Effects);
        }
        for(const auto& animal:world.wildlife)
        {
            if(animal.health<=0 || Game::Distance(animal.actor.p,world.player.p)>1200 ||
               Game::VillageHallAt(animal.actor.p) != hall)continue;
            auto& actor=Place(graph,{AnimalNode,animal.actor.id},root,animal.actor.p,animal,
                [this](const Game::Animal& a)
                {
                    auto p=Project({});
                    Art::DrawRequest request;
                    request.assets={Wildlife::Asset(a.species)};
                    request.clip=a.actor.motion.Clip();
                    request.normalizedTime=a.moving;
                    request.seconds=a.moving?a.actor.motion.ClipPhase():world.time;
                    request.x=(float)p.x;request.y=(float)p.y;
                    request.scale=a.disasterBoss ? 2.2f * zoom : zoom;
                    request.yaw=a.yaw;request.pixelDepth=true;request.deferAnimation=true;
                    request.hitFlash=a.hitFlash/Society::HitFlashDuration;
                    request.animationStream=1000000+a.actor.id;
                    if (a.disasterBoss)
                    {
                        r.Ellipse((float)p.x, (float)p.y + 5 * zoom, 42 * zoom, 16 * zoom,
                                  Color(.75f, .11f, .06f, .42f), Color(.53f, .06f, .03f, 0.f));
                    }
                    Art::Draw(r,request);
                    if(a.hitFlash>0)
                        r.Ellipse((float)p.x,(float)p.y-28*zoom,12*zoom,12*zoom,
                                  Color(1,.9f,.45f,a.hitFlash*3),Color(1,.5f,.15f,0));
                    if (a.disasterBoss)
                    {
                        r.Rect((float)p.x - 49 * zoom, (float)p.y - 123 * zoom, 98 * zoom, 5 * zoom, PixelUi::Inset());
                        r.Rect((float)p.x - 49 * zoom, (float)p.y - 123 * zoom,
                               98 * zoom * Wildlife::HealthRatio(a), 5 * zoom, PixelUi::Health());
                        r.Text((float)p.x - 38 * zoom, (float)p.y - 146 * zoom, L"\uc7ac\ud574\uc758 \uac70\uc218", PixelUi::Gold(), 16);
                    }
                    else if(a.chasing || a.health<a.maxHealth)
                    {
                        r.Rect((float)p.x-18*zoom,(float)p.y-52*zoom,36*zoom,3*zoom,Color(.12f,.12f,.12f));
                        r.Rect((float)p.x-18*zoom,(float)p.y-52*zoom,36*zoom*Wildlife::HealthRatio(a),3*zoom,Color(.8f,.3f,.25f));
                    }
                });
            actor.streamed=true;
        }
        if (m_HallView)
        {
            graph.EndSync();
            RenderGraph(graph);
            return;
        }
        int radius = (int)((width * .5f + height) / zoom / 64) + 6;
        int tx = (int)std::floor(world.player.p.x / 32), ty = (int)std::floor(world.player.p.y / 32);
        for (int y = ty - radius; y <= ty + radius; ++y)
        {
            for (int x = tx - radius; x <= tx + radius; ++x)
            {
                Game::Vec position(x * 32.0 + 16, y * 32.0 + 16);
                auto screen = Project(position);
                if (screen.x < -90 || screen.x > width + 90 || screen.y < -50 || screen.y > height + 150)
                {
                    continue;
                }
                if (Game::Obstacle(x, y))
                {
                    unsigned seed = Game::Hash(x, y, 37);
                    auto& obstacle = Place(
                        graph,
                        {ObstacleNode, x, y},
                        scenery,
                        position,
                        seed,
                        [this](unsigned seed)
                        {
                            DrawObstacle(seed);
                        }
                    );
                    obstacle.depthOffset =
                        (seed / 101) % 3 == 2 ? IsometricView::GroundHalfExtents({20, 6}).y * zoom : 0;
                }
            }
        }
        ActorId target = 0;
        for (size_t i = 0; i < sites.size(); ++i)
        {
            const auto& site = sites[i];
            if (!Story::SiteAvailable(world, site)) continue;
            auto& actor = Place(
                graph,
                {SiteNode, site.key.first, site.key.second},
                scenery,
                site.p,
                site,
                [this](Game::Site data)
                {
                    data.p = {};
                    DrawSite(data);
                }
            );
            if (targetKind == 1 && targetIndex == (int)i)
            {
                target = actor.Id();
            }
        }
        if (targetKind == 2 && targetIndex >= 0 && targetIndex < (int)world.npcs.size())
        {
            const auto& npc = world.npcs[targetIndex];
            if (Game::Distance(npc.p, world.player.p) < 1400)
            {
                if (auto* actor = graph.Find(ActorKey{NpcNode, npc.id}))
                {
                    target = actor->Id();
                }
            }
        }
        if (target)
        {
            auto& marker = Place(
                graph,
                {TargetNode},
                target,
                {},
                0,
                [this](int)
                {
                    auto p = Project({});
                    r.Ellipse(
                        (float)p.x,
                        (float)p.y,
                        26 * zoom,
                        11 * zoom,
                        Color(.83f, .76f, .48f, .03f),
                        Color(.83f, .76f, .48f, .36f)
                    );
                },
                ActorLayer::Ground
            );
            marker.order = 1;
        }
        SyncRain(scenery);
        graph.EndSync();
        RenderGraph(graph);
    }

private:
    bool m_HallView = false;
    float m_HallZoomFactor = 1;
    struct BuildingFootprint
    {
        Game::Vec center;
        IsometricView::Point halfSize;
        IsometricView::Point screenHalfSize;
    };

    std::vector<BuildingFootprint> m_BuildingFootprints;

    // Reuse a small number of depth-sorted actors, even in a storm.
    struct RainBand
    {
        std::vector<Rain::Drop> drops;
        std::vector<size_t> buildings;
    };
    std::array<RainBand, 64> m_RainBands;

    void SyncRain(ActorId scenery)
    {
        if (!r.GetPostProcessing().enabled || Rain::Intensity(world.time, Game::WeatherAt(world.time)) <= 0)
        {
            return;
        }
        const auto origin = cameraOverride ? camera : world.player.p;
        const auto center = IsometricView::Project({origin.x, origin.y, 0});
        const double bandHeight = (height + 380 * zoom) / m_RainBands.size();
        for (auto& band : m_RainBands)
        {
            band.drops.clear();
            band.buildings.clear();
        }
        for (size_t i = 0; i < m_BuildingFootprints.size(); ++i)
        {
            const auto& rect = m_BuildingFootprints[i];
            const int first = (int)((rect.center.y - rect.screenHalfSize.y) / bandHeight);
            const int last = (int)((rect.center.y + rect.screenHalfSize.y) / bandHeight);
            for (int b = std::max(0, first); b <= last && b < (int)m_RainBands.size(); ++b)
            {
                m_RainBands[b].buildings.push_back(i);
            }
        }
        Rain::Sample(world.time, center, width, height, zoom, [&](const Rain::Drop& drop)
        {
            const int index = (int)(drop.groundY / bandHeight);
            if (index < 0 || index >= (int)m_RainBands.size()) return;
            auto& band = m_RainBands[index];
            // Reject landings inside walls. Drops behind buildings are occluded
            // by the normal actor sort, including those falling behind a roof.
            for (size_t id : band.buildings)
            {
                const auto& building = m_BuildingFootprints[id];
                const double dx = drop.x - building.center.x;
                const double dy = drop.groundY - building.center.y;
                if (std::abs(dx) > building.screenHalfSize.x || std::abs(dy) > building.screenHalfSize.y) continue;
                const auto local = IsometricView::GroundFromScreen({dx / zoom, dy / zoom});
                if (std::abs(local.x) <= building.halfSize.x && std::abs(local.y) <= building.halfSize.y) return;
            }
            band.drops.push_back(drop);
        });
        for (int i = 0; i < (int)m_RainBands.size(); ++i)
        {
            if (m_RainBands[i].drops.empty()) continue;
            const double depth = (i + .5) * bandHeight;
            const auto delta = IsometricView::GroundFromScreen({0, (depth - height * IsometricView::AnchorY) / zoom});
            Place(graph, {RainBandNode, i}, scenery, {origin.x + delta.x, origin.y + delta.y}, i,
                [this](int band)
                {
                    for (const auto& drop : m_RainBands[band].drops)
                    {
                        if (drop.splash < 0)
                        {
                            Rain::DrawStreak(r, drop.x - drop.elevation * drop.slope, drop.groundY - drop.elevation,
                                             drop.length, drop.slope, drop.scale, drop.alpha);
                        }
                        else
                        {
                            Rain::DrawSplash(r, drop.x, drop.groundY, drop.scale, drop.splash, drop.alpha);
                        }
                    }
                });
        }
    }

    double RegisterBuildingFootprint(Game::Vec center, IsometricView::Point halfSize)
    {
        const auto bounds = IsometricView::GroundHalfExtents(halfSize);
        m_BuildingFootprints.push_back({center, halfSize, {bounds.x * zoom, bounds.y * zoom}});
        return bounds.y * zoom;
    }

    double CharacterBuildingDepthOffset(Game::Vec feet) const
    {
        double offset = 0;
        for (const auto& building : m_BuildingFootprints)
        {
            const double dx = feet.x - building.center.x;
            const double dy = feet.y - building.center.y;
            if (std::abs(dx) > building.screenHalfSize.x || std::abs(dy) > building.screenHalfSize.y)
            {
                continue;
            }

            const double front = IsometricView::GroundFrontEdge(dx / zoom, building.halfSize) * zoom;
            if (dy >= front)
            {
                // The building is sorted by its nearest corner. Keep characters in front of the wall at their feet.
                offset = std::max(offset, building.screenHalfSize.y - dy + .05 + dy * .001);
            }
        }
        return offset;
    }

    double CharacterSceneryDepth(Game::Vec position, int hall, int seat) const
    {
        const auto screen = Project(position);
        const double buildings = CharacterBuildingDepthOffset(screen);
        if (seat < 0)
        {
            return buildings;
        }
        const auto chair = Game::VillageHallChair(seat);
        const auto bounds = IsometricView::GroundHalfExtents({chair.halfWidth, chair.halfDepth});
        const auto chairScreen = Project(Game::VillageHallChairPosition(hall, seat));
        return std::max(buildings, chairScreen.y - screen.y + bounds.y * zoom + .1);
    }

    int m_InspectedNpc = 0;
    const ActorTransform* m_ActorTransform = nullptr;
    float m_ProjectionZoom = 1;

    void DrawObstacle(unsigned seed)
    {
        auto p = Project({});
        switch ((seed / 101) % 3)
        {
            case 0:
                Tree((float)p.x, (float)p.y, seed, SceneryOpacity(p, 40, 120));
                break;
            case 1:
                Shadow((float)p.x, (float)p.y);
                Rock((float)p.x, (float)p.y, 1.15f, seed, SceneryOpacity(p, 20, 26));
                break;
            case 2: {
                auto bounds = IsometricView::GroundHalfExtents({20, 6});
                Wall((float)p.x, (float)p.y, seed, SceneryOpacity(p, (float)bounds.x, 60, (float)bounds.y));
                break;
            }
        }
    }
};
