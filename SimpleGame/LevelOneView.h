#pragma once
#include <cwchar>
#include "GameScene.h"
#include "LevelOne.h"
#include "CombatActors.h"
#include "PixelUi.h"

class LevelOneView
{
public:
    enum Command
    {
        None,
        TogglePause,
        Resume,
        SaveGame,
        Retry,
        Leave
    };

    GameScene& scene;
    LevelOne::Session& level;
    bool paused = false;

    LevelOneView(GameScene& renderer, LevelOne::Session& session)
        : scene(renderer),
          level(session)
    {
    }

    Game::Vec Project(LevelOne::Point p) const
    {
        return scene.Project(Game::Vec(p.x, p.y));
    }

    void Ring(LevelOne::Point p, float radius, Color color, float thickness = 1, int segments = 64)
    {
        Game::Vec previous = Project(LevelOne::Point(p.x + radius, p.y));
        for (int i = 1; i <= segments; ++i)
        {
            double a = i * 6.2831853 / segments;
            auto next = Project(LevelOne::Point(p.x + std::cos(a) * radius, p.y + std::sin(a) * radius));
            scene.r.Line((float)previous.x, (float)previous.y, (float)next.x, (float)next.y, thickness, color);
            previous = next;
        }
    }

    void Block(int x, int y)
    {
        auto p = Project({});
        unsigned variant = Game::Hash(x, y, level.seed) % 17;
        float h = (20 + variant) * IsometricView::HeightScale * scene.zoom;
        auto bounds = IsometricView::GroundHalfExtents({LevelOne::CellSize * .5, LevelOne::CellSize * .5});
        float depth = (float)bounds.y;
        float opacity = scene.SceneryOpacity(p, (float)bounds.x, h / scene.zoom + depth + 16, depth);
        scene.r.CachedMesh(
            Renderer::MeshKind::LevelBlock,
            (std::uint64_t(IsometricView::MeshRevision) << 32) | variant,
            (float)p.x,
            (float)p.y,
            scene.zoom,
            opacity,
            [this, variant]
            {
                float height = 20 + variant;
                float half = LevelOne::CellSize * .5f;
                Color top(.37f, .40f, .35f), front(.22f, .27f, .25f), side(.29f, .32f, .28f);
                GameScene mesh(scene.r, scene.world);
                mesh.zoom = 1;
                mesh.Prism(half, half, height, side, front, top);
            }
        );
        scene.Rock((float)p.x, (float)p.y - h, .7f, Game::Hash(x, y, 77), opacity);
        double half = LevelOne::CellSize * .5;
        auto edgeStart = IsometricView::Project({-half, -half, (double)(20 + variant)});
        auto edgeEnd = IsometricView::Project({half, -half, (double)(20 + variant)});
        scene.r.Line(
            (float)p.x + (float)edgeStart.x * scene.zoom,
            (float)p.y + (float)edgeStart.y * scene.zoom,
            (float)p.x + (float)edgeEnd.x * scene.zoom,
            (float)p.y + (float)edgeEnd.y * scene.zoom,
            1,
            Color(.50f, .52f, .45f, opacity)
        );
    }

    void Enemy(const LevelOne::Enemy& enemy)
    {
        DrawEnemy(enemy, enemy.p);
    }

    float BossWindupProgress(const LevelOne::Enemy& enemy) const
    {
        const auto pattern = LevelOne::CurrentBossPattern(enemy, level.encounter, level.phaseTwo);
        return std::max(0.f, std::min(1.f, 1.f - enemy.windup / LevelOne::BossWindup(pattern)));
    }

    void DrawEnemy(const LevelOne::Enemy& enemy, LevelOne::Point drawPosition)
    {
        auto p = Project(drawPosition);
        if (enemy.spawnTime > 0)
        {
            Ring(drawPosition, 24, Color(.78f, .42f, .33f, .7f), 2);
            return;
        }
        struct BossAppearance
        {
            const char* asset;
            float healthBarHeight;
            double walkSpeed;
            int walkFrames;
            int impactFrame;
            int attackFrames;
        };
        // Clip frame offsets are relative to the first key at Blender frame 1.
        static constexpr BossAppearance bossAppearances[] = {
            {"BOSS_RaidCaptain", 138.f, .491, 44, 34, 68},
            {"BOSS_Abelon", 188.f, .453, 47, 38, 73},
            {"BOSS_Enoch", 205.f, .392, 49, 43, 78}
        };
        const bool isBoss = enemy.kind == LevelOne::Boss;
        const auto* bossAppearance =
            isBoss && level.encounter >= 1 && level.encounter <= 3 ? &bossAppearances[level.encounter - 1] : nullptr;

        Art::DrawRequest imported;
        imported.pixelDepth = true;
        imported.preciseDepth = true;
        imported.assets = {
            bossAppearance                   ? bossAppearance->asset
            : isBoss                         ? "MOB_Bear"
            : enemy.kind == LevelOne::Runner ? "MOB_Wolf"
            : enemy.kind == LevelOne::Archer ? "MOB_AshenRevenant"
                                             : "MOB_Boar"
        };
        imported.x = (float)p.x;
        imported.y = (float)p.y;
        constexpr float bossScale = 1.5f;
        imported.scale = scene.zoom * (isBoss ? bossScale : 1.f);
        if (bossAppearance)
        {
            imported.animationStream = static_cast<std::uint64_t>(enemy.id);
            imported.deferAnimation = true;
            imported.clip = "Idle";
            imported.seconds = level.elapsed;

            const auto pattern = LevelOne::CurrentBossPattern(enemy, level.encounter, level.phaseTwo);
            const bool windingUp = enemy.windup > 0 && LevelOne::IsBossAreaPattern(pattern);
            if (windingUp || enemy.areaRecovery > 0)
            {
                const double impact = bossAppearance->impactFrame;
                const double total = bossAppearance->attackFrames;
                const double windupProgress = windingUp ? BossWindupProgress(enemy) : 0.0;
                const double frame = windingUp ? impact * windupProgress
                    : impact + (total - impact) * (1.0 - enemy.areaRecovery / LevelOne::BossAreaRecoveryDuration);
                imported.clip = "Attack";
                imported.loop = false;
                imported.normalizedTime = true;
                imported.seconds = std::min(1.0, (frame + .5) / total);
                // Draw the start and hit poses even if the asynchronous pose cache is behind.
                imported.deferAnimation = windingUp ? windupProgress > 0.0
                    : enemy.areaRecovery < LevelOne::BossAreaRecoveryDuration;
                imported.priorityAnimation = true;
            }
            else if (enemy.movementDirection.x != 0 || enemy.movementDirection.y != 0)
            {
                const double walkPlaybackRate = level.encounter == 3 ? .75 : 1.0;
                const double stride = bossAppearance->walkSpeed * bossAppearance->walkFrames / 30.0 *
                    imported.unitsPerMeter * bossScale;
                imported.clip = "Walk";
                imported.normalizedTime = true;
                imported.seconds = std::fmod(enemy.walkDistance * walkPlaybackRate / stride, 1.0);
            }
        }
        else
        {
            imported.deferAnimation = true;
            imported.clip = enemy.windup > 0 ? "Attack" :
                (enemy.movementDirection.x != 0 || enemy.movementDirection.y != 0) ? "Walk" : "Idle";
            imported.seconds = scene.world.time;
            if (isBoss && enemy.windup > 0)
            {
                imported.normalizedTime = true;
                imported.loop = false;
                imported.seconds = BossWindupProgress(enemy);
            }
        }
        imported.hitFlash = enemy.flash / LevelOne::HitFlashDuration;
        const auto direction = LevelOne::EnemyFacing(level, enemy);
        // Imported poses are keyed by yaw. Share meshes across nearly identical directions.
        constexpr int facingSteps = 24;
        constexpr float angleStep = 6.28318530718f / facingSteps;
        const int facingStep = (int)std::round(Wildlife::Yaw({direction.x, direction.y}) / angleStep);
        imported.yaw = ((facingStep + facingSteps) % facingSteps) * angleStep;
        bool loaded = Art::Draw(scene.r, imported);
        if (!loaded && isBoss)
        {
            BossFallback((float)p.x, (float)p.y, imported.hitFlash);
        }
        else if (!loaded)
        {
            CharacterMotion motion;
            motion.Update(direction.x, direction.y, 0, 0);
            scene.Person(
                Game::Vec(drawPosition.x, drawPosition.y),
                enemy.kind == LevelOne::Archer   ? Game::Matter
                : enemy.kind == LevelOne::Runner ? Game::Sense
                                                 : Game::Body,
                false,
                0,
                enemy.id,
                false,
                false,
                &motion,
                imported.hitFlash
            );
        }
        const float width = isBoss ? 70.f : 28.f;
        const float healthBarHeight = loaded && bossAppearance ? bossAppearance->healthBarHeight : (isBoss ? 128.f : 62.f);
        const float top = (float)p.y - healthBarHeight * scene.zoom;
        scene.r.Rect((float)p.x - width * .5f, top, width, 4, Color(.10f, .12f, .11f));
        scene.r.Rect(
            (float)p.x - width * .5f,
            top,
            width * std::max(0.f, enemy.health) / enemy.maxHealth,
            4,
            Color(.73f, .33f, .27f)
        );
        if (enemy.flash > 0)
        {
            Ring(drawPosition, isBoss ? 24.f : 17.f, Color(2.f, 1.7f, 1.2f, enemy.flash * 4), 2);
        }
        if (enemy.id == level.targetId)
        {
            scene.r.Line((float)p.x - 12, top - 6, (float)p.x - 5, top - 10, 1.5f, Color(.91f, .81f, .47f));
            scene.r.Line((float)p.x + 12, top - 6, (float)p.x + 5, top - 10, 1.5f, Color(.91f, .81f, .47f));
        }
    }

