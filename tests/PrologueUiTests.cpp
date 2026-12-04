// Exercise the prologue buttons with the production UI and an in-memory world.
#ifdef NDEBUG
#undef NDEBUG
#endif
#define main EmbeddedGameEntry
#include "../SimpleGame/SimpleGame.cpp"
#undef main
#include "GlfwTestContext.h"
#include <cassert>

void DrawPrologueUi()
{
    g_Renderer->BeginFrame();
    g_Renderer->BeginWorld();
    g_Renderer->EndWorld();
    RenderUI();
    g_Renderer->EndFrame();
    assert(glGetError() == GL_NO_ERROR);
}

const Button& PrologueButton(int action)
{
    const auto button = std::find_if(
        g_Buttons.begin(),
        g_Buttons.end(),
        [action](const Button& item)
        {
            return item.action == action;
        }
    );
    assert(button != g_Buttons.end());
    assert(button->x >= 0 && button->y >= 0);
    assert(button->x + button->w <= UiWidth() && button->y + button->h <= UiHeight());
    return *button;
}

void ClickPrologueButton(int action)
{
    const auto& button = PrologueButton(action);
    const int x = (int)((button.x + button.w * .5f) * g_UiScale);
    const int y = (int)((button.y + button.h * .5f) * g_UiScale);
    Mouse(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, x, y);
}

int main()
{
    GlfwTestContext context(960, 640, 4, "PrologueUiTests");
    assert(context.window);
    g_Window = context.window;
    glewExperimental = GL_TRUE;
    assert(glewInit() == GLEW_OK);
    while (glGetError() != GL_NO_ERROR)
    {
    }
    g_Renderer.reset(new Renderer(960, 640));
    assert(g_Renderer->IsInitialized());
    g_Scene.reset(new GameScene(*g_Renderer, g_World));
    Reshape(960, 640);
    g_SaveBlocked = true;
    g_World.levelOne.active = false;
    g_World.player.inventory = InventoryLayout(g_World.player);

    RefreshTargets();
    Site target{};
    assert(Story::FindPrologueSite(g_World, target));
    DrawPrologueUi();
    assert(PrologueButton(StoryBattle).enabled);
    assert(std::count_if(g_Buttons.begin(), g_Buttons.end(), [](const Button& button)
    {
        return button.action == StoryBattle;
    }) == 1);
    assert(std::none_of(g_Buttons.begin(), g_Buttons.end(), [](const Button& button)
    {
        return button.action == UseBread || button.action == WorldMapOpen;
    }));
    assert(std::none_of(
        g_Buttons.begin(),
        g_Buttons.end(),
        [](const Button& button)
        {
            return button.action == PrologueInspect;
        }
    )); // The arrow guides from afar without opening a distant site.

    KeyDown('m', 0, 0);
    assert(g_Panel == WorldMapPanel);
    KeyUp('m', 0, 0);
    KeyDown('m', 0, 0);
    assert(!g_Panel);
    KeyUp('m', 0, 0);
    g_World.player.health = 80;
    const int startingBread = g_World.player.bread;
    KeyDown('2', 0, 0);
    KeyDown('e', 0, 0);
    assert(g_World.player.health == 80 && g_World.player.bread == startingBread);
    KeyUp('e', 0, 0);
    KeyDown('1', 0, 0);
    KeyDown('e', 0, 0);
    assert(g_World.player.health == 100 && g_World.player.bread == startingBread - 1 && g_ToastTime > 0);
    KeyUp('e', 0, 0);

    const auto pilgrim = GetSite(-1, 0);
    g_World.player.p = {pilgrim.p.x + 10, pilgrim.p.y};
    g_World.npcs.emplace_back();
    g_World.npcs.back().id = 1;
    g_World.npcs.back().p = g_World.player.p;
    RefreshTargets();
    assert(g_TargetKind == 2); // The normal interaction targets the nearer resident.
    KeyDown('e', 0, 0);
    assert(g_Dialog && g_TargetKind == 2 && g_World.player.bread == startingBread - 1);
    KeyUp('e', 0, 0);
    Act(Close);

    DrawPrologueUi();
    ClickPrologueButton(PrologueInspect);
    assert(g_Dialog && g_TargetKind == 1 && g_Sites[g_TargetIndex].key == pilgrim.key);
    Act(HealHerb);
    assert(Story::Bits(g_World.story.villageChoices) == 1 && !InCombat());

    const auto cache = GetSite(1, 0);
    g_World.player.p = cache.p;
    RefreshTargets();
    DrawPrologueUi();
    ClickPrologueButton(PrologueInspect);
    Act(TakeCache);
    assert(g_World.story.villageChoices == (Story::PrologueAid | Story::PrologueSupplies));
    DrawPrologueUi();
    assert(PrologueButton(StoryBattle).enabled);
    g_World.story.stage = Story::Abelon;
    DrawPrologueUi();
    assert(std::count_if(g_Buttons.begin(), g_Buttons.end(), [](const Button& button)
    {
        return button.action == StoryBattle;
    }) == 1);
    g_World.story.stage = Story::Prologue;
    g_World.story.villageChoices = 0;
    DrawPrologueUi();
    ClickPrologueButton(StoryBattle);
    assert(InCombat() && g_World.storyBattle.encounter == 1 && g_Panel == 0);
    assert(g_World.story.villageChoices == 0);

    g_World.storyBattle.active = false;
    g_World.story.stage = Story::Child;
    DrawPrologueUi();
    assert(PrologueButton(StoryBattle).enabled);
    SpecialKey(GLFW_KEY_F1, 0, 0);
    assert(InCombat() && g_World.storyBattle.encounter == 1);
    assert(g_World.story.stage == Story::Child && !g_World.story.childId);

    g_LevelView.reset();
    g_Scene.reset();
    g_Renderer.reset();
    g_Window = nullptr;
}
