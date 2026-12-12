/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)
Distributed under the What The Hell License.
*/
#include "stdafx.h"
#define NOMINMAX
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <future>
#include <iostream>
#include <memory>
#include "Dependencies/GLEW/glew-2.2.0/include/GL/glew.h"
#define GLFW_INCLUDE_NONE
#include "Dependencies/GLFW/glfw-3.4/include/GLFW/glfw3.h"
#include "Renderer.h"
#include "GameWorld.h"
#include "GameStory.h"
#include "GameScene.h"
#include "LevelOneView.h"
#include "WorldMonitor.h"
#include "AudioEngine.h"
#include "PixelUi.h"
#include "TitleScreen.h"

using namespace Game;
World g_World;
std::unique_ptr<Renderer> g_Renderer;
std::unique_ptr<TitleScreen> g_Title;
std::unique_ptr<GameScene> g_Scene;
std::unique_ptr<LevelOneView> g_LevelView;
std::unique_ptr<WorldMonitor> g_Monitor;
GameAudio::Engine g_Audio;
std::vector<Site> g_Sites;
bool g_Keys[256] = {};
double g_LastTick = 0;
int g_Width = 1440, g_Height = 900;
GLFWwindow* g_Window = nullptr;
double g_UpdateMs = 0, g_PreviousSwapMs = 0;
int g_TargetKind = -1, g_TargetIndex = -1, g_Panel = 0;
int g_JournalOffset = 0;
int g_AffinityPage = 0, g_AffinityVillage = -1, g_AffinitySelected = 0;
bool g_AffinityMetOnly = false, g_AffinityDescending = true;
double g_AffinityRefresh = -1;
uint64_t g_AffinityRevision = 0;
size_t g_AffinityPopulation = 0;
std::vector<size_t> g_AffinityRanking;
constexpr double AffinityFeedbackDuration = 1.65;
constexpr float AffinityFeedbackWidth = 130, AffinityFeedbackHeight = 25;
constexpr float AffinityFeedbackRise = 8;

struct AffinityFeedback
{
    int npcId = 0;
    int gain = 0;
    double startedAt = 0;
};

AffinityFeedback g_AffinityFeedback;
std::uint64_t g_NextAffinityFeedbackId = 1;
PlayerProfile g_ProfileDraft;
int g_ProfileField = 0;
bool g_ProfileSelected = false;
CharacterFacing g_ProfileFacing = CharacterFacing::Front;
Ability g_Secondary = AbilityCount;
int g_MouseX = 0, g_MouseY = 0;
bool g_Dialog = false, g_DeathConfirm = false, g_SaveBlocked = false, g_Focused = true;
bool g_NpcEconomy = false;
bool g_EquipmentShop = false;
std::wstring g_NpcDialogue;
int g_DivorceSpeaker = 0;
std::function<void()> g_HoverTooltip;
bool g_NpcTalkAwarded = false;
double g_Autosave = 0;
std::unique_ptr<World> g_PendingWorldSave;
std::future<bool> g_WorldSaveJob;
constexpr double InteractionRange = 64;
float g_UiScale = 1;
std::wstring g_Toast;
float g_ToastTime = 0;
float g_SleepTimer = 0;
bool g_CollapsePending = false;
bool g_ToastAtTop = false;
const Color g_Ink = PixelUi::Ink(), g_Muted = PixelUi::Muted(), g_Accent = PixelUi::Accent();

struct Button
{
    float x, y, w, h;
    int action;
    bool enabled;
    std::wstring label;
};

std::vector<Button> g_Buttons;

struct Choice
{
    std::wstring text;
    int action;
    bool enabled;
};

enum Action
{
    Open = 1,
    Close,
    Journal,
    Abilities,
    SaveNow,
    DeathQuestion,
    DeathAccept,
    CastInnate,
    CastAdjacent,
    UseRecovery = 12,
    Repair = 20,
    Rest,
    PickHerb,
    TakeCache,
    HealHerb,
    CarryWounded,
    Rob,
    ReadRelic,
    ReadFate,
    Offer,
    Train,
    Talk = 40,
    Share,
    TrainNpc,
    PrologueInspect = 61,
    StoryAdvance = 71,
    StoryBattle,
    StoryInvestigate,
    RescueNpc,
    ChangeNpc,
    ThreatenNpc,
    EndDestroy,
    EndSuccessor,
    EndFreedom,
    NpcEconomy,
    NpcSocial,
    BuyFood,
    SellHerb,
    AttackNpc,
    AvatarOpen = 100,
    AvatarApply,
    AvatarCancel,
    AvatarName,
    AvatarMotto,
    AvatarTurn,
    AffinityOpen = 120,
    AffinityPrevious,
    AffinityNext,
    AffinitySort,
    AffinityVillage,
    AffinityMet,
    WorldMapOpen,
    NpcDialogueContinue,
    InventoryOpen,
    InventorySlotFirst,
    Propose = 144,
    EnterHome,
    LeaveHome,
    SleepAtHome,
    DivorceNpc,
    EquipmentShopOpen,
    VillageShopOpen,
    VillageShopMode,
    BuyPotion,
    TreasuryOpen,
    HallGuide,
    EnterVillageHall,
    LeaveVillageHall,
    SitHall,
    StandHall,
    TreasuryRaid,
    AvatarHairColor = 200,
    AvatarSkin = 220,
    AvatarHairShape = 240,
    AvatarExpression = 260,
    AvatarOutfit = 280,
    AvatarCloth = 300,
    SelectTrainingFirst = 320,
    EquipmentBuyFirst = 400,
    EquipmentTargetFirst = 430,
    EquipmentCategoryFirst = 450,
    EquipmentSellFirst = 470,
    SkillTreeOpen = 500,
    LearnSkillFirst = 510,
    AffinitySelect = 1000
};

constexpr int WorldMapPanel = 6;
constexpr int InventoryPanel = 7;
constexpr int VillageShopPanel = 8;
constexpr int VillageTreasuryPanel = 9;
constexpr int SkillTreePanel = 10;
constexpr unsigned char InventoryLeft = 128, InventoryRight = 129;
constexpr unsigned char SprintLeft = 130, SprintRight = 131;

struct InventoryItem
{
    const wchar_t* name;
    const wchar_t* description;
};

constexpr InventoryItem InventoryItems[] = {
    {L"\ube75", L"\ube75\uc744 \uc120\ud0dd\ud558\uace0 \uc0c1\ud638\uc791\uc6a9\ud560 \ub300\uc0c1\uc774 \uc5c6\uc744 \ub54c E\ub97c \ub204\ub974\uba74 \uccb4\ub825\uc744 \ucd5c\ub300 30 \ud68c\ubcf5\ud569\ub2c8\ub2e4."},
    {L"\uc57d\ucd08", L"\ubd80\uc0c1\ub2f9\ud55c \ud589\uc778\uc774\ub098 \uc8fc\ubbfc\uc744 \uce58\ub8cc\ud560 \ub54c \uc0ac\uc6a9\ud569\ub2c8\ub2e4."},
    {L"\ubaa9\uc7ac", L"\uc57c\uc601\uc9c0\ub97c \uc218\ub9ac\ud558\uac70\ub098 \uc8fc\ubbfc\uc758 \uc0c8 \uc0b6\uc744 \ub3c4\uc6b8 \ub54c \uc0ac\uc6a9\ud569\ub2c8\ub2e4."},
    {L"\uae30\uc5b5 \ud30c\ud3b8", L"\uae30\uc5b5\uc774 \uae43\ub4e0 \uc81c\ub2e8\uc5d0 \ubc14\uce60 \uc218 \uc788\uc2b5\ub2c8\ub2e4."}
};
static_assert(sizeof(InventoryItems) / sizeof(InventoryItems[0]) == FirstEquipmentItem - 1, "Missing item metadata");
int g_InventorySlot = 0, g_InventoryDrag = -1;
int g_ShopVillage = -1;
int g_TreasuryVillage = -1;
constexpr float TreasuryRaidSeconds = 2.f;
struct TreasuryInteraction
{
    float remaining = 0;
    int fine = -1, speaker = 0;
};
TreasuryInteraction g_Treasury;
EquipmentSlot g_ShopCategory = EquipmentSlot::Weapon;
bool g_ShopSelling = false;

const wchar_t* EquipmentSlotName(EquipmentSlot slot)
{
    static const wchar_t* const names[] = {L"\ubb34\uae30", L"\ud22c\uad6c", L"\uac11\uc637", L"\ubc14\uc9c0", L"\ubd80\uce20"};
    static_assert(sizeof(names) / sizeof(names[0]) == EquipmentSlotCount, "Missing equipment slot labels");
    return names[(int)slot];
}

const wchar_t* InventoryItemName(int item)
{
    if (item == PotionItem) return L"\ud68c\ubcf5 \ud3ec\uc158";
    const auto* offer = EquipmentOffer(item);
    return offer ? offer->name : InventoryItems[item - 1].name;
}

std::vector<int> MarketItems(EquipmentSlot slot)
{
    if (slot == EquipmentSlot::Count) return {PotionItem};
    std::vector<int> items;
    for (int item = FirstEquipmentItem; item <= LastEquipmentItem; ++item)
    {
        if (EquipmentOffer(item)->slot == slot) items.push_back(item);
    }
    return items;
}

std::wstring EquipmentBonus(int item)
{
    const auto& offer = *EquipmentOffer(item);
    return std::wstring(offer.slot == EquipmentSlot::Weapon ? L"\uacf5\uaca9 \ud53c\ud574 +" : L"\ubc1b\ub294 \ud53c\ud574 -") +
        std::to_wstring(offer.bonusPercent) + L"%";
}

void AbilityUse(bool secondary);

void InputProfileCharacter(unsigned code)
{
    if (g_Panel != 4 || !g_ProfileField || code < 32 || code == 127 || code > 0x10ffff ||
        (code >= 0xd800 && code <= 0xdfff))
    {
        return;
    }
    auto& text = g_ProfileField == 1 ? g_ProfileDraft.name : g_ProfileDraft.motto;
    if (g_ProfileSelected)
    {
        text.clear();
        g_ProfileSelected = false;
    }
    AppendProfileCharacter(text, code, g_ProfileField == 1 ? PlayerProfile::NameLimit : PlayerProfile::MottoLimit);
}

bool InCombat()
{
    return g_World.levelOne.active || g_World.storyBattle.active;
}

LevelOne::Session& CurrentLevel()
{
    return g_World.storyBattle.active ? g_World.storyBattle : g_World.levelOne;
}

void EmitPlayerCue(GameAudio::Cue cue)
{
    if (InCombat())
    {
        const auto& position = CurrentLevel().p;
        GameAudio::Emit(cue, position.x, position.y, GameAudio::Space::Encounter);
    }
    else
    {
        const auto& position = g_World.player.p;
        GameAudio::Emit(cue, position.x, position.y);
    }
}

float UiWidth()
{
    return g_Width / g_UiScale;
}

float UiHeight()
{
    return g_Height / g_UiScale;
}

void Box(float x, float y, float w, float h, Color c)
{
    g_Renderer->Rect(x * g_UiScale, y * g_UiScale, w * g_UiScale, h * g_UiScale, c);
}

void PaperPanel(float x, float y, float w, float h)
{
    PixelUi::Panel(*g_Renderer, g_UiScale, x, y, w, h);
}

void Line(float ax, float ay, float bx, float by, float width, Color c)
{
    g_Renderer->Line(ax * g_UiScale, ay * g_UiScale, bx * g_UiScale, by * g_UiScale, width * g_UiScale, c);
}

void Text(float x, float y, const std::wstring& value, Color c, int size = 16)
{
    g_Renderer->Text(x * g_UiScale, y * g_UiScale, value, c, std::max(8, (int)(size * g_UiScale)));
}

void Notify(const std::wstring& s, bool atTop = false)
{
    g_Toast = s;
    g_ToastTime = 5;
    g_ToastAtTop = atTop;
    if (InCombat())
    {
        LevelOne::Notice(CurrentLevel(), s);
    }
}

bool HasSecondaryAbility(Ability ability)
{
    const auto& player = g_World.player;
    return ability >= Body && ability < AbilityCount && ability != player.ability && player.training[ability] > 0;
}

void RefreshSecondaryAbility()
{
    if (HasSecondaryAbility(g_Secondary))
    {
        return;
    }
    g_Secondary = AbilityCount;
    int strongest = 0;
    for (int i = Body; i < AbilityCount; ++i)
    {
        const auto ability = (Ability)i;
        if (HasSecondaryAbility(ability) && g_World.player.training[ability] > strongest)
        {
            strongest = g_World.player.training[ability];
            g_Secondary = ability;
        }
    }
}

void NotifyRebirth()
{
    RefreshSecondaryAbility();
    const std::wstring ability = std::wstring(L"\uc0c8 \uc120\ucc9c \uacc4\uc5f4 \ub7 ") + AbilityName(g_World.player.ability);
    Notify(InCombat() ? ability : Story::DeathMessage(g_World) + std::wstring(L"\n") + ability, true);
}

void NotifySaveFailure()
{
    Notify(
        L"\uc800\uc7a5\ud558\uc9c0 \ubabb\ud588\uc2b5\ub2c8\ub2e4. \uc800\uc7a5 \ud3f4\ub354\ub97c \ud655\uc778\ud574\uc8fc\uc138\uc694."
    );
}