    void BossFallback(float x, float y, float hitFlash)
    {
        const float scale = scene.zoom * 1.65f;
        const float zoom = scene.zoom;
        scene.zoom = scale;
        scene.Shadow(x, y, 24, 9);
        scene.zoom = zoom;
        scene.r.CachedMesh(Renderer::MeshKind::Character, 0x424f535346414c4cull,
            x, y, scale, 1, [this]
        {
            GameScene mesh(scene.r, scene.world);
            mesh.zoom = 1;
            const float x = 0, y = 0;
            mesh.Stroke(x, y, -7, -24, -9, -1, 7, Color(.24f, .25f, .24f));
            mesh.Stroke(x, y, 7, -24, 9, -1, 7, Color(.19f, .22f, .22f));
            mesh.Tri(
                x,
                y,
                -15,
                -52,
                -13,
                -18,
                15,
                -18,
                Color(.50f, .53f, .51f),
                Color(.28f, .31f, .31f),
                Color(.23f, .27f, .27f)
            );
            mesh.Tri(
                x,
                y,
                -15,
                -52,
                15,
                -18,
                15,
                -52,
                Color(.50f, .53f, .51f),
                Color(.23f, .27f, .27f),
                Color(.40f, .44f, .43f)
            );
            mesh.Oval(x, y, 0, -62, 10, 12, Color(.49f, .52f, .48f), Color(.21f, .26f, .25f));
            mesh.Stroke(x, y, -7, -63, 7, -63, 2, Color(.11f, .15f, .14f));
            mesh.Stroke(x, y, -5, -63, -2, -63, 1, Color(2.4f, .45f, .18f));
            mesh.Stroke(x, y, 3, -63, 6, -63, 1, Color(2.4f, .45f, .18f));
            mesh.Stroke(x, y, 18, -47, 22, -26, 8, Color(.38f, .43f, .42f));
            mesh.Stroke(x, y, 23, -39, 30, -4, 4, Color(.65f, .68f, .63f));
            mesh.Stroke(x, y, -21, -43, -21, -17, 10, Color(.32f, .37f, .36f));
        }, true, nullptr, false, hitFlash);
    }

    SceneGraph graph;

    enum NodeKind
    {
        Root = 1,
        Simulation,
        TerrainNode,
        Scenery,
        Characters,
        PlayerNode,
        EnemyNode,
        BlockNode,
        GrassNode,
        DropNode,
        ProjectileNode,
        EffectNode,
        MemoryNode,
        WitnessNode,
        RangeNode,
        BossWarningNode,
        WindupNode,
        LevelFlashNode,
        BossGroundImpactNode,
        ArenaTileNode
    };

    void EnsureSession()
    {
        if (m_Generation != level.generation)
        {
            graph.Clear();
            scene.playerMotion.Stop();
            m_Generation = level.generation;
        }
    }

    void Update(float dt, LevelOne::Point movement, bool sprinting)
    {
        EnsureSession();
        auto root = graph.Group({Root}).Id();
        auto& simulation = graph.GetOrCreate<CombatSimulationActor>({Simulation}, root, level);
        simulation.movement = movement;
        simulation.sprinting = sprinting;
        graph.Update(dt);
    }

    template <class Data, class Draw>
    VisualActor<Data>& Place(
        ActorKey key,
        ActorId parent,
        LevelOne::Point position,
        const Data& data,
        Draw draw,
        ActorLayer layer = ActorLayer::Objects
    )
    {
        return scene.Place(graph, key, parent, Game::Vec(position.x, position.y), data, draw, layer);
    }

    template <class Data> void AssignIds(std::vector<Data>& items)
    {
        for (auto& item : items)
        {
            if (!item.actorId)
            {
                item.actorId = ++level.nextActorId;
            }
        }
    }

    struct ArenaTheme
    {
        const char* tiles[5]; // Ground, straight, curve, T-junction, crossroads.
        const char* grass;
        const char* obstacles[2];
        float obstacleUnits[2];
    };

    const ArenaTheme* Theme() const
    {
        static const ArenaTheme themes[] = {
            {{"SM_ENV_AR_Raid_Ground", "SM_ENV_AR_Raid_RoadStraight", "SM_ENV_AR_Raid_RoadCurve",
              "SM_ENV_AR_Raid_RoadT", "SM_ENV_AR_Raid_RoadCross"},
             "SM_ENV_AR_Raid_TrampledGrass",
             {"SM_ENV_AR_Raid_BrokenBarricade", "SM_ENV_AR_Raid_CharredLog"}, {18.f, 25.f}},
            {{"SM_ENV_AR_Chapel_Ground", "SM_ENV_AR_Chapel_RoadStraight", "SM_ENV_AR_Chapel_RoadCurve",
              "SM_ENV_AR_Chapel_RoadT", "SM_ENV_AR_Chapel_RoadCross"},
             "SM_ENV_AR_Chapel_CrackTufts",
             {"SM_ENV_AR_Chapel_BrokenWall", "SM_ENV_AR_Chapel_FallenColumn"}, {21.f, 22.f}},
            {{"SM_ENV_AR_Graveyard_Ground", "SM_ENV_AR_Graveyard_RoadStraight", "SM_ENV_AR_Graveyard_RoadCurve",
              "SM_ENV_AR_Graveyard_RoadT", "SM_ENV_AR_Graveyard_RoadCross"},
             "SM_ENV_AR_Graveyard_AshGrass",
             {"SM_ENV_AR_Graveyard_LeaningGrave", "SM_ENV_AR_Graveyard_SlabDebris"}, {28.f, 22.f}}
        };
        return level.encounter >= 1 && level.encounter <= 3 ? &themes[level.encounter - 1] : nullptr;
    }

