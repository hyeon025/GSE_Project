#pragma once
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace Game
{
    struct World;
}

namespace Monitoring
{
    enum class Window { None, Dialogue, Inventory, Map, Appearance, Shop, Treasury, Other };

    struct Interaction
    {
        Window window = Window::None;
        int treasuryVillage = -1;
        float treasuryRaidRemainingSeconds = 0;
        float treasuryRaidDurationSeconds = 0;
        int treasuryFine = -1;
        int treasuryHeadmanId = 0;
    };
}

class WorldMonitor
{
public:
    WorldMonitor();
    ~WorldMonitor();
    WorldMonitor(const WorldMonitor&) = delete;
    WorldMonitor& operator=(const WorldMonitor&) = delete;
    void Publish(const Game::World& world, bool paused, bool stopped = false,
                 Monitoring::Interaction interaction = {});

private:
    struct PendingSnapshot;
    void WriteLoop();
    std::wstring m_Path;
    std::mutex m_Mutex;
    std::condition_variable m_Ready;
    std::thread m_Worker;
    std::unique_ptr<PendingSnapshot> m_Pending;
    bool m_Stop = false;
    unsigned long long m_Session = 0, m_Sequence = 0;
    std::chrono::steady_clock::time_point m_Next;
};