void UpdateWorldSave()
{
    if (g_WorldSaveJob.valid())
    {
        if (g_WorldSaveJob.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        {
            return;
        }
        if (!g_WorldSaveJob.get())
        {
            NotifySaveFailure();
        }
    }
    if (!g_PendingWorldSave)
    {
        return;
    }

    // Only the snapshot crosses threads. A single writer owns the save's temporary file.
    try
    {
        g_WorldSaveJob = std::async(
            std::launch::async,
            [snapshot = std::move(g_PendingWorldSave)]
            {
                return Save(*snapshot);
            }
        );
    }
    catch (const std::system_error&)
    {
        NotifySaveFailure();
    }
}

void QueueWorldSave()
{
    if (g_SaveBlocked)
    {
        return;
    }

    g_PendingWorldSave.reset(new World(g_World));
    UpdateWorldSave();
}

bool Persist()
{
    if (g_SaveBlocked)
    {
        Notify(
            L"\uae30\uc874 \uc800\uc7a5\uc744 \uc77d\uc744 \uc218 \uc5c6\uc5b4 \ub36e\uc5b4\uc4f0\uae30\ub97c \uc911\ub2e8\ud588\uc2b5\ub2c8\ub2e4."
        );
        return false;
    }
    // An explicit save supersedes queued snapshots and must follow any active write.
    g_PendingWorldSave.reset();
    if (g_WorldSaveJob.valid())
    {
        g_WorldSaveJob.wait();
        g_WorldSaveJob = std::future<bool>();
    }
    if (!Save(g_World))
    {
        NotifySaveFailure();
        return false;
    }
    return true;
}

void RefreshTargets()
{
    if (g_Dialog)
    {
        return;
    }
    const int hall = VillageHallAt(g_World.player.p);
    if (hall < 0) g_Sites = Sites(g_World.player.p, 3);
    else g_Sites.clear();
    double best = InteractionRange;
    g_TargetKind = -1;
    g_TargetIndex = -1;
    for (size_t i = 0; i < g_Sites.size(); ++i)
    {
        const auto& site = g_Sites[i];
        if (!Story::SiteAvailable(g_World, site)) continue;
        double d = Distance(g_World.player.p, site.p);
        if (d < best)
        {
            best = d;
            g_TargetKind = 1;
            g_TargetIndex = (int)i;
        }
    }
    for (size_t i = 0; i < g_World.npcs.size(); ++i)
    {
        if (!g_World.npcs[i].life.alive || ResidentIndoors(g_World, g_World.npcs[i]))
        {
            continue;
        }
        double d = Distance(g_World.player.p, g_World.npcs[i].p);
        if (d < best && Society::HallResidentVisible(hall, g_World.npcs[i].p))
        {
            best = d;
            g_TargetKind = 2;
            g_TargetIndex = (int)i;
        }
    }
}

unsigned NewLevelSeed()
{
    std::random_device random;
    unsigned seed = random();
    return seed ? seed : 1;
}

void LevelCommand(LevelOneView::Command command)
{
    if (!g_LevelView)
    {
        return;
    }
    auto& level = CurrentLevel();
    switch (command)
    {
        case LevelOneView::TogglePause:
            if (level.phase == LevelOne::Fighting)
            {
                g_LevelView->paused = !g_LevelView->paused;
            }
            break;
        case LevelOneView::Resume:
            if (level.judgementPending)
            {
                level.judgementPending = false;
                level.judgementSeen = true;
                Persist();
            }
            g_LevelView->paused = false;
            break;
        case LevelOneView::Retry:
            if (level.phase == LevelOne::Fighting)
            {
                return;
            }
            if (level.encounter)
            {
                Story::BeginBattle(g_World, NewLevelSeed(), level.encounter);
            }
            else
            {
                LevelOne::Start(level, NewLevelSeed());
            }
            g_LevelView->paused = false;
            Persist();
            break;
        case LevelOneView::SaveGame:
            if (Persist())
            {
                LevelOne::Notice(
                    level,
                    L"\uacbd\uc791\uc9c0\uc758 \uc9c4\ud589 \uc0c1\ud669\uc744 \uc800\uc7a5\ud588\uc2b5\ub2c8\ub2e4."
                );
            }
            break;
        case LevelOneView::Leave:
            level.active = false;
            g_LevelView->paused = false;
            g_Panel = level.encounter && level.phase != LevelOne::Fighting ? 3 : 0;
            g_Scene->cameraOverride = false;
            RefreshTargets();
            Persist();
            break;
        default:
            return;
    }
    std::fill(std::begin(g_Keys), std::end(g_Keys), false);
    g_Buttons.clear();
}

std::wstring SiteName(const Site& s)
{
    auto st = State(g_World, s.key);
    switch (s.kind)
    {
        case Camp:
            return st.stage ? L"\ubd88\ube5b\uc774 \ub3cc\uc544\uc628 \uc57c\uc601\uc9c0"
                            : L"\uaebc\uc9c4 \uc57c\uc601\uc9c0";
        case Wounded:
            if (st.trained) return L"\uc21c\ub840\uc790\uac00 \ub0a8\uae34 \uc99d\uc5b8";
            return st.stage == 1   ? L"\uc0b4\uc544\ub0a8\uc740 \uc21c\ub840\uc790"
                   : st.stage == 2 ? L"\uc785\uc744 \ub2eb\uc740 \ud589\uc778"
                                   : L"\ubd80\uc0c1\ub2f9\ud55c \ud589\uc778";
        case Herb:
            return L"\uc740\uc78e \uc57d\ucd08 \uad70\ub77d";
        case Cache:
            return st.stage ? L"\ube44\uc6cc\uc9c4 \uc218\ub808" : L"\ubc84\ub824\uc9c4 \ubcf4\uae09 \uc218\ub808";
        case Relic:
            return L"\uae30\uc5b5\uc774 \ub0a8\uc740 \ud3d0\ud5c8";
        default:
            return L"\uc774\ub984 \uc5c6\ub294 \uc790\ub4e4\uc758 \uc81c\ub2e8";
    }
}

std::wstring TargetName()
{
    if (g_TargetKind == 1)
    {
        return SiteName(g_Sites[g_TargetIndex]);
    }
    if (g_TargetKind == 2)
    {
        if (g_World.npcs[g_TargetIndex].id == g_World.story.childId)
        {
            return g_World.npcs[g_TargetIndex].Name() +
                   L" / \uae30\uc5b5\uc758 \ud30c\ud3b8\uc744 \uc9c0\ub2cc \uc544\uc774";
        }
        const auto& n = g_World.npcs[g_TargetIndex];
        if (g_World.society.villages[n.life.village].headmanId == n.id)
        {
            return n.Name() + L" / \uc774\uc7a5";
        }
        return n.Name() + L" / " + (Spouse(g_World) == &n ? L"\ubc30\uc6b0\uc790" : Society::JobName(n.life.job)) +
            (n.origin == 0 ? L"  \uacc4\uc2b9\uc790" : L"");
    }
    return L"";
}

std::vector<Choice> Choices()
{
    std::vector<Choice> c;
    const auto& p = g_World.player;
    if (g_DeathConfirm)
    {
        return {
            {L"\uc774 \uc0b6\uc744 \ub9c8\uce5c\ub2e4", DeathAccept, true},
            {L"\uc0b4\uc544\uac08 \uae38\uc744 \ub354 \ucc3e\ub294\ub2e4", Close, true}
        };
    }
    if (g_TargetKind == 2)
    {
        if (g_TargetIndex < 0 || g_TargetIndex >= (int)g_World.npcs.size())
        {
            return c;
        }
        const auto& n = g_World.npcs[g_TargetIndex];
        if (!n.life.alive)
        {
            return c;
        }
        if (!g_NpcDialogue.empty())
        {
            return {{L"\uacc4\uc18d", NpcDialogueContinue, true}};
        }
        if (Distance(n.p, p.p) > 90)
        {
            return c;
        }
        if (g_EquipmentShop)
        {
            for (int item : Society::MerchantEquipment(n))
            {
                c.push_back({InventoryItemName(item), EquipmentBuyFirst + item - FirstEquipmentItem,
                             Society::CanBuyEquipment(g_World, n, item)});
            }
            c.push_back({L"\ub3cc\uc544\uac00\uae30", NpcSocial, true});
            return c;
        }
        if (g_NpcEconomy)
        {
            c.push_back({L"\ube75 \uad6c\ub9e4  /  \uc740\ud654 " + std::to_wstring(Society::BreadPrice(g_World)),
                         BuyFood, Society::CanPlayerTrade(g_World, n, true)});
            c.push_back({L"\uc57d\ucd08 \ud310\ub9e4  /  \uc740\ud654 " + std::to_wstring(Society::HerbSalePrice(g_World)),
                         SellHerb, Society::CanPlayerTrade(g_World, n, false)});
            c.push_back(
                {L"\uacf5\uaca9",
                 AttackNpc,
                 g_World.society.playerCooldown <= 0 && Distance(n.p, p.p) <= 65 &&
                     (n.id != g_World.story.childId || g_World.story.childComplete)}
            );
            c.push_back({L"\ub300\ud654", NpcSocial, true});
            return c;
        }
        c.push_back({L"\uac70\ub798 / \uc804\ud22c", NpcEconomy, true});
        if (n.life.job == Society::Merchant)
        {
            c.push_back({L"\uc0c1\uc778\uc758 \uc7a5\ube44 \ubcf4\uae30", EquipmentShopOpen, Society::CanTrade(g_World, n)});
        }
        double talkWait = Affinity::Remaining(g_World.society.elapsed, n.affinity.lastTalk, Affinity::TalkCooldown);
        std::wstring talkReward = n.relationship >= 100 ? L"\ucd5c\ub300 \ud638\uac10\ub3c4" : talkWait > 1e-8
            ? L"\ud638\uac10\ub3c4 \ubcf4\uc0c1\uae4c\uc9c0 " + std::to_wstring((int)std::ceil(talkWait)) + L"\ucd08"
            : L"\ud638\uac10\ub3c4 +" + std::to_wstring(Affinity::Amount(Affinity::Conversation));
        c.push_back({L"\ub2e4\uc2dc \ub300\ud654\ud558\uae30  \u00b7  " + talkReward, Talk, true});
        if (Spouse(g_World) == &n)
        {
            c.push_back({L"\uc774\ud63c\ud558\uae30", DivorceNpc, true});
        }
        else if (CanPropose(g_World, n))
        {
            c.push_back({L"\uccad\ud63c\ud558\uae30", Propose, true});
        }
        c.push_back({L"\ube75\uc744 \ub098\ub208\ub2e4  \u00b7  \ube75 1", Share, p.bread > 0 && n.relationship < 100});
        bool related = Adjacent(p.ability, n.ability);
        c.push_back(
            {related ? std::wstring(AbilityName(n.ability)) +
                           L" \uacc4\uc5f4 \uc218\ub828  \u00b7  \uc2e0\ub8b0 1, \uae30\ub825 25"
                     : L"\uc774 \uacc4\uc5f4\uc740 \ub0b4 \uace0\uc720\ub2a5\ub825\uacfc \uba40\ub2e4",
             TrainNpc,
             related && n.trust > 0 && !p.training[n.ability] && p.stamina >= 25}
        );
        c.push_back(
            {L"\uc0c1\ucc98\ub97c \ub3cc\ubcf4\uace0 \ubcf4\ud638\ud55c\ub2e4 \u00b7 \uc57d\ucd08 1",
             RescueNpc,
             n.met && !n.saved && p.herbs > 0}
        );
        c.push_back(
            {L"\ub2e4\ub978 \uc0b6\uc744 \uc2dc\uc791\ud558\ub3c4\ub85d \ub3d5\ub294\ub2e4 \u00b7 \ubaa9\uc7ac 2",
             ChangeNpc,
             !n.changed && n.relationship >= 50 && p.wood >= 2}
        );
        c.push_back({L"\ubcf5\uc885\uc744 \uac15\uc694\ud55c\ub2e4", ThreatenNpc, n.relationship > -100});
        return c;
    }
    if (g_TargetKind != 1)
    {
        return c;
    }
    const auto& s = g_Sites[g_TargetIndex];
    auto st = State(g_World, s.key);
    if (Story::CanInvestigate(g_World, s))
    {
        c.push_back(
            {L"\uacc4\uc2b9\uc758 \ubc95\uce59\uc5d0 \uad00\ud55c \ud754\uc801\uc744 \uc870\uc0ac\ud55c\ub2e4",
             StoryInvestigate,
             true}
        );
    }
    switch (s.kind)
    {
        case Camp:
            if (!st.stage)
            {
                c.push_back(
                    {L"\uc57c\uc601\uc9c0 \ubcf5\uad6c  \u00b7  \ubaa9\uc7ac " + std::to_wstring(RepairWood(p)), Repair, p.wood >= RepairWood(p)}
                );
            }
            else
            {
                c.push_back({L"\uc2dd\uc0ac\ud558\uace0 \uc270\ub2e4  \u00b7  \ube75 1", Rest, p.bread > 0});
            }
            break;
        case Wounded:
            if (st.trained) break;
            if (st.stage == 0)
            {
                c.push_back(
                    {L"\uc57d\ucd08\ub85c \uce58\ub8cc\ud55c\ub2e4  \u00b7  \uc57d\ucd08 1", HealHerb, p.herbs > 0}
                );
                c.push_back(
                    {L"\uc0c1\ucc98\ub97c \ubb34\ub985\uc4f0\uace0 \ubd80\ucd95\ud574 \uad6c\uc870\ud55c\ub2e4  \u00b7  \uccb4\ub825 18",
                     CarryWounded,
                     p.health > 18}
                );
                c.push_back({L"\uc2dd\ub7c9\uc744 \ube7c\uc557\ub294\ub2e4  \u00b7  \ube75 2 \ud68d\ub4dd", Rob, true});
            }
            else if (st.stage == 1)
            {
                const auto lesson = PilgrimLesson(p, s.ability);
                const int gain = TrainingGain(p, lesson);
                if (!gain)
                {
                    c.push_back({L"\ub354 \ubc30\uc6b8 \uc218 \uc788\ub294 \uae30\uc220\uc774 \uc5c6\ub2e4", Train, false});
                }
                else
                {
                    c.push_back({std::wstring(AbilityName(lesson)) +
                                     L" \uc218\ub828 +" + std::to_wstring(gain) +
                                     L"  \u00b7  \ube75 1, \uae30\ub825 25",
                                 Train, p.bread > 0 && p.stamina >= PilgrimTrainingCost});
                }
            }
            break;
        case Herb:
            c.push_back(
                {g_World.time >= st.readyAt
                     ? L"\ubfcc\ub9ac\ub97c \ub0a8\uae30\uace0 \ucc44\uc9d1  \u00b7  \uc57d\ucd08 " + std::to_wstring(HerbYield(g_World))
                     : L"\uc0c8 \uc78e\uc774 \uc790\ub77c\uae30\ub97c \uae30\ub2e4\ub9b0\ub2e4",
                 PickHerb,
                 g_World.time >= st.readyAt}
            );
            break;
        case Cache:
            c.push_back(
                {L"\ubcf4\uae09\ud488 \ucc59\uae30\uae30  \u00b7  \ubaa9\uc7ac " + std::to_wstring(CacheWood(g_World)) + L", \ube75 1",
                 TakeCache,
                 st.stage == 0}
            );
            break;
        case Relic:
            c.push_back(
                {L"\uae30\uc5b5\uc5d0 \uc190\uc744 \ub304\ub2e4  \u00b7  \uccb4\ub825 16, \ud30c\ud3b8 1 \ud68d\ub4dd",
                 ReadRelic,
                 st.stage == 0}
            );
            c.push_back(
                {L"\uace0\uc720\ub2a5\ub825\uc73c\ub85c \uc9d5\uc870\ub97c \uc77d\ub294\ub2e4  \u00b7  \uae30\ub825 35",
                 ReadFate,
                 st.stage == 0 && p.ability == Fate && p.stamina >= 35}
            );
            break;
        case Shrine:
            c.push_back(
                {L"\uae30\uc5b5\uc758 \ud30c\ud3b8\uc744 \ubc14\uce5c\ub2e4  \u00b7  \ud30c\ud3b8 1",
                 Offer,
                 p.fragments > 0 && st.stage == 0}
            );
            c.push_back({L"\ub0b4 \uc0b6\uc758 \ub05d\uc744 \uc0dd\uac01\ud55c\ub2e4", DeathQuestion, true});
            break;
    }
    return c;
}

std::wstring Description()
{
    if (g_DeathConfirm)
    {
        return g_World.story.ending == Story::Destroy
                   ? L"\uacc4\uc2b9\uc758 \ubc95\uce59\uc740 \ub05d\ub0ac\ub2e4. \uc774 \uc8fd\uc74c\uc740 \uc0c8 \uacc4\uc2b9\uc790\ub97c \ub9cc\ub4e4\uc9c0 \uc54a\ub294\ub2e4. \uc2dd\ub7c9\uacfc \ud30c\ud3b8\uc758 \uc808\ubc18\uc744 \uc783\uace0, \uc0c1\ucc98\ub97c \uc548\uc740 \ucc44 \ub3cc\uc544\uc628\ub2e4."
                   : L"\ud558\ub098\uc758 \uc8fd\uc74c\uc740 \ud558\ub098\uc758 \uc0dd\uba85\uc744 \ub9cc\ub4e0\ub2e4. \uc0c8 \uc0dd\uba85\uc740 \ub098\uc758 \uae30\uc5b5\uc774 \uc544\ub2c8\ub77c \uc0b6\uc758 \ubc29\ud5a5\uc744 \ubb3c\ub824\ubc1b\ub294\ub2e4. \uc138\uacc4\uc640 \uad00\uacc4\ub294 \uacc4\uc18d\ub41c\ub2e4.";
    }
    if (g_TargetKind == 2)
    {
        auto& n = g_World.npcs[g_TargetIndex];
        return Society::Status(n) + L"\n" + AbilityName(n.ability) + L" / " + Society::VillageName(n.life.village);
    }
    const auto& s = g_Sites[g_TargetIndex];
    auto st = State(g_World, s.key);
    switch (s.kind)
    {
        case Camp:
            return st.stage
                       ? L"\ub2e4\uc2dc \ud53c\uc6b4 \ubd88\uc774 \uc5ec\ud589\uc790\ub4e4\uc744 \uae30\ub2e4\ub9b0\ub2e4. \uc5ec\uae30\uc11c \uc26c\uba74 \uc0c1\ucc98\uc640 \uae30\ub825\uc774 \ud68c\ubcf5\ub418\uace0, \ub2e4\uc74c \uc0b6\uc774 \uc2dc\uc791\ub420 \uc7a5\uc18c\ub85c \ub0a8\ub294\ub2e4."
                       : L"\uc816\uc740 \uc7ac \uc544\ub798 \uc791\uc740 \ubd88\uc528\uac00 \ub0a8\uc544 \uc788\ub2e4. \uc218\ub808\uc5d0\uc11c \ubaa9\uc7ac\ub97c \uac00\uc838\uc624\uba74 \uc774\uacf3\uc5d0 \ub2e4\uc2dc \ubd88\uc744 \ud53c\uc6b8 \uc218 \uc788\ub2e4.";
        case Wounded:
            if (st.trained)
            {
                return L"\ub5a0\ub09c \uc21c\ub840\uc790\uac00 \uad50\ub2e8\uc5d0 \uad00\ud55c \uc99d\uc5b8\uc744 \uc885\uc774\uc5d0 \ub0a8\uacbc\ub2e4.";
            }
            return st.stage == 0
                       ? L"\ud589\uc778\uc774 \uc0c1\ucc98\ub97c \ub204\ub978 \ucc44 \ub5a8\uace0 \uc788\ub2e4. \uc57d\ucd08\uac00 \uc5c6\ub2e4\uba74 \uc548\uc804\ud55c \uacf3\uae4c\uc9c0 \ubd80\ucd95\ud574 \uad6c\uc870\ud560 \uc218 \uc788\ub2e4. \ubb34\ub9ac\ud55c \uad6c\uc870\ub294 \ub0b4 \ubab8\uc5d0 \uc0c1\ucc98\ub97c \ub0a8\uae34\ub2e4."
                   : st.stage == 1
                       ? std::wstring(
                             L"\ub2f9\uc2e0\uc774 \uc0b4\ub9b0 \uc21c\ub840\uc790\uac00 \ub3cc\uc544\uc654\ub2e4. \ub2f9\uc2e0\uacfc \uc5f0\uad00\ub41c \uacc4\uc5f4\uc758 \uae30\uc220\uc744 \ub098\ub204\uace0 \uc2f6\uc5b4 \ud55c\ub2e4."
                         )
                       : L"\ud589\uc778\uc740 \ub2f9\uc2e0\uc744 \uc54c\uc544\ubcf4\uace0 \uc18c\uc9c0\ud488\uc744 \uac10\ucd98\ub2e4. \uae38\uc740 \uadf8\ub300\ub85c\uc9c0\ub9cc, \uad00\uacc4\ub294 \uc774\uc804\uc73c\ub85c \ub3cc\uc544\uac00\uc9c0 \uc54a\ub294\ub2e4.";
        case Herb:
            return g_World.time >= st.readyAt
                       ? L"\ucc28\uac00\uc6b4 \ub545\uc5d0\uc11c\ub3c4 \uc740\ube5b \uc78e\uc774 \ub3cb\uc558\ub2e4. \ubfcc\ub9ac\ub97c \ub0a8\uae30\uba74 \uc2dc\uac04\uc774 \ud750\ub978 \ub4a4 \ub2e4\uc2dc \ucc44\uc9d1\ud560 \uc218 \uc788\ub2e4."
                       : L"\uc78e\uc744 \uac70\ub454 \uc790\ub9ac\uc5d0 \uc5b4\ub9b0 \uc2f9\uc774 \ub0a8\uc558\ub2e4. \uc774 \uad70\ub77d\uc740 \uc0ac\ub77c\uc9c0\uc9c0 \uc54a\ub294\ub2e4.";
        case Cache:
            return st.stage
                       ? L"\ucc59\uaca8\uac04 \ubb3c\uac74\uc758 \uc790\ub9ac\ub294 \ube44\uc5b4 \uc788\ub2e4. \ubd80\uc11c\uc9c4 \uc218\ub808\ub294 \ub204\uad70\uac00 \uc9c0\ub098\uac14\ub2e4\ub294 \ud754\uc801\uc73c\ub85c \ub0a8\ub294\ub2e4."
                       : L"\uc9c4\ud759 \uc18d\uc5d0 \uc218\ub808\uac00 \ubc84\ub824\uc838 \uc788\ub2e4. \ub9c8\ub978 \ubaa9\uc7ac\uc640 \uba39\uc744 \uc218 \uc788\ub294 \ube75\uc774 \ucc9c \uc544\ub798 \ub0a8\uc544 \uc788\ub2e4.";
        case Relic:
            return st.stage
                       ? L"\uc77d\uc5b4\ub0b8 \uae30\uc5b5\uc740 \uc774\ubbf8 \ub2f9\uc2e0\uc5d0\uac8c \uc62e\uaca8\uc654\ub2e4. \ud3d0\ud5c8\ub294 \uc5ec\uc804\ud788 \uc774 \uc790\ub9ac\uc5d0 \ub0a8\uc544 \uc788\ub2e4."
                       : L"\ub3cc \ud2c8\uc5d0 \ub204\uad70\uac00\uc758 \ub9c8\uc9c0\ub9c9 \uc21c\uac04\uc774 \ub0a8\uc544 \uc788\ub2e4. \ub9e8\uc190\uc73c\ub85c \ub9cc\uc9c0\uba74 \uc0dd\uba85\ub825\uc744 \uc783\ub294\ub2e4. \uc6b4\uba85 \uacc4\uc5f4\uc758 \uc9d5\uc870 \uc77d\uae30\ub85c \uc704\ud5d8\uc744 \ud53c\ud560 \uc218 \uc788\ub2e4.";
        default:
            return st.stage
                       ? L"\ub2f9\uc2e0\uc774 \ub0a8\uae34 \ucd1b\ubd88\uc774 \uc5b4\ub460 \uc18d\uc5d0\uc11c \ud0c0\uc624\ub978\ub2e4. \uc8fd\uc740 \uc790\ub4e4\uc758 \uc774\ub984\uc740 \uc544\uc9c1 \uc9c0\uc6cc\uc9c0\uc9c0 \uc54a\uc558\ub2e4."
                       : L"\ub3cc\uc5d0 \uc0c8\uae34 \uc774\ub984\ub4e4\uc774 \ub2f3\uc544 \uc788\ub2e4. \uae30\uc5b5\uc758 \ud30c\ud3b8 \ud558\ub098\ub97c \ubc14\uce58\uba74 \uc774\uacf3\uc5d0 \uc791\uc740 \ubd88\ube5b\uc744 \ub0a8\uae38 \uc218 \uc788\ub2e4.";
    }
}

bool CanSelectInventorySlots()
{
    if (g_Panel == InventoryPanel)
    {
        return true;
    }
    return !g_Dialog && !g_Panel && (!InCombat() ||
        (!g_LevelView->paused && !CurrentLevel().judgementPending && CurrentLevel().phase == LevelOne::Fighting));
}

int NearbyHomeAction()
{
    const auto& player = g_World.player;
    if (!player.indoors)
    {
        return Distance(player.p, PlayerHouseEntrance()) <= 44 ? EnterHome : 0;
    }
    const auto home = PlayerHome(g_World);
    if (Bedtime(g_World.time) && Distance(player.roomPosition, home.BedApproach()) <= 27) return SleepAtHome;
    if (Distance(player.roomPosition, home.Door()) <= 26) return LeaveHome;
    return 0;
}

int NearbyHallGuide()
{
    const auto& p = g_World.player;
    const int hall = VillageHallAt(p.p);
    return !p.indoors && hall >= 0 &&
        Distance(p.p, VillageHallPoint(hall, VillageHallCounter.x, VillageHallCounter.y - 17)) <= 19 ? hall : -1;
}

int NearbyHallAction()
{
    if (ActiveHallSeat(g_World.player) >= 0) return StandHall;
    const int door = NearbyHallDoor(g_World);
    if (door >= 0) return VillageHallInterior(g_World.player.p, door) ? LeaveVillageHall : EnterVillageHall;
    return NearbyHallChair(g_World) >= 0 ? SitHall : 0;
}

const wchar_t* HallActionLabel(int action)
{
    switch (action)
    {
        case EnterVillageHall: return L"\uc785\uc7a5\ud558\uae30  E";
        case LeaveVillageHall: return L"\ub098\uac00\uae30  E";
        case SitHall: return L"\uc549\uae30  E";
        default: return L"\uc77c\uc5b4\ub098\uae30  E";
    }
}

int HeldRecoveryItem()
{
    if (g_InventorySlot < 0 || g_InventorySlot >= InventoryColumns) return 0;
    const int item = g_World.player.inventory[g_InventorySlot];
    return item == BreadItem || item == PotionItem ? item : 0;
}

void BeginHomeSleep(bool collapsed)
{
    g_World.player.hallSeat = -1;
    g_SleepTimer = 2.2f;
    g_CollapsePending = collapsed;
    if (!collapsed) g_World.player.roomPosition = PlayerHome(g_World).BedApproach();
    g_Dialog = g_DeathConfirm = false;
    g_NpcDialogue.clear();
    g_DivorceSpeaker = 0;
    g_Panel = 0;
    g_InventoryDrag = -1;
    g_InventorySlot %= InventoryColumns;
    g_Buttons.clear();
    std::fill(std::begin(g_Keys), std::end(g_Keys), false);
    g_Scene->playerMotion.Stop();
}

bool BeginSpouseDivorce(Npc& npc)
{
    if (Spouse(g_World) != &npc || npc.relationship >= 50) return false;
    g_DivorceSpeaker = npc.id;
    g_TargetKind = 2;
    g_TargetIndex = npc.id - 1;
    g_Dialog = true;
    g_NpcTalkAwarded = false;
    g_NpcDialogue = L"\uc6b0\ub9ac \uc0ac\uc774\uac00 \uc608\uc804 \uac19\uc9c0 \uc54a\uc544\uc694. \uc774\uc81c \uc774\ud63c\ud558\uace0 \uac01\uc790\uc758 \uae38\uc744 \uac00\uace0 \uc2f6\uc5b4\uc694.";
    npc.motion.Update(g_World.player.p.x - npc.p.x, g_World.player.p.y - npc.p.y, 0, 0);
    g_Buttons.clear();
    std::fill(std::begin(g_Keys), std::end(g_Keys), false);
    return true;
}

void UpdateTreasuryRaid(float dt)
{
    if (g_Panel != VillageTreasuryPanel || g_Treasury.remaining <= 0)
    {
        return;
    }
    g_Treasury.remaining = std::max(0.f, g_Treasury.remaining - dt);
    const auto result = Society::AdvancePlayerTreasuryRaid(g_World, g_TreasuryVillage, g_Treasury.remaining <= 0);
    if (result.outcome == Society::TreasuryRaidOutcome::Pending)
    {
        return;
    }
    g_Treasury.remaining = 0;
    g_Buttons.clear();
    if (result.outcome == Society::TreasuryRaidOutcome::Caught)
    {
        g_Treasury.fine = result.amount;
        g_Treasury.speaker = result.headmanId;
        QueueWorldSave();
    }
    else if (result.outcome == Society::TreasuryRaidOutcome::Looted)
    {
        EmitPlayerCue(GameAudio::Cue::Trade);
        Notify(L"\uae08\uace0 \uc57d\ud0c8  \uc740\ud654 +" + std::to_wstring(result.amount));
        QueueWorldSave();
    }
    else
    {
        Notify(L"\uc9c0\uae08\uc740 \uae08\uace0\ub97c \uc57d\ud0c8\ud560 \uc218 \uc5c6\uc2b5\ub2c8\ub2e4.");
    }
}

void Act(int action)
{
    if (g_SleepTimer > 0)
    {
        return;
    }
    if (g_DivorceSpeaker)
    {
        if (action != Close && action != NpcDialogueContinue) return;
        auto* spouse = Society::Find(g_World, g_DivorceSpeaker);
        g_DivorceSpeaker = 0;
        g_Dialog = false;
        g_NpcDialogue.clear();
        g_Buttons.clear();
        if (spouse && Divorce(g_World, *spouse))
        {
            Notify(L"\uc774\ud63c\ud588\uc2b5\ub2c8\ub2e4.", true);
            QueueWorldSave();
        }
        return;
    }
    if (action == SkillTreeOpen && !InCombat() && !g_Dialog && !g_World.player.indoors &&
        (!g_Panel || g_Panel == 2 || g_Panel == SkillTreePanel))
    {
        g_Panel = g_Panel == SkillTreePanel ? 0 : SkillTreePanel;
        g_Buttons.clear();
        return;
    }
    if (g_Panel == SkillTreePanel && action >= LearnSkillFirst &&
        action < LearnSkillFirst + AbilityCount * SkillsPerTree)
    {
        const int index = action - LearnSkillFirst;
        if (LearnSkill(g_World, static_cast<Ability>(index / SkillsPerTree), index % SkillsPerTree))
        {
            EmitPlayerCue(GameAudio::Cue::Growth);
            g_Buttons.clear();
            QueueWorldSave();
        }
        return;
    }
    if (action >= EnterVillageHall && action <= StandHall)
    {
        if (!g_Panel && !g_Dialog && !InCombat() && NearbyHallAction() == action)
        {
            const bool moved = action == EnterVillageHall || action == LeaveVillageHall
                ? UseHallDoor(g_World) : UseHallChair(g_World);
            if (moved)
            {
                if (action == EnterVillageHall) g_Scene->ResetHallZoom();
                g_Scene->playerMotion.Stop();
                g_Buttons.clear();
                RefreshTargets();
                QueueWorldSave();
            }
        }
        return;
    }
    if (action == TreasuryOpen)
    {
        if (!g_Panel && !g_Dialog && !InCombat() &&
            (g_TreasuryVillage = Society::NearbyTreasury(g_World)) >= 0)
        {
            g_Panel = VillageTreasuryPanel;
            g_Treasury = {};
            g_Buttons.clear();
            std::fill(std::begin(g_Keys), std::end(g_Keys), false);
        }
        return;
    }
    if (g_Panel == VillageTreasuryPanel)
    {
        if (action == Close)
        {
            g_Panel = 0;
            g_TreasuryVillage = -1;
            g_Treasury = {};
            g_Buttons.clear();
        }
        else if (action == TreasuryRaid && g_Treasury.remaining <= 0 && g_Treasury.fine < 0 &&
                 Society::CanRaidTreasury(g_World, g_TreasuryVillage))
        {
            g_Treasury.remaining = TreasuryRaidSeconds;
            g_Buttons.clear();
            UpdateTreasuryRaid(0);
        }
        return;
    }
    if (action == VillageShopOpen)
    {
        if (!g_Panel && !g_Dialog && !InCombat() && (g_ShopVillage = NearbyVillageShop(g_World)) >= 0)
        {
            g_ShopCategory = EquipmentSlot::Weapon;
            g_ShopSelling = false;
            g_Panel = VillageShopPanel;
            g_Buttons.clear();
            std::fill(std::begin(g_Keys), std::end(g_Keys), false);
        }
        return;
    }
    if (g_Panel == VillageShopPanel)
    {
        if (action == Close)
        {
            g_Panel = 0;
            g_ShopVillage = -1;
            g_Buttons.clear();
        }
        else if (action >= EquipmentCategoryFirst &&
                 action < EquipmentCategoryFirst + EquipmentSlotCount + (g_ShopSelling ? 0 : 1))
        {
            g_ShopCategory = (EquipmentSlot)(action - EquipmentCategoryFirst);
            g_Buttons.clear();
        }
        else if (action == VillageShopMode)
        {
            g_ShopSelling = !g_ShopSelling;
            if (g_ShopSelling && g_ShopCategory == EquipmentSlot::Count) g_ShopCategory = EquipmentSlot::Weapon;
            g_Buttons.clear();
        }
        else if (action == BuyPotion && !g_ShopSelling && g_ShopCategory == EquipmentSlot::Count &&
                 Society::PlayerBuyPotion(g_World, g_ShopVillage))
        {
            EmitPlayerCue(GameAudio::Cue::Trade);
            g_Buttons.clear();
            QueueWorldSave();
        }
        else if (!g_ShopSelling && action >= EquipmentBuyFirst && action < EquipmentBuyFirst + EquipmentItemCount)
        {
            const int item = FirstEquipmentItem + action - EquipmentBuyFirst;
            if (EquipmentOffer(item)->slot == g_ShopCategory && Society::PlayerBuyMarketEquipment(g_World, g_ShopVillage, item))
            {
                EmitPlayerCue(GameAudio::Cue::Trade);
                g_Buttons.clear();
                QueueWorldSave();
            }
        }
        else if (g_ShopSelling && action >= EquipmentSellFirst && action < EquipmentSellFirst + EquipmentItemCount)
        {
            const int item = FirstEquipmentItem + action - EquipmentSellFirst;
            if (EquipmentOffer(item)->slot == g_ShopCategory && Society::PlayerSellMarketEquipment(g_World, g_ShopVillage, item))
            {
                EmitPlayerCue(GameAudio::Cue::Trade);
                g_Buttons.clear();
                QueueWorldSave();
            }
        }
        return;
    }
    if (action == InventoryOpen)
    {
        const bool closing = g_Panel == InventoryPanel;
        if (!closing && (g_Dialog || g_Panel == 4 ||
            (InCombat() && (g_LevelView->paused || CurrentLevel().judgementPending ||
                (CurrentLevel().phase != LevelOne::Fighting && !LevelOne::HasNextBoss(CurrentLevel()))))))
        {
            return;
        }
        g_Panel = closing ? 0 : InventoryPanel;
        g_InventoryDrag = -1;
        if (!g_Panel) g_InventorySlot %= InventoryColumns;
        g_Buttons.clear();
        std::fill(std::begin(g_Keys), std::end(g_Keys), false);
        return;
    }
    if (action >= InventorySlotFirst && action < InventorySlotFirst +
        (g_Panel == InventoryPanel ? InventoryCapacity : InventoryColumns))
    {
        if (CanSelectInventorySlots())
        {
            g_InventorySlot = action - InventorySlotFirst;
        }
        return;
    }
    if (action == UseRecovery)
    {
        const bool encounter = InCombat();
        const int item = HeldRecoveryItem();
        if (!g_Focused || g_Dialog || g_Panel || !item ||
            (!encounter && (NearbyHomeAction() || NearbyHallAction() || NearbyHallGuide() >= 0 ||
                            NearbyVillageShop(g_World) >= 0 || Society::NearbyTreasury(g_World) >= 0 ||
                            (!g_World.player.indoors && g_TargetKind >= 0))) ||
            (encounter && (g_LevelView->paused || CurrentLevel().judgementPending ||
                           CurrentLevel().phase != LevelOne::Fighting)))
        {
            return;
        }
        auto& player = g_World.player;
        auto& health = encounter ? CurrentLevel().health : player.health;
        const float maxHealth = encounter ? LevelOne::MaxHealth(CurrentLevel()) : 100.f;
        const float restored = item == PotionItem ? DrinkPotion(player, health, maxHealth) :
            EatBread(player, health, maxHealth);
        if (restored > 0)
        {
            EmitPlayerCue(GameAudio::Cue::Consume);
            g_World.dirty = true;
            Notify(std::wstring(InventoryItemName(item)) + L" \uc0ac\uc6a9 \ub7 \uccb4\ub825 +" +
                   std::to_wstring((int)std::ceil(restored)));
            QueueWorldSave();
        }
        return;
    }
    if (g_Panel == InventoryPanel)
    {
        return;
    }
    if (action == EnterHome || action == LeaveHome || action == SleepAtHome)
    {
        if (g_Panel || g_Dialog || InCombat() || NearbyHomeAction() != action)
        {
            return;
        }
        auto& player = g_World.player;
        if (action == SleepAtHome)
        {
            BeginHomeSleep(false);
            return;
        }
        else
        {
            player.indoors = action == EnterHome;
            player.p = PlayerHouseEntrance();
            player.roomPosition = PlayerHome(g_World).Door();
            g_World.dirty = true;
            if (!player.indoors) RefreshTargets();
            QueueWorldSave();
        }
        std::fill(std::begin(g_Keys), std::end(g_Keys), false);
        g_Buttons.clear();
        g_Scene->playerMotion.Stop();
        return;
    }
    if (!InCombat() && g_Panel != 4 &&
        (action == WorldMapOpen || (action == Close && g_Panel == WorldMapPanel)))
    {
        g_Panel = g_Panel == WorldMapPanel ? 0 : WorldMapPanel;
        g_Dialog = g_DeathConfirm = false;
        g_Buttons.clear();
        std::fill(std::begin(g_Keys), std::end(g_Keys), false);
        return;
    }
    if (g_World.player.indoors)
    {
        return;
    }
    if (action == AffinityOpen && !InCombat() && g_Panel != 4)
    {
        g_Panel = g_Panel == 5 ? 0 : 5;
        g_Dialog = g_DeathConfirm = false;
        g_AffinityRefresh = -1;
        g_Buttons.clear();
        std::fill(std::begin(g_Keys), std::end(g_Keys), false);
        return;
    }
    if (g_Panel == 5)
    {
        if (action >= AffinitySelect)
        {
            g_AffinitySelected = action - AffinitySelect;
            return;
        }
        if (action >= AffinityPrevious && action <= AffinityMet)
        {
            if (action == AffinityPrevious) g_AffinityPage = std::max(0, g_AffinityPage - 1);
            if (action == AffinityNext) ++g_AffinityPage;
            if (action == AffinitySort) g_AffinityDescending = !g_AffinityDescending;
            if (action == AffinityVillage) g_AffinityVillage = (g_AffinityVillage + 2) % (Society::VillageCount + 1) - 1;
            if (action == AffinityMet) g_AffinityMetOnly = !g_AffinityMetOnly;
            if (action >= AffinitySort) g_AffinityPage = 0;
            g_AffinityRefresh = -1;
            return;
        }
    }
    if (action == AvatarOpen)
    {
        if (InCombat()) return;
        g_ProfileDraft = g_World.player.profile;
        g_ProfileField = 0;
        g_ProfileSelected = false;
        g_ProfileFacing = CharacterFacing::Front;
        g_ToastTime = 0;
        g_Panel = 4;
        g_Dialog = g_DeathConfirm = false;
        std::fill(std::begin(g_Keys), std::end(g_Keys), false);
        return;
    }
    if (g_Panel == 4)
    {
        if (action == AvatarCancel || action == Close)
        {
            g_Panel = 0;
            g_ProfileField = 0;
            return;
        }
        if (action == AvatarApply)
        {
            if (!ProfileValid(g_ProfileDraft))
            {
                Notify(L"\uc774\ub984\uc744 \uc785\ub825\ud574 \uc8fc\uc138\uc694.");
                return;
            }
            auto previous = g_World.player.profile;
            g_World.player.profile = g_ProfileDraft;
            g_World.dirty = true;
            if (!Persist())
            {
                g_World.player.profile = previous;
                return;
            }
            g_Panel = 0;
            g_ProfileField = 0;
            Notify(L"\ud504\ub85c\ud544\uc744 \uc800\uc7a5\ud588\uc2b5\ub2c8\ub2e4.");
            return;
        }
        if (action == AvatarName)
        {
            g_ProfileField = 1;
            g_ProfileSelected = true;
        }
        else if (action == AvatarMotto)
        {
            g_ProfileField = 2;
            g_ProfileSelected = true;
        }
        else if (action == AvatarTurn)
        {
            g_ProfileFacing = (CharacterFacing)(((unsigned)g_ProfileFacing + 1) % 4);
        }
        else
        {
            g_ProfileField = 0;
            if (action >= AvatarHairColor && action < AvatarHairColor + Art::Styles::HairCount)
            {
                g_ProfileDraft.style.hair = action - AvatarHairColor;
            }
            if (action >= AvatarSkin && action < AvatarSkin + Art::Styles::SkinCount)
            {
                g_ProfileDraft.style.skin = action - AvatarSkin;
            }
            if (action >= AvatarHairShape && action < AvatarHairShape + 5)
            {
                g_ProfileDraft.hairShape = 1 + action - AvatarHairShape;
            }
            if (action >= AvatarExpression && action < AvatarExpression + Art::Styles::ExpressionCount)
            {
                g_ProfileDraft.style.expression = action - AvatarExpression;
            }
            if (action >= AvatarOutfit && action < AvatarOutfit + 6)
            {
                g_ProfileDraft.outfit = 1 + action - AvatarOutfit;
            }
            if (action >= AvatarCloth && action <= AvatarCloth + Art::Styles::NpcClothCount)
            {
                g_ProfileDraft.style.cloth = action - AvatarCloth;
            }
        }
        return;
    }
    if (action == StoryBattle && !InCombat() && !g_Dialog && !g_Panel)
    {
        Story::BeginBattle(g_World, NewLevelSeed());
        g_LevelView.reset(new LevelOneView(*g_Scene, g_World.storyBattle));
        g_Panel = 0;
        g_Buttons.clear();
        std::fill(std::begin(g_Keys), std::end(g_Keys), false);
        QueueWorldSave();
        return;
    }
    if (!g_Panel && !g_Dialog && !InCombat())
    {
        if (action == StoryAdvance && Story::CanAdvance(g_World))
        {
            Story::Advance(g_World);
            Persist();
            return;
        }
        if (g_World.story.stage == Story::EndingChoice && action >= EndDestroy && action <= EndFreedom)
        {
            Story::ChooseEnding(g_World, action - EndDestroy + Story::Destroy);
            Persist();
            return;
        }
    }
    auto& p = g_World.player;
    if (action == CastInnate || action == CastAdjacent)
    {
        AbilityUse(action == CastAdjacent);
        return;
    }
    if (action >= SelectTrainingFirst && action < SelectTrainingFirst + AbilityCount)
    {
        const auto ability = (Ability)(action - SelectTrainingFirst);
        if (!InCombat() && g_Panel == 2 && HasSecondaryAbility(ability))
        {
            g_Secondary = ability;
        }
        return;
    }
    if (action == Close)
    {
        g_Dialog = false;
        g_NpcDialogue.clear();
        g_DeathConfirm = false;
        g_Panel = 0;
        g_Buttons.clear();
        return;
    }
    if (action == Journal || action == Abilities)
    {
        g_Panel = g_Panel == (action == Journal ? 1 : 2) ? 0 : (action == Journal ? 1 : 2);
        g_Dialog = false;
        g_DeathConfirm = false;
        g_Buttons.clear();
        return;
    }
    if (action == SaveNow)
    {
        if (Persist())
        {
            Notify(L"\uc138\uacc4\uc758 \ud754\uc801\uc744 \uc800\uc7a5\ud588\uc2b5\ub2c8\ub2e4.");
        }
        return;
    }
    if (action == Open || action == PrologueInspect || action == HallGuide)
    {
        if (g_Dialog || InCombat() || (action != Open && g_Panel))
        {
            return;
        }
        g_NpcEconomy = false;
        g_EquipmentShop = false;
        g_NpcDialogue.clear();
        RefreshTargets();
        if (action == HallGuide)
        {
            const int hall = NearbyHallGuide();
            if (hall < 0) return;
            const auto* headman = Society::Find(g_World, g_World.society.villages[hall].headmanId);
            if (!headman || !headman->life.alive || Distance(headman->p, VillageHeadmanDesk(hall)) > 16)
            {
                Notify(L"\uc774\uc7a5\uc774 \uc790\ub9ac\ub97c \ube44\uc6e0\uc2b5\ub2c8\ub2e4. \ud734\uac8c\uacf5\uac04\uc758 \uc758\uc790\uc5d0 \uc549\uc73c\uba74 \uccb4\ub825\uacfc \uae30\ub825\uc744 \ud68c\ubcf5\ud569\ub2c8\ub2e4.");
                return;
            }
            g_TargetKind = 2;
            g_TargetIndex = headman->id - 1;
        }
        if (action == PrologueInspect)
        {
            Site site{};
            if (!Story::FindPrologueSite(g_World, site) || Distance(g_World.player.p, site.p) >= InteractionRange)
            {
                return;
            }
            const auto target = std::find_if(
                g_Sites.begin(),
                g_Sites.end(),
                [&](const Site& nearby)
                {
                    return nearby.key == site.key;
                }
            );
            if (target == g_Sites.end())
            {
                return;
            }
            g_TargetKind = 1;
            g_TargetIndex = (int)(target - g_Sites.begin());
        }
        if (g_TargetKind < 0)
        {
            return;
        }
        g_Dialog = true;
        g_Panel = 0;
        g_Buttons.clear();
        std::fill(std::begin(g_Keys), std::end(g_Keys), false);
        if (g_TargetKind != 2)
        {
            return;
        }
        action = Talk;
    }
    if (!g_Dialog)
    {
        return;
    }
    bool allowed = false;
    for (const auto& c : Choices())
    {
        if (c.action == action && c.enabled)
        {
            allowed = true;
        }
    }
    if (!allowed)
    {
        return;
    }
    if (action == DeathQuestion)
    {
        g_DeathConfirm = true;
        return;
    }
    if (action == DeathAccept)
    {
        Die(g_World);
        g_Dialog = false;
        g_DeathConfirm = false;
        NotifyRebirth();
        RefreshTargets();
        Persist();
        return;
    }
    if (g_TargetKind == 2)
    {
        auto& n = g_World.npcs[g_TargetIndex];
        if (action == NpcDialogueContinue)
        {
            g_NpcDialogue.clear();
            g_Buttons.clear();
            return;
        }
        if (action == NpcEconomy || action == NpcSocial)
        {
            g_NpcEconomy = action == NpcEconomy;
            g_EquipmentShop = false;
            g_Buttons.clear();
            return;
        }
        if (action == EquipmentShopOpen)
        {
            g_EquipmentShop = true;
            g_Buttons.clear();
            return;
        }
        const int gearIndex = action - EquipmentBuyFirst;
        if (gearIndex >= 0 && gearIndex < EquipmentItemCount)
        {
            if (Society::PlayerBuyEquipment(g_World, n, FirstEquipmentItem + gearIndex))
            {
                EmitPlayerCue(GameAudio::Cue::Trade);
                g_Buttons.clear();
                QueueWorldSave();
            }
            return;
        }
        if (action == BuyFood || action == SellHerb)
        {
            if (Society::PlayerTrade(g_World, n, action == BuyFood))
            {
                EmitPlayerCue(GameAudio::Cue::Trade);
            }
            Persist();
            return;
        }
        if (action == AttackNpc)
        {
            Society::PlayerAttack(g_World, n.id);
            g_Dialog = false;
            RefreshTargets();
            Persist();
            return;
        }
        if (action == Talk)
        {
            if (BeginSpouseDivorce(n)) return;
            if (Spouse(g_World) == &n)
            {
                n.motion.Update(p.p.x - n.p.x, p.p.y - n.p.y, 0, 0);
            }
            const int previousAffinity = n.relationship;
            Story::Talk(g_World, n);
            g_NpcTalkAwarded = n.relationship > previousAffinity;
            g_NpcDialogue = Story::NpcLine(g_World, n);
            g_World.Record(Remembered);
            g_Buttons.clear();
            QueueWorldSave();
            return;
        }
        if (action == Propose)
        {
            if (Marry(g_World, n))
            {
                g_NpcTalkAwarded = false;
                g_NpcDialogue = L"\uc88b\uc544\uc694. \uc55e\uc73c\ub85c \uc5b4\ub5a4 \ub0a0\uc774 \uc624\ub354\ub77c\ub3c4, \ub2f9\uc2e0\uacfc \ud568\uaed8 \uac78\uc5b4\uac08\uac8c\uc694.";
                g_Buttons.clear();
                QueueWorldSave();
            }
            return;
        }
        if (action == DivorceNpc)
        {
            if (Divorce(g_World, n))
            {
                g_NpcTalkAwarded = false;
                g_NpcDialogue = L"\uc774\uc81c \uac01\uc790\uc758 \uae38\uc744 \uac00\uae30\ub85c \ud588\uc2b5\ub2c8\ub2e4.";
                g_Buttons.clear();
                QueueWorldSave();
            }
            return;
        }
        if (action == Share)
        {
            --p.bread;
            n.life.health = std::min(n.life.maxHealth, n.life.health + 12);
            Affinity::Apply(g_World, n, Affinity::Bread);
            p.echo[1] += 5;
            p.echo[6] += 2;
            g_World.Record(Befriended);
            Notify(L"\uadf8\uac00 \ub2f9\uc2e0 \uacc1\uc5d0 \uc870\uae08 \ub354 \uac00\uae4c\uc774 \uc120\ub2e4.");
        }
        if (action == TrainNpc)
        {
            Affinity::Apply(g_World, n, Affinity::Training);
            p.training[n.ability] += TrainingGain(p, n.ability);
            g_Secondary = n.ability;
            p.stamina -= 25;
            g_World.Record(Learned);
            Notify(L"\uc778\uc811 \uacc4\uc5f4\uc758 \uc57d\ud55c \uae30\uc220\uc744 \uc775\ud614\uc2b5\ub2c8\ub2e4.");
        }
        if (action == RescueNpc)
        {
            --p.herbs;
            n.saved = true;
            n.life.health = n.life.maxHealth;
            Affinity::Apply(g_World, n, Affinity::Rescue);
            n.power = std::min(100, n.power + 10);
            p.echo[1] += 10;
            p.echo[4] += 6;
            Notify(
                L"\uc0c1\ucc98\uac00 \uc544\ubb3c\uc5c8\ub2e4. \uadf8\ub294 \uc624\ub298\uc758 \ub3c4\uc6c0\uc744 \uc790\uc2e0\uc758 \uae30\uc5b5\uc73c\ub85c \ub0a8\uae34\ub2e4."
            );
        }
        if (action == ChangeNpc)
        {
            p.wood -= 2;
            n.changed = n.freeWill = true;
            n.life.job = Society::Hunter;
            n.life.raidWeight = 0;
            n.life.target = 0;
            n.archetype = (n.archetype + 3) % 7;
            Affinity::Apply(g_World, n, Affinity::Support);
            n.power = std::min(100, n.power + 30);
            p.echo[6] += 12;
            Notify(
                L"\uacc4\uc2b9\uc790\ub294 \ubb3c\ub824\ubc1b\uc740 \ubc29\ud5a5\uacfc \ub2e4\ub978 \uc0b6\uc744 \uc120\ud0dd\ud588\ub2e4."
            );
        }
        if (action == ThreatenNpc)
        {
            Affinity::Apply(g_World, n, Affinity::Threat);
            p.echo[0] += 8;
            p.echo[5] += 4;
            Notify(
                L"\uadf8\ub294 \uace0\uac1c\ub97c \uc219\uc600\uc9c0\ub9cc, \ub2f9\uc2e0\uc744 \ud5a5\ud55c \uc801\uc758\ub294 \ub0a8\uc558\ub2e4."
            );
        }
    }
    else
    {
        const auto s = g_Sites[g_TargetIndex];
        auto& st = g_World.states[s.key];
        switch (action)
        {
            case StoryInvestigate:
                Notify(Story::Investigate(g_World, s));
                break;
            case Repair:
                p.wood -= RepairWood(p);
                EmitPlayerCue(GameAudio::Cue::Equip);
                st.stage = 1;
                p.echo[6] += 8;
                g_World.Record(Repaired);
                Notify(L"\uc57c\uc601\uc9c0\uc5d0 \ubd88\uc774 \ub3cc\uc544\uc654\uc2b5\ub2c8\ub2e4.");
                break;
            case Rest:
                --p.bread;
                EmitPlayerCue(GameAudio::Cue::Consume);
                p.health = p.stamina = 100;
                p.checkpoint = s.p;
                p.echo[6] += 2;
                g_World.Record(Rested);
                Notify(
                    L"\uc774 \uc57c\uc601\uc9c0\uac00 \uc0c8\ub85c\uc6b4 \uc7ac\uc2dc\uc791 \uc9c0\uc810\uc774 \ub418\uc5c8\uc2b5\ub2c8\ub2e4."
                );
                break;
            case PickHerb:
                p.herbs += HerbYield(g_World);
                EmitPlayerCue(GameAudio::Cue::Pickup);
                st.readyAt = g_World.time + 120;
                p.echo[3] += 2;
                g_World.Record(Gathered);
                Notify(
                    L"\uc57d\ucd08\ub97c \uc5bb\uc5c8\uc2b5\ub2c8\ub2e4. \ubfcc\ub9ac\ub294 \ub2e4\uc2dc \uc790\ub78d\ub2c8\ub2e4."
                );
                break;
            case TakeCache:
                p.wood += CacheWood(g_World);
                ++p.bread;
                EmitPlayerCue(GameAudio::Cue::Pickup);
                st.stage = 1;
                p.echo[3] += 3;
                g_World.Record(Salvaged);
                Notify(L"\ubaa9\uc7ac\uc640 \ube75\uc744 \ucc59\uacbc\uc2b5\ub2c8\ub2e4.");
                break;
            case HealHerb:
                --p.herbs;
                EmitPlayerCue(GameAudio::Cue::Consume);
                st.stage = 1;
                p.echo[1] += 12;
                p.echo[6] += 3;
                g_World.Record(Healed);
                Notify(L"\ud589\uc778\uc758 \ud638\ud761\uc774 \uace0\ub974\uac8c \ub3cc\uc544\uc654\uc2b5\ub2c8\ub2e4."
                );
                break;
            case CarryWounded:
                p.health -= 18;
                st.stage = 1;
                p.echo[4] += 14;
                p.echo[1] += 6;
                g_World.Record(Sacrificed);
                Notify(
                    L"\ubab8\uc744 \ub2e4\ucce4\uc9c0\ub9cc, \ud589\uc778\uc744 \uc548\uc804\ud558\uac8c \uad6c\uc870\ud588\uc2b5\ub2c8\ub2e4."
                );
                break;
            case Rob:
                p.bread += 2;
                EmitPlayerCue(GameAudio::Cue::Pickup);
                st.stage = 2;
                p.echo[5] += 12;
                p.echo[0] += 6;
                g_World.Record(Robbed);
                Notify(L"\ud589\uc778\uc740 \ub2f9\uc2e0\uc5d0\uac8c\uc11c \ub208\uc744 \ub3cc\ub838\uc2b5\ub2c8\ub2e4."
                );
                break;
            case ReadRelic:
                p.health -= 16;
                st.stage = 1;
                ++p.fragments;
                EmitPlayerCue(GameAudio::Cue::Pickup);
                p.echo[3] += 8;
                p.echo[2] += 3;
                g_World.Record(Investigated);
                Notify(
                    L"\uc624\ub798\ub41c \uae30\uc5b5\uc774 \uc0c1\ucc98\uc640 \ud568\uaed8 \ub0a8\uc558\uc2b5\ub2c8\ub2e4."
                );
                break;
            case ReadFate:
                p.stamina -= 35;
                st.stage = 1;
                ++p.fragments;
                EmitPlayerCue(GameAudio::Cue::Pickup);
                p.echo[3] += 8;
                g_World.Record(Investigated);
                Notify(
                    L"\uc9d5\uc870\ub97c \ub530\ub77c \uc548\uc804\ud558\uac8c \uae30\uc5b5\uc744 \uc77d\uc5c8\uc2b5\ub2c8\ub2e4."
                );
                break;
            case Offer:
                --p.fragments;
                st.stage = 1;
                p.echo[4] += 5;
                p.echo[6] += 10;
                g_World.Record(Offered);
                Notify(
                    L"\uc774\ub984 \uc5c6\ub294 \uc790\ub4e4\uc744 \uc704\ud55c \ucd1b\ubd88\uc774 \ucf1c\uc84c\uc2b5\ub2c8\ub2e4."
                );
                break;
            case Train:
            {
                const auto lesson = PilgrimLesson(p, s.ability);
                const int gain = TrainWithPilgrim(g_World, s);
                if (!gain) return;
                EmitPlayerCue(GameAudio::Cue::Growth);
                g_Secondary = lesson;
                Notify(std::wstring(AbilityName(lesson)) + L" \uc219\ub828\ub3c4 +" + std::to_wstring(gain) +
                       L"  (" + std::to_wstring(p.training[lesson]) + L"/" + std::to_wstring(MaxProficiency) +
                       L"). \uc218\ub828\uc744 \ub9c8\uce5c \uc21c\ub840\uc790\uac00 \ub5a0\ub0ac\uc2b5\ub2c8\ub2e4.");
                break;
            }
        }
    }
    if (p.health <= 0)
    {
        Die(g_World, Story::Ruin);
        NotifyRebirth();
    }
    g_Dialog = false;
    g_DeathConfirm = false;
    RefreshTargets();
    Persist();
}

const wchar_t* LearnedActionName(Ability ability)
{
    switch (ability)
    {
        case Body: return L"\uac15\ud0c0";
        case Sense: return L"\uae30\ucc99 \uac10\uc9c0";
        case Mind: return L"\uace0\uc694\ud55c \ud638\ud761";
        case Fate: return L"\uc9d5\uc870 \uc77d\uae30";
        case Matter: return L"\ubd88\uc528 \uc0b4\ub9ac\uae30";
        case Life: return L"\uc0dd\uba85 \ud68c\ubcf5";
        default: return L"\ubcf4\uc870 \ub2a5\ub825";
    }
}

void AbilityUse(bool secondary)
{
    if (g_Dialog || g_Panel || InCombat()) return;
    auto& p = g_World.player;
    if (secondary && !HasSecondaryAbility(g_Secondary))
    {
        Notify(L"\ubc30\uc6b4 \ubcf4\uc870 \ub2a5\ub825\uc744 \uc120\ud0dd\ud558\uc138\uc694.");
        return;
    }
    const auto ability = secondary ? g_Secondary : p.ability;
    if (ability == Body && ActiveHallSeat(p) >= 0)
    {
        Notify(L"\uc758\uc790\uc5d0\uc11c \uc77c\uc5b4\ub09c \ub4a4 \uacf5\uaca9\ud560 \uc218 \uc788\uc2b5\ub2c8\ub2e4.");
        return;
    }
    constexpr int innateProficiency = 35;
    const int proficiency = secondary ? p.training[ability] : std::max(innateProficiency, p.training[ability]);
    const float cost = AbilityCost(p, secondary, proficiency);
    if (p.stamina < cost)
    {
        Notify(L"\uae30\ub825\uc774 \ubd80\uc871\ud569\ub2c8\ub2e4.");
        return;
    }

    switch (ability)
    {
        case Body:
            if (!WorldCombat::Fire(g_World, true, LearnedStrikeBonus(proficiency)))
            {
                Notify(L"\uacf5\uaca9\ud560 \ub3d9\ubb3c\uc774 \uac00\uae4c\uc774 \uc788\uace0 \ubb34\uae30\uac00 \uc900\ube44\ub410\uc744 \ub54c \uac15\ud0c0\ud560 \uc218 \uc788\uc2b5\ub2c8\ub2e4.");
                return;
            }
            Notify(L"\uc721\uccb4 \ub2a5\ub825\uc73c\ub85c \uac15\ud0c0\ud588\uc2b5\ub2c8\ub2e4.");
            break;
        case Mind:
        case Life:
        {
            const float restored = std::min(100.f - p.health, LearnedHealing(ability, proficiency));
            if (restored <= 0)
            {
                Notify(L"\uccb4\ub825\uc774 \uac00\ub4dd \ucc3c\uc2b5\ub2c8\ub2e4.");
                return;
            }
            p.health += restored;
            Notify(std::wstring(LearnedActionName(ability)) + L" \u00b7 \uccb4\ub825 +" + std::to_wstring((int)std::ceil(restored)));
            break;
        }
        case Matter:
        {
            RefreshTargets();
            if (g_TargetKind != 1 || g_Sites[g_TargetIndex].kind != Camp ||
                State(g_World, g_Sites[g_TargetIndex].key).stage)
            {
                Notify(L"\ubd88\uc774 \uaebc\uc9c4 \uc57c\uc601\uc9c0 \uac00\uae4c\uc774\uc5d0\uc11c \ubd88\uc528\ub97c \uc0b4\ub9b4 \uc218 \uc788\uc2b5\ub2c8\ub2e4.");
                return;
            }
            const int wood = LearnedKindlingCost(proficiency);
            if (p.wood < wood)
            {
                Notify(L"\ubd88\uc528\ub97c \uc0b4\ub9ac\ub824\uba74 \ubaa9\uc7ac " + std::to_wstring(wood) + L"\uac1c\uac00 \ud544\uc694\ud569\ub2c8\ub2e4.");
                return;
            }
            p.wood -= wood;
            g_World.states[g_Sites[g_TargetIndex].key].stage = 1;
            p.echo[6] += 5;
            g_World.Record(Repaired);
            Notify(L"\ubb3c\uc9c8 \ub2a5\ub825\uc73c\ub85c \uc57c\uc601\uc9c0\uc758 \ubd88\uc528\ub97c \uc0b4\ub838\uc2b5\ub2c8\ub2e4.");
            break;
        }
        case Sense:
        case Fate:
        {
            Vec nearest;
            double best = ability == Sense ? 120.0 + 9 * proficiency : 1e20;
            bool found = false;
            const auto consider = [&](Vec position)
            {
                const double distance = Distance(position, p.p);
                if (distance < best)
                {
                    best = distance;
                    nearest = position;
                    found = true;
                }
            };

            if (ability == Sense)
            {
                for (const auto& animal : g_World.wildlife)
                {
                    if (animal.health > 0) consider(animal.actor.p);
                }
            }
            else
            {
                const auto nearby = secondary ? Sites(p.p, 1 + proficiency / 20) : g_Sites;
                for (const auto& site : nearby)
                {
                    if ((site.kind == Relic || site.kind == Cache) && State(g_World, site.key).stage == 0)
                    {
                        consider(site.p);
                    }
                }
            }

            if (found)
            {
                const auto offset = IsometricView::Project({nearest.x - p.p.x, nearest.y - p.p.y, 0});
                const wchar_t* direction = std::abs(offset.x) > std::abs(offset.y)
                    ? (offset.x > 0 ? L"\ub3d9\ucabd" : L"\uc11c\ucabd")
                    : (offset.y > 0 ? L"\ub0a8\ucabd" : L"\ubd81\ucabd");
                Notify(std::wstring(direction) + (ability == Sense ? L"\uc5d0\uc11c \ub3d9\ubb3c\uc758 \uae30\ucc99\uc774 \ub290\uaef4\uc9d1\ub2c8\ub2e4." :
                    L"\uc5d0\uc11c \uc0ac\ub77c\uc9c0\uc9c0 \uc54a\uc740 \ud754\uc801\uc774 \ub290\uaef4\uc9d1\ub2c8\ub2e4."));
            }
            else
            {
                Notify(ability == Sense ? L"\uac10\uc9c0 \ubc94\uc704\uc5d0 \ub3d9\ubb3c\uc774 \uc5c6\uc2b5\ub2c8\ub2e4." :
                    L"\uac00\uae4c\uc6b4 \uacf3\uc5d0\uc11c \uc0c8\ub85c\uc6b4 \uc9d5\uc870\uac00 \ub290\uaef4\uc9c0\uc9c0 \uc54a\uc2b5\ub2c8\ub2e4.");
            }
            break;
        }
        default:
            return;
    }
    p.stamina -= cost;
    g_World.dirty = true;
    Persist();
}

float Wrap(float x, float y, float maxWidth, const std::wstring& value, Color color, int size = 16, bool draw = true)
{
    std::wstring line;
    float width = 0;
    for (wchar_t c : value)
    {
        float step = c >= 0x2e80 ? (float)size : size * .61f;
        if (c == L'\n' || width + step > maxWidth)
        {
            if (draw) Text(x, y, line, color, size);
            y += size + 9;
            line.clear();
            width = 0;
            if (c == L'\n')
            {
                continue;
            }
        }
        line += c;
        width += step;
    }
    if (!line.empty())
    {
        if (draw) Text(x, y, line, color, size);
        y += size + 9;
    }
    return y;
}

bool Hover(float x, float y, float w, float h)
{
    float mx = g_MouseX / g_UiScale, my = g_MouseY / g_UiScale;
    return mx >= x && mx < x + w && my >= y && my < y + h;
}

void AddButton(float x, float y, float w, float h, const std::wstring& label, int action, bool enabled = true)
{
    g_Buttons.push_back({x, y, w, h, action, enabled, label});
    using PixelUi::Tone;
    Tone tone = Tone::Gold;
    switch (action)
    {
        case StoryBattle:
        case StoryAdvance:
        case Open:
        case Talk:
        case AvatarApply:
        case HealHerb:
        case RescueNpc:
            tone = Tone::Green;
            break;
        case SaveNow:
        case AvatarOpen:
            tone = Tone::Blue;
            break;
        case Close:
        case AvatarCancel:
        case DeathAccept:
        case EndDestroy:
        case AttackNpc:
            tone = Tone::Red;
            break;
    }
    const Color ink = PixelUi::Button(*g_Renderer, g_UiScale, x, y, w, h, tone, Hover(x, y, w, h), enabled);
    if (action == StoryBattle)
    {
        const float cy = y + h * .5f;
        const Color blade = PixelUi::Gold();
        Line(x + 13, cy - 7, x + 27, cy + 7, 2, blade);
        Line(x + 27, cy - 7, x + 13, cy + 7, 2, blade);
        Line(x + 21, cy + 6, x + 26, cy + 1, 1.5f, blade);
        Line(x + 14, cy + 1, x + 19, cy + 6, 1.5f, blade);
        Text(x + 36, cy - 10, label, ink, 15);
        PixelUi::Keycap(*g_Renderer, g_UiScale, x + w - 39, cy - 10, 28, 20, L"F1");
        return;
    }
    Text(PixelUi::ButtonLabelX(x, w, label, 15), y + (h - 20) * .5f, label, ink, 15);
}

void DrawInventoryIcon(int slot, float x, float y, float size, float opacity)
{
    static constexpr int pixels = 12;
    static const char* const sprites[][pixels] = {
        {
            "............", ".......111..", ".....112431.", "....1244441.",
            "...12435431.", "..124434431.", "..14354431..", ".12444431...",
            ".1344431....", ".123331.....", "..1111......", "............"
        },
        {
            "............", ".......11...", "......1431..", "...11.1431..",
            "..1341131...", "..1332531...", "...12251.11.", "....251.1431",
            "..112511431.", ".134251331..", "..11151111..", ".....1......"
        },
        {
            "............", ".......111..", "......13331.", ".....133321.",
            "....133321..", "...13332111.", "..1444213331", ".14541133321",
            ".1442133321.", "..11144421..", "...145411...", "....111....."
        },
        {
            "......11....", ".....1451...", "....145341..", "...1454331..",
            "..13544321..", "..1543321...", ".14534321...", ".1434331....",
            "..134321....", "...1231.....", "....11......", "............"
        },
        {
            ".......11...", "........31..", "........131.", ".......1.41.",
            "......1..41.", ".....1..131.", "....1...31..", "...1..131...",
            "..1..131....", ".13131......", ".111........", "............"
        },
        {
            "......11....", "......451...", ".......451..", ".......1451.",
            ".....1131451", "....12311.11", "...12321.11.",
            "..12321.11..", ".1232111....", ".1321.......", ".111........", "............"
        },
        {
            "............", "...11..11...", "..13411341..", ".1344334431.",
            ".1343333431.", "..13444431..", "...134431...", "...133331...",
            "...124421...", "...134431...", "....1111....", "............"
        },
        {
            "............", "..111..111..", ".1345114531.", ".1344554431.",
            ".1443443441.", "..14444441..", "...135531...", "...144441...",
            "...133331...", "...134431...", "....1111....", "............"
        },
        {
            "............", "....1111....", "...145541...", "..14544441..",
            "..14444441..", "..11111111..", "..14333341..", "..14322341..",
            "..14111141..", "...133331...", "....1111....", "............"
        },
        {
            "............", "..11111111..", "..14455441..", "..14344341..",
            "..14311341..", "..14311341..", "..143..341..", "..143..341..",
            "..143..341..", "..143..341..", "..111..111..", "............"
        },
        {
            "............", "..111..111..", "..155..551..", "..143..341..",
            "..143..341..", "..143..341..", ".1343..3431.", ".1343..3431.",
            ".1221..1221.", ".1111..1111.", "............", "............"
        },
        {
            "............", "....1111....", "....1221....", "....1111....",
            "....1551....", "...155551...", "..15444551..", "..15434451..",
            "..14333341..", "..14333341..", "...111111...", "............"
        }
    };
    static const Color palettes[][5] = {
        {{.18f,.095f,.055f}, {.44f,.23f,.11f}, {.66f,.39f,.17f}, {.86f,.60f,.27f}, {.96f,.76f,.41f}},
        {{.09f,.14f,.09f}, {.23f,.38f,.14f}, {.40f,.60f,.25f}, {.63f,.78f,.37f}, {.63f,.47f,.25f}},
        {{.15f,.09f,.055f}, {.36f,.22f,.13f}, {.53f,.34f,.20f}, {.73f,.55f,.32f}, {.83f,.65f,.42f}},
        {{.12f,.21f,.29f}, {.26f,.39f,.45f}, {.46f,.63f,.68f}, {.65f,.78f,.82f}, {.84f,.91f,.91f}},
        {{.17f,.12f,.08f}, {.36f,.24f,.13f}, {.58f,.39f,.20f}, {.83f,.59f,.33f}, {.91f,.73f,.51f}},
        {{.10f,.14f,.17f}, {.51f,.32f,.19f}, {.73f,.48f,.27f}, {.58f,.70f,.74f}, {.87f,.91f,.90f}},
    };
    static const Color potionPalette[5] = {
        {.16f,.09f,.15f}, {.59f,.38f,.24f}, {.58f,.14f,.24f}, {.90f,.31f,.42f}, {.99f,.75f,.73f}
    };
    static constexpr int potionSprite = 11;
    const int item = slot + 1;
    auto finish = Art::ArmorFinish::None;
    if (item == PotionItem)
    {
        slot = potionSprite;
    }
    else if (const auto* offer = EquipmentOffer(item))
    {
        finish = offer->finish;
        constexpr int equipmentSprites[] = {5, 8, 7, 9, 10};
        static_assert(sizeof(equipmentSprites) / sizeof(equipmentSprites[0]) == EquipmentSlotCount,
                      "Missing equipment sprite");
        slot = equipmentSprites[static_cast<int>(offer->slot)];
        if (item == 5) slot = 4; // Hunting bow.
        if (item == 7) slot = 6; // Leather vest.
    }
    else if (item < BreadItem || item >= FirstEquipmentItem) return;

    constexpr int spriteCount = sizeof(sprites) / sizeof(sprites[0]);
    const int key = static_cast<int>(finish) * spriteCount + slot;
    g_Renderer->CachedMesh(Renderer::MeshKind::InventoryIcon, key, x * g_UiScale, y * g_UiScale,
        size * g_UiScale / pixels, opacity, [slot, finish]
        {
            const auto* armor = slot >= 6 && slot < potionSprite ? &Art::ArmorPalette(finish) : nullptr;
            const auto color = [slot, armor](int index)
            {
                if (slot == potionSprite) return potionPalette[index];
                if (!armor) return palettes[slot][index];
                const auto& rgb = (*armor)[index];
                return Color(rgb[0], rgb[1], rgb[2]);
            };
            for (int row = 0; row < pixels; ++row)
            {
                const char* line = sprites[slot][row];
                for (int col = 0; col < pixels;)
                {
                    const int start = col++;
                    while (col < pixels && line[col] == line[start]) ++col;
                    if (line[start] != '.')
                    {
                        g_Renderer->Rect((float)start, (float)row, (float)(col - start), 1, color(line[start] - '1'));
                    }
                }
            }
        }, false);
}

int DraggedInventoryItem()
{
    if (g_InventoryDrag < 0) return 0;
    if (g_InventoryDrag < InventoryCapacity) return g_World.player.inventory[g_InventoryDrag];
    return EquippedItem(g_World.player, (EquipmentSlot)(g_InventoryDrag - InventoryCapacity));
}

bool DrawInventorySlot(float x, float y, float size, int slot, bool detailed = false)
{
    const int item = g_World.player.inventory[slot];
    const bool hover = (detailed || g_Panel != InventoryPanel) && Hover(x, y, size, size);
    g_Buttons.push_back({x, y, size, size, InventorySlotFirst + slot, true, L""});
    const bool selected = slot == g_InventorySlot;
    const Color fill = selected || hover ? Color(.10f, .23f, .29f, .98f) : PixelUi::Inset();
    const Color edge = selected ? g_Accent : hover ? g_Muted : PixelUi::Edge();
    PixelUi::Panel(*g_Renderer, g_UiScale, x, y, size, size, fill, edge, 7);
    if (!detailed)
    {
        PixelUi::Keycap(*g_Renderer, g_UiScale, x + (size - 22) * .5f, y - 6, 22, 16,
                        std::to_wstring(slot + 1), selected);
    }
    const int count = InventoryQuantity(g_World.player, item);
    if (count <= 0 || (detailed && slot == g_InventoryDrag))
    {
        return hover;
    }
    const float iconSize = size >= 64 ? 42.f : 36.f;
    const float iconY = detailed ? y + (size - iconSize) * .5f : y + 7;
    DrawInventoryIcon(item - 1, x + (size - iconSize) * .5f, iconY, iconSize, 1.f);
    if (detailed)
    {
        return hover;
    }
    const auto amount = std::to_wstring(count);
    const int textSize = std::min(14, (int)((size - 12) / (amount.size() * .61f)));
    const float amountWidth = amount.size() * textSize * .61f;
    Box(x + size - amountWidth - 9, y + size - 17, amountWidth + 6, 14, PixelUi::Inset());
    Text(x + size - amountWidth - 6, y + size - 18, amount, g_Ink, textSize);
    return hover;
}

void DrawInventoryTooltip(int item, float centerX, float bottom)
{
    constexpr float width = 284, height = 91;
    const float x = std::max(8.f, std::min(UiWidth() - width - 8, centerX - width * .5f));
    const float y = std::max(8.f, bottom - height);
    PaperPanel(x, y, width, height);
    Text(x + 14, y + 8, InventoryItemName(item), PixelUi::Gold(), 17);
    if (const auto* offer = EquipmentOffer(item))
    {
        Text(x + 14, y + 35, EquipmentBonus(item), g_Ink, 14);
        const bool equipped = EquippedItem(g_World.player, offer->slot) == item;
        Text(x + 14, y + 58, equipped ? L"\uac00\ubc29\uc73c\ub85c \ub4dc\ub798\uadf8\ud574 \ud574\uc81c" : L"\uc7a5\ube44 \uce78\uc5d0 \ub4dc\ub798\uadf8\ud574 \ucc29\uc6a9", g_Muted, 13);
    }
    else if (item == BreadItem)
    {
        Wrap(x + 14, y + 35, width - 28, L"\uc0c1\ud638\uc791\uc6a9 \ub300\uc0c1\uc774 \uc5c6\uc744 \ub54c E\ub85c \uba39\uc73c\uba74 \uccb4\ub825\uc744 \ucd5c\ub300 " +
             std::to_wstring((int)BreadPower(g_World.player)) + L" \ud68c\ubcf5\ud569\ub2c8\ub2e4.", g_Ink, 14);
    }
    else if (item == PotionItem)
    {
        Wrap(x + 14, y + 35, width - 28, L"\ud035\uc2ac\ub86f\uc5d0\uc11c E\ub85c \ub9c8\uc2dc\uba74 \uccb4\ub825\uc744 \ucd5c\ub300 " +
             std::to_wstring((int)PotionPower(g_World.player)) + L" \ud68c\ubcf5\ud569\ub2c8\ub2e4.", g_Ink, 14);
    }
    else
    {
        Wrap(x + 14, y + 35, width - 28, InventoryItems[item - 1].description, g_Ink, 14);
    }
}

void DrawInventoryHotbar(float footerHeight)
{
    constexpr float size = 54, step = 60;
    const float x = (UiWidth() - InventoryColumns * step + step - size) * .5f;
    const float y = UiHeight() - footerHeight - size - 8;
    int hovered = -1;
    for (int slot = 0; slot < InventoryColumns; ++slot)
    {
        if (DrawInventorySlot(x + slot * step, y, size, slot)) hovered = slot;
    }
    AddButton(x + InventoryColumns * step + 3, y + 15, 44, 28, L"Tab", InventoryOpen);
    if (hovered >= 0 && g_World.player.inventory[hovered])
    {
        const int item = g_World.player.inventory[hovered];
        const float center = x + hovered * step + size * .5f;
        g_HoverTooltip = [=] { DrawInventoryTooltip(item, center, y - 7); };
    }
    const int item = HeldRecoveryItem();
    if (hovered < 0 && !g_Panel && !g_Dialog && g_SleepTimer <= 0 && item &&
             (InCombat() || (!NearbyHomeAction() && !NearbyHallAction() && NearbyHallGuide() < 0 &&
                             NearbyVillageShop(g_World) < 0 && Society::NearbyTreasury(g_World) < 0 &&
                             (g_World.player.indoors || g_TargetKind < 0))))
    {
        const float health = InCombat() ? CurrentLevel().health : g_World.player.health;
        const float maxHealth = InCombat() ? LevelOne::MaxHealth(CurrentLevel()) : 100.f;
        const bool usable = item == PotionItem ? CanDrinkPotion(g_World.player, health, maxHealth) :
            CanEatBread(g_World.player, health, maxHealth);
        if (usable)
        {
            PaperPanel(UiWidth() * .5f - 62, y - 28, 124, 24);
            Text(UiWidth() * .5f - 49, y - 25,
                 item == PotionItem ? L"E  \ud3ec\uc158 \ub9c8\uc2dc\uae30" : L"E  \ube75 \uba39\uae30", g_Ink, 13);
        }
    }
}

void DrawEquipmentTarget(float x, float y, float width, EquipmentSlot slot)
{
    constexpr float height = 61;
    const int index = (int)slot;
    const int item = EquippedItem(g_World.player, slot);
    const bool hovered = Hover(x, y, width, height);
    const auto* draggedOffer = EquipmentOffer(DraggedInventoryItem());
    const bool accepts = g_InventoryDrag >= 0 && g_InventoryDrag < InventoryCapacity && draggedOffer &&
        draggedOffer->slot == slot;
    const Color border = accepts ? g_Accent : item ? PixelUi::Positive() :
        hovered ? g_Muted : PixelUi::Edge();
    PixelUi::Panel(*g_Renderer, g_UiScale, x, y, width, height,
                   accepts ? Color(.10f, .23f, .29f) : PixelUi::Inset(), border, 6);
    g_Buttons.push_back({x, y, width, height, EquipmentTargetFirst + index, false, L""});
    const std::wstring label = EquipmentSlotName(slot);
    Text(PixelUi::ButtonLabelX(x, width, label, 12), y + 43, label, accepts ? g_Accent : g_Muted, 12);
    if (item && g_InventoryDrag != InventoryCapacity + index)
    {
        DrawInventoryIcon(item - 1, x + (width - 35) * .5f, y + 5, 35, 1.f);
        if (hovered && g_InventoryDrag < 0)
        {
            g_HoverTooltip = [=] { DrawInventoryTooltip(item, x + width * .5f, y - 7); };
        }
    }
}

void DrawInventory()
{
    g_UiScale = std::min(1.f, std::min(g_Width / 960.f, g_Height / 640.f));
    g_Buttons.erase(std::remove_if(g_Buttons.begin(), g_Buttons.end(),
                    [](const Button& button) { return button.action != InventoryOpen; }), g_Buttons.end());
    const bool compact = UiWidth() < 1176;
    const float width = compact ? 338.f : 560.f, height = compact ? 388.f : 306.f;
    const float slotSize = compact ? 59.f : 68.f, step = compact ? 64.f : 72.f;
    const float gridWidth = (InventoryColumns - 1) * step + slotSize;
    const float gridLeft = compact ? (width - gridWidth) * .5f : 246.f;
    const float gridTop = compact ? 187.f : 18.f;
    const float x = compact ? 378 + (UiWidth() - 234 - 378 - width) * .5f :
        std::max(378.f, (UiWidth() - width) * .5f);
    const float y = compact ? std::max(82.f, std::min((UiHeight() - height) * .5f, UiHeight() - height - 166))
        : (UiHeight() - height) * .5f;
    PaperPanel(x, y, width, height);
    const auto& player = g_World.player;
    const float previewWidth = compact ? 116.f : 209.f, previewHeight = compact ? 94.f : 133.f;
    PixelUi::Panel(*g_Renderer, g_UiScale, x + 17, y + 18, previewWidth, previewHeight,
                   PixelUi::Inset(), PixelUi::Edge(), 8);
    Art::DrawRequest preview;
    g_Scene->SetPlayerArt(preview);
    preview.clip = "Idle";
    preview.seconds = glfwGetTime();
    preview.yaw = Art::FacingYaw(CharacterFacing::Front);
    preview.x = (x + 17 + previewWidth * .5f) * g_UiScale;
    preview.y = (y + 18 + previewHeight - 21) * g_UiScale;
    preview.scale = (compact ? .9f : 1.35f) * g_UiScale;
    preview.deferAnimation = true;
    preview.preciseDepth = true;
    preview.animationStream = (std::uint64_t(1) << 63) | 1;
    g_Renderer->Ellipse(preview.x, preview.y, 43 * g_UiScale, 9 * g_UiScale,
                        Color(.02f, .03f, .025f, .8f), Color(.02f, .03f, .025f, 0));
    if (!Art::Draw(*g_Renderer, preview))
    {
        Text(x + 26, y + 70, L"\uc544\ubc14\ud0c0 \uc900\ube44 \uc911", g_Muted, 12);
    }
    if (compact)
    {
        DrawEquipmentTarget(x + 39, y + 116, 72, EquipmentSlot::Weapon);
        for (int i = 0; i < EquipmentSlotCount - 1; ++i)
        {
            DrawEquipmentTarget(x + 152 + (i % 2) * 82, y + 27 + (i / 2) * 69, 74, (EquipmentSlot)(i + 1));
        }
    }
    else
    {
        DrawEquipmentTarget(x + 85, y + 158, 72, EquipmentSlot::Weapon);
        for (int i = 0; i < EquipmentSlotCount - 1; ++i)
        {
            DrawEquipmentTarget(x + 17 + i * 53, y + 226, 50, (EquipmentSlot)(i + 1));
        }
    }
    for (int slot = 0; slot < InventoryCapacity; ++slot)
    {
        const float slotX = x + gridLeft + slot % InventoryColumns * step;
        const float slotY = y + gridTop + slot / InventoryColumns * step;
        if (DrawInventorySlot(slotX, slotY, slotSize, slot, true) && g_InventoryDrag < 0)
        {
            const int item = g_World.player.inventory[slot];
            if (item) g_HoverTooltip = [=] { DrawInventoryTooltip(item, slotX + slotSize * .5f, slotY - 7); };
        }
    }
    const int item = DraggedInventoryItem();
    if (item) DrawInventoryIcon(item - 1, g_MouseX / g_UiScale - 20, g_MouseY / g_UiScale - 20, 40, .91f);
    g_Renderer->Flush();
}

std::wstring WeatherMarketLabel()
{
    const auto weather = WeatherAt(g_World.time);
    return std::wstring(WeatherName(weather)) + L" \u00b7 \uc2dc\uc138 " + std::to_wstring(WeatherPricePercent(weather)) + L"%";
}

void DrawEquipmentShop(const Npc* merchant)
{
    constexpr float width = 640, height = 424, cardWidth = 290, cardHeight = 116;
    const float x = (UiWidth() - width) * .5f, y = (UiHeight() - height) * .5f;
    Box(0, 0, UiWidth(), UiHeight(), PixelUi::Shade());
    PaperPanel(x, y, width, height);
    const bool selling = !merchant && g_ShopSelling;
    Text(x + 270, y + 26, WeatherMarketLabel(), g_Accent, 14);
    Text(x + 24, y + 17, merchant ? merchant->Name() :
         selling ? L"\uc7a5\ube44 \ud310\ub9e4" : L"\ub9c8\uc744 \uc7a5\ube44 \uc0c1\uc810", g_Ink, 22);
    Text(x + 446, y + 26, L"\ubcf4\uc720 \uc740\ud654 " + std::to_wstring(g_World.society.gold), PixelUi::Gold(), 16);
    auto items = MarketItems(g_ShopCategory);
    if (merchant)
    {
        const auto stock = Society::MerchantEquipment(*merchant);
        items.assign(stock.begin(), stock.end());
        Text(x + 24, y + 63, L"\uc0c1\uc778 \uac00\uaca9", g_Muted, 15);
    }
    else
    {
        const int tabs = EquipmentSlotCount + (selling ? 0 : 1);
        const float step = (width - 48) / tabs;
        for (int i = 0; i < tabs; ++i)
        {
            const auto slot = (EquipmentSlot)i;
            const float left = x + 24 + step * i;
            AddButton(left, y + 59, step - 6, 31, slot == EquipmentSlot::Count ? L"\ud3ec\uc158" : EquipmentSlotName(slot),
                      EquipmentCategoryFirst + i,
                      slot != g_ShopCategory);
            if (slot == g_ShopCategory)
            {
                Line(left + 10, y + 88, left + step - 16, y + 88, 2, g_Accent);
            }
        }
    }
    for (size_t i = 0; i < items.size(); ++i)
    {
        const int item = items[i];
        const auto* offer = EquipmentOffer(item);
        const int price = merchant ? Society::MerchantEquipmentPrice(g_World, item) :
            selling ? Society::MarketEquipmentSalePrice(g_World, item) :
            offer ? Society::MarketEquipmentPrice(g_World, item) : Society::PotionPrice(g_World);
        const float left = x + 24 + (i % 2) * (cardWidth + 12);
        const float top = y + 105 + (i / 2) * (cardHeight + 10);
        PixelUi::Panel(*g_Renderer, g_UiScale, left, top, cardWidth, cardHeight,
                       PixelUi::Inset(), PixelUi::Edge(), 7);
        DrawInventoryIcon(item - 1, left + 13, top + 13, 48, 1.f);
        Text(left + 74, top + 13, InventoryItemName(item), g_Ink, 17);
        Text(left + 74, top + 39, offer ? EquipmentBonus(item) :
             L"\uccb4\ub825 \ud68c\ubcf5 +" + std::to_wstring((int)PotionPower(g_World.player)), g_Muted, 14);
        Text(left + 16, top + 79, L"\uc740\ud654 " + std::to_wstring(price), PixelUi::Gold(), 15);
        const bool owned = OwnsEquipment(g_World.player, item);
        if (item == PotionItem)
        {
            AddButton(left + 164, top + 71, 112, 32,
                      g_World.society.gold < price ? L"\uc740\ud654 \ubd80\uc871" :
                      CanAddPotion(g_World.player) ? L"\uad6c\ub9e4" : L"\uac00\ubc29 \ubd80\uc871",
                      BuyPotion, Society::CanBuyPotion(g_World, g_ShopVillage));
        }
        else if (selling)
        {
            const bool available = Society::CanSellMarketEquipment(g_World, g_ShopVillage, item);
            const wchar_t* label = !owned ? L"\ubbf8\ubcf4\uc720" :
                EquippedItem(g_World.player, offer->slot) == item ? L"\ucc29\uc6a9 \uc911" :
                available ? L"\ud310\ub9e4" : L"\uac70\ub798 \ubd88\uac00";
            AddButton(left + 164, top + 71, 112, 32, label,
                      EquipmentSellFirst + item - FirstEquipmentItem, available);
        }
        else
        {
            const bool available = merchant ? Society::CanBuyEquipment(g_World, *merchant, item) :
                Society::CanBuyMarketEquipment(g_World, g_ShopVillage, item);
            const wchar_t* label = owned ? L"\ubcf4\uc720 \uc911" :
                g_World.society.gold < price ? L"\uc740\ud654 \ubd80\uc871" :
                !CanAddEquipment(g_World.player, item) ? L"\uac00\ubc29 \ubd80\uc871" :
                available ? L"\uad6c\ub9e4" : L"\uac70\ub798 \ubd88\uac00";
            AddButton(left + 164, top + 71, 112, 32, label,
                      EquipmentBuyFirst + item - FirstEquipmentItem, available);
        }
    }
    if (g_SaveBlocked || g_ToastTime > 0)
    {
        const std::wstring message = g_SaveBlocked
            ? L"\uae30\uc874 \uae30\ub85d\uc744 \uc77d\uc9c0 \ubabb\ud574 \uad6c\ub9e4 \ub0b4\uc6a9\uc744 \uc800\uc7a5\ud560 \uc218 \uc5c6\uc2b5\ub2c8\ub2e4."
            : g_Toast;
        Wrap(x + (merchant ? 24.f : 158.f), y + height - 49,
             width - (merchant ? 180.f : 310.f), message, g_Muted, 13);
    }
    if (!merchant)
    {
        AddButton(x + 24, y + height - 47, 120, 32, selling ? L"\uad6c\ub9e4 \ubaa9\ub85d" : L"\ud310\ub9e4 \ubaa9\ub85d", VillageShopMode);
    }
    AddButton(x + width - 132, y + height - 47, 108, 32,
              merchant ? L"\ub3cc\uc544\uac00\uae30" : L"\ub2eb\uae30", merchant ? NpcSocial : Close);
}

void DrawVillageTreasury()
{
    constexpr float width = 484, height = 300;
    const float x = (UiWidth() - width) * .5f, y = (UiHeight() - height) * .5f;
    const auto& village = g_World.society.villages[g_TreasuryVillage];
    const auto* leader = Society::Find(g_World, village.headmanId);
    Box(0, 0, UiWidth(), UiHeight(), PixelUi::Shade());
    PaperPanel(x, y, width, height);
    if (g_Treasury.fine >= 0)
    {
        const auto* headman = Society::Find(g_World, g_Treasury.speaker);
        Text(x + 24, y + 18, L"\uae08\uace0 \uc57d\ud0c8 \uc801\ubc1c", g_Ink, 22);
        if (headman)
        {
            g_Scene->DrawNpcPortrait(*headman, (x + 93) * g_UiScale, (y + 222) * g_UiScale,
                                     2.5f * g_UiScale, glfwGetTime());
        }
        const std::wstring speaker = headman ? L"\uc774\uc7a5 " + headman->Name() : L"\uc774\uc7a5";
        Text(x + 174, y + 75, speaker, g_Accent, 16);
        Wrap(x + 174, y + 106, width - 202, Story::TreasuryFineLine, g_Ink, 16);
        const std::wstring fineText = g_Treasury.fine > 0 ? L"\ubc8c\uae08 \ub0a9\ubd80  \uc740\ud654 -" + std::to_wstring(g_Treasury.fine) :
            L"\ubcf4\uc720 \uc740\ud654\uac00 \uc5c6\uc5b4 \uc9d5\uc218\uc561\uc740 0\ub2e2\uc785\ub2c8\ub2e4.";
        Text(x + 174, y + 184, fineText, PixelUi::Health(), 15);
        AddButton(x + width - 128, y + height - 54, 104, 34, L"\ud655\uc778", Close);
        return;
    }
    Text(x + 24, y + 18, std::wstring(Society::VillageName(g_TreasuryVillage)) + L" \uc8fc\ubbfc\uc13c\ud130", g_Ink, 22);
    Text(x + 24, y + 62, L"\uc774\uc7a5  " + (leader ? leader->Name() : std::wstring(L"\uacf5\uc11d")), g_Accent, 17);
    const bool guarded = Society::TreasuryGuarded(g_World, g_TreasuryVillage);
    Text(x + width - 138, y + 65, guarded ? L"\uc774\uc7a5 \uadfc\ubb34 \uc911" : L"\uc774\uc7a5 \uc790\ub9ac \ube44\uc6c0", guarded ? g_Muted : PixelUi::Gold(), 14);
    Text(x + 24, y + 94, L"\ubcf4\uad00 \uc740\ud654  " + std::to_wstring(village.treasury), PixelUi::Gold(), 18);
    Text(x + 24, y + 125, L"\ud558\ub8e8 \uc138\uae08  \uc8fc\ubbfc " + std::to_wstring(Society::ResidentTax) +
         L" \ub7 \ubc29\ubb38 \uc911\uc778 \ud50c\ub808\uc774\uc5b4 " + std::to_wstring(Society::PlayerLevy), g_Muted, 14);
    Text(x + 24, y + 161, L"\ubb34\uae30 " + std::to_wstring(village.armsTech) + L"   \ubc29\uc5b4 " +
         std::to_wstring(village.defenseTech) + L"   \uad50\uc5ed " + std::to_wstring(village.tradeTech), g_Ink, 17);
    if (g_Treasury.remaining > 0)
    {
        Text(x + 24, y + 187, L"\uae08\uace0\ub97c \uc5f4\uace0 \uc788\uc2b5\ub2c8\ub2e4", g_Accent, 14);
        PixelUi::Meter(Box, x + 24, y + 210, width - 48, 8,
                       1 - g_Treasury.remaining / TreasuryRaidSeconds, PixelUi::Gold());
    }
    else if (g_ToastTime > 0)
    {
        Wrap(x + 24, y + 197, width - 48, g_Toast, g_Muted, 14);
    }
    else if (village.treasury >= 2)
    {
        const int loot = std::min(village.treasury / 2, Society::SilverCap - g_World.society.gold);
        Text(x + 24, y + 199, L"\uc57d\ud0c8 \uac00\ub2a5\uc561  \uc740\ud654 " + std::to_wstring(loot), g_Muted, 14);
    }
    AddButton(x + 24, y + height - 54, 152, 34, L"\uae08\uace0 \uc57d\ud0c8", TreasuryRaid,
              g_Treasury.remaining <= 0 && Society::CanRaidTreasury(g_World, g_TreasuryVillage));
    AddButton(x + width - 128, y + height - 54, 104, 34, L"\ub2eb\uae30", Close);
}

void IconButton(float x, float y, int action, const std::wstring& label)
{
    g_Buttons.push_back({x, y, 40, 40, action, true, label});
    const bool hover = Hover(x, y, 40, 40);
    const Color c = PixelUi::Button(
        *g_Renderer, g_UiScale, x, y, 40, 40, action == SaveNow ? PixelUi::Tone::Blue : PixelUi::Tone::Gold, hover
    );
    if (action == SaveNow)
    {
        Line(x + 11, y + 10, x + 29, y + 10, 1.5f, c);
        Line(x + 11, y + 10, x + 11, y + 30, 1.5f, c);
        Line(x + 29, y + 10, x + 29, y + 30, 1.5f, c);
        Line(x + 11, y + 30, x + 29, y + 30, 1.5f, c);
        Box(x + 15, y + 11, 10, 6, c);
        Line(x + 16, y + 23, x + 24, y + 23, 1, c);
    }
    else if (action == Journal)
    {
        Line(x + 10, y + 11, x + 10, y + 29, 1.5f, c);
        Line(x + 30, y + 11, x + 30, y + 29, 1.5f, c);
        Line(x + 10, y + 11, x + 20, y + 14, 1.5f, c);
        Line(x + 20, y + 14, x + 30, y + 11, 1.5f, c);
        Line(x + 10, y + 29, x + 20, y + 32, 1.5f, c);
        Line(x + 20, y + 32, x + 30, y + 29, 1.5f, c);
        Line(x + 20, y + 14, x + 20, y + 32, 1.5f, c);
    }
    else
    {
        Line(x + 20, y + 8, x + 30, y + 20, 1.5f, c);
        Line(x + 30, y + 20, x + 20, y + 32, 1.5f, c);
        Line(x + 20, y + 32, x + 10, y + 20, 1.5f, c);
        Line(x + 10, y + 20, x + 20, y + 8, 1.5f, c);
    }
    if (hover && !g_Dialog && g_Panel != InventoryPanel)
    {
        g_HoverTooltip = [=]
        {
            const float left = std::max(8.f, std::min(UiWidth() - 84, x - 18));
            PaperPanel(left, y - 32, 76, 26);
            Text(PixelUi::ButtonLabelX(left, 76, label, 14), y - 27, label, g_Ink, 14);
        };
    }
}

void Bar(float x, float y, float w, float value, Color c)
{
    PixelUi::Meter(Box, x, y - 2, w, 9, value / 100.f, c);
}

Color HouseMarkerColor()
{
    return Color(.49f, .83f, .81f);
}

void DrawHouseGlyph(float x, float y)
{
    const Color ink = HouseMarkerColor();
    Line(x - 7, y - 1, x, y - 7, 2, ink);
    Line(x, y - 7, x + 7, y - 1, 2, ink);
    Box(x - 4, y - 1, 8, 6, ink);
    Box(x - 1, y + 2, 2, 3, PixelUi::Inset());
}

std::wstring HouseDistanceLabel()
{
    const double distance = g_World.player.indoors ? 0.0 : Distance(HallWorldPosition(g_World.player.p), PlayerHouseEntrance());
    return L"\uc9d1\uae4c\uc9c0 " + std::to_wstring((long long)std::ceil(distance)) + L"m";
}

enum class MapActor { Npc, Hostile, Neutral, Disaster };
constexpr float MapActorRadius = 3.5f;

void DrawMapActorMarker(Vec point, MapActor actor)
{
    const float x = (float)point.x * g_UiScale, y = (float)point.y * g_UiScale;
    const float radius = MapActorRadius * g_UiScale;
    if (actor == MapActor::Npc)
    {
        const Color cyan(.27f, .89f, 1.f);
        g_Renderer->Ellipse(x, y, radius, radius, cyan, cyan);
    }
    else if (actor == MapActor::Disaster)
    {
        const Color fire(1.f, .42f, .27f);
        g_Renderer->Triangle(x, y - radius, x - radius, y, x + radius, y, fire, fire, fire);
        g_Renderer->Triangle(x, y + radius, x - radius, y, x + radius, y, fire, fire, fire);
    }
    else
    {
        const Color color = actor == MapActor::Hostile ? Color(1.f, .29f, .25f) : Color(1.f, .66f, .20f);
        g_Renderer->Triangle(x, y - radius, x - radius, y + radius, x + radius, y + radius, color, color, color);
    }
}

template <typename Project>
void DrawMapActors(float x, float y, float width, float height, const Project& project)
{
    const float left = x + MapActorRadius, right = x + width - MapActorRadius;
    const float top = y + MapActorRadius, bottom = y + height - MapActorRadius;
    const auto mark = [&](Vec position, MapActor actor)
    {
        const Vec point = project(position);
        if (point.x >= left && point.x <= right && point.y >= top && point.y <= bottom)
        {
            DrawMapActorMarker(point, actor);
        }
    };
    for (const auto& n : g_World.npcs)
    {
        if (n.life.alive) mark(HallWorldPosition(n.p), MapActor::Npc);
    }
    for (const auto& a : g_World.wildlife)
    {
        if (Wildlife::CanFight(g_World, a))
        {
            mark(a.actor.p, a.disasterBoss ? MapActor::Disaster :
                Wildlife::IsHostile(a) ? MapActor::Hostile : MapActor::Neutral);
        }
    }
}

void Map(const Vec* questTarget)
{
    constexpr float y = 84, size = 192;
    const float x = UiWidth() - 216;
    PaperPanel(x - 8, y - 8, size + 16, size + 38);
    Box(x, y, size, size, PixelUi::Inset());
    // The mask depends only on the exact map center. Keep every moving frame's
    // samples unchanged, but avoid 2,304 road queries per idle frame.
    static std::array<bool, 48 * 48> roads = {};
    static Vec roadCenter;
    static bool roadMaskReady = false;
    if (!roadMaskReady || roadCenter.x != g_World.player.p.x || roadCenter.y != g_World.player.p.y)
    {
        for (int iy = 0; iy < 48; ++iy)
        {
            for (int ix = 0; ix < 48; ++ix)
            {
                double sx = (ix - 24) * 12.0, sy = (iy - 24) * 12.0;
                auto ground = IsometricView::GroundFromScreen({sx, sy});
                Vec p(g_World.player.p.x + ground.x, g_World.player.p.y + ground.y);
                roads[iy * 48 + ix] = WorldGroundRoad(p);
            }
        }
        roadCenter = g_World.player.p;
        roadMaskReady = true;
    }
    for (int iy = 0; iy < 48; ++iy)
    {
        for (int ix = 0; ix < 48;)
        {
            const int first = ix++;
            if (!roads[iy * 48 + first]) continue;
            while (ix < 48 && roads[iy * 48 + ix]) ++ix;
            Box(x + first * 4, y + iy * 4, (ix - first) * 4.f, 4, Color(.58f, .55f, .41f));
        }
    }
    const auto localPoint = [&](Vec p)
    {
        double dx = p.x - g_World.player.p.x, dy = p.y - g_World.player.p.y;
        auto projected = IsometricView::Project({dx, dy, 0});
        return Vec(projected.x / 3, projected.y / 3);
    };
    const auto mark = [&](Vec p, Color c, float radius)
    {
        const auto point = localPoint(p);
        if (std::abs(point.x) < 90 && std::abs(point.y) < 90)
        {
            g_Renderer->Ellipse(
                (float)(x + 96 + point.x) * g_UiScale,
                (float)(y + 96 + point.y) * g_UiScale,
                radius * g_UiScale,
                radius * g_UiScale,
                c,
                c
            );
        }
    };
    const int tileX = (int)std::floor(g_World.player.p.x / 32);
    const int tileY = (int)std::floor(g_World.player.p.y / 32);
    static Key treeTile = {std::numeric_limits<int>::min(), std::numeric_limits<int>::min()};
    static std::vector<Vec> trees;
    if (treeTile != Key(tileX, tileY))
    {
        treeTile = {tileX, tileY};
        trees.clear();
        for (int ty = tileY - 16; ty <= tileY + 16; ++ty)
        {
            for (int tx = tileX - 16; tx <= tileX + 16; ++tx)
            {
                if ((Hash(tx, ty, 37) / 101) % 3 == 0 && Obstacle(tx, ty))
                {
                    trees.emplace_back(tx * 32.0 + 16, ty * 32.0 + 16);
                }
            }
        }
    }
    const Color tree(.33f, .39f, .28f);
    for (const auto& treePosition : trees)
    {
        mark(treePosition, tree, 4.f);
    }
    for (int village = 0; village < Society::VillageCount; ++village)
    {
        if (Distance(VillageCenter(village), g_World.player.p) > HouseExtent + 480) continue;
        for (int plot = 0; plot < Society::HousingCapacity; ++plot)
        {
            const auto point = localPoint(HousePosition(village, plot));
            if (std::abs(point.x) < 88 && std::abs(point.y) < 88)
            {
                Box((float)(x + 92 + point.x), (float)(y + 93 + point.y), 8, 6, Color(.47f, .50f, .47f));
            }
        }
    }
    for (const auto& s : g_Sites)
    {
        if (!Story::SiteAvailable(g_World, s)) continue;
        mark(s.p, s.kind == Wounded && !PilgrimDeparted(g_World, s) ? PixelUi::Positive() : PixelUi::Gold(), 2.5f);
    }
    for (int village = 0; village < Society::VillageCount; ++village)
    {
        mark(VillageCenter(village), Color(.88f, .81f, .52f), 5);
    }
    DrawMapActors(x, y, size, size, [&](Vec position)
    {
        const auto point = localPoint(position);
        return Vec(x + 96 + point.x, y + 96 + point.y);
    });
    if (questTarget)
    {
        const auto offset =
            IsometricView::Project({questTarget->x - g_World.player.p.x, questTarget->y - g_World.player.p.y, 0});
        const double divisor = std::max(3.0, std::max(std::abs(offset.x), std::abs(offset.y)) / 84);
        const float mx = x + 96 + (float)(offset.x / divisor);
        const float my = y + 96 + (float)(offset.y / divisor);
        Box(mx - 5, my - 5, 10, 10, Color(.13f, .10f, .08f));
        Box(mx - 3, my - 3, 6, 6, Color(.89f, .72f, .52f));
    }
    const Color mapInk = PixelUi::Gold();
    mark(g_World.player.p, PixelUi::Inset(), 8.f);
    mark(g_World.player.p, g_Accent, 6.f);

    const auto house = localPoint(PlayerHouseCenter());
    const double edge = std::max({1.0, std::abs(house.x) / 75, house.y / 75, -house.y / 55});
    const float houseX = x + 96 + (float)(house.x / edge);
    const float houseY = y + 96 + (float)(house.y / edge);
    const bool besidePlayer = std::hypot(house.x, house.y) < 21;
    const float badgeX = besidePlayer ? x + 96 + (house.x < 0 ? -26.f : 26.f) : houseX;
    const Color houseColor = HouseMarkerColor();
    if (besidePlayer)
    {
        Line(houseX, houseY, badgeX, houseY, 1, houseColor);
    }
    else if (edge > 1)
    {
        const double distance = std::hypot(house.x, house.y);
        const float dx = (float)(house.x / distance), dy = (float)(house.y / distance);
        const float tipX = houseX + dx * 17, tipY = houseY + dy * 17;
        Line(tipX - dx * 5 - dy * 4, tipY - dy * 5 + dx * 4, tipX, tipY, 2, houseColor);
        Line(tipX, tipY, tipX - dx * 5 + dy * 4, tipY - dy * 5 - dx * 4, 2, houseColor);
    }
    PixelUi::Panel(*g_Renderer, g_UiScale, badgeX - 11, houseY - 10, 22, 20,
                   PixelUi::Inset(), houseColor, 4);
    DrawHouseGlyph(badgeX, houseY + 1);

    auto north = IsometricView::Project({0, 1, 0});
    double northLength = std::hypot(north.x, north.y);
    float nx = (float)(north.x / northLength), ny = (float)(north.y / northLength);
    Line(x + 26, y + 28, x + 26 + nx * 12, y + 28 + ny * 12, 1.5f, mapInk);
    Text(x + 22 + nx * 20, y + 20 + ny * 20, L"N", mapInk, 13);
    PixelUi::Keycap(*g_Renderer, g_UiScale, x + size - 26, y + 2, 24, 21, L"M");
    DrawHouseGlyph(x + 16, y + size + 14);
    Text(x + 32, y + size + 4, HouseDistanceLabel(), houseColor, 14);
}

void DrawMapQuestMarker(float x, float y, Color color)
{
    Line(x, y - 6, x + 6, y, 2, color);
    Line(x + 6, y, x, y + 6, 2, color);
    Line(x, y + 6, x - 6, y, 2, color);
    Line(x - 6, y, x, y - 6, 2, color);
}

void DrawWorldMap(const Vec* questTarget)
{
    constexpr float width = 760, height = 496;
    const float x = (UiWidth() - width) * .5f, y = (UiHeight() - height) * .5f;
    constexpr float mapWidth = width - 40, mapHeight = height - 112;
    const float mapX = x + 20, mapY = y + 57;
    const float cx = mapX + mapWidth * .5f, cy = mapY + mapHeight * .5f;
    const Color mapInk(.87f, .88f, .80f);
    const Color playerGold(1.f, .84f, .26f);
    const Color houseColor = HouseMarkerColor();
    const Color questColor(.89f, .72f, .52f);

    Box(0, 0, UiWidth(), UiHeight(), PixelUi::Shade());
    PaperPanel(x, y, width, height);
    Text(x + 20, y + 16, L"\uc6d4\ub4dc \uc9c0\ub3c4", g_Ink, 22);
    AddButton(x + width - 124, y + 14, 104, 30, L"\ub2eb\uae30  M", Close);
    Box(mapX, mapY, mapWidth, mapHeight, PixelUi::Inset());
    Text(mapX + 14, mapY + 10, L"N", mapInk, 15);
    Line(mapX + 18, mapY + 44, mapX + 18, mapY + 32, 2, mapInk);

    double extent = 0;
    for (int village = 0; village < Society::VillageCount; ++village)
    {
        const Vec center = VillageCenter(village);
        extent = std::max(extent, std::max(std::abs(center.x), std::abs(center.y)));
    }
    const double mapScale = (mapHeight * .5f - 48) / (extent + Society::VillageRadius * .22);
    const auto project = [&](Vec position)
    {
        return Vec(cx + position.x * mapScale, cy - position.y * mapScale);
    };
    for (int village = 0; village < Society::VillageCount; ++village)
    {
        const Vec world = VillageCenter(village);
        const Vec node = project(world);
        for (int other = village + 1; other < Society::VillageCount; ++other)
        {
            const Vec destination = VillageCenter(other);
            if (Distance(world, destination) <= Society::VillageSpacing * 1.01)
            {
                const Vec end = project(destination);
                Line((float)node.x, (float)node.y, (float)end.x, (float)end.y, 2, Color(.52f, .56f, .46f));
            }
        }
    }
    for (int village = 0; village < Society::VillageCount; ++village)
    {
        const Vec node = project(VillageCenter(village));
        const std::wstring name = Society::VillageName(village);
        const float labelX = (float)node.x - name.size() * 7.f;
        Box((float)node.x - 5, (float)node.y - 5, 10, 10, mapInk);
        Box(labelX - 3, (float)node.y + 9, name.size() * 14.f + 6, 22, PixelUi::Paper());
        Text(labelX, (float)node.y + 10, name, mapInk, 14);
    }
    DrawMapActors(mapX, mapY, mapWidth, mapHeight, project);

    const Vec player = project(HallWorldPosition(g_World.player.p));
    const double edge = std::max(std::abs(player.x - cx) / (mapWidth * .5f - 14),
                                 std::abs(player.y - cy) / (mapHeight * .5f - 14));
    // Keep the settlement layout readable even when the player travels past its bounds.
    const float px = cx + (float)((player.x - cx) / std::max(1.0, edge));
    const float py = cy + (float)((player.y - cy) / std::max(1.0, edge));

    const Vec house = project(PlayerHouseCenter());
    const float hx = (float)house.x, hy = (float)house.y;
    const float labelY = hy - 45;
    const bool playerAtLabel = px > hx + 12 && px < hx + 125 && py > labelY - 10 && py < labelY + 36;
    const float labelX = playerAtLabel ? hx - 116 : hx + 22;
    const float lineX = playerAtLabel ? labelX + 94 : labelX;
    Line(hx, hy, lineX, labelY + 21, 2, houseColor);
    g_Renderer->Ellipse(hx * g_UiScale, hy * g_UiScale, 4 * g_UiScale, 4 * g_UiScale, houseColor, houseColor);
    PixelUi::Panel(*g_Renderer, g_UiScale, labelX, labelY, 94, 26, PixelUi::Paper(), houseColor, 5);
    Line(labelX, labelY + 25, labelX + 94, labelY + 25, 2, houseColor);
    DrawHouseGlyph(labelX + 15, labelY + 13);
    Text(labelX + 30, labelY + 2, L"\uc9d1", houseColor, 15);

    g_Renderer->Ellipse(px * g_UiScale, py * g_UiScale, 10 * g_UiScale, 10 * g_UiScale, g_Ink, g_Ink);
    g_Renderer->Ellipse(px * g_UiScale, py * g_UiScale, 7 * g_UiScale, 7 * g_UiScale, playerGold, playerGold);
    const float actorLegendY = mapY + mapHeight + 9;
    DrawMapActorMarker({mapX + 14, actorLegendY}, MapActor::Npc);
    Text(mapX + 29, actorLegendY - 8, L"NPC", g_Ink, 13);
    DrawMapActorMarker({mapX + 216, actorLegendY}, MapActor::Hostile);
    Text(mapX + 231, actorLegendY - 8, L"\uc801\ub300 \uc57c\uc0dd\ub3d9\ubb3c", g_Ink, 13);
    DrawMapActorMarker({mapX + 325, actorLegendY}, MapActor::Neutral);
    Text(mapX + 341, actorLegendY - 8, L"\uc911\ub9bd \uc57c\uc0dd\ub3d9\ubb3c", g_Ink, 13);
    if (g_World.disaster.Active(g_World.time))
    {
        DrawMapActorMarker({mapX + 529, actorLegendY}, MapActor::Disaster);
        Text(mapX + 545, actorLegendY - 8, L"\uc7ac\ud574 \ubcf4\uc2a4", g_Ink, 13);
    }
    Box(mapX + 8, y + height - 34, 13, 13, playerGold);
    Text(mapX + 29, y + height - 36,
         edge > 1 ? L"\ud50c\ub808\uc774\uc5b4 \ubc29\ud5a5 \u00b7 \uc9c0\ub3c4 \ubc16" : L"\ud50c\ub808\uc774\uc5b4 \uc704\uce58", g_Ink, 15);
    Box(mapX + 210, y + height - 34, 13, 13, mapInk);
    Text(mapX + 231, y + height - 36, L"\ub9c8\uc744", g_Ink, 15);
    DrawHouseGlyph(mapX + 325, y + height - 28);
    Text(mapX + 341, y + height - 36, HouseDistanceLabel(), houseColor, 15);
    if (questTarget)
    {
        const Vec quest = project(*questTarget);
        const double bound = std::max({1.0, std::abs(quest.x - cx) / (mapWidth * .5f - 16),
                                           std::abs(quest.y - cy) / (mapHeight * .5f - 16)});
        const float qx = cx + (float)((quest.x - cx) / bound);
        const float qy = cy + (float)((quest.y - cy) / bound);
        const float markerY = std::hypot(qx - px, qy - py) < 18 ? qy + (qy < cy ? 19.f : -19.f) : qy;
        if (markerY != qy) Line(qx, qy, qx, markerY, 1, questColor);
        DrawMapQuestMarker(qx, markerY, questColor);
        DrawMapQuestMarker(mapX + 529, y + height - 28, questColor);
        Text(mapX + 545, y + height - 36, L"\ud018\uc2a4\ud2b8 \ubaa9\ud45c", questColor, 15);
    }
}

void DrawSkillTree()
{
    static const wchar_t* const names[AbilityCount][SkillsPerTree] = {
        {L"\ub2e8\ub828", L"\uad34\ub825", L"\uac15\uac74"},
        {L"\ub9e4\uc758 \ub208", L"\uc18d\uc0ac", L"\uc218\uc9d1\uac00"},
        {L"\ud638\ud761", L"\uc9d1\uc911", L"\ubab0\uc785"},
        {L"\uc601\ud63c\uc758 \uc6b8\ub9bc", L"\uc2b9\uc804\ubcf4", L"\uad6c\uc0ac\uc77c\uc0dd"},
        {L"\ubc8c\ubaa9", L"\ubaa9\uacf5", L"\uac15\ud654 \uc678\ud53c"},
        {L"\uc18c\ud654", L"\uc57d\ud559", L"\uc548\uc2dd"}
    };
    static const wchar_t* const effects[AbilityCount][SkillsPerTree] = {
        {L"\uae30\ubcf8 \uacf5\uaca9\ub825 +8%", L"\uae30\ubcf8 \uacf5\uaca9\ub825 +10%", L"\ubc1b\ub294 \ud53c\ud574 -8%p"},
        {L"\uc0ac\uac70\ub9ac +35", L"\ubc1c\uc0ac \uac04\uaca9 -10%", L"\uc804\ud22c\uc7a5 \ud761\uc218 \ubc18\uacbd +40"},
        {L"\uc6d4\ub4dc \uae30\ub825 \ud68c\ubcf5 +2/\ucd08", L"Q \uae30\ub825 \uc18c\ubaa8 -5", L"R \uae30\ub825 \uc18c\ubaa8 -5"},
        {L"\uc601\ud63c\uc11d \uacbd\ud5d8\uce58 +2", L"\ucd5c\uc885 \uc2b9\ub9ac \uc740\ud654 +25", L"\uc804\ud22c\uc7a5 \ubb34\uc801 \uc2dc\uac04 +0.15\ucd08"},
        {L"\ubcf4\uae09\ud488 \ubaa9\uc7ac +1", L"\uc57c\uc601\uc9c0 \ubcf5\uad6c \ubaa9\uc7ac -1", L"\ubc1b\ub294 \ud53c\ud574 -6%p"},
        {L"\ube75 \ud68c\ubcf5\ub7c9 +10", L"\ud3ec\uc158 \ud68c\ubcf5\ub7c9 +20", L"\ud734\uac8c \uc758\uc790 \uccb4\ub825 +3/\ucd08"}
    };
    const auto& player = g_World.player;
    const float x = (UiWidth() - 860) * .5f, y = (UiHeight() - 548) * .5f;
    Box(0, 0, UiWidth(), UiHeight(), PixelUi::Shade());
    PaperPanel(x, y, 860, 548);
    Text(x + 24, y + 19, L"\uacc4\uc5f4 \uc2a4\ud0ac\ud2b8\ub9ac", g_Ink, 22);
    Text(x + 230, y + 22, L"\ub0a8\uc740 \ud3ec\uc778\ud2b8  " + std::to_wstring(SkillPoints(g_World)), PixelUi::Gold(), 17);
    AddButton(x + 614, y + 15, 104, 32, L"\ub2a5\ub825  C", Abilities);
    AddButton(x + 730, y + 15, 106, 32, L"\ub2eb\uae30  K", Close);
    Text(x + 24, y + 60, L"\uccab \uc2a4\ud0ac\uc744 \uc775\ud788\uba74 \ub450 \uac08\ub798\uac00 \uc5f4\ub9bd\ub2c8\ub2e4. \ub2e4\ub978 \uacc4\uc5f4\uc740 \uc218\ub828\uc73c\ub85c \ud574\uae08\ud558\uc138\uc694.", g_Muted, 14);
    for (int i = 0; i < AbilityCount; ++i)
    {
        const auto ability = static_cast<Ability>(i);
        const float top = y + 96 + i * 67.f;
        const bool unlocked = player.ability == ability || player.training[i] || player.skills[i];
        Text(x + 24, top + 3, AbilityName(ability), unlocked ? g_Accent : g_Muted, 17);
        Text(x + 24, top + 30, player.ability == ability ? L"\uc120\ucc9c" : unlocked ? L"\uac1c\ubc29" : L"\uc218\ub828 \ud544\uc694", g_Muted, 13);
        const float lefts[] = {x + 112, x + 375, x + 613};
        const Color branch = HasSkill(player, ability, 0) ? g_Accent : PixelUi::Edge();
        Line(x + 332, top + 26, x + 375, top + 26, 2, branch);
        Line(x + 353, top + 26, x + 353, top + 59, 2, branch);
        Line(x + 353, top + 59, x + 723, top + 59, 2, branch);
        Line(x + 723, top + 59, x + 723, top + 52, 2, branch);
        for (int node = 0; node < SkillsPerTree; ++node)
        {
            const float left = lefts[node];
            const bool learned = HasSkill(player, ability, node);
            const bool available = CanLearnSkill(g_World, ability, node);
            const bool hover = available && Hover(left, top, 220, 52);
            PixelUi::Panel(*g_Renderer, g_UiScale, left, top, 220, 52,
                           learned || hover ? Color(.12f, .29f, .34f) : PixelUi::Inset(),
                           learned ? PixelUi::Gold() : available ? g_Accent : PixelUi::Edge(), 6);
            Text(left + 10, top + 5, names[i][node], learned || available ? g_Ink : g_Muted, 15);
            Text(left + 158, top + 6, learned ? L"\uc2b5\ub4dd" : available ? L"1P +" : L"\uc7a0\uae40",
                 learned ? PixelUi::Gold() : available ? g_Accent : g_Muted, 13);
            Text(left + 10, top + 28, effects[i][node], g_Muted, 13);
            g_Buttons.push_back({left, top, 220, 52, LearnSkillFirst + i * SkillsPerTree + node, available, L""});
        }
    }
    Text(x + 24, y + 510, L"\ucd5c\uace0 \ub808\ubca8\ub2f9 1P  \u00b7  \uc218\ub828\ub3c4 \ud569\uacc4 5\ub9c8\ub2e4 1P  \u00b7  \ud074\ub9ad\ud558\uba74 1P\ub97c \uc0ac\uc6a9\ud569\ub2c8\ub2e4. \uc2b5\ub4dd\ud55c \uc2a4\ud0ac\uc740 \ub2e4\uc74c \uc0dd\uc5d0\ub3c4 \uc774\uc5b4\uc9d1\ub2c8\ub2e4.", g_Muted, 14);
}

void SidePanel()
{
    float x = UiWidth() - 372, y = 104, w = 348, bottom = UiHeight() - 100;
    PaperPanel(x, y, w, bottom - y);
    Text(x + 20, y + 18, g_Panel == 1 ? L"\ub0a8\uaca8\uc9c4 \uae30\ub85d" : L"\uace0\uc720\ub2a5\ub825", g_Ink, 21);
    g_Buttons.push_back({x + w - 44, y + 12, 32, 32, Close, true, L"\ub2eb\uae30"});
    Line(x + w - 34, y + 22, x + w - 22, y + 34, 1.4f, g_Muted);
    Line(x + w - 22, y + 22, x + w - 34, y + 34, 1.4f, g_Muted);
    if (g_Panel == 1)
    {
        float row = y + 68;
        int offset = std::min(g_JournalOffset, std::max(0, (int)g_World.events.size() - 1));
        for (auto i = g_World.events.rbegin() + offset; i != g_World.events.rend() && row + 64 < bottom; ++i)
        {
            row = Wrap(x + 20, row, w - 40, EventText(*i), g_Muted, 15) + 16;
            Line(x + 20, row - 8, x + w - 20, row - 8, 1, PixelUi::Edge());
        }
    }
    else
    {
        auto& p = g_World.player;
        float row = y + 62;
        AddButton(x + 158, y + 13, 130, 32, L"\uc2a4\ud0ac\ud2b8\ub9ac  K", SkillTreeOpen);
        Text(x + 20, row, std::wstring(L"\uc120\ucc9c \uacc4\uc5f4  \u00b7  ") + AbilityName(p.ability), g_Accent, 18);
        row =
            Wrap(
                x + 20,
                row + 32,
                w - 40,
                std::wstring(LearnedActionName(p.ability)) + L"  Q \ub7 \uae30\ub825 " + std::to_wstring((int)AbilityCost(p, false)),
                g_Muted,
                14
            ) +
            10;
        for (int i = 0; i < AbilityCount; ++i)
        {
            const auto ability = (Ability)i;
            const bool innate = ability == p.ability;
            const int proficiency = p.training[i];
            const std::wstring state = innate ? L"\uc120\ucc9c" :
                std::wstring(Adjacent(p.ability, ability) ? L"\uc778\uc811" : L"\ube44\uc778\uc811") +
                    L"  \u00b7  " + std::to_wstring(proficiency) + L"/" + std::to_wstring(MaxProficiency);
            if (HasSecondaryAbility(ability))
            {
                g_Buttons.push_back({x + 12, row - 2, w - 24, 26, SelectTrainingFirst + i, true, L""});
                if (ability == g_Secondary)
                {
                    PixelUi::Panel(*g_Renderer, g_UiScale, x + 12, row - 2, w - 24, 26,
                                   Color(.13f, .29f, .35f), g_Accent, 5);
                }
            }
            Text(x + 20, row, AbilityName(ability), innate ? g_Accent : g_Muted, 16);
            Text(x + 110, row, state, proficiency || innate ? g_Ink : g_Muted, 14);
            row += 28;
        }
        if (HasSecondaryAbility(g_Secondary))
        {
            const int proficiency = p.training[g_Secondary];
            Text(x + 20, row + 8, std::wstring(LearnedActionName(g_Secondary)) + L"  R  \u00b7  \uae30\ub825 " +
                 std::to_wstring((int)AbilityCost(p, true, proficiency)), g_Ink, 15);
            std::wstring effect;
            switch (g_Secondary)
            {
                case Body:
                    effect = L"\uc0ac\uac70\ub9ac \uc548\uc758 \ub3d9\ubb3c\uc5d0 \uac15\ud654 \uc0ac\uaca9\uc744 \ud569\ub2c8\ub2e4.";
                    break;
                case Sense:
                    effect = L"\uac00\uc7a5 \uac00\uae4c\uc6b4 \ub3d9\ubb3c\uc758 \ubc29\ud5a5\uc744 \uac10\uc9c0\ud569\ub2c8\ub2e4.";
                    break;
                case Mind:
                case Life:
                    effect = L"\uccb4\ub825\uc744 \ucd5c\ub300 " +
                        std::to_wstring((int)std::ceil(LearnedHealing(g_Secondary, proficiency))) + L" \ud68c\ubcf5\ud569\ub2c8\ub2e4.";
                    break;
                case Fate:
                    effect = L"\ubcf4\uae09\ud488\uacfc \uc720\ubb3c\uc758 \ubc29\ud5a5\uc744 \uac10\uc9c0\ud569\ub2c8\ub2e4.";
                    break;
                case Matter:
                    effect = L"\uc57c\uc601\uc9c0\uc758 \ubd88\uc744 \uc0b4\ub9bd\ub2c8\ub2e4. \ubaa9\uc7ac " +
                        std::to_wstring(LearnedKindlingCost(proficiency)) + L"\uac1c\uac00 \ud544\uc694\ud569\ub2c8\ub2e4.";
                    break;
                default:
                    break;
            }
            Wrap(x + 20, row + 33, w - 40, effect, g_Muted, 13);
        }
    }
}

void AvatarPanel()
{
    g_UiScale = std::min(1.f, std::min(g_Width / 960.f, g_Height / 640.f));
    g_Buttons.clear();
    float w = 900, h = 580, x = (UiWidth() - w) * .5f, y = (UiHeight() - h) * .5f;
    Box(0, 0, UiWidth(), UiHeight(), PixelUi::Shade());
    PaperPanel(x, y, w, h);
    Text(x + 24, y + 18, L"\ud504\ub85c\ud544 \u00b7 \uc544\ubc14\ud0c0", g_Ink, 21);
    Line(x + 270, y + 64, x + 270, y + h - 76, 1, PixelUi::Edge());
    Art::DrawRequest preview;
    preview.assets = Art::Assets().PlayerRecipe(g_ProfileDraft.hairShape, g_ProfileDraft.outfit);
    preview.style = g_ProfileDraft.style;
    preview.clip = "Idle";
    preview.seconds = glfwGetTime();
    preview.yaw = Art::FacingYaw(g_ProfileFacing);
    preview.x = (x + 142) * g_UiScale;
    preview.y = (y + 335) * g_UiScale;
    preview.scale = 3 * g_UiScale;
    preview.deferAnimation = true;
    preview.preciseDepth = true;
    preview.animationStream = std::uint64_t(1) << 63;
    g_Renderer->Ellipse(
        preview.x,
        preview.y + 6 * g_UiScale,
        74 * g_UiScale,
        15 * g_UiScale,
        Color(.02f, .03f, .025f, .8f),
        Color(.02f, .03f, .025f, 0)
    );
    if (!Art::Draw(*g_Renderer, preview))
    {
        Text(x + 36, y + 250, L"\ubaa8\ub378 \ub85c\ub529 \ub300\uae30", g_Muted, 15);
    }
    AddButton(x + 89, y + 361, 106, 36, L"\ud68c\uc804", AvatarTurn);
    Wrap(x + 28, y + 417, 220, g_ProfileDraft.name, g_Ink, 13);
    Wrap(x + 28, y + 451, 220, g_ProfileDraft.motto, g_Muted, 13);
    float cx = x + 294, cw = 578;
    auto field = [&](float top, const wchar_t* title, const std::wstring& text, int action, int active, float height)
    {
        Text(cx, top, title, g_Muted, 13);
        PixelUi::Panel(*g_Renderer, g_UiScale, cx, top + 20, cw, height,
                       PixelUi::Inset(), active == g_ProfileField ? g_Accent : PixelUi::Edge(), 5);
        if (active == g_ProfileField && g_ProfileSelected)
        {
            Box(cx + 6, top + 24, cw - 12, height - 8, Color(.16f, .33f, .41f, .82f));
        }
        Wrap(cx + 10, top + 25, cw - 20, text + (active == g_ProfileField ? L"|" : L""), g_Ink, 15);
        g_Buttons.push_back({cx, top + 20, cw, height, action, true, title});
    };
    field(y + 62, L"\uc774\ub984", g_ProfileDraft.name, AvatarName, 1, 32);
    field(y + 122, L"\ud55c\ub9c8\ub514", g_ProfileDraft.motto, AvatarMotto, 2, 36);
    Text(cx, y + 189, std::wstring(L"\uc131\ubcc4  ") + PlayerProfile::Gender() + L"  (\uace0\uc815)", g_Muted, 14);
    auto swatches = [&](float top, const wchar_t* title, unsigned count, int base, unsigned selected, int role)
    {
        Text(cx, top + 6, title, g_Muted, 13);
        for (unsigned i = 0; i < count; ++i)
        {
            auto style = g_ProfileDraft.style;
            if (role == 0)
            {
                style.skin = i;
            }
            if (role == 1)
            {
                style.hair = i;
            }
            if (role == 2)
            {
                style.cloth = i;
            }
            const auto rgb = Art::Styles::Palette(style)[role];
            float sx = cx + 96 + i * 34.f;
            Box(sx,
                top,
                26,
                26,
                Color(std::pow(rgb[0], 1 / 2.2f), std::pow(rgb[1], 1 / 2.2f), std::pow(rgb[2], 1 / 2.2f)));
            if (i == selected)
            {
                Line(sx - 2, top - 2, sx + 28, top - 2, 2, g_Accent);
                Line(sx - 2, top + 28, sx + 28, top + 28, 2, g_Accent);
                Line(sx - 2, top - 2, sx - 2, top + 28, 2, g_Accent);
                Line(sx + 28, top - 2, sx + 28, top + 28, 2, g_Accent);
            }
            g_Buttons.push_back({sx, top, 26, 26, base + (int)i, true, L""});
        }
    };
    swatches(y + 224, L"\uba38\ub9ac\uc0c9", Art::Styles::HairCount, AvatarHairColor, g_ProfileDraft.style.hair, 1);
    swatches(y + 265, L"\ud53c\ubd80\uc0c9", Art::Styles::SkinCount, AvatarSkin, g_ProfileDraft.style.skin, 0);
    auto options =
        [&](float top, const wchar_t* title, const std::vector<std::wstring>& labels, int base, unsigned selected)
    {
        Text(cx, top, title, g_Muted, 13);
        float width = (cw - (labels.size() - 1) * 6) / labels.size();
        for (size_t i = 0; i < labels.size(); ++i)
        {
            float left = cx + i * (width + 6);
            AddButton(left, top + 20, width, 32, labels[i], base + (int)i);
            if (i == selected)
            {
                Line(left, top + 52, left + width, top + 52, 2, g_Accent);
            }
        }
    };
    options(
        y + 309,
        L"\ud5e4\uc5b4",
        {L"\uc20f\ucef7", L"\ub2e8\ubc1c", L"\uae34 \uba38\ub9ac", L"\ub54b\uae30", L"\ub118\uae40"},
        AvatarHairShape,
        g_ProfileDraft.hairShape - 1
    );
    options(
        y + 370,
        L"\ud45c\uc815",
        {L"\uc628\ud654", L"\ud3c9\uc628", L"\uacb0\uc758", L"\uac71\uc815", L"\uc878\ub9bc", L"\ubbf8\uc18c"},
        AvatarExpression,
        g_ProfileDraft.style.expression
    );
    options(
        y + 431,
        L"\uc758\uc0c1",
        {L"\ud29c\ub2c9", L"\ud310\uae08", L"\uad81\uc218", L"\ub85c\ube0c", L"\uc0c1\uc778", L"\uce58\uc720\uc0ac"},
        AvatarOutfit,
        g_ProfileDraft.outfit - 1
    );
    swatches(y + 491, L"\uc637 \uc0c9", Art::Styles::NpcClothCount + 1, AvatarCloth, g_ProfileDraft.style.cloth, 2);
    AddButton(x + w - 232, y + h - 46, 100, 32, L"\ucde8\uc18c", AvatarCancel);
    AddButton(x + w - 122, y + h - 46, 100, 32, L"\uc801\uc6a9", AvatarApply, ProfileValid(g_ProfileDraft));
    if (g_ToastTime > 0)
    {
        Wrap(x + 24, y + h - 46, 620, g_Toast, g_Accent, 13);
    }
}

Color AffinityColor(int score)
{
    return score < 0 ? PixelUi::Health() : score >= 25 ? PixelUi::Positive() : g_Muted;
}

void AffinityPanel()
{
    const float w = 900, h = std::min(720.f, UiHeight() - 64);
    const float x = (UiWidth() - w) * .5f, y = (UiHeight() - h) * .5f;
    const int pageSize = std::max(1, (int)((h - 212) / 48));
    if (glfwGetTime() >= g_AffinityRefresh || g_AffinityRevision != g_World.affinity.revision ||
        g_AffinityPopulation != g_World.npcs.size())
    {
        g_AffinityRanking = Affinity::Ranking(g_World, g_AffinityVillage, g_AffinityMetOnly, g_AffinityDescending);
        g_AffinityRefresh = glfwGetTime() + 1;
        g_AffinityRevision = g_World.affinity.revision;
        g_AffinityPopulation = g_World.npcs.size();
    }
    int pages = ((int)g_AffinityRanking.size() + pageSize - 1) / pageSize;
    g_AffinityPage = std::max(0, std::min(g_AffinityPage, pages - 1));
    const Npc* selected = nullptr;
    for (auto i : g_AffinityRanking)
        if (g_World.npcs[i].id == g_AffinitySelected) { selected = &g_World.npcs[i]; break; }
    if (!selected && !g_AffinityRanking.empty())
    {
        selected = &g_World.npcs[g_AffinityRanking[g_AffinityPage * pageSize]];
        g_AffinitySelected = selected->id;
    }

    g_Buttons.clear();
    Box(0, 0, UiWidth(), UiHeight(), PixelUi::Shade());
    PaperPanel(x, y, w, h);
    Text(x + 24, y + 20, L"\ud638\uac10\ub3c4 \uc21c\uc704", g_Ink, 24);
    Text(x + 24, y + 56, L"\uc8fc\ubbfc\ubcc4 \ud638\uac10\ub3c4  \u00b7  -100 ~ +100", g_Muted, 14);
    AddButton(x + w - 110, y + 18, 86, 32, L"\ub2eb\uae30  Esc", Close);
    AddButton(x + 24, y + 90, 146, 32, g_AffinityDescending ? L"\ub192\uc740 \uc21c \u2193" : L"\ub0ae\uc740 \uc21c \u2191", AffinitySort);
    AddButton(x + 180, y + 90, 190, 32,
              g_AffinityVillage < 0 ? L"\ubaa8\ub4e0 \ub9c8\uc744" : Society::VillageName(g_AffinityVillage), AffinityVillage);
    AddButton(x + 380, y + 90, 148, 32, g_AffinityMetOnly ? L"\ub300\ud654\ud55c NPC" : L"\ubaa8\ub4e0 \uc0dd\uc874 NPC", AffinityMet);
    if (const auto* spouse = Spouse(g_World))
    {
        Text(x + 574, y + 56, L"\ubc30\uc6b0\uc790  " + spouse->Name(), g_Accent, 16);
    }
    Text(x + 24, y + 134, L"\uc21c\uc11c   \uc774\ub984 / \ub9c8\uc744", g_Muted, 12);
    Text(x + 330, y + 134, L"\ud638\uac10\ub3c4 / \uad00\uacc4 \ub2e8\uacc4", g_Muted, 12);
    for (int row = 0; row < pageSize; ++row)
    {
        int index = g_AffinityPage * pageSize + row;
        if (index >= (int)g_AffinityRanking.size()) break;
        const auto& n = g_World.npcs[g_AffinityRanking[index]];
        float ry = y + 158 + row * 48.f;
        const Color rowTint = n.id == g_AffinitySelected
            ? Color(.14f, .29f, .35f)
            : PixelUi::Inset();
        Box(x + 18, ry, 516, 44, rowTint);
        Text(x + 28, ry + 10, std::to_wstring(index + 1), g_Accent, 16);
        Text(x + 68, ry + 3, n.Name() + L"  #" + std::to_wstring(n.id), g_Ink, 15);
        Text(x + 68, ry + 24, std::wstring(Society::VillageName(n.life.village)) + L" \u00b7 " + Society::JobName(n.life.job), g_Muted, 11);
        Text(x + 330, ry + 4, Affinity::Signed(n.relationship) + L"  " + Affinity::Tier(n.relationship), AffinityColor(n.relationship), 14);
        Box(x + 330, ry + 31, 176, 4, Color(.18f, .27f, .30f));
        float fill = n.relationship * .88f;
        Box(x + 418 + std::min(0.f, fill), ry + 31, std::abs(fill), 4, AffinityColor(n.relationship));
        Line(x + 418, ry + 29, x + 418, ry + 37, 1, g_Muted);
        g_Buttons.push_back({x + 18, ry, 516, 44, AffinitySelect + n.id, true, n.Name()});
    }
    if (g_AffinityRanking.empty()) Text(x + 40, y + 200, L"\uc870\uac74\uc5d0 \ub9de\ub294 \uc0dd\uc874 NPC\uac00 \uc5c6\uc2b5\ub2c8\ub2e4.", g_Muted, 16);
    Text(x + 24, y + h - 36, std::to_wstring(g_AffinityRanking.size()) + L"\uba85 \u00b7 \ub3d9\uc810\uc740 ID \uc21c", g_Muted, 12);
    Text(x + 285, y + h - 36, std::to_wstring(pages ? g_AffinityPage + 1 : 0) + L" / " + std::to_wstring(pages), g_Ink, 14);
    AddButton(x + 374, y + h - 46, 72, 30, L"\uc774\uc804", AffinityPrevious, g_AffinityPage > 0);
    AddButton(x + 456, y + h - 46, 72, 30, L"\ub2e4\uc74c", AffinityNext, g_AffinityPage + 1 < pages);
    Line(x + 550, y + 90, x + 550, y + h - 22, 1, PixelUi::Edge());
    float dx = x + 574;
    if (selected)
    {
        const auto& n = *selected;
        Text(dx, y + 96, n.Name() + L"  #" + std::to_wstring(n.id), g_Ink, 20);
        Text(dx, y + 130, Affinity::Signed(n.relationship) + L"  " + Affinity::Tier(n.relationship), AffinityColor(n.relationship), 24);
        Text(dx, y + 169, L"\uc2e0\ub8b0 " + std::to_wstring(n.trust) + L" / 3  \u00b7  " + (n.met ? L"\ub300\ud654\ud55c \uc0ac\uc774" : L"\uc544\uc9c1 \ub300\ud654 \uc804"), g_Muted, 13);
        double wait = Affinity::Remaining(g_World.society.elapsed, n.affinity.lastTalk, Affinity::TalkCooldown);
        Text(dx, y + 194, n.relationship >= 100 ? L"\ucd5c\ub300 \ud638\uac10\ub3c4" : wait > 1e-8 ? L"\ub300\ud654 \ubcf4\uc0c1\uae4c\uc9c0 " + std::to_wstring((int)std::ceil(wait)) + L"\ucd08" : L"\ub300\ud654 \ud638\uac10\ub3c4 +5 \uac00\ub2a5", g_Accent, 13);
        Text(dx, y + 230, L"\ucd5c\uadfc \ubcc0\ud654", g_Ink, 16);
        int row = 0, limit = std::max(1, std::min(5, (int)((h - 360) / 42)));
        for (auto it = g_World.affinity.events.rbegin(); it != g_World.affinity.events.rend() && row < limit; ++it)
        {
            if (it->npcId != n.id) continue;
            float ry = y + 262 + row++ * 42.f;
            Text(dx, ry, std::wstring(Affinity::ReasonName(it->reason)) + L"  " + Affinity::Signed(it->after - it->before),
                 AffinityColor(it->after - it->before), 14);
            Text(dx, ry + 20, std::to_wstring((int)std::max(0.0, g_World.society.elapsed - it->time)) + L"\ucd08 \uc804  \u00b7  " +
                 Affinity::Signed(it->before) + L" \u2192 " + Affinity::Signed(it->after), g_Muted, 11);
        }
        if (!row) Text(dx, y + 264, L"\uae30\ub85d\ub41c \ubcc0\ud654\uac00 \uc5c6\uc2b5\ub2c8\ub2e4.", g_Muted, 14);
    }
    Wrap(dx, y + h - 82, 298, L"\ub300\ud654 +5 \u00b7 \ube75 +25 \u00b7 \uce58\ub8cc +35\n\uac70\ub798 +2 \u00b7 \uc218\ub828 +5\n\uc704\ud611 -40 \u00b7 \uacf5\uaca9 -15", g_Muted, 12);
}

void DrawAffinityGain(float x, float y, float progress)
{
    const float opacity = std::min(1.f, (1.f - progress) * 4.f);
    y -= AffinityFeedbackRise * std::min(1.f, progress * 9.f);
    const Color glow(.98f, .84f, .48f, opacity);
    PixelUi::Panel(*g_Renderer, g_UiScale, x, y, AffinityFeedbackWidth, AffinityFeedbackHeight,
                   Color(.076f, .137f, .181f, .95f * opacity), Color(.40f, .57f, .65f, opacity), 5);
    const float bottom = y + AffinityFeedbackHeight - 1;
    Line(x, bottom, x + AffinityFeedbackWidth, bottom, 1, Color(.60f, .82f, .55f, .84f * opacity));
    Text(x + 24, y + 3, L"\ud638\uac10\ub3c4 " + Affinity::Signed(g_AffinityFeedback.gain), glow, 15);
    const float spark = 3.f + 3.f * std::sin(std::min(1.f, progress * 4.f) * 3.14159265f);
    Line(x + 13 - spark, y + 12, x + 13 + spark, y + 12, 1, glow);
    Line(x + 13, y + 12 - spark, x + 13, y + 12 + spark, 1, glow);
}

constexpr float QuestCardLeft = 16;
constexpr float QuestCardWidth = 350;
constexpr float QuestCardTop = 104;
constexpr float PrologueCardBottom = 347;

void DrawQuestHeading(float x, float y, const std::wstring& label)
{
    const float cx = (x + 7) * g_UiScale, cy = (y + 9) * g_UiScale, d = 6 * g_UiScale;
    g_Renderer->Triangle(cx, cy - d, cx - d, cy, cx, cy + d, g_Accent, g_Accent, g_Accent);
    g_Renderer->Triangle(cx, cy - d, cx, cy + d, cx + d, cy, g_Accent, g_Accent, g_Accent);
    Text(x + 4, y, L"!", PixelUi::Inset(), 12);
    Text(x + 21, y, label, g_Ink, 14);
    Line(x, y + 22, QuestCardLeft + QuestCardWidth - 13, y + 22, 1, PixelUi::Edge());
}

const wchar_t* QuestDirections(const World& world)
{
    switch (world.story.stage)
    {
        case Story::Successors:
            return L"\uacc4\uc2b9\uc790 \uc138 \uba85\uc744 \ucc3e\uc544\uac00 \ub300\ud654\ud558\uc138\uc694.";
        case Story::Church:
            return L"\uc57c\uc601\uc9c0\uc640 \ud589\uc778\uc758 \uc99d\uc5b8, \ud3d0\ud5c8\ub97c \uc870\uc0ac\ud558\uc138\uc694.";
        case Story::Abelon:
            return L"\ubd89\uc740 \uc608\ubc30\ub2f9\uc5d0 \ub4e4\uc5b4\uac00 \uc544\ubca8\ub860\uc744 \uc4f0\ub7ec\ub728\ub9ac\uc138\uc694.";
        case Story::Child:
            if (!world.story.childId)
            {
                return L"\ub2e4\uc74c \uc8fd\uc74c \ub4a4 \ubcc0\ubc29 \uc57c\uc601\uc9c0\uc5d0\uc11c \uc544\uc774\ub97c \ub9cc\ub098\uc138\uc694.";
            }
            if (const auto* child = Story::LivingChild(world))
            {
                if (ResidentIndoors(world, *child)) return L"\uc544\uc774\uac00 \uc544\uce68 7\uc2dc\uc5d0 \ub098\uc624\uba74 \ub300\ud654\ud558\uc138\uc694.";
            }
            return L"\uc544\uc774\uc5d0\uac8c \uac00\uc11c \ub300\ud654\ud558\uc138\uc694.";
        case Story::Ruins:
            return L"\uc720\uc801\uc5d0 \uac00\uc11c \uc720\ubb3c \uc5ec\uc12f \uac1c\ub97c \uc870\uc0ac\ud558\uc138\uc694.";
        case Story::Truth:
            return L"\uc544\uc774\uc5d0\uac8c \ub3cc\uc544\uac00 \uc9c4\uc2e4\uc744 \uc804\ud558\uc138\uc694.";
        case Story::ShapedWorld:
            return L"\uacc4\uc2b9\uc790\ub4e4\uc744 \ub3d5\uace0 \ub0a8\uaca8\uc9c4 \uae30\ub85d\uc744 \ud655\uc778\ud558\uc138\uc694.";
        case Story::Keeper:
            return L"\uc5d0\ub179\uc758 \uae30\ub85d\uc744 \uc77d\uace0 \ud0dc\ucd08\uc758 \ubb18\uc9c0\ub97c \uc5ec\uc138\uc694.";
        case Story::FirstGrave:
        case Story::Enoch:
            return L"\ud0dc\ucd08\uc758 \ubb18\uc9c0\uc5d0 \ub4e4\uc5b4\uac00 \uc5d0\ub179\uc744 \uc4f0\ub7ec\ub728\ub9ac\uc138\uc694.";
        case Story::EndingChoice:
            return L"\uc544\ub798\uc5d0\uc11c \uc6d0\ud558\ub294 \uacb0\ub9d0\uc744 \uc120\ud0dd\ud558\uc138\uc694.";
        default:
            return L"";
    }
}

float DrawStoryQuest(const Vec* target)
{
    const int stage = g_World.story.stage;
    const std::wstring objective = Story::Objective(g_World);
    const wchar_t* directions = QuestDirections(g_World);
    constexpr float textX = QuestCardLeft + 16, textWidth = QuestCardWidth - 32;
    const bool ending = stage == Story::EndingChoice;
    const bool canAdvance = Story::CanAdvance(g_World);
    float bottom = Wrap(textX, 171, textWidth, objective, g_Ink, 14, false);
    bottom = Wrap(textX, bottom + 4, textWidth, directions, g_Muted, 13, false);
    if (target) bottom += 22;
    if (ending || canAdvance) bottom += ending ? 107 : 40;
    PaperPanel(QuestCardLeft, QuestCardTop, QuestCardWidth, bottom - QuestCardTop + 10);

    DrawQuestHeading(textX, 114, L"\uba54\uc778 \ud018\uc2a4\ud2b8");
    Text(textX, 145, Story::Title(stage), PixelUi::Gold(), 18);
    float row = Wrap(textX, 171, textWidth, objective, g_Ink, 14);
    row = Wrap(textX, row + 4, textWidth, directions, g_Muted, 13);
    if (target)
    {
        Text(textX, row, L"\ubaa9\ud45c\uae4c\uc9c0 " + std::to_wstring((long long)std::ceil(Distance(g_World.player.p, *target))) + L"m",
             g_Accent, 13);
        row += 22;
    }
    if (ending)
    {
        AddButton(textX, row, textWidth, 30, L"\uacc4\uc2b9\uc758 \uc885\ub9d0", EndDestroy);
        AddButton(textX, row + 36, textWidth, 30, L"\uc0c8\ub85c\uc6b4 \uacc4\uc2b9\uc790", EndSuccessor);
        AddButton(textX, row + 72, textWidth, 30, L"\uacc4\uc2b9\uc758 \ud574\ubc29", EndFreedom, Story::FreedomReady(g_World));
    }
    else if (canAdvance)
    {
        AddButton(textX, row, textWidth, 32, L"\ub0a8\uaca8\uc9c4 \uae30\ub85d \ud655\uc778", StoryAdvance);
    }
    return bottom + 10;
}

void DrawPrologueGuide(const Site* site)
{
    const int done = Story::Bits(g_World.story.villageChoices);
    PaperPanel(QuestCardLeft, QuestCardTop, QuestCardWidth, PrologueCardBottom - QuestCardTop);
    DrawQuestHeading(32, 114, L"\ud018\uc2a4\ud2b8 \u00b7 \uccab \uc804\ud22c \uc900\ube44");
    Text(309, 117, std::to_wstring(done) + L" / " + std::to_wstring(Story::PrologueGoals().size()), g_Accent, 15);
    Text(36, 144, L"\uc900\ube44\ub97c \uac74\ub108\ub6f0\uace0 \uc804\ud22c\uc7a5\uc5d0 \uc785\uc7a5\ud560 \uc218 \uc788\uc2b5\ub2c8\ub2e4.", g_Muted, 13);
    const int tracked = site ? Story::PrologueSiteChoice(g_World, *site) : 0;
    float row = 167;
    for (const auto& goal : Story::PrologueGoals())
    {
        const bool completed = (g_World.story.villageChoices & goal.choice) != 0;
        const bool active = !completed && goal.choice == tracked;
        if (completed || active)
        {
            Box(36, row - 2, QuestCardWidth - 24, 22,
                completed ? Color(.14f, .28f, .26f) : Color(.14f, .29f, .35f));
        }
        Text(43, row, goal.title, active ? g_Accent : g_Ink, 14);
        Text(296, row, completed ? L"\uc644\ub8cc" : active ? L"\uc548\ub0b4 \uc911" : L"\ubbf8\uc644\ub8cc",
             completed ? PixelUi::Positive() : g_Muted, 13);
        Wrap(43, row + 21, QuestCardWidth - 38, goal.instruction, g_Muted, 13);
        row += 43;
    }
    if (site)
    {
        const double distance = Distance(g_World.player.p, site->p);
        Text(36, 301, std::wstring(L"\ubaa9\ud45c \u00b7 ") + SiteName(*site) + L"  " + std::to_wstring((long long)std::ceil(distance)) + L"m",
             g_Accent, 15);
        if (distance < InteractionRange)
        {
            AddButton(36, 319, 132, 23, L"\ubaa9\ud45c \uc0b4\ud3b4\ubcf4\uae30", PrologueInspect);
        }
    }
    else if (done == (int)Story::PrologueGoals().size())
    {
        Text(36, 301, L"\uc804\ud22c\uc7a5\uc5d0 \uc785\uc7a5\ud558\uc138\uc694.", g_Accent, 14);
    }
}

void DrawNpcDialogue(const Npc& npc, bool showGain, float gainProgress)
{
    const float width = std::min(960.f, UiWidth() - 96);
    constexpr float height = 152;
    const float x = (UiWidth() - width) * .5f, y = UiHeight() - height - 94;
    Box(0, 0, UiWidth(), UiHeight(), Color(.026f, .056f, .084f, .36f));
    const float portraitX = x + 128;
    g_Scene->DrawNpcPortrait(npc, portraitX * g_UiScale, (y + 52) * g_UiScale, 3.45f * g_UiScale, glfwGetTime());

    PaperPanel(x, y, width, height);
    Wrap(x + 30, y + 40, width - 60, g_NpcDialogue, g_Ink, 20);

    const std::wstring name = npc.Name() + (Spouse(g_World) == &npc ? L"  \u00b7  \ubc30\uc6b0\uc790" : L"");
    const float tabWidth = std::max(126.f, name.size() * 19.f + 36);
    const float tabX = portraitX - tabWidth * .5f, tabY = y - 17;
    PixelUi::Panel(*g_Renderer, g_UiScale, tabX, tabY, tabWidth, 37,
                   PixelUi::Inset(), PixelUi::Edge(), 7);
    Text(PixelUi::ButtonLabelX(tabX, tabWidth, name, 18), tabY + 7, name, g_Accent, 18);
    if (g_NpcTalkAwarded && showGain && npc.id == g_AffinityFeedback.npcId)
    {
        DrawAffinityGain(tabX + tabWidth + 16, tabY + 5, gainProgress);
    }

    const Color arrow = Hover(x, y, width, height) ? g_Accent : g_Muted;
    for (int step = 0; step < 5; ++step)
    {
        Box(x + width - 38 + 2 * step, y + height - 31 + 3 * step, 22 - 4 * step, 3, arrow);
    }
    g_Buttons.push_back({x, y, width, height, NpcDialogueContinue, true, L"\uacc4\uc18d"});
}

std::wstring WorldClockLabel(double hour)
{
    const wchar_t* phase = hour < 5.5 || hour >= 20 ? L"\ubc24"
                         : hour < 10 ? L"\uc544\uce68" : hour < 16 ? L"\ub0ae" : L"\uc800\ub141";
    const int minutes = (int)(hour * 60);
    wchar_t clock[32] = {};
    swprintf_s(clock, L"%ls  %02d:%02d", phase, minutes / 60, minutes % 60);
    return clock;
}

void DrawPlayerStatus()
{
    constexpr float x = 16, y = 14;
    const auto& player = g_World.player;
    PaperPanel(x, y, 374, 62);
    PixelUi::Panel(*g_Renderer, g_UiScale, x + 11, y + 10, 40, 42, PixelUi::Inset(), PixelUi::Edge(), 6);
    const auto palette = Art::Styles::Palette(player.profile.style);
    const auto pigment = [](const Art::Styles::Rgb& rgb)
    {
        return Color(std::pow(rgb[0], 1 / 2.2f), std::pow(rgb[1], 1 / 2.2f), std::pow(rgb[2], 1 / 2.2f));
    };
    const Color skin = pigment(palette[0]), hair = pigment(palette[1]), cloth = pigment(palette[2]);
    Box(x + 21, y + 43, 20, 5, cloth);
    Box(x + 20, y + 21, 22, 18, hair);
    Box(x + 22, y + 18, 18, 5, hair);
    Box(x + 23, y + 27, 16, 14, skin);
    Box(x + 26, y + 40, 10, 3, skin);
    Box(x + 21, y + 25, 18, 3, hair);
    Box(x + 26, y + 32, 2, 3, PixelUi::Inset());
    Box(x + 34, y + 32, 2, 3, PixelUi::Inset());
    Box(x + 29, y + 38, 4, 1, Color(.49f, .27f, .21f));

    Text(x + 59, y + 11, L"\uc0dd\uba85", g_Ink, 13);
    Text(x + 59, y + 34, L"\uae30\ub825", g_Ink, 13);
    Bar(x + 99, y + 20, 108, player.health, PixelUi::Health());
    Bar(x + 99, y + 43, 108, player.stamina, PixelUi::Stamina());
    Text(x + 214, y + 12, std::to_wstring((int)player.health) + L" / 100", g_Ink, 12);
    Text(x + 214, y + 35, std::to_wstring((int)player.stamina) + L" / 100", g_Ink, 12);
    Line(x + 273, y + 12, x + 273, y + 50, 1, PixelUi::Edge());
    for (int layer = 2; layer >= 0; --layer)
    {
        g_Renderer->Ellipse((x + 289) * g_UiScale, (y + 26 + layer * 4) * g_UiScale,
                            8 * g_UiScale, 3.6f * g_UiScale, PixelUi::Gold(), Color(.61f, .49f, .29f));
    }
    Text(x + 305, y + 11, L"\uc740\ud654", PixelUi::Gold(), 13);
    Text(x + 305, y + 33, std::to_wstring(g_World.society.gold), PixelUi::Gold(), 14);
}

Color WorldDaylight(double hour)
{
    struct LightKey
    {
        double hour;
        Color light;
    };
    static const LightKey keys[] = {
        {0.0, Color(.32f, .42f, .65f)},
        {4.5, Color(.32f, .42f, .65f)},
        {6.0, Color(.88f, .74f, .60f)},
        {9.5, Color(1.f, .97f, .88f)},
        {14.0, Color(1.f, 1.f, 1.f)},
        {17.8, Color(.97f, .60f, .42f)},
        {20.5, Color(.44f, .46f, .65f)},
        {24.0, Color(.32f, .42f, .65f)}
    };
    for (size_t i = 1; i < sizeof(keys) / sizeof(keys[0]); ++i)
    {
        if (hour <= keys[i].hour)
        {
            const auto& from = keys[i - 1];
            const auto& to = keys[i];
            const float t = (float)IsometricView::SmoothUnit((hour - from.hour) / (to.hour - from.hour));
            return Color(from.light.r + (to.light.r - from.light.r) * t,
                         from.light.g + (to.light.g - from.light.g) * t,
                         from.light.b + (to.light.b - from.light.b) * t);
        }
    }
    return keys[0].light;
}

const wchar_t* WeatherEvent(Weather weather)
{
    switch (weather)
    {
    case Weather::Rain: return L"\ube44\ub97c \uba38\uae08\uc740 \uc57d\ucd08\ub97c \ub450 \ubc30\ub85c \ucc44\uc9d1\ud560 \uc218 \uc788\uc2b5\ub2c8\ub2e4.";
    case Weather::Fog: return L"\uc548\uac1c\uac00 \uc9d9\uc5b4\uc838 \uc77c\ubc18 \ubaac\uc2a4\ud130\uc758 \ud0d0\uc9c0 \uac70\ub9ac\uac00 \uc904\uc5c8\uc2b5\ub2c8\ub2e4.";
    case Weather::Storm: return L"\ud3ed\ud48d\uc5d0 \ub098\ubb34\uac00 \uc4f0\ub7ec\uc838 \ubcf4\uae09\ud488\uc5d0\uc11c \ubaa9\uc7ac\ub97c 2\uac1c \ub354 \uc5bb\uc2b5\ub2c8\ub2e4.";
    default: return L"\ub0a0\uc774 \uac1c\uc5b4 \uc2dc\uc7a5 \uc2dc\uc138\uc640 \ubb3c\uc790 \uacf5\uae09\uc774 \ud3c9\uc18c\ub85c \ub3cc\uc544\uc654\uc2b5\ub2c8\ub2e4.";
    }
}

void DrawOutdoorWeather()
{
    const auto weather = WeatherAt(g_World.time);
    if (weather == Weather::Clear || !g_Renderer->GetPostProcessing().enabled) return;
    const float width = UiWidth(), height = UiHeight();
    if (weather == Weather::Fog)
    {
        Box(0, 0, width, height, Color(.71f, .78f, .80f, .28f));
        return;
    }
    const float shade = weather == Weather::Storm ? .26f : .11f;
    Box(0, 0, width, height, Color(.05f, .12f, .24f, shade * Rain::Intensity(g_World.time, weather)));
}

void RenderUI()
{
    if (g_Panel == 4)
    {
        AvatarPanel();
        return;
    }
    g_UiScale = std::min(1.f, std::min(g_Width / 960.f, g_Height / 640.f));
    g_Buttons.clear();
    if (!g_World.player.indoors && VillageHallAt(g_World.player.p) < 0)
    {
        DrawOutdoorWeather();
    }
    if (g_Panel == SkillTreePanel)
    {
        DrawSkillTree();
        g_Renderer->Flush();
        return;
    }
    Vec questTarget;
    Site prologueSite{};
    const bool hasQuestTarget = Story::FindQuestTarget(g_World, questTarget, &prologueSite);
    if (g_Panel == WorldMapPanel)
    {
        DrawWorldMap(hasQuestTarget ? &questTarget : nullptr);
        g_Renderer->Flush();
        return;
    }
    if (g_Panel == VillageShopPanel)
    {
        DrawEquipmentShop(nullptr);
        g_Renderer->Flush();
        return;
    }
    if (g_Panel == VillageTreasuryPanel)
    {
        DrawVillageTreasury();
        g_Renderer->Flush();
        return;
    }
    auto& p = g_World.player;
    float w = UiWidth(), h = UiHeight();
    const bool showGameHud = !g_Dialog && (!g_Panel || g_Panel == InventoryPanel);
    const int room = VillageHallAt(p.p);
    if (hasQuestTarget && room < 0)
    {
        g_Scene->DrawQuestArrow(questTarget, g_UiScale);
    }
    if (showGameHud && room < 0)
    {
        float questBottom = PrologueCardBottom;
        if (g_World.story.stage == Story::Prologue)
        {
            DrawPrologueGuide(hasQuestTarget ? &prologueSite : nullptr);
        }
        else
        {
            questBottom = DrawStoryQuest(hasQuestTarget ? &questTarget : nullptr);
        }
        const float marketY = questBottom + 23.f;
        const float marketHeight = 52 + 22.f * std::min<size_t>(3, g_World.society.events.size());
        const float marketBottom = std::min(marketY + marketHeight, h - (g_ToastTime > 0 && !g_ToastAtTop ? 228 : 156));
        if (marketBottom >= marketY + 44)
        {
            PaperPanel(QuestCardLeft, marketY - 8, QuestCardWidth, marketBottom - marketY + 8);
            int village = Society::NearestVillage(p.p);
            const auto& market = g_World.society.villages[village];
            Text(
                24,
                marketY,
                std::wstring(Society::VillageName(village)) + L"  /  " +
                    std::to_wstring((int)Distance(p.p, VillageCenter(village))) + L"m",
                g_Ink,
                15
            );
            Text(
                24,
                marketY + 25,
                L"\uc2dc\uc7a5 \ubb3c\ud488 " + std::to_wstring(market.stock) + L"  \uacf5\ub3d9 \uae08\uace0 " +
                    std::to_wstring(market.treasury),
                g_Muted,
                13
            );
            int row = 0;
            for (auto it = g_World.society.events.rbegin(); it != g_World.society.events.rend() && row < 3; ++it, ++row)
            {
                const float eventY = marketY + 56 + row * 22.f;
                if (eventY + 20 > marketBottom)
                {
                    break;
                }
                auto event = Society::EventText(*it);
                if (event.size() > 25)
                {
                    event = event.substr(0, 24) + L"\u2026";
                }
                Text(24, eventY, event, g_Muted, 13);
            }
        }
    }
    DrawPlayerStatus();
    size_t alive = (size_t)std::count_if(
        g_World.npcs.begin(),
        g_World.npcs.end(),
        [](const Npc& n)
        {
            return n.life.alive;
        }
    );
    PaperPanel(w - 224, 14, 208, 54);
    Text(w - 212, 19, WorldClockLabel(Game::WorldHour(g_World.time)), g_Ink, 16);
    Text(w - 115, 21, WeatherName(WeatherAt(g_World.time)), g_Accent, 14);
    Text(w - 68, 21, std::to_wstring(WeatherPricePercent(WeatherAt(g_World.time))) + L"%", PixelUi::Gold(), 14);
    if (showGameHud && Hover(w - 224, 14, 208, 54))
    {
        g_HoverTooltip = [w]()
        {
            const auto weather = WeatherAt(g_World.time);
            PaperPanel(w - 370, 74, 354, 96);
            Text(w - 355, 85, WeatherMarketLabel() + L"  \u00b7  \uae30\ubcf8 \ubcf4\uae09 +" +
                 std::to_wstring(WeatherRestock(weather)), g_Accent, 14);
            Wrap(w - 355, 112, 324, WeatherEvent(weather), g_Ink, 14);
        };
    }
    const auto location = room >= 0 ? std::wstring(Society::VillageName(room)) + L" \uc8fc\ubbfc\uc13c\ud130" :
        L"\uc8fc\ubbfc " + std::to_wstring(alive) + L"  \u00b7  \uc0ac\ub9dd " + std::to_wstring(g_World.deaths);
    Text(w - 212, 43, location, g_Muted, 12);
    if (room >= 0 && showGameHud && !g_Panel)
    {
        PaperPanel(w - 224, 76, 208, 92);
        Text(w - 212, 84, L"\uc8fc\ubbfc\uc13c\ud130 \uc870\uc791", g_Ink, 14);
        Text(w - 212, 106, L"\ud720 \u2191 \ud655\ub300  \u2193 \ucd95\uc18c", g_Muted, 13);
        Text(w - 212, 124, L"WASD  \uc774\ub3d9", g_Muted, 13);
        Text(w - 212, 142, L"E  \ub300\ud654 \u00b7 \ucc29\uc11d \u00b7 \ucd9c\uc785", g_Muted, 13);
    }
    if (showGameHud && room < 0)
    {
        Map(hasQuestTarget ? &questTarget : nullptr);
        AddButton(w - 224, 316, 208, 38, L"\uc804\ud22c\uc7a5 \uc785\uc7a5", StoryBattle);
        const auto& disaster = g_World.disaster;
        if (disaster.Active(g_World.time))
        {
            PaperPanel(w - 224, 364, 208, 88);
            Text(w - 212, 374, L"\uc7ac\ud574\uc758 \uac70\uc218", PixelUi::Gold(), 17);
            Text(w - 212, 400, std::wstring(Society::VillageName(disaster.village)) + L" \uc778\uadfc \u00b7 " +
                 std::to_wstring((int)std::ceil(disaster.expiresAt - g_World.time)) + L"\ucd08", g_Ink, 12);
            Box(w - 212, 428, 184, 7, PixelUi::Inset());
            Box(w - 212, 428, 184 * disaster.health / disaster.maxHealth, 7, PixelUi::Health());
        }
    }
    PaperPanel(16, h - 57, 252, 39);
    Text(
        24,
        h - 47,
        std::wstring(L"\uace0\uc720\ub2a5\ub825 \u00b7 ") + AbilityName(p.ability) + L" / " + LearnedActionName(p.ability),
        g_Muted,
        14
    );
    IconButton(w - 160, h - 58, Journal, L"\uae30\ub85d");
    IconButton(w - 112, h - 58, Abilities, L"\ub2a5\ub825");
    IconButton(w - 64, h - 58, SaveNow, L"\uc800\uc7a5");
    if (showGameHud)
    {
        AddButton(641, 14, 86, 30, L"\uc2a4\ud0ac  K", SkillTreeOpen);
        AddButton(405, 14, 104, 30, L"\uafb8\ubbf8\uae30", AvatarOpen);
        AddButton(519, 14, 112, 30, L"\ud638\uac10\ub3c4  H", AffinityOpen);
        PaperPanel(405, 50, 226, 26);
        Text(417, 54, p.profile.name, g_Muted, 13);
    }
    const bool seated = ActiveHallSeat(p) >= 0;
    AddButton(w - 292, h - 94, 124, 29, std::wstring(LearnedActionName(p.ability)) + L"  Q", CastInnate,
              p.stamina >= AbilityCost(p, false) && (!seated || p.ability != Body));
    const int proficiency = HasSecondaryAbility(g_Secondary) ? p.training[g_Secondary] : 0;
    AddButton(w - 158, h - 94, 134, 29, std::wstring(LearnedActionName(g_Secondary)) + L"  R",
              CastAdjacent, proficiency > 0 && p.stamina >= AbilityCost(p, true, proficiency) && (!seated || g_Secondary != Body));
    const bool byHome = NearbyHomeAction() == EnterHome;
    const int hallAction = byHome ? 0 : NearbyHallAction();
    const int shopVillage = NearbyVillageShop(g_World);
    const bool byShop = !byHome && !hallAction && shopVillage >= 0;
    const int treasuryVillage = Society::NearbyTreasury(g_World);
    const bool byTreasury = !byHome && !hallAction && !byShop && treasuryVillage >= 0;
    const bool byGuide = !byHome && !hallAction && !byShop && !byTreasury && NearbyHallGuide() >= 0;
    if ((g_TargetKind >= 0 || byHome || hallAction || byShop || byTreasury || byGuide) && showGameHud)
    {
        const bool resident = g_TargetKind == 2;
        const float cw = 500.f, cx = (w - cw) * .5f;
        std::wstring name = byHome ? L"\uc9d1" : hallAction
            ? (hallAction == SitHall || hallAction == StandHall ? L"\ud734\uac8c\uacf5\uac04 \uc758\uc790" : L"\uc8fc\ubbfc\uc13c\ud130 \uc815\ubb38") : byShop
            ? std::wstring(Society::VillageName(shopVillage)) + L" \uc7a5\ud130" : byTreasury
            ? std::wstring(Society::VillageName(treasuryVillage)) + L" \uae08\uace0" : byGuide
            ? L"\uc8fc\ubbfc\uc13c\ud130 \uc548\ub0b4\ub370\uc2a4\ud06c" : TargetName();
        if (name.size() > 22)
        {
            name = name.substr(0, 21) + L"...";
        }
        PaperPanel(cx, h - 156, cw, 58);
        Text(cx + 16, h - 137, name, g_Ink, 15);
        const float actionWidth = byHome || hallAction || byShop || byTreasury || byGuide ? 136.f : 100.f;
        AddButton(cx + cw - actionWidth - 10, h - 147, actionWidth, 40,
            byHome ? L"\uc9d1\uc5d0 \ub4e4\uc5b4\uac00\uae30" : hallAction ? HallActionLabel(hallAction) : byShop
                ? L"\uc0c1\uc810 \uc5f4\uae30  E" : byTreasury ? L"\uae08\uace0 \ubcf4\uae30  E" :
                  byGuide ? L"\ub370\uc2a4\ud06c \uc774\uc6a9  E" : resident ? L"\ub300\ud654\ud558\uae30" : L"\uc0b4\ud3b4\ubcf4\uae30",
            byHome ? EnterHome : hallAction ? hallAction : byShop ? VillageShopOpen : byTreasury ? TreasuryOpen : byGuide ? HallGuide : Open);
        if ((byShop || byTreasury || byGuide) && g_TargetKind >= 0)
        {
            AddButton(cx + cw - actionWidth - 114, h - 147, 94, 40,
                      resident ? L"\ub300\ud654\ud558\uae30" : L"\uc0b4\ud3b4\ubcf4\uae30", Open);
        }
    }
    if (g_Panel && g_Panel != InventoryPanel)
    {
        if (g_Panel == 5)
        {
            AffinityPanel();
        }
        else
        {
            SidePanel();
        }
    }
    const float gainProgress = (float)((glfwGetTime() - g_AffinityFeedback.startedAt) / AffinityFeedbackDuration);
    const bool showGain = g_AffinityFeedback.gain > 0 && gainProgress >= 0 && gainProgress < 1;
    if (showGain && showGameHud)
    {
        const auto* resident = Society::Find(g_World, g_AffinityFeedback.npcId);
        if (resident && resident->life.alive && Society::HallResidentVisible(room, resident->p))
        {
            const int hall = VillageHallAt(resident->p);
            const int seat = ResidentHallSeat(*resident, hall);
            const auto position = seat >= 0 ? VillageHallChairPosition(hall, seat) : resident->p;
            const auto screen = room >= 0 ? g_Scene->ProjectHall(position, room) : g_Scene->Project(position);
            const float zoom = room >= 0 ? g_Scene->HallZoom() : g_Scene->zoom;
            const float x = (float)(screen.x / g_UiScale) - AffinityFeedbackWidth * .5f;
            const float y = (float)((screen.y - 108 * zoom) / g_UiScale) - AffinityFeedbackHeight - 6;
            if (x >= 0 && x + AffinityFeedbackWidth <= w && y - AffinityFeedbackRise >= 105 &&
                y + AffinityFeedbackHeight <= h - 76)
            {
                DrawAffinityGain(x, y, gainProgress);
            }
        }
    }
    if (g_Dialog)
    {
        g_Buttons.clear();
        if (!g_NpcDialogue.empty() && g_TargetKind == 2 && !g_DeathConfirm)
        {
            DrawNpcDialogue(g_World.npcs[g_TargetIndex], showGain, gainProgress);
            g_Renderer->Flush();
            return;
        }
        if (g_EquipmentShop && g_TargetKind == 2 && !g_DeathConfirm)
        {
            DrawEquipmentShop(&g_World.npcs[g_TargetIndex]);
            g_Renderer->Flush();
            return;
        }
        Box(0, 0, w, h, PixelUi::Shade());
        auto choices = Choices();
        float dw = 640, dh = std::max(372.f, 184.f + choices.size() * 48.f);
        float x = (w - dw) * .5f, y = (h - dh) * .5f;
        PaperPanel(x, y, dw, dh);
        Text(x + 26, y + 22, g_DeathConfirm ? L"\uacc4\uc2b9\uc758 \ubc95\uce59" : TargetName(), g_Ink, 22);
        Wrap(x + 26, y + 67, dw - 52, Description(), g_Muted, 16);
        if (g_TargetKind == 2 && !g_DeathConfirm)
        {
            const auto& n = g_World.npcs[g_TargetIndex];
            Text(x + 26, y + 144, L"\ud638\uac10\ub3c4 " + Affinity::Signed(n.relationship) + L"  " + Affinity::Tier(n.relationship) +
                 L"  \u00b7  \uc2e0\ub8b0 " + std::to_wstring(n.trust) + L"/3", AffinityColor(n.relationship), 14);
            if (n.affinity.lastChange >= 0)
            {
                Text(x + 300, y + 144, std::wstring(Affinity::ReasonName(n.affinity.lastReason)) + L" " +
                     Affinity::Signed(n.affinity.lastDelta), g_Accent, 13);
            }
            if (showGain && n.id == g_AffinityFeedback.npcId)
            {
                DrawAffinityGain(x + dw - AffinityFeedbackWidth - 26, y + 141, gainProgress);
            }
        }
        float by = y + 178;
        for (const auto& c : choices)
        {
            AddButton(x + 26, by, dw - 52, 40, c.text, c.action, c.enabled);
            by += 48;
        }
        g_Buttons.push_back({x + dw - 48, y + 14, 34, 34, Close, true, L"\ub2eb\uae30"});
        Line(x + dw - 37, y + 25, x + dw - 25, y + 37, 1.5f, g_Muted);
        Line(x + dw - 25, y + 25, x + dw - 37, y + 37, 1.5f, g_Muted);
        if (choices.empty())
        {
            Text(
                x + 26,
                by,
                L"\uc774\uacf3\uc5d0\ub294 \ub2f9\uc2e0\uc774 \ub0a8\uae34 \ud754\uc801\uc774 \uc788\uc2b5\ub2c8\ub2e4.",
                g_Muted,
                15
            );
        }
    }
    if (g_ToastTime > 0 && showGameHud)
    {
        const float tw = std::min(g_ToastAtTop ? 480.f : 720.f, w - 48);
        const float y = g_ToastAtTop ? 108.f : h - (g_TargetKind >= 0 ? 277 : 208);
        const float x = (w - tw) * .5f;
        const float bottom = Wrap(x + 18, y + 11, tw - 36, g_Toast, g_Ink, 15, false);
        PaperPanel(x, y, tw, std::max(60.f, bottom - y + 4));
        Wrap(x + 18, y + 11, tw - 36, g_Toast, g_Ink, 15);
    }
    if (showGameHud)
    {
        DrawInventoryHotbar(16.f);
    }
    g_Renderer->Flush();
}

void DrawHomeUi()
{
    g_UiScale = std::min(1.f, std::min(g_Width / 960.f, g_Height / 640.f));
    g_Buttons.clear();
    Vec questTarget;
    if (g_SleepTimer <= 0 && Story::FindQuestTarget(g_World, questTarget))
    {
        g_Scene->DrawQuestArrow(questTarget, g_UiScale);
    }
    const float w = UiWidth(), h = UiHeight();
    DrawPlayerStatus();
    PaperPanel(w - 224, 14, 208, 58);
    const auto& p = g_World.player;
    Text(w - 212, 20, L"\uc9d1  \u00b7  " + WorldClockLabel(WorldHour(g_World.time)), g_Ink, 16);
    Text(w - 212, 46, L"\uc9c0\ub3c4", g_Muted, 14);
    PixelUi::Keycap(*g_Renderer, g_UiScale, w - 54, 40, 28, 22, L"M");
    DrawInventoryHotbar(16.f);
    if (g_ToastTime > 0 && !g_Panel && g_SleepTimer <= 0)
    {
        PaperPanel(w * .5f - 205, h - 256, 410, 45);
        Wrap(w * .5f - 189, h - 244, 378, g_Toast, g_Ink, 15);
    }
    if (!g_Panel && g_SleepTimer <= 0)
    {
        const int action = NearbyHomeAction();
        if (action)
        {
            AddButton(w * .5f - 84, h - 198, 168, 38,
                      action == SleepAtHome ? L"\uce68\ub300\uc5d0\uc11c \uc790\uae30  E" : L"\uc9d1\uc5d0\uc11c \ub098\uac00\uae30  E", action);
        }
        else if (!Bedtime(g_World.time) && Distance(p.roomPosition, PlayerHome(g_World).BedApproach()) <= 27)
        {
            Text(w * .5f - 108, h - 177, L"\uc800\ub141 8\uc2dc\ubd80\ud130 \uc798 \uc218 \uc788\uc2b5\ub2c8\ub2e4.", g_Muted, 15);
        }
    }
}

void PresentFrame()
{
    g_Renderer->EndFrame();
    auto swapStart = std::chrono::steady_clock::now();
    glfwSwapBuffers(g_Window);
    g_PreviousSwapMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - swapStart).count();
}