    void SyncArenaTiles(ActorId scenery)
    {
        constexpr int extent = 5;
        constexpr int ring = 3;
        constexpr float tileSize = LevelOne::CellSize * 3;
        static constexpr float units = tileSize / 4;
        const auto bounds = IsometricView::GroundHalfExtents({tileSize * .5, tileSize * .5});
        const double padX = bounds.x * scene.zoom, padY = (bounds.y + 4) * scene.zoom;
        for (int y = -extent; y <= extent; ++y)
        {
            for (int x = -extent; x <= extent; ++x)
            {
                const LevelOne::Point position(x * tileSize, y * tileSize);
                const auto p = Project(position);
                if (p.x < -padX || p.x > scene.width + padX || p.y < -padY || p.y > scene.height + padY)
                {
                    continue;
                }
                int openings = 0;
                if ((x == 0 || std::abs(x) == ring) && std::abs(y) <= ring)
                {
                    if (y < ring) openings |= 1;
                    if (y > -ring) openings |= 4;
                }
                if ((y == 0 || std::abs(y) == ring) && std::abs(x) <= ring)
                {
                    if (x < ring) openings |= 2;
                    if (x > -ring) openings |= 8;
                }
                const int variant = GameScene::RoadTileVariant(openings) + 1;
                auto& tile = Place({ArenaTileNode, x, y}, scenery, position, variant,
                    [this](int type)
                    {
                        // Read the current theme on each draw because the boss chain keeps the same scene graph.
                        const auto* theme = Theme();
                        if (!theme) return;
                        const int road = type - 1;
                        scene.DrawGroundAsset(theme->tiles[type ? 1 + road / 4 : 0], units, type ? road % 4 : 0);
                    }, ActorLayer::Ground);
                tile.order = variant - 25;
            }
        }
    }

    void DrawArenaBlock(int x, int y)
    {
        if (const auto* theme = Theme())
        {
            const unsigned seed = Game::Hash(x, y, level.seed);
            const int model = seed % 2;
            // Both variants fit the existing 48-unit blocked cell at all quarter turns.
            if (scene.DrawGroundAsset(theme->obstacles[model], theme->obstacleUnits[model], (seed / 2) % 4))
            {
                return;
            }
        }
        Block(x, y);
    }

    void DrawWorld()
    {
        EnsureSession();
        scene.cameraOverride = true;
        scene.camera = Game::Vec(level.p.x, level.p.y);
        const float remaining = level.bossGroundImpact.remaining;
        if (remaining > 0 && level.phase == LevelOne::Fighting && scene.r.GetPostProcessing().enabled)
        {
            const double elapsed = LevelOne::BossGroundImpactDuration - remaining;
            const double weight = remaining / LevelOne::BossGroundImpactDuration;
            const double amplitude = weight * weight / scene.zoom;
            const auto shake = IsometricView::GroundFromScreen({
                1.6 * amplitude * std::sin(97.0 * elapsed),
                3.4 * amplitude * std::cos(76.0 * elapsed)
            });
            scene.camera.x += shake.x;
            scene.camera.y += shake.y;
        }
        AssignIds(level.drops);
        AssignIds(level.projectiles);
        AssignIds(level.effects);
        graph.BeginSync();
        auto root = graph.Group({Root}).Id();
        auto scenery = graph.Group({Scenery}, root).Id();
        auto characters = graph.Group({Characters}, root).Id();
        auto& terrain = graph.GetOrCreate<CallbackActor>({TerrainNode}, root);
        terrain.layer = ActorLayer::Background;
        terrain.draw = [this](const ActorTransform&)
        {
            scene.r.Terrain((float)scene.camera.x, (float)scene.camera.y, scene.zoom, true, (float)(level.seed % 10000));
        };
        const bool themedArena = Theme() != nullptr;
        if (themedArena)
        {
            SyncArenaTiles(scenery);
        }
        if (level.encounter == 3)
        {
            for (size_t i = 0; i < level.memories.size(); ++i)
            {
                Place(
                    {MemoryNode, (std::int64_t)i},
                    scenery,
                    level.memories[i],
                    (unsigned)i,
                    [this](unsigned index)
                    {
                        auto p = Project({});
                        Ring({}, 28, Color(.56f, .73f, .76f, .5f));
                        scene.Rock((float)p.x, (float)p.y, .8f, index + 19);
                        scene.r.Text(
                            (float)p.x - 18,
                            (float)p.y - 38 * scene.zoom,
                            L"\uc8fd\uc74c\uc758 \uc794\ud5a5",
                            Color(.68f, .77f, .77f),
                            12
                        );
                    }
                );
            }
            int friends = 0, rivals = 0;
            for (const auto& npc : scene.world.npcs)
            {
                bool ally = npc.relationship > 70 && friends < 4;
                bool rival = npc.relationship < -70 && rivals < 4;
                if (npc.origin != 0 || (!ally && !rival))
                {
                    continue;
                }
                int slot = ally ? friends++ : rivals++;
                Place(
                    {WitnessNode, npc.id},
                    characters,
                    {ally ? -48.0 : 48.0, (slot - 1) * 48.0},
                    npc,
                    [this](const Game::Npc& data)
                    {
                        Ring(
                            {},
                            16,
                            data.relationship > 0 ? Color(.42f, .88f, .66f, .6f) : Color(.94f, .38f, .32f, .6f)
                        );
                        scene.Person(
                            {},
                            data.ability,
                            false,
                            data.archetype,
                            data.id,
                            false,
                            data.id == scene.world.story.childId
                        );
                    }
                );
            }
        }
        for (int y = 0; y < LevelOne::MapSize; ++y)
        {
            for (int x = 0; x < LevelOne::MapSize; ++x)
            {
                auto center = LevelOne::CenterOf(x, y);
                auto p = Project(center);
                if (p.x < -120 || p.x > scene.width + 120 || p.y < -100 || p.y > scene.height + 150)
                {
                    continue;
                }
                if (level.blocked[y * LevelOne::MapSize + x])
                {
                    auto& block = Place(
                        {BlockNode, x, y},
                        scenery,
                        center,
                        std::make_pair(x, y),
                        [this](const std::pair<int, int>& tile)
                        {
                            DrawArenaBlock(tile.first, tile.second);
                        }
                    );
                    block.depthOffset =
                        IsometricView::GroundHalfExtents({LevelOne::CellSize * .5, LevelOne::CellSize * .5}).y *
                        scene.zoom;
                }
                else if ((std::abs(x - LevelOne::Center) > 2 && std::abs(y - LevelOne::Center) > 2) &&
                         Game::Hash(x, y, level.seed) % 100 < (themedArena ? 22u : 55u))
                {
                    unsigned seed = Game::Hash(x, y, level.seed);
                    center.x += (int)(seed / 100 % 21) - 10;
                    center.y += (int)(seed / 2100 % 21) - 10;
                    Place(
                        {GrassNode, x, y},
                        scenery,
                        center,
                        seed,
                        [this](unsigned seed)
                        {
                            const auto* theme = Theme();
                            if (!theme || !scene.DrawGroundAsset(theme->grass, 23.f, (seed / 13) % 4))
                            {
                                scene.Grass(seed);
                            }
                        },
                        ActorLayer::Ground
                    );
                }
            }
        }
        auto& player = Place(
            {PlayerNode},
            characters,
            level.p,
            0,
            [this](int)
            {
                scene.Person({}, Game::Fate, true, 6, 0, true, false, nullptr, 0, &level);
            }
        );
        // Blink only the player's body; child range and level-up effects remain visible.
        player.renderable = level.invulnerable <= 0 || (int)(level.invulnerable * 18) % 2 == 0;
        auto& range = Place(
            {RangeNode},
            player.Id(),
            {},
            LevelOne::Range(level),
            [this](float radius)
            {
                Ring({}, radius, Color(.73f, .79f, .63f, .12f));
            },
            ActorLayer::Ground
        );
        range.order = 1;
        if (level.bossState == 1)
        {
            auto& warning = Place(
                {BossWarningNode},
                root,
                LevelOne::CenterOf(LevelOne::Center, LevelOne::Center + 9),
                0,
                [this](int)
                {
                    Ring({}, 72, Color(1, .38f, .20f, .9f), 2);
                },
                ActorLayer::Ground
            );
            warning.order = 1;
        }
        if (level.bossGroundImpact.remaining > 0)
        {
            auto local = level.bossGroundImpact;
            const auto origin = local.p;
            local.aim = {local.aim.x - origin.x, local.aim.y - origin.y};
            local.p = {};
            auto& impact = Place(
                {BossGroundImpactNode},
                root,
                origin,
                local,
                [this](const LevelOne::BossGroundImpact& data)
                {
                    DrawBossGroundImpact(data);
                },
                ActorLayer::Ground
            );
            impact.order = 1;
        }
        for (const auto& enemy : level.enemies)
        {
            auto& actor = Place(
                {EnemyNode, enemy.id},
                characters,
                enemy.p,
                enemy,
                [this](const LevelOne::Enemy& data)
                {
                    DrawEnemy(data, {});
                }
            );
            if (enemy.windup > 0)
            {
                // The enemy actor supplies the world origin for both points.
                auto local = enemy;
                local.aim = {enemy.aim.x - enemy.p.x, enemy.aim.y - enemy.p.y};
                local.p = {};
                auto& warning = Place(
                    {WindupNode, enemy.id},
                    actor.Id(),
                    {},
                    local,
                    [this](const LevelOne::Enemy& data)
                    {
                        DrawWindup(data);
                    },
                    ActorLayer::Ground
                );
                warning.order = 1;
            }
        }
        for (const auto& drop : level.drops)
        {
            auto local = drop;
            local.p = {};
            auto& actor = Place(
                {DropNode, drop.actorId},
                root,
                drop.p,
                local,
                [this](const LevelOne::Drop& data)
                {
                    DrawDrop(data);
                },
                ActorLayer::Ground
            );
            actor.order = 2;
        }
        for (const auto& shot : level.projectiles)
        {
            auto local = shot;
            local.p = {};
            Place(
                {ProjectileNode, shot.actorId},
                root,
                shot.p,
                local,
                [this](const LevelOne::Projectile& data)
                {
                    DrawProjectile(data);
                },
                ActorLayer::Effects
            );
        }
        for (const auto& effect : level.effects)
        {
            auto& actor = Place(
                {EffectNode, effect.actorId},
                root,
                effect.p,
                effect,
                [this](const LevelOne::HitEffect& data)
                {
                    Ring(
                        {},
                        (.4f - data.time) * 90,
                        data.healing ? Color(.5f, 1.2f, .6f, data.time * 2) : Color(1.8f, .9f, .5f, data.time * 2),
                        2
                    );
                },
                ActorLayer::Effects
            );
            actor.order = 1;
        }
        if (level.levelFlash > 0)
        {
            auto& flash = Place(
                {LevelFlashNode},
                player.Id(),
                {},
                level.levelFlash,
                [this](float time)
                {
                    Ring({}, (1.2f - time) * 100, Color(.62f, 1.3f, 1.1f, time * .4f), 2);
                },
                ActorLayer::Effects
            );
            flash.order = 2;
        }
        graph.EndSync();
        scene.RenderGraph(graph);
    }

