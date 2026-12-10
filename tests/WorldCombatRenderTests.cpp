#define NOMINMAX
#include <Windows.h>
#include <array>
#include <cassert>
#include <fstream>
#include "../SimpleGame/Renderer.h"
#include "../SimpleGame/GameScene.h"
#include "GlfwTestContext.h"

static std::array<unsigned char, 4> ReadPixel(int x, int y)
{
    std::array<unsigned char, 4> pixel{};
    glReadPixels(x, 639 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
    return pixel;
}

static void CheckProjectileGlow(Renderer& renderer)
{
    const auto original = renderer.GetPostProcessing();
    for (const bool postEnabled : {false, true})
    {
        auto settings = original;
        settings.enabled = postEnabled;
        renderer.SetPostProcessing(settings);
        const auto draw = [&](bool addHostile)
        {
            renderer.BeginFrame();
            renderer.BeginWorld();
            renderer.ProjectileGlow(200, 320, 260, 320, 10, Color(1.f, .66f, .22f));
            if (addHostile)
            {
                renderer.ProjectileGlow(600, 320, 660, 320, 10, Color(1.f, .25f, .14f));
            }
            renderer.EndWorld();
            renderer.EndFrame();
            return renderer.GetFrameDrawCalls();
        };
        const auto single = draw(false);
        assert(draw(true) == single);
        const auto core = ReadPixel(260, 320);
        const auto halo = ReadPixel(260, 326);
        const auto hostileHalo = ReadPixel(660, 326);
        const auto background = ReadPixel(260, 375);
        assert(core[0] > halo[0] && halo[0] > background[0]);
        assert(halo[1] > hostileHalo[1] && hostileHalo[0] > background[0]);
        assert(glGetError() == GL_NO_ERROR);
    }
    renderer.SetPostProcessing(original);
}

int main()
{
    GlfwTestContext context(960,640,4,"WorldCombatRenderTests");assert(context.window);
    glewExperimental=GL_TRUE;assert(glewInit()==GLEW_OK);
    while(glGetError()!=GL_NO_ERROR){}
    Game::World w;w.levelOne.active=false;w.player.p={1100,0};
    Game::Animal animal;animal.actor.id=1;animal.actor.p=animal.actor.home={1200,0};w.wildlife.push_back(animal);
    Renderer renderer(960,640);assert(renderer.IsInitialized());
    CheckProjectileGlow(renderer);
    GameScene scene(renderer,w);scene.width=960;scene.height=640;
    WorldCombat::Update(w,.03f);
    renderer.BeginFrame();renderer.BeginWorld();scene.Render(-1,-1,{});renderer.EndWorld();renderer.EndFrame();
    glFinish();assert(glGetError()==GL_NO_ERROR);
    assert(scene.graph.Find(ActorKey{GameScene::PlayerRangeNode}));
    assert(scene.graph.Find(ActorKey{GameScene::WorldShotNode,0}));
    assert(w.worldAttackAnimation>0 && w.worldShots.size()==1);
    std::vector<unsigned char> pixels(960*640*4);
    glReadPixels(0,0,960,640,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    std::ofstream out("x64/npc-navigation/world-combat-960x640.rgba",std::ios::binary);
    out.write((const char*)pixels.data(),pixels.size());
    w.worldShots.clear();renderer.BeginFrame();renderer.BeginWorld();scene.Render(-1,-1,{});renderer.EndWorld();renderer.EndFrame();
    assert(!scene.graph.Find(ActorKey{GameScene::WorldShotNode,0}));
    assert(glGetError()==GL_NO_ERROR);
}