void Display()
{
    if (!g_Renderer)
    {
        return;
    }
    g_Renderer->SetGameFrameTiming(g_UpdateMs, g_PreviousSwapMs);
    g_Renderer->BeginFrame();
    if (g_Title)
    {
        g_Renderer->BeginInterface();
        glClearColor(.025f, .041f, .063f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        g_Title->Draw(g_Width, g_Height, g_MouseX, g_MouseY, g_Audio.IsMuted() ? 0 : g_Audio.VolumePercent(),
                      g_Renderer->GetPostProcessing().enabled);
        PresentFrame();
        return;
    }

    g_World.player.inventory = InventoryLayout(g_World.player);
    g_Renderer->BeginWorld();
    const int hall = VillageHallAt(g_World.player.p);
    if (g_World.player.indoors)
    {
        g_Scene->RenderHome(g_SleepTimer > .85f);
    }
    else if (InCombat())
    {
        g_LevelView->DrawWorld();
    }
    else if (hall >= 0)
    {
        g_Scene->playerCollapsed = g_CollapsePending;
        g_Scene->RenderHall(hall);
    }
    else
    {
        g_Scene->cameraOverride = false;
        g_Scene->playerCollapsed = g_CollapsePending;
        g_Scene->Render(g_TargetKind, g_TargetIndex, g_Sites);
    }
    const Color light = g_World.player.indoors ? Color(.98f, .87f, .72f)
        : InCombat() ? Color(1.f, 1.f, 1.f)
        : hall >= 0 ? Color(1.f, .94f, .83f) : WorldDaylight(Game::WorldHour(g_World.time));
    g_Renderer->EndWorld(light);
    g_Scene->DrawOverlay(
        []
        {
            g_HoverTooltip = {};
            if (g_World.player.indoors && g_Panel == WorldMapPanel)
            {
                RenderUI();
            }
            else if (g_World.player.indoors)
            {
                DrawHomeUi();
            }
            else if (InCombat())
            {
                g_UiScale = std::min(1.f, std::min(g_Width / 960.f, g_Height / 640.f));
                g_Buttons.clear();
                g_LevelView->DrawHud(g_MouseX, g_MouseY);
                const auto& level = CurrentLevel();
                if (!g_LevelView->paused && !level.judgementPending && level.phase == LevelOne::Fighting)
                {
                    DrawInventoryHotbar(64.f);
                }
            }
            else
            {
                RenderUI();
            }
            if (g_Panel == InventoryPanel)
            {
                DrawInventory();
            }
            if (g_SleepTimer > 0)
            {
                const float shade = std::min(1.f, std::min((2.2f - g_SleepTimer) / .9f, g_SleepTimer / .85f));
                Box(0, 0, UiWidth(), UiHeight(), Color(.052f, .039f, .031f, shade));
                if (g_CollapsePending)
                {
                    Text(UiWidth() * .5f - 142, UiHeight() * .5f,
                         L"\ubc24 11\uc2dc. \ud53c\ub85c\ub85c \uc4f0\ub7ec\uc84c\uc2b5\ub2c8\ub2e4.", g_Ink, 18);
                }
                g_Buttons.clear();
            }
            else if (g_HoverTooltip)
            {
                g_HoverTooltip();
            }
        }
    );
    PresentFrame();
}

IsometricView::Point MovementInput()
{
    return IsometricView::GroundFromScreen({(double)g_Keys['d'] - g_Keys['a'], (double)g_Keys['s'] - g_Keys['w']});
}

bool SprintHeld()
{
    return g_Keys[SprintLeft] || g_Keys[SprintRight];
}

void Update(float dt)
{
    const bool inventoryOpen = g_Panel == InventoryPanel;
    if (g_SleepTimer > 0)
    {
        if (!g_Focused) return;
        g_Scene->UpdateSociety(dt, false);
        const float previous = g_SleepTimer;
        g_SleepTimer = std::max(0.f, g_SleepTimer - dt);
        if (previous > .85f && g_SleepTimer <= .85f)
        {
            if (g_CollapsePending)
            {
                auto& player = g_World.player;
                player.indoors = true;
                player.p = PlayerHouseEntrance();
                player.roomPosition = PlayerHome(g_World).BedApproach();
                g_CollapsePending = false;
            }
            Society::FinishOvernightReturns(g_World);
            WakeAtSeven(g_World);
            QueueWorldSave();
        }
        return;
    }
    if (g_World.player.indoors)
    {
        if (!g_Focused) return;
        g_World.time += dt;
        RecoverPlayerVitals(g_World, dt);
        g_Scene->UpdateSociety(dt, false);
        if (!g_Panel)
        {
            auto& position = g_World.player.roomPosition;
            const auto home = PlayerHome(g_World);
            if (!home.Walkable(position)) position = home.Door();
            const auto previous = position;
            const auto input = MovementInput();
            const double length = std::hypot(input.x, input.y);
            const double speed = length > 0 ? 86.0 * dt / length : 0;
            const Vec nextX(position.x + input.x * speed, position.y);
            if (home.Walkable(nextX)) position.x = nextX.x;
            const Vec nextY(position.x, position.y + input.y * speed);
            if (home.Walkable(nextY)) position.y = nextY.y;
            g_Scene->playerMotion.Update(input.x, input.y, position.x - previous.x, position.y - previous.y);
        }
        else
        {
            g_Scene->playerMotion.Stop();
        }
        return;
    }
    if (InCombat())
    {
        if (!g_Focused || g_LevelView->paused || CurrentLevel().judgementPending)
        {
            return;
        }
        auto& level = CurrentLevel();
        ApplyCombatBonuses(g_World.player, level);
        const bool waitingForBoss = LevelOne::HasNextBoss(level);
        if (!waitingForBoss)
        {
            g_Scene->UpdateSociety(dt, false);
        }
        const bool wasFighting = level.phase == LevelOne::Fighting;
        int kills = level.kills;
        int souls = level.souls;
        auto previous = level.p;
        const auto input = inventoryOpen ? IsometricView::Point{} : MovementInput();
        const bool sprinting = !inventoryOpen && SprintHeld();
        LevelOne::Point movement(input.x, input.y);
        g_LevelView->Update(dt, movement, sprinting);
        g_Scene->playerMotion.Update(
            movement.x,
            movement.y,
            level.p.x - previous.x,
            level.p.y - previous.y,
            level.playerSprinting
        );
        if (waitingForBoss)
        {
            if (Story::AdvanceBossChain(g_World, dt))
            {
                QueueWorldSave();
            }
            return;
        }
        g_World.player.echo[0] += (level.kills - kills) * 3;
        g_World.player.echo[3] += level.souls - souls;
        const bool fightEnded = wasFighting && level.phase != LevelOne::Fighting;
        if (inventoryOpen && (level.judgementPending || (fightEnded && !LevelOne::HasNextBoss(level))))
        {
            Act(InventoryOpen);
        }
        if (wasFighting)
        {
            g_World.time += dt;
            g_World.dirty = true;
            if (level.phase == LevelOne::Defeated)
            {
                int cause = level.encounter == 1   ? Story::VillageRaid
                            : level.encounter == 2 ? Story::ChurchBattle
                            : level.encounter == 3 ? Story::FinalBattle
                                                   : Story::Field;
                Die(g_World, cause);
                NotifyRebirth();
            }
            else if (level.phase == LevelOne::Cleared)
            {
                if (level.encounter)
                {
                    Story::FinishBattle(g_World);
                }
                else
                {
                    g_World.player.fragments += 3;
                    g_World.player.echo[6] += 12;
                    g_World.Record(FieldCleared);
                }
            }
        }
        const bool returningToVillage = LevelOne::ReturningToVillage(level);
        if (returningToVillage)
        {
            const int silver = Story::ClaimBossClearSilver(g_World);
            g_World.player.p = VillageCenter(Society::NearestVillage(g_World.player.p));
            GameAudio::EmitVillageReward(g_World.player.p.x, g_World.player.p.y, silver);
            g_Scene->cameraOverride = false;
            g_Scene->playerMotion.Stop();
            g_Panel = 0;
            std::fill(std::begin(g_Keys), std::end(g_Keys), false);
            g_Buttons.clear();
            RefreshTargets();
            std::wstring message = L"\ubaa8\ub4e0 \ubcf4\uc2a4 \uaca9\ud30c! \ub9c8\uc744\ub85c \ub3cc\uc544\uc654\uc2b5\ub2c8\ub2e4.";
            if (silver > 0)
            {
                message += L"  \uc740\ud654 +" + std::to_wstring(silver);
            }
            Notify(message, true);
        }
        if (returningToVillage || fightEnded)
        {
            QueueWorldSave();
        }
        return;
    }
    if (!g_Focused)
    {
        return;
    }
    const auto previousWeather = WeatherAt(g_World.time);
    g_World.time += dt;
    const auto weather = WeatherAt(g_World.time);
    if (weather != previousWeather && !g_Dialog && !g_Panel && g_ToastTime <= 0)
    {
        Notify(WeatherEvent(weather));
    }
    if (MissedCurfew(g_World.time))
    {
        BeginHomeSleep(true);
        return;
    }
    int previousDeaths = g_World.deaths;
    const int conversationNpc = g_Dialog && g_TargetKind == 2 && g_TargetIndex >= 0 &&
        g_TargetIndex < (int)g_World.npcs.size() ? g_World.npcs[g_TargetIndex].id : 0;
    const bool playerAutoFire = !g_Dialog && (!g_Panel || inventoryOpen) && ActiveHallSeat(g_World.player) < 0;
    g_Scene->UpdateSociety(dt, true, conversationNpc, playerAutoFire);
    Story::UpdateWorld(g_World);
    if (g_World.deaths != previousDeaths)
    {
        if (inventoryOpen) Act(InventoryOpen);
        g_Dialog = g_DeathConfirm = false;
        g_DivorceSpeaker = 0;
        g_Panel = 0;
        NotifyRebirth();
    }
    UpdateTreasuryRaid(dt);
    const int hall = VillageHallAt(g_World.player.p);
    if (g_Dialog && g_TargetKind == 2 &&
        (g_TargetIndex < 0 || g_TargetIndex >= (int)g_World.npcs.size() ||
         !g_World.npcs[g_TargetIndex].life.alive ||
         !Society::HallResidentVisible(hall, g_World.npcs[g_TargetIndex].p) ||
         (conversationNpc != g_World.player.spouseId && ResidentIndoors(g_World, g_World.npcs[g_TargetIndex])) ||
         (g_NpcDialogue.empty() && Distance(g_World.npcs[g_TargetIndex].p, g_World.player.p) > 90)))
    {
        g_Dialog = false;
        g_NpcDialogue.clear();
        g_DivorceSpeaker = 0;
    }
    if (!g_Panel && !g_DeathConfirm && !g_DivorceSpeaker)
    {
        if (auto* spouse = Society::Find(g_World, g_World.player.spouseId))
        {
            if (!ResidentIndoors(g_World, *spouse) && Society::HallResidentVisible(hall, spouse->p) &&
                Distance(spouse->p, g_World.player.p) <= SpouseSettleDistance + 12 &&
                (!g_Dialog || conversationNpc == spouse->id))
            {
                BeginSpouseDivorce(*spouse);
            }
        }
    }
    if (g_Dialog || g_Panel)
    {
        RecoverPlayerVitals(g_World, dt);
        if (!g_Dialog) Society::KeepSpouseNearby(g_World);
        g_Scene->playerMotion.Stop();
        return;
    }
    auto movement = MovementInput();
    g_Scene->Update(dt, Vec(movement.x, movement.y), SprintHeld());
    Society::KeepSpouseNearby(g_World);
    RefreshTargets();
}

void UpdateAffinityFeedback(double now)
{
    const auto& affinity = g_World.affinity;
    if (g_NextAffinityFeedbackId == affinity.nextId)
    {
        return;
    }
    for (const auto& event : affinity.events)
    {
        if (event.id < g_NextAffinityFeedbackId || event.after <= event.before)
        {
            continue;
        }
        const int gain = event.after - event.before;
        if (g_AffinityFeedback.npcId == event.npcId && g_AffinityFeedback.startedAt == now)
        {
            g_AffinityFeedback.gain += gain;
        }
        else
        {
            g_AffinityFeedback = {event.npcId, gain, now};
        }
        const auto* resident = Society::Find(g_World, event.npcId);
        if (resident)
        {
            GameAudio::Emit(GameAudio::Cue::AffinityGain, resident->p.x, resident->p.y);
        }
    }
    g_NextAffinityFeedbackId = affinity.nextId;
}

void UpdateAudio(float dt, bool encounter)
{
    GameAudio::Context context;
    context.audible =
        g_Focused && !(encounter && (g_LevelView->paused || CurrentLevel().judgementPending));
    if (encounter)
    {
        const auto& level = CurrentLevel();
        context.scene = (std::uint64_t(level.generation) << 2) | (g_World.storyBattle.active ? 3u : 1u);
        context.listenerX = level.p.x;
        context.listenerY = level.p.y;
        switch (LevelOne::ActiveStoryBoss(level))
        {
            case 1:
                context.battleScore = GameAudio::BattleScore::RaidCaptain;
                break;
            case 2:
                context.battleScore = GameAudio::BattleScore::Abelon;
                break;
            case 3:
                context.battleScore = GameAudio::BattleScore::Enoch;
                break;
            default:
                if (LevelOne::StoryBossCleared(level))
                {
                    context.battleScore = GameAudio::BattleScore::Interlude;
                }
                break;
        }
    }
    else
    {
        const auto position = g_World.player.p;
        context.listenerX = position.x;
        context.listenerY = position.y;
        const int village = Society::NearestVillage(position);
        context.indoors = g_World.player.indoors || VillageHallAt(position) >= 0;
        const double distance = context.indoors ? 0.0 : Distance(position, VillageCenter(village));
        context.village = (float)std::max(0.0, std::min(1.0, (Society::VillageRadius + 100 - distance) / 350));
        unsigned residents = 0, working = 0;
        float danger = 0;
        for (const auto& npc : g_World.npcs)
        {
            if (npc.life.alive && npc.life.village == village)
            {
                ++residents;
                danger += npc.life.raidWeight;
                working += npc.life.activity != Society::Recovering && npc.life.activity != Society::Resting;
            }
        }
        if (residents)
        {
            context.danger = danger / residents;
            if (!context.indoors && !HomeHours(g_World.time))
            {
                context.activity = std::min(1.f, working / 24.f);
            }
        }
    }
    g_Audio.Update(dt, context);
    const auto space = encounter ? GameAudio::Space::Encounter : GameAudio::Space::World;
    const auto& pending = GameAudio::Pending(space);
    if (context.audible)
    {
        // A distant NPC must not consume the shared cooldown before a nearby hit.
        const GameAudio::Event* closest[static_cast<unsigned>(GameAudio::Cue::Count)] = {};
        for (size_t i = 0; i < pending.count; ++i)
        {
            const auto& event = pending.events[i];
            if (!encounter && (event.cue == GameAudio::Cue::Attack ||
                               event.cue == GameAudio::Cue::MonsterHit ||
                               event.cue == GameAudio::Cue::ResidentHurt))
            {
                auto& selected = closest[static_cast<unsigned>(event.cue)];
                const double distance = std::hypot(event.x - context.listenerX, event.y - context.listenerY);
                if (std::isfinite(distance) &&
                    (!selected || distance < std::hypot(selected->x - context.listenerX, selected->y - context.listenerY)))
                {
                    selected = &event;
                }
                continue;
            }
            g_Audio.Play(event.cue, event.x, event.y);
        }
        for (const auto* event : closest)
        {
            if (event)
            {
                g_Audio.Play(event->cue, event->x, event->y);
            }
        }
    }
    GameAudio::ClearEvents();
}

Monitoring::Interaction MonitorInteraction()
{
    using Monitoring::Window;
    Monitoring::Interaction interaction;
    switch (g_Panel)
    {
    case 0: interaction.window = g_Dialog ? Window::Dialogue : Window::None; break;
    case 4: interaction.window = Window::Appearance; break;
    case WorldMapPanel: interaction.window = Window::Map; break;
    case InventoryPanel: interaction.window = Window::Inventory; break;
    case VillageShopPanel: interaction.window = Window::Shop; break;
    case VillageTreasuryPanel:
        interaction.window = Window::Treasury;
        interaction.treasuryVillage = g_TreasuryVillage;
        interaction.treasuryRaidRemainingSeconds = g_Treasury.remaining;
        interaction.treasuryRaidDurationSeconds = TreasuryRaidSeconds;
        interaction.treasuryFine = g_Treasury.fine;
        interaction.treasuryHeadmanId = g_Treasury.speaker;
        break;
    default: interaction.window = Window::Other; break;
    }
    return interaction;
}

void Idle()
{
    if (g_Title)
    {
        return;
    }
    auto updateStart = std::chrono::steady_clock::now();
    double now = glfwGetTime();
    float dt = (float)std::max(0.0, std::min(.05, now - g_LastTick));
    g_LastTick = now;
    g_ToastTime = std::max(0.f, g_ToastTime - dt);
    UpdateWorldSave();
    const bool hadDisaster = g_World.disaster.village >= 0;
    Update(dt);
    const bool encounter = InCombat();
    const auto& disaster = g_World.disaster;
    const bool activeDisaster = disaster.Active(g_World.time);
    if (!encounter && activeDisaster != hadDisaster)
    {
        Notify(activeDisaster ? std::wstring(Society::VillageName(disaster.village)) +
               L" \uc778\uadfc\uc5d0 \uc7ac\ud574\uc758 \uac70\uc218\uac00 \ub098\ud0c0\ub0ac\uc2b5\ub2c8\ub2e4." : L"\uc7ac\ud574\uc758 \uac70\uc218\uac00 \ubb3c\ub7ec\ub0ac\uc2b5\ub2c8\ub2e4.", true);
        QueueWorldSave();
    }
    UpdateAffinityFeedback(now);
    UpdateAudio(dt, encounter);
    if (g_Monitor)
    {
        const bool paused = !g_Focused || g_SleepTimer > 0 ||
            (InCombat() && (g_LevelView->paused || CurrentLevel().judgementPending));
        g_Monitor->Publish(g_World, paused, false, MonitorInteraction());
    }
    g_Autosave += dt;
    if (g_Autosave >= 15)
    {
        g_Autosave = 0;
        QueueWorldSave();
    }
    g_UpdateMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - updateStart).count();
}