    void DrawHud(int mouseX, int mouseY)
    {
        scale = std::min(1.f, std::min(scene.width / 960.f, scene.height / 640.f));
        width = scene.width / scale;
        height = scene.height / scale;
        mx = mouseX / scale;
        my = mouseY / scale;
        buttons.clear();
        PaperPanel(14, 8, 288, 87);
        PaperPanel(310, 8, 276, 87);
        PaperPanel(width - 244, 8, 230, 87);
        Text(24, 12, LevelOne::AreaName(level), PixelUi::Ink(), 20);
        Text(
            24,
            45,
            L"\uc0dd\uba85 " + std::to_wstring((int)level.health) + L" / " +
                std::to_wstring((int)LevelOne::MaxHealth(level)),
            PixelUi::Ink(),
            14
        );
        Text(202, 46, L"\uae30\ub825 " + std::to_wstring((int)level.stamina), PixelUi::Muted(), 13);
        Bar(24, 72, 260, level.health / LevelOne::MaxHealth(level), PixelUi::Health());
        Bar(24, 84, 260, level.stamina / 100, PixelUi::Stamina());
        Text(324, 16, L"Lv. " + std::to_wstring(level.level), PixelUi::Ink(), 22);
        Text(
            407,
            19,
            level.level == 30 ? L"\ucd5c\uace0 \ub808\ubca8"
                              : L"\uacbd\ud5d8\uce58 " + std::to_wstring(level.xp) + L" / " +
                                    std::to_wstring(LevelOne::NextXp(level)),
            PixelUi::Ink(),
            14
        );
        Bar(324, 52, 248, level.level == 30 ? 1.f : (float)level.xp / LevelOne::NextXp(level), PixelUi::Accent());
        Text(
            324,
            66,
            L"\ucc98\uce58 " + std::to_wstring(level.kills) + L"    \uc601\ud63c\uc11d " + std::to_wstring(level.souls),
            PixelUi::Ink(),
            13
        );
        Text(
            width - 230,
            19,
            L"\ud68c\uc0c9 \uc11d\uad81 +" + std::to_wstring(level.weapon),
            PixelUi::Ink(),
            16
        );
        const bool showBossClearBanner = !paused && !level.judgementPending && LevelOne::HasNextBoss(level);
        if (!showBossClearBanner)
        {
            PauseButton(width - 60, 49);
        }
        const LevelOne::Enemy* boss = nullptr;
        for (const auto& enemy : level.enemies)
        {
            if (enemy.kind == LevelOne::Boss)
            {
                boss = &enemy;
                break;
            }
        }
        if (showBossClearBanner)
        {
            DrawBossClearBanner();
        }
        else if (boss)
        {
            DrawBossHud(*boss);
        }
        else if (level.encounter == 0)
        {
            PaperPanel(14, 104, 244, level.bossState == 0 ? 136.f : 36.f);
            Text(
                24,
                112,
                level.bossState == 1 ? L"\ubcf4\uc2a4 \ucd9c\ud604\uae4c\uc9c0 " +
                                           std::to_wstring((int)std::ceil(level.bossTimer)) + L"\ucd08"
                : level.phase == LevelOne::Cleared
                    ? L"\uacbd\uc791\uc9c0\uc758 \ubd88\ube5b\uc774 \ub3cc\uc544\uc654\ub2e4"
                    : L"\ud30c\ubc0d \ubaa9\ud45c",
                PixelUi::Ink(),
                17
            );
            if (level.bossState == 0)
            {
                Text(
                    24,
                    143,
                    L"\uc601\ud63c\uc11d " + std::to_wstring(std::min(LevelOne::SoulGoal, level.souls)) + L" / 12",
                    PixelUi::Ink(),
                    14
                );
                Text(
                    24,
                    167,
                    L"\ubb34\uae30 \uac15\ud654 " + std::to_wstring(std::min(1, level.upgrades)) + L" / 1",
                    PixelUi::Ink(),
                    14
                );
                Text(
                    24,
                    191,
                    L"\ub808\ubca8 " + std::to_wstring(std::min(4, level.level)) + L" / 4",
                    PixelUi::Ink(),
                    14
                );
                Text(
                    24,
                    215,
                    L"\uc801 \ucc98\uce58 " + std::to_wstring(std::min(LevelOne::KillGoal, level.kills)) + L" / 24",
                    PixelUi::Ink(),
                    14
                );
            }
        }
        if (level.encounter == 1 && level.phase == LevelOne::Fighting)
        {
            DrawRaidHud(boss);
        }
        if (level.encounter == 3 && !showBossClearBanner)
        {
            PaperPanel(14, 175, 182, 58);
            Text(
                24,
                184,
                L"\ud568\uaed8 \uc120 \uc774\ub4e4 " + std::to_wstring(level.allies),
                PixelUi::Positive(),
                14
            );
            Text(
                24,
                208,
                L"\ub4f1\uc744 \ub3cc\ub9b0 \uc774\ub4e4 " + std::to_wstring(level.opponents),
                PixelUi::Health(),
                14
            );
        }
        MiniMap(width - 186, 112);
        PaperPanel(14, height - 58, 280, 48);
        PaperPanel(300, height - 58, 414, 48);
        PaperPanel(width - 224, height - 58, 210, 48);
        Text(
            24,
            height - 49,
            L"\ud53c\ud574\ub7c9 " + std::to_wstring((int)LevelOne::Damage(level)) + L"     \uc0ac\uac70\ub9ac " +
                std::to_wstring((int)LevelOne::Range(level)),
            PixelUi::Ink(),
            15
        );
        wchar_t cadence[64] = {};
        swprintf_s(cadence, L"\ubc1c\uc0ac \uac04\uaca9 %.2f\ucd08", LevelOne::Cooldown(level));
        Text(310, height - 49, cadence, PixelUi::Ink(), 15);
        Bar(310, height - 20, 164, 1 - level.shotTimer / LevelOne::Cooldown(level), PixelUi::Gold());
        Text(
            522,
            height - 49,
            level.magnetTimer > 0
                ? L"\ud761\uc778\uc11d " + std::to_wstring((int)std::ceil(level.magnetTimer)) + L"\ucd08"
                : L"\uc2b5\ub4dd \ubc18\uacbd " + std::to_wstring((int)LevelOne::PickupRadius(level)),
            PixelUi::Ink(),
            15
        );
        Text(
            width - 214,
            height - 27,
            L"\uacbd\uc791\uc9c0 \uae30\ub85d " + std::to_wstring(level.seed % 100000),
            PixelUi::Ink(),
            12
        );
        if (level.noticeTimer > 0 && !paused && level.phase == LevelOne::Fighting)
        {
            PaperPanel((width - 600) * .5f, height - 188, 600, 42);
            Text((width - 600) * .5f + 16, height - 178, level.notice, PixelUi::Ink(), 15);
        }
        if (!showBossClearBanner && (paused || level.phase != LevelOne::Fighting || level.judgementPending))
        {
            buttons.clear();
            Rect(0, 0, width, height, PixelUi::Shade());
            float x = (width - 520) * .5f;
            float y = (height - 326) * .5f;
            PaperPanel(x, y, 520, 326);
            const bool bossCleared = level.phase == LevelOne::Cleared && level.bossState == 3;
            Text(
                x + 26,
                y + 24,
                level.judgementPending ? L"\uc5d0\ub179\uc758 \ub9c8\uc9c0\ub9c9 \uc9c8\ubb38"
                : bossCleared                        ? L"\ubcf4\uc2a4 \uaca9\ud30c"
                : level.phase == LevelOne::Cleared && level.encounter ? L"\ub300\uba74\uc744 \ub9c8\ucce4\ub2e4"
                : level.phase == LevelOne::Cleared                    ? L"\ub808\ubca8 1 \uc644\ub8cc"
                : level.phase == LevelOne::Defeated                   ? L"\uc774 \uc0b6\uc774 \ub0a8\uae34 \uac83"
                                                                      : L"\uc7a0\uc2dc \uc228\uc744 \uace0\ub978\ub2e4",
                PixelUi::Ink(),
                25
            );
            Text(
                x + 26,
                y + 74,
                L"Lv. " + std::to_wstring(level.level) + L"   \u00b7   \ucc98\uce58 " + std::to_wstring(level.kills) +
                    L"   \u00b7   \ubb34\uae30 +" + std::to_wstring(level.weapon),
                PixelUi::Ink(),
                16
            );
            Text(
                x + 26,
                bossCleared ? y + 133 : y + 110,
                level.judgementPending
                    ? L"\ub0b4\uac00 \uc0ac\ub77c\uc9c0\uba74 \uc8fd\uc74c\uc740 \ub2e4\uc2dc \uc8fd\uc74c\uc774 \ub41c\ub2e4."
                : level.phase == LevelOne::Defeated && level.encounter == 1 &&
                          level.elapsed >= LevelOne::RaidTimeLimit
                    ? L"\uc81c\ud55c\uc2dc\uac04 \uc548\uc5d0 \ubcf4\uc2a4\ub97c \uc4f0\ub7ec\ub728\ub9ac\uc9c0 \ubabb\ud588\ub2e4."
                : level.phase == LevelOne::Defeated
                    ? (scene.world.story.ending == Story::Destroy
                           ? L"\uc774 \uc8fd\uc74c\uc5d0\uc11c \uacc4\uc2b9\uc790\ub294 \ud0dc\uc5b4\ub098\uc9c0 \uc54a\uc558\ub2e4."
                           : L"\ub2f9\uc2e0\uc758 \uc0b6\uc740 \ub05d\ub0ac\ub2e4. \uadf8\ub7ec\ub098 \ub0a8\uae34 \ubc29\ud5a5\uc740 \ub05d\ub098\uc9c0 \uc54a\uc558\ub2e4."
                      )
                : level.phase == LevelOne::Cleared
                    ? L"\ubcf4\uc0c1\uc744 \ud68c\uc218\ud588\ub2e4. \uc774\uc81c \ub354 \uba3c \uae38\ub85c \ub098\uc544\uac08 \uc218 \uc788\ub2e4."
                    : L"\uacbd\uc791\uc9c0\uc758 \uc2dc\uac04\ub3c4 \uc7a0\uc2dc \uba48\ucd98\ub2e4.",
                PixelUi::Ink(),
                15
            );
            if (bossCleared)
            {
                Text(x + 26, y + 107, LevelOne::BossName(level), PixelUi::Ink(), 18);
            }
            if (level.judgementPending)
            {
                Text(
                    x + 26,
                    y + 133,
                    L"\ub2e4\uc2dc\ub294 \uadf8 \uc8fd\uc74c\uc5d0\uc11c \ub204\uad70\uac00 \ud0dc\uc5b4\ub098\uc9c0 \uc54a\ub294\ub2e4. \uadf8\ub798\ub3c4?",
                    PixelUi::Ink(),
                    14
                );
            }
            bool leaveStory = level.encounter && (level.phase == LevelOne::Cleared ||
                                                  (level.encounter == 1 && level.phase == LevelOne::Defeated));
            Button(
                x + 26,
                y + 157,
                468,
                42,
                level.judgementPending
                    ? L"\uadf8\ub798\ub3c4 \uc6b0\ub9ac\uc758 \uc120\ud0dd\uc73c\ub85c \ub05d\ub0b4\uaca0\ub2e4"
                : leaveStory ? L"\uc5ec\uc815\uc73c\ub85c \ub3cc\uc544\uac04\ub2e4"
                : level.encounter && level.phase == LevelOne::Defeated ? L"\ub2e4\uc2dc \ub300\uba74\ud55c\ub2e4"
                : level.phase == LevelOne::Fighting                    ? L"\uacc4\uc18d\ud55c\ub2e4"
                                                    : L"\uc0c8 \uacbd\uc791\uc9c0\uc5d0 \ub3c4\uc804\ud55c\ub2e4",
                leaveStory                          ? Leave
                : level.phase == LevelOne::Fighting ? Resume
                                                    : Retry
            );
            Button(x + 26, y + 209, 226, 42, L"\uc800\uc7a5", SaveGame);
            Button(x + 268, y + 209, 226, 42, L"\uc138\uacc4\ub85c \ub3cc\uc544\uac04\ub2e4", Leave);
            if (level.noticeTimer > 0)
            {
                Text(x + 26, y + 275, level.notice.substr(0, 30), PixelUi::Ink(), 13);
            }
        }
        scene.r.Flush();
    }