void Reshape(int w, int h)
{
    g_Width = std::max(1, w);
    g_Height = std::max(1, h);
    if (g_Renderer)
    {
        g_Renderer->Resize(g_Width, g_Height);
    }
    if (g_Scene)
    {
        g_Scene->width = g_Width;
        g_Scene->height = g_Height;
    }
}

void KeyDown(unsigned char key, int, int)
{
    if (key >= 'A' && key <= 'Z')
    {
        key += 32;
    }
    if (g_Keys[key])
    {
        return;
    }
    g_Keys[key] = true;
    if (key == '\t' || (g_Panel == InventoryPanel && key == 27))
    {
        Act(InventoryOpen);
        return;
    }
    if (CanSelectInventorySlots())
    {
        if (key >= '1' && key < '1' + InventoryColumns)
        {
            Act(InventorySlotFirst + key - '1');
            return;
        }
        if (key == InventoryLeft || key == InventoryRight)
        {
            const int direction = key == InventoryLeft ? -1 : 1;
            const int slots = g_Panel == InventoryPanel ? InventoryCapacity : InventoryColumns;
            Act(InventorySlotFirst + (g_InventorySlot + direction + slots) % slots);
            return;
        }
    }
    if (g_Panel == InventoryPanel)
    {
        if (key == '\r')
        {
            g_World.player.inventory = InventoryLayout(g_World.player);
            if (const auto* offer = EquipmentOffer(g_World.player.inventory[g_InventorySlot]))
            {
                if (MoveBagEquipment(g_World, g_InventorySlot, offer->slot))
                {
                    EmitPlayerCue(GameAudio::Cue::Equip);
                    g_InventoryDrag = -1;
                    QueueWorldSave();
                }
            }
        }
        return;
    }
    if (g_Panel == VillageShopPanel)
    {
        if (key == 27)
        {
            Act(Close);
        }
        else if (key >= '1' && key <= '4')
        {
            const auto items = MarketItems(g_ShopCategory);
            const size_t index = key - '1';
            if (index < items.size() && !g_ShopSelling)
            {
                const int item = items[index];
                Act(item == PotionItem ? BuyPotion : EquipmentBuyFirst + item - FirstEquipmentItem);
            }
        }
        return;
    }
    if (InCombat())
    {
        if (key == 27 || key == 'p')
        {
            LevelCommand(LevelOneView::TogglePause);
        }
        else if (key == 'e' && HeldRecoveryItem())
        {
            Act(UseRecovery);
        }
        return;
    }
    if (key == 27)
    {
        Act(Close);
        return;
    }
    if (key == 'm')
    {
        Act(WorldMapOpen);
        return;
    }
    if (g_Panel == WorldMapPanel)
    {
        return;
    }
    if (g_Dialog)
    {
        if (key == '\r' && !g_NpcDialogue.empty())
        {
            Act(NpcDialogueContinue);
            return;
        }
        if (key >= '1' && key <= '9')
        {
            auto c = Choices();
            size_t i = key - '1';
            if (i < c.size())
            {
                Act(c[i].action);
            }
        }
        return;
    }
    if (key == 'e' && !g_Panel)
    {
        const int homeAction = NearbyHomeAction();
        if (homeAction)
        {
            Act(homeAction);
            return;
        }
        const int hallAction = NearbyHallAction();
        if (hallAction)
        {
            Act(hallAction);
            return;
        }
        if (NearbyVillageShop(g_World) >= 0)
        {
            Act(VillageShopOpen);
            return;
        }
        if (Society::NearbyTreasury(g_World) >= 0)
        {
            Act(TreasuryOpen);
            return;
        }
        if (NearbyHallGuide() >= 0)
        {
            Act(HallGuide);
            return;
        }
        if (!g_World.player.indoors) RefreshTargets();
        if (!g_World.player.indoors && g_TargetKind >= 0)
        {
            Act(Open);
        }
        else if (HeldRecoveryItem())
        {
            Act(UseRecovery);
        }
        return;
    }
    if (g_World.player.indoors)
    {
        return;
    }
    if (key == 'f' && !g_Panel)
    {
        if (ActiveHallSeat(g_World.player) >= 0) return;
        if(g_World.worldShotTimer>0)return;
        if(WorldCombat::Fire(g_World,true))return;
        int target = 0;
        double nearest = 65;
        const int hall = VillageHallAt(g_World.player.p);
        for (const auto& n : g_World.npcs)
        {
            double distance = Distance(n.p, g_World.player.p);
            if (n.life.alive && !ResidentIndoors(g_World, n) && distance < nearest &&
                Society::HallResidentVisible(hall, n.p) &&
                (n.id != g_World.story.childId || g_World.story.childComplete))
            {
                nearest = distance;
                target = n.id;
            }
        }
        Society::PlayerAttack(g_World, target);
    }
    if (key == 'k')
    {
        Act(SkillTreeOpen);
    }
    if (key == 'j')
    {
        Act(Journal);
    }
    if (key == 'h')
    {
        Act(AffinityOpen);
    }
    if (key == 'c')
    {
        Act(Abilities);
    }
    if (key == 'q')
    {
        AbilityUse(false);
    }
    if (key == 'r')
    {
        AbilityUse(true);
    }
}