    Command Hit(int x, int y) const
    {
        float ux = x / scale, uy = y / scale;
        for (auto i = buttons.rbegin(); i != buttons.rend(); ++i)
        {
            if (ux >= i->x && ux < i->x + i->w && uy >= i->y && uy < i->y + i->h)
            {
                return i->command;
            }
        }
        return None;
    }

private:
    std::uint64_t m_Generation = ~std::uint64_t(0);

    void DrawBossClearBanner()
    {
        constexpr float bannerWidth = 480;
        constexpr float bannerY = 108;
        const float x = (width - bannerWidth) * .5f;
        const Color titleColor = PixelUi::Accent();
        const Color detailColor = PixelUi::Muted();
        PaperPanel(x, bannerY, bannerWidth, 66);

        Text(x + 14, bannerY + 8, std::wstring(LevelOne::BossName(level)) + L" \uaca9\ud30c", titleColor, 18);
        const int seconds = static_cast<int>(std::ceil(std::max(0.f, level.bossTimer)));
        Text(
            x + 14,
            bannerY + 36,
            std::wstring(L"\ub2e4\uc74c \ubcf4\uc2a4 \u00b7 ") + LevelOne::BossName(level.encounter + 1) +
                L" \u00b7 " + std::to_wstring(seconds) + L"\ucd08 \ud6c4 \uc18c\ud658",
            detailColor,
            14
        );
    }

    void DrawBossHud(const LevelOne::Enemy& boss)
    {
        const float bw = std::min(540.f, width - 360);
        const float bx = (width - bw) * .5f;
        const bool enraged = level.phaseTwo;
        Color stageColor = enraged ? PixelUi::Health() : PixelUi::Muted();
        std::wstring stage = enraged ? L"2\ub2e8\uacc4 \u00b7 \ubd84\ub178" : L"1\ub2e8\uacc4 \u00b7 50% \ubd84\ub178";
        if (boss.windup > 0)
        {
            const auto pattern = LevelOne::CurrentBossPattern(boss, level.encounter, level.phaseTwo);
            stage += L"   |   ";
            stage += LevelOne::BossPatternName(pattern);
            stage += L" \uc900\ube44 \uc911";
            if (pattern == LevelOne::BossPattern::Crossfire || pattern == LevelOne::BossPattern::TwinStrike)
            {
                stageColor = PixelUi::Accent();
            }
        }
        PaperPanel(bx - 14, 108, bw + 28, 76);
        std::wstring name = LevelOne::BossName(level);
        if (level.encounter >= 1 && level.encounter <= 3)
        {
            name = L"\ubcf4\uc2a4 " + std::to_wstring(level.encounter) + L"/3 \u00b7 " + name;
        }
        Text(bx, 115, name, PixelUi::Ink(), 18);
        Text(bx, 143, stage, stageColor, 14);
        Bar(bx, 168, bw, boss.health / boss.maxHealth, enraged ? Color(.96f, .37f, .25f) : PixelUi::Health());
        Rect(bx + bw * .5f - 1, 166, 2, 9, Color(.95f, .75f, .56f));
    }

    void DrawRaidHud(const LevelOne::Enemy* boss)
    {
        const float remaining = std::max(0.f, LevelOne::RaidTimeLimit - level.elapsed);
        const Color timerColor = remaining <= 15 ? PixelUi::Health() : PixelUi::Accent();
        std::wstring objective = L"\uc2b5\uaca9\ub300\ub97c \ub9c9\uc544\ub77c";
        if (level.bossState == 1)
        {
            const int seconds = (int)std::ceil(std::max(0.f, level.bossTimer));
            objective = L"\ubcf4\uc2a4 \uc18c\ud658\uae4c\uc9c0 " + std::to_wstring(seconds) + L"\ucd08";
        }
        else if (boss)
        {
            objective = boss->spawnTime > 0 ? L"\ubcf4\uc2a4 \ub4f1\uc7a5 \uc911"
                                            : L"\ubcf4\uc2a4\ub97c \uc4f0\ub7ec\ub728\ub824\ub77c";
        }
        PaperPanel(14, 108, 172, 102);
        Text(24, 115, L"\ub9c8\uc744 \ubc29\uc5b4", PixelUi::Ink(), 18);
        Text(24, 143, objective, PixelUi::Ink(), 14);
        Text(
            24,
            168,
            L"\ub0a8\uc740 \uc2dc\uac04 " + std::to_wstring((int)std::ceil(remaining)) + L"\ucd08",
            timerColor,
            14
        );
        Bar(24, 193, 152, remaining / LevelOne::RaidTimeLimit, timerColor);
    }

    void DrawDrop(const LevelOne::Drop& drop)
    {
        auto p = Project(drop.p);
        float x = (float)p.x, y = (float)p.y - 6 * scene.zoom;
        Color color = drop.kind == LevelOne::Soul      ? Color(.49f, 1.35f, 1.1f)
                      : drop.kind == LevelOne::Weapon  ? Color(1.4f, 1.05f, .42f)
                      : drop.kind == LevelOne::Healing ? Color(.92f, .31f, .29f)
                                                       : Color(.66f, .70f, 1.4f);
        scene.Shadow(x, y + 7 * scene.zoom, 7, 3);
        if (drop.kind == LevelOne::Healing)
        {
            scene.Stroke(x, y, -4, 0, 4, 0, 3, color);
            scene.Stroke(x, y, 0, -4, 0, 4, 3, color);
        }
        else if (drop.kind == LevelOne::Weapon)
        {
            scene.Stroke(x, y, -4, 4, 4, -6, 2.8f, color);
            scene.Stroke(x, y, -5, -1, 1, 3, 2, color);
        }
        else if (drop.kind == LevelOne::Magnet)
        {
            scene.Stroke(x, y, -4, -4, -4, 3, 2, color);
            scene.Stroke(x, y, 4, -4, 4, 3, 2, color);
            scene.Stroke(x, y, -4, 3, 4, 3, 2, color);
        }
        else
        {
            scene.Tri(x, y, 0, -6, -4, 0, 0, 5, color, scene.Shade(color, .5f), scene.Shade(color, .6f));
            scene.Tri(x, y, 0, -6, 0, 5, 4, 0, color, scene.Shade(color, .6f), color);
        }
    }