void KeyUp(unsigned char key, int, int)
{
    if (key >= 'A' && key <= 'Z')
    {
        key += 32;
    }
    g_Keys[key] = false;
}

void SpecialKey(int key, int, int)
{
    if (key == GLFW_KEY_F9)
    {
        g_Audio.ToggleMute();
        return;
    }
    if (key == GLFW_KEY_F8)
    {
        bool loaded = Art::Reload();
        std::cout << "[Art] reload=" << (loaded ? "ok" : "failed; previous catalog retained") << '\n';
        return;
    }
    if (key == GLFW_KEY_F1)
    {
        Act(StoryBattle);
        return;
    }
    if (key == GLFW_KEY_F6 && g_Renderer)
    {
        auto settings = g_Renderer->GetPostProcessing();
        settings.enabled = !settings.enabled;
        g_Renderer->SetPostProcessing(settings);
        std::cout << "Post-processing: " << (settings.enabled ? "on" : "off") << '\n';
    }
}

int InventorySlotUnderCursor()
{
    for (const auto& button : g_Buttons)
    {
        const int slot = button.action - InventorySlotFirst;
        if (slot >= 0 && slot < InventoryCapacity && Hover(button.x, button.y, button.w, button.h))
        {
            return slot;
        }
    }
    return -1;
}

int EquipmentSlotUnderCursor()
{
    for (const auto& button : g_Buttons)
    {
        const int slot = button.action - EquipmentTargetFirst;
        if (slot >= 0 && slot < EquipmentSlotCount && Hover(button.x, button.y, button.w, button.h))
        {
            return slot;
        }
    }
    return -1;
}

void BeginGame(bool continueSave);

void HandleTitleAction(TitleScreen::Action action)
{
    switch (action)
    {
    case TitleScreen::Action::NewGame: BeginGame(false); break;
    case TitleScreen::Action::Continue: BeginGame(true); break;
    case TitleScreen::Action::Exit: glfwSetWindowShouldClose(g_Window, GLFW_TRUE); break;
    case TitleScreen::Action::Sound: g_Audio.SetVolumePercent(g_Title->RequestedVolume()); break;
    case TitleScreen::Action::Effects: SpecialKey(GLFW_KEY_F6, 0, 0); break;
    case TitleScreen::Action::None: break;
    }
}

void Mouse(int button, int state, int x, int y)
{
    g_MouseX = x;
    g_MouseY = y;
    if (g_Title)
    {
        if (button != GLFW_MOUSE_BUTTON_LEFT || glfwWindowShouldClose(g_Window))
        {
            return;
        }
        if (state == GLFW_RELEASE)
        {
            g_Title->Release();
        }
        else if (state == GLFW_PRESS)
        {
            const int volume = g_Audio.IsMuted() ? 0 : g_Audio.VolumePercent();
            HandleTitleAction(g_Title->Click(g_Width, g_Height, x, y, volume));
        }
        return;
    }
    if (g_Panel == InventoryPanel && button == GLFW_MOUSE_BUTTON_LEFT)
    {
        const int slot = InventorySlotUnderCursor();
        const int equipment = EquipmentSlotUnderCursor();
        auto& player = g_World.player;
        player.inventory = InventoryLayout(player);
        if (state == GLFW_RELEASE)
        {
            const int from = g_InventoryDrag;
            g_InventoryDrag = -1;
            bool moved = false;
            if (from >= InventoryCapacity && slot >= 0)
            {
                moved = MoveEquippedToBag(g_World, (EquipmentSlot)(from - InventoryCapacity), slot);
            }
            else if (from >= 0 && from < InventoryCapacity)
            {
                if (equipment >= 0)
                {
                    moved = MoveBagEquipment(g_World, from, (EquipmentSlot)equipment);
                }
                else if (slot >= 0 && slot != from && player.inventory[from])
                {
                    std::swap(player.inventory[slot], player.inventory[from]);
                    g_World.dirty = true;
                    moved = true;
                }
            }
            if (moved)
            {
                if (from >= InventoryCapacity || equipment >= 0)
                {
                    EmitPlayerCue(GameAudio::Cue::Equip);
                }
                if (slot >= 0)
                {
                    g_InventorySlot = slot;
                }
                QueueWorldSave();
            }
            return;
        }
        if (state == GLFW_PRESS && slot >= 0)
        {
            g_InventorySlot = slot;
            g_InventoryDrag = player.inventory[slot] ? slot : -1;
            return;
        }
        if (state == GLFW_PRESS && equipment >= 0)
        {
            g_InventoryDrag = EquippedItem(player, (EquipmentSlot)equipment) ? InventoryCapacity + equipment : -1;
            return;
        }
    }
    if (button != GLFW_MOUSE_BUTTON_LEFT || state != GLFW_PRESS)
    {
        return;
    }
    if (g_Panel == 4 || g_Panel == InventoryPanel || InCombat())
    {
        for (auto i = g_Buttons.rbegin(); i != g_Buttons.rend(); ++i)
        {
            if (i->enabled && Hover(i->x, i->y, i->w, i->h))
            {
                Act(i->action);
                return;
            }
        }
        if (g_Panel == 4)
        {
            g_ProfileField = 0;
            return;
        }
        if (g_Panel == InventoryPanel)
        {
            return;
        }
        LevelCommand(g_LevelView->Hit(x, y));
        return;
    }
    for (auto i = g_Buttons.rbegin(); i != g_Buttons.rend(); ++i)
    {
        if (i->enabled && Hover(i->x, i->y, i->w, i->h))
        {
            int action = i->action;
            Act(action);
            return;
        }
    }
}