    void DrawBossGroundImpact(const LevelOne::BossGroundImpact& impact)
    {
        using LevelOne::BossPattern;
        constexpr int segments = 40;
        constexpr double fullTurn = 6.283185307179586;
        const float reachScale = LevelOne::BossReachScale(level.encounter);
        const float fade = std::min(1.f, impact.remaining / LevelOne::BossGroundImpactDuration);
        const Color fill(.94f, .14f, .10f, .6f * fade);

        const auto triangle = [&](Game::Vec a, Game::Vec b, Game::Vec c)
        {
            scene.r.Triangle(
                (float)a.x, (float)a.y, (float)b.x, (float)b.y, (float)c.x, (float)c.y, fill, fill, fill
            );
        };
        const auto radialFill = [&](LevelOne::Point center, float inner, float outer, double start, double arc)
        {
            const auto edge = [&](float radius, double angle)
            {
                return Project({center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius});
            };
            const auto projectedCenter = Project(center);
            auto previousInner = inner > 0 ? edge(inner, start) : projectedCenter;
            auto previousOuter = edge(outer, start);
            for (int i = 1; i <= segments; ++i)
            {
                const double angle = start + arc * i / segments;
                const auto nextInner = inner > 0 ? edge(inner, angle) : projectedCenter;
                const auto nextOuter = edge(outer, angle);
                triangle(previousInner, previousOuter, nextOuter);
                if (inner > 0)
                {
                    triangle(previousInner, nextOuter, nextInner);
                }
                previousInner = nextInner;
                previousOuter = nextOuter;
            }
        };

        // The model's aim and twin-center helpers take an Enemy.
        LevelOne::Enemy source;
        source.p = impact.p;
        source.aim = impact.aim;
        switch (impact.pattern)
        {
            case BossPattern::Slam:
                radialFill(impact.aim, 0, LevelOne::BossSlamRadius * reachScale, 0, fullTurn);
                return;
            case BossPattern::TwinStrike:
                for (int index = 0; index < 2; ++index)
                {
                    const auto center = LevelOne::BossTwinCenter(source, index);
                    radialFill(center, 0, LevelOne::BossTwinRadius * reachScale, 0, fullTurn);
                }
                return;
            case BossPattern::Sweep:
            {
                const double heading = LevelOne::BossAimAngle(source);
                const double halfAngle = LevelOne::BossSweepHalfAngle;
                radialFill(impact.p, 0, LevelOne::BossSweepRadius * reachScale, heading - halfAngle, 2 * halfAngle);
                return;
            }
            case BossPattern::Quake:
                radialFill(
                    impact.p,
                    LevelOne::BossQuakeInnerRadius * reachScale,
                    LevelOne::BossQuakeOuterRadius * reachScale,
                    0,
                    fullTurn
                );
                return;
            case BossPattern::Crossfire:
            {
                const double heading = LevelOne::BossAimAngle(source);
                const double cosine = std::cos(heading);
                const double sine = std::sin(heading);
                const auto corner = [&](double x, double y)
                {
                    return Project({impact.p.x + x * cosine - y * sine, impact.p.y + x * sine + y * cosine});
                };
                const auto rectangle = [&](double left, double bottom, double right, double top)
                {
                    const auto a = corner(left, bottom);
                    const auto b = corner(right, bottom);
                    const auto c = corner(right, top);
                    const auto d = corner(left, top);
                    triangle(a, b, c);
                    triangle(a, c, d);
                };
                const float length = LevelOne::BossCrossLength * reachScale;
                const float halfWidth = LevelOne::BossCrossHalfWidth * reachScale;
                // The two shorter rectangles leave the shared center to the full arm.
                rectangle(-length, -halfWidth, length, halfWidth);
                rectangle(-halfWidth, -length, halfWidth, -halfWidth);
                rectangle(-halfWidth, halfWidth, halfWidth, length);
                return;
            }
            case BossPattern::Volley:
            case BossPattern::Shockwave:
                return;
        }
    }

    void DrawWindup(const LevelOne::Enemy& enemy)
    {
        if (enemy.kind == LevelOne::Boss)
        {
            const auto pattern = LevelOne::CurrentBossPattern(enemy, level.encounter, level.phaseTwo);
            const float progress = BossWindupProgress(enemy);
            const float reachScale = LevelOne::BossReachScale(level.encounter);
            const Color outline(.94f, .25f, .17f, .85f);
            const Color charge(1, .54f, .24f, .85f);
            if (pattern == LevelOne::BossPattern::Crossfire)
            {
                const double angle = LevelOne::BossAimAngle(enemy);
                const double cosAngle = std::cos(angle);
                const double sinAngle = std::sin(angle);
                const auto corner = [&](double x, double y)
                {
                    return Project({enemy.p.x + x * cosAngle - y * sinAngle, enemy.p.y + x * sinAngle + y * cosAngle});
                };
                const auto rectangle = [&](double halfX, double halfY)
                {
                    const Game::Vec corners[] =
                        {corner(-halfX, -halfY), corner(halfX, -halfY), corner(halfX, halfY), corner(-halfX, halfY)};
                    for (int i = 0; i < 4; ++i)
                    {
                        const auto& from = corners[i];
                        const auto& to = corners[(i + 1) % 4];
                        scene.r.Line((float)from.x, (float)from.y, (float)to.x, (float)to.y, 2, outline);
                    }
                };
                const float length = LevelOne::BossCrossLength * reachScale;
                const float halfWidth = LevelOne::BossCrossHalfWidth * reachScale;
                rectangle(length, halfWidth);
                rectangle(halfWidth, length);
                return;
            }
            if (pattern == LevelOne::BossPattern::TwinStrike)
            {
                const float radius = LevelOne::BossTwinRadius * reachScale;
                for (int index = 0; index < 2; ++index)
                {
                    const auto center = LevelOne::BossTwinCenter(enemy, index);
                    Ring(center, radius, outline, 2, 32);
                    if (progress > 0)
                    {
                        Ring(center, radius * progress, charge, 2, 32);
                    }
                }
                return;
            }
            if (pattern == LevelOne::BossPattern::Slam)
            {
                const float radius = LevelOne::BossSlamRadius * reachScale;
                Ring(enemy.aim, radius, outline, 2);
                if (progress > 0)
                {
                    Ring(enemy.aim, radius * progress, charge, 2);
                }
                return;
            }

            if (pattern == LevelOne::BossPattern::Sweep)
            {
                constexpr int segments = 32;
                const double aim = LevelOne::BossAimAngle(enemy);
                const double startAngle = aim - LevelOne::BossSweepHalfAngle;
                const double arcAngle = 2 * LevelOne::BossSweepHalfAngle;
                const float radius = LevelOne::BossSweepRadius * reachScale;
                const Color fill(.94f, .25f, .17f, .20f);
                const auto from = Project(enemy.p);
                const auto edge = [&](double angle)
                {
                    return Project({enemy.p.x + std::cos(angle) * radius, enemy.p.y + std::sin(angle) * radius});
                };
                const auto start = edge(startAngle);
                auto previous = start;
                for (int segment = 1; segment <= segments; ++segment)
                {
                    const auto next = edge(startAngle + arcAngle * segment / segments);
                    scene.r.Triangle(
                        (float)from.x,
                        (float)from.y,
                        (float)previous.x,
                        (float)previous.y,
                        (float)next.x,
                        (float)next.y,
                        fill,
                        fill,
                        fill
                    );
                    scene.r.Line((float)previous.x, (float)previous.y, (float)next.x, (float)next.y, 2, outline);
                    previous = next;
                }
                scene.r.Line((float)from.x, (float)from.y, (float)start.x, (float)start.y, 2, outline);
                scene.r.Line((float)from.x, (float)from.y, (float)previous.x, (float)previous.y, 2, outline);
                if (progress > 0)
                {
                    const float distance = radius * progress;
                    const auto tip =
                        Project({enemy.p.x + std::cos(aim) * distance, enemy.p.y + std::sin(aim) * distance});
                    scene.r.Line((float)from.x, (float)from.y, (float)tip.x, (float)tip.y, 2, charge);
                }
                return;
            }
            if (pattern == LevelOne::BossPattern::Quake)
            {
                const float inner = LevelOne::BossQuakeInnerRadius * reachScale;
                const float outer = LevelOne::BossQuakeOuterRadius * reachScale;
                Ring(enemy.p, inner, outline, 2);
                Ring(enemy.p, outer, outline, 2);
                if (progress > 0)
                {
                    Ring(enemy.p, inner + (outer - inner) * progress, charge, 2);
                }
                return;
            }

            const auto from = Project(enemy.p);
            const int count = LevelOne::BossProjectileCount(pattern, level.encounter);
            const float range = LevelOne::BossProjectileRange(pattern, level.encounter);
            for (int shot = 0; shot < count; ++shot)
            {
                const auto direction = LevelOne::BossProjectileDirection(enemy, pattern, shot, level.encounter);
                const auto end = Project({enemy.p.x + direction.x * range, enemy.p.y + direction.y * range});
                scene.r.Line((float)from.x, (float)from.y, (float)end.x, (float)end.y, 2, outline);
                if (progress > 0)
                {
                    const auto tip =
                        Project({enemy.p.x + direction.x * range * progress, enemy.p.y + direction.y * range * progress}
                        );
                    scene.r.Line((float)from.x, (float)from.y, (float)tip.x, (float)tip.y, 2, charge);
                }
            }
            return;
        }

        Ring(enemy.p, 25.f, Color(.86f, .38f, .24f, .8f), 2);
        if (enemy.kind == LevelOne::Archer)
        {
            auto from = Project(enemy.p);
            auto to = Project(enemy.aim);
            scene.r.Line(
                (float)from.x,
                (float)from.y - 24 * scene.zoom,
                (float)to.x,
                (float)to.y - 24 * scene.zoom,
                1,
                Color(.88f, .35f, .26f, .45f)
            );
        }
    }