void Motion(int x, int y)
{
    g_MouseX = x;
    g_MouseY = y;
    if (g_Title)
    {
        HandleTitleAction(g_Title->Drag(g_Width, g_Height, x));
    }
}

void Wheel(int, int direction, int, int)
{
    if (g_Title || g_Panel == 4 || g_Panel == InventoryPanel)
    {
        return;
    }
    if (InCombat())
    {
        if (!g_LevelView->paused && CurrentLevel().phase == LevelOne::Fighting)
        {
            g_Scene->zoom = std::max(.8f, std::min(2.f, g_Scene->zoom + direction * .1f));
        }
        return;
    }
    if (g_Panel == 5)
    {
        Act(direction > 0 ? AffinityPrevious : AffinityNext);
    }
    else if (g_Panel == 1)
    {
        g_JournalOffset =
            std::max(0, std::min(std::max(0, (int)g_World.events.size() - 1), g_JournalOffset - direction * 2));
    }
    else if (!g_Dialog && !g_Panel)
    {
        if (VillageHallAt(g_World.player.p) >= 0)
        {
            g_Scene->AdjustHallZoom(direction);
        }
        else
        {
            g_Scene->zoom = std::max(.8f, std::min(2.f, g_Scene->zoom + direction * .1f));
        }
    }
}

void Entry(int state)
{
    if (state == GLFW_FALSE)
    {
        g_MouseX = g_MouseY = -1;
        std::fill(std::begin(g_Keys), std::end(g_Keys), false);
    }
}

void Visibility(int state)
{
    g_Focused = state == GLFW_TRUE;
    if (!g_Focused)
    {
        if (g_Title)
        {
            g_Title->Release();
        }
        g_InventoryDrag = -1;
        std::fill(std::begin(g_Keys), std::end(g_Keys), false);
        GameAudio::Context context;
        context.audible = false;
        g_Audio.Update(0, context);
        GameAudio::ClearEvents();
    }
}

void OnClose()
{
    g_Audio.Shutdown();
    GameAudio::ClearEvents();
    if (g_Monitor)
    {
        g_Monitor->Publish(g_World, true, true);
        g_Monitor.reset();
    }
    if (!g_Title && !g_SaveBlocked)
    {
        Persist();
    }
    g_LevelView.reset();
    g_Scene.reset();
    g_Title.reset();
    g_Renderer.reset();
}

void BeginGame(bool continueSave)
{
    const bool loaded = continueSave && Load(g_World, g_SaveBlocked);
    g_NextAffinityFeedbackId = g_World.affinity.nextId;
    if (!loaded)
    {
        WakeAtSeven(g_World);
        g_World.player.p = PlayerHouseEntrance();
        g_World.player.checkpoint = g_World.player.p;
    }
    Society::Initialize(g_World);
    g_Monitor.reset(new WorldMonitor());
    if (!Walkable(g_World.player.p))
    {
        g_World.player.p = VillageCenter(Society::NearestVillage(g_World.player.p));
        g_World.dirty = true;
    }
    if (!Walkable(g_World.player.checkpoint))
    {
        g_World.player.checkpoint = VillageCenter(Society::NearestVillage(g_World.player.checkpoint));
        g_World.dirty = true;
    }
    Story::PrepareMemories(g_World);
    if (!g_World.levelOne.seed)
    {
        LevelOne::Start(g_World.levelOne, NewLevelSeed(), false);
    }
    g_World.levelOne.active = false;
    g_LevelView.reset(new LevelOneView(*g_Scene, CurrentLevel()));
    if (!loaded)
    {
        g_World.Record(Awakened);
    }
    RefreshSecondaryAbility();
    if (g_SaveBlocked)
    {
        Notify(
            L"\uae30\uc874 \uc800\uc7a5\uc744 \uc77d\uc9c0 \ubabb\ud588\uc2b5\ub2c8\ub2e4. \uc6d0\ubcf8\uc740 \ubcf4\uc874\ub429\ub2c8\ub2e4."
        );
    }
    else
    {
        Notify(
            loaded
                ? L"\ub2f9\uc2e0\uc774 \ub0a8\uae34 \uc138\uacc4\ub85c \ub3cc\uc544\uc654\uc2b5\ub2c8\ub2e4."
                : std::wstring(Society::VillageName(0)) + L"\uc758 \uc9d1 \uc55e\uc5d0\uc11c \uc5ec\uc815\uc744 \uc2dc\uc791\ud569\ub2c8\ub2e4."
        );
    }
    RefreshTargets();
    g_LastTick = glfwGetTime();
    g_Title.reset();
}

int main(int argc, char** argv)
{
    glfwSetErrorCallback(
        [](int code, const char* description)
        {
            std::cerr << "[GLFW] error=" << code << " " << description << '\n';
        }
    );
    if (!glfwInit())
    {
        return 1;
    }

    struct WindowLifetime
    {
        ~WindowLifetime()
        {
            if (g_Window)
            {
                glfwDestroyWindow(g_Window);
            }
            g_Window = nullptr;
            glfwTerminate();
        }
    } lifetime;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);
    glfwWindowHint(GLFW_DOUBLEBUFFER, GLFW_TRUE);
    if (auto* monitor = glfwGetPrimaryMonitor())
    {
        if (const auto* mode = glfwGetVideoMode(monitor))
        {
            g_Width = std::max(800, std::min(g_Width, mode->width - 100));
            g_Height = std::max(600, std::min(g_Height, mode->height - 140));
        }
    }
    g_Window = glfwCreateWindow(g_Width, g_Height, "Age of Echoes", nullptr, nullptr);
    if (!g_Window)
    {
        return 1;
    }
    glfwSetWindowPos(g_Window, 60, 40);
    glfwMakeContextCurrent(g_Window);
    int swapInterval = 1;
    for (int i = 1; i < argc; ++i)
    {
        if (std::string(argv[i]) == "--no-vsync")
        {
            swapInterval = 0;
        }
    }
    glfwSwapInterval(swapInterval);
    std::cout << "[Window] backend=GLFW version=" << glfwGetVersionString() << " swapInterval=" << swapInterval
              << " samples=4\n";
    glfwGetFramebufferSize(g_Window, &g_Width, &g_Height);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK || !GLEW_VERSION_3_3)
    {
        std::cerr << "OpenGL 3.3 is required.\n";
        return 1;
    }
    glEnable(GL_MULTISAMPLE);
    g_Renderer.reset(new Renderer(g_Width, g_Height));
    if (!g_Renderer->IsInitialized())
    {
        g_Renderer.reset();
        return 1;
    }
    g_Scene.reset(new GameScene(*g_Renderer, g_World));
    g_Scene->width = g_Width;
    g_Scene->height = g_Height;
    g_Audio.Initialize();
    wchar_t executable[32768] = {};
    const DWORD length = GetModuleFileNameW(nullptr, executable, _countof(executable));
    std::wstring installed;
    if (length && length < _countof(executable))
    {
        const std::wstring path(executable, length);
        installed = path.substr(0, path.find_last_of(L"/\\") + 1);
    }
    const auto& artRoot = Art::Assets().Root();
    const auto titleSource = artRoot.empty() ? std::wstring{} : artRoot + L"\\Prototypes\\TitleScreen\\DawnVillage\\";
    g_Title.reset(new TitleScreen(*g_Renderer, installed + L"TitleScreen\\", titleSource));
    g_MouseX = g_MouseY = -1;
    glfwSetFramebufferSizeCallback(
        g_Window,
        [](GLFWwindow*, int width, int height)
        {
            if (width > 0 && height > 0)
            {
                Reshape(width, height);
            }
        }
    );
    glfwSetKeyCallback(
        g_Window,
        [](GLFWwindow* window, int key, int, int action, int mods)
        {
            if (g_Title)
            {
                const bool repeats = key == GLFW_KEY_BACKSPACE || key == GLFW_KEY_LEFT ||
                                     key == GLFW_KEY_RIGHT || key == GLFW_KEY_UP || key == GLFW_KEY_DOWN;
                if (g_Title->SettingsOpen() && (action == GLFW_PRESS || (action == GLFW_REPEAT && repeats)))
                {
                    HandleTitleAction(g_Title->Key(key, g_Audio.IsMuted() ? 0 : g_Audio.VolumePercent(),
                                                   (mods & GLFW_MOD_SHIFT) != 0));
                }
                return;
            }
            if (key == GLFW_KEY_F9)
            {
                if (action == GLFW_PRESS)
                {
                    SpecialKey(key, 0, 0);
                }
                return;
            }
            if (g_Panel == 4)
            {
                if (action == GLFW_RELEASE)
                {
                    return;
                }
                if (g_ProfileField && (mods & GLFW_MOD_CONTROL))
                {
                    if (key == GLFW_KEY_A)
                    {
                        g_ProfileSelected = true;
                        return;
                    }
                    if (key == GLFW_KEY_V)
                    {
                        const char* clipboard = glfwGetClipboardString(window);
                        wchar_t paste[512] = {};
                        int count = clipboard
                                        ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, clipboard, -1, paste, 512)
                                        : 0;
                        for (int i = 0; i < count - 1; ++i)
                        {
                            unsigned code = paste[i];
                            if (code >= 0xd800 && code <= 0xdbff && i + 1 < count - 1 && paste[i + 1] >= 0xdc00 &&
                                paste[i + 1] <= 0xdfff)
                            {
                                code = 0x10000 + ((code - 0xd800) << 10) + (paste[++i] - 0xdc00);
                            }
                            InputProfileCharacter(code);
                        }
                        return;
                    }
                }
                if (key == GLFW_KEY_ESCAPE)
                {
                    Act(AvatarCancel);
                    return;
                }
                if (key == GLFW_KEY_TAB)
                {
                    Act(g_ProfileField == 1 ? AvatarMotto : AvatarName);
                    return;
                }
                if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER)
                {
                    g_ProfileField = 0;
                    return;
                }
                if (key == GLFW_KEY_BACKSPACE && g_ProfileField)
                {
                    auto& text = g_ProfileField == 1 ? g_ProfileDraft.name : g_ProfileDraft.motto;
                    if (g_ProfileSelected)
                    {
                        text.clear();
                    }
                    else
                    {
                        EraseProfileCharacter(text);
                    }
                    g_ProfileSelected = false;
                }
                return;
            }
            if (action == GLFW_REPEAT)
            {
                return;
            }
            if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F25)
            {
                if (action == GLFW_PRESS)
                {
                    SpecialKey(key, 0, 0);
                }
                return;
            }
            int mapped = -1;
            if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z)
            {
                mapped = 'a' + key - GLFW_KEY_A;
            }
            else if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
            {
                mapped = '0' + key - GLFW_KEY_0;
            }
            else if (key >= GLFW_KEY_KP_1 && key <= GLFW_KEY_KP_4)
            {
                mapped = '1' + key - GLFW_KEY_KP_1;
            }
            else if (key == GLFW_KEY_LEFT || key == GLFW_KEY_RIGHT)
            {
                mapped = key == GLFW_KEY_LEFT ? InventoryLeft : InventoryRight;
            }
            else if (key == GLFW_KEY_ESCAPE)
            {
                mapped = 27;
            }
            else if (key == GLFW_KEY_TAB)
            {
                mapped = '\t';
            }
            else if (key == GLFW_KEY_LEFT_SHIFT || key == GLFW_KEY_RIGHT_SHIFT)
            {
                mapped = key == GLFW_KEY_LEFT_SHIFT ? SprintLeft : SprintRight;
            }
            else if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER)
            {
                mapped = '\r';
            }
            if (mapped < 0)
            {
                return;
            }
            if (action == GLFW_PRESS)
            {
                KeyDown((unsigned char)mapped, 0, 0);
            }
            else if (action == GLFW_RELEASE)
            {
                KeyUp((unsigned char)mapped, 0, 0);
            }
        }
    );
    glfwSetCharCallback(
        g_Window,
        [](GLFWwindow*, unsigned int code)
        {
            if (!g_Title)
            {
                InputProfileCharacter(code);
            }
        }
    );
    glfwSetCursorPosCallback(
        g_Window,
        [](GLFWwindow* window, double x, double y)
        {
            int width, height;
            glfwGetWindowSize(window, &width, &height);
            Motion((int)(x * g_Width / std::max(1, width)), (int)(y * g_Height / std::max(1, height)));
        }
    );
    glfwSetMouseButtonCallback(
        g_Window,
        [](GLFWwindow* window, int button, int action, int)
        {
            double x, y;
            int width, height;
            glfwGetCursorPos(window, &x, &y);
            glfwGetWindowSize(window, &width, &height);
            Mouse(button, action, (int)(x * g_Width / std::max(1, width)), (int)(y * g_Height / std::max(1, height)));
        }
    );
    glfwSetScrollCallback(
        g_Window,
        [](GLFWwindow*, double, double y)
        {
            if (y != 0)
            {
                Wheel(0, y > 0 ? 1 : -1, g_MouseX, g_MouseY);
            }
        }
    );
    glfwSetCursorEnterCallback(
        g_Window,
        [](GLFWwindow*, int entered)
        {
            Entry(entered);
        }
    );
    glfwSetWindowFocusCallback(
        g_Window,
        [](GLFWwindow* window, int focused)
        {
            Visibility(focused && !glfwGetWindowAttrib(window, GLFW_ICONIFIED));
        }
    );
    glfwSetWindowIconifyCallback(
        g_Window,
        [](GLFWwindow* window, int iconified)
        {
            Visibility(!iconified && glfwGetWindowAttrib(window, GLFW_FOCUSED));
        }
    );
    Visibility(glfwGetWindowAttrib(g_Window, GLFW_FOCUSED));
    std::cout << "Story battles: auto-fire | WASD move | Shift sprint | Esc/P pause\n"
              << "F6 toggle post-processing | F9 mute/unmute audio\n"
              << "WASD move | Shift sprint | E interact | M world map | F1 arena | 1-3 choose | Q innate | R adjacent\n"
              << "J journal | C abilities | wheel zoom | Esc close panel | window close saves\n";
    while (!glfwWindowShouldClose(g_Window))
    {
        int width, height;
        glfwGetFramebufferSize(g_Window, &width, &height);
        if (glfwGetWindowAttrib(g_Window, GLFW_ICONIFIED) || width == 0 || height == 0)
        {
            glfwWaitEventsTimeout(.1);
        }
        else
        {
            glfwPollEvents();
        }
        if (glfwWindowShouldClose(g_Window))
        {
            break;
        }
        Idle();
        if (width > 0 && height > 0 && !glfwGetWindowAttrib(g_Window, GLFW_ICONIFIED))
        {
            Display();
        }
    }
    // Renderer resources must be released while their GL context is still current.
    OnClose();
    return 0;
}