    void DrawProjectile(const LevelOne::Projectile& shot)
    {
        const auto head = Project(shot.p);
        const auto tail = Project({shot.p.x - shot.direction.x * 16, shot.p.y - shot.direction.y * 16});
        const float height = 24 * scene.zoom;
        const Color tint = shot.hostile ? Color(1.f, .25f, .14f) : Color(1.f, .66f, .22f);
        scene.r.ProjectileGlow(
            (float)tail.x,
            (float)tail.y - height,
            (float)head.x,
            (float)head.y - height,
            8 * scene.zoom,
            tint
        );
    }

    struct Region
    {
        float x, y, w, h;
        Command command;
    };

    std::vector<Region> buttons;
    float scale = 1, width = 1440, height = 900, mx = 0, my = 0;

    void Rect(float x, float y, float w, float h, Color color)
    {
        scene.r.Rect(x * scale, y * scale, w * scale, h * scale, color);
    }

    void Text(float x, float y, const std::wstring& text, Color color, int size)
    {
        scene.r.Text(x * scale, y * scale, text, color, std::max(8, (int)(size * scale)));
    }

    void PaperPanel(float x, float y, float w, float h)
    {
        PixelUi::Panel(scene.r, scale, x, y, w, h);
    }

    void Bar(float x, float y, float w, float fill, Color color)
    {
        PixelUi::Meter([this](float px, float py, float pw, float ph, Color tint)
        {
            Rect(px, py, pw, ph, tint);
        }, x, y - 1, w, 8, fill, color);
    }

    Color ButtonSurface(float x, float y, float w, float h, PixelUi::Tone tone)
    {
        const bool hover = mx >= x && mx < x + w && my >= y && my < y + h;
        return PixelUi::Button(scene.r, scale, x, y, w, h, tone, hover);
    }

    void Button(float x, float y, float w, float h, const std::wstring& label, Command command)
    {
        using PixelUi::Tone;
        const Tone tone = command == SaveGame ? Tone::Blue : command == Leave ? Tone::Red : Tone::Green;
        const Color ink = ButtonSurface(x, y, w, h, tone);
        Text(PixelUi::ButtonLabelX(x, w, label, 16), y + (h - 22) * .5f, label, ink, 16);
        buttons.push_back({x, y, w, h, command});
    }

    void PauseButton(float x, float y)
    {
        const Color ink = ButtonSurface(x, y, 32, 30, PixelUi::Tone::Gold);
        Rect(x + 9, y + 7, 4, 16, ink);
        Rect(x + 19, y + 7, 4, 16, ink);
        buttons.push_back({x, y, 32, 30, TogglePause});
    }

    void MiniMap(float x, float y)
    {
        PaperPanel(x - 11, y - 11, 177, 177);
        Rect(x - 3, y - 3, 161, 161, PixelUi::Inset());
        auto mapPoint = [&](double gx, double gy)
        {
            auto p = IsometricView::Project({gx, gy, 0});
            return IsometricView::Point{x + 77.5 + p.x * 2.4, y + 77.5 + p.y * 2.4};
        };
        for (int cy = 0; cy < LevelOne::MapSize; ++cy)
        {
            for (int cx = 0; cx < LevelOne::MapSize; ++cx)
            {
                double gx = cx - LevelOne::Center, gy = cy - LevelOne::Center;
                auto a = mapPoint(gx - .5, gy - .5), b = mapPoint(gx + .5, gy - .5);
                auto c = mapPoint(gx + .5, gy + .5), d = mapPoint(gx - .5, gy + .5);
                Color color =
                    level.blocked[cy * LevelOne::MapSize + cx] ? Color(.30f, .36f, .28f) : Color(.17f, .23f, .26f);
                scene.r.Triangle(
                    (float)a.x * scale,
                    (float)a.y * scale,
                    (float)b.x * scale,
                    (float)b.y * scale,
                    (float)c.x * scale,
                    (float)c.y * scale,
                    color,
                    color,
                    color
                );
                scene.r.Triangle(
                    (float)a.x * scale,
                    (float)a.y * scale,
                    (float)c.x * scale,
                    (float)c.y * scale,
                    (float)d.x * scale,
                    (float)d.y * scale,
                    color,
                    color,
                    color
                );
            }
        }
        auto marker = [&](LevelOne::Point p, Color c, float size)
        {
            auto point = mapPoint(p.x / LevelOne::CellSize, p.y / LevelOne::CellSize);
            Rect((float)point.x - size * .5f, (float)point.y - size * .5f, size, size, c);
        };
        for (const auto& e : level.enemies)
        {
            marker(
                e.p,
                e.kind == LevelOne::Boss ? Color(1, .57f, .23f) : Color(.72f, .33f, .27f),
                e.kind == LevelOne::Boss ? 6.f : 3.f
            );
        }
        if (level.bossState == 1)
        {
            marker(LevelOne::CenterOf(LevelOne::Center, LevelOne::Center + 9), Color(1, .65f, .3f), 7);
        }
        marker(level.p, PixelUi::Accent(), 5);
    }
};
