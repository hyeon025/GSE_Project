#include "stdafx.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <iostream>
#include "WorldMonitor.h"
#include "MonitorSnapshot.h"

namespace
{
    unsigned long long Timestamp()
    {
        return (unsigned long long
        )std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
            .count();
    }

    void StartDashboard(const std::wstring& snapshot)
    {
        wchar_t executable[32768] = {};
        wchar_t system[MAX_PATH] = {};
        const auto executableLength = GetModuleFileNameW(nullptr, executable, _countof(executable));
        const auto systemLength = GetSystemDirectoryW(system, _countof(system));
        if (!executableLength || executableLength >= _countof(executable) ||
            !systemLength || systemLength >= _countof(system))
        {
            std::cerr << "[Monitor] Cannot locate dashboard launcher.\n";
            return;
        }

        const std::wstring executablePath(executable, executableLength);
        const auto directory = executablePath.substr(0, executablePath.find_last_of(L'\\') + 1);
        const auto launcher = directory + L"tools\\Start-Monitor.ps1";
        const auto powershell = std::wstring(system) + L"\\WindowsPowerShell\\v1.0\\powershell.exe";
        const auto attributes = GetFileAttributesW(launcher.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY))
        {
            std::cerr << "[Monitor] Dashboard launcher missing beside game executable.\n";
            return;
        }

        std::wstring command = L"\"" + powershell + L"\" -NoProfile -NonInteractive -File \"" +
            launcher + L"\" -Background -Automatic -OpenBrowser -Snapshot \"" + snapshot + L"\"";
        STARTUPINFOW startup = {};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process = {};
        if (!CreateProcessW(powershell.c_str(), &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                            nullptr, directory.c_str(), &startup, &process))
        {
            std::cerr << "[Monitor] Dashboard launch failed (Windows error " << GetLastError() << ").\n";
            return;
        }

        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        std::cout << "[Monitor] Starting dashboard at http://127.0.0.1:8765/\n"
                  << "[Monitor] Actual URL and startup details: %LOCALAPPDATA%\\GSE_Project\\Monitor\\startup.log\n";
    }
}

struct WorldMonitor::PendingSnapshot
{
    Game::World world;
    unsigned long long sequence, timestamp;
    bool paused, stopped;
    Monitoring::Interaction interaction;
};

WorldMonitor::WorldMonitor()
{
    wchar_t base[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, base)))
    {
        std::cerr << "[Monitor] LocalAppData unavailable; export disabled.\n";
        return;
    }
    std::wstring root = std::wstring(base) + L"\\GSE_Project";
    std::wstring directory = root + L"\\Monitor";
    if ((!CreateDirectoryW(root.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) ||
        (!CreateDirectoryW(directory.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS))
    {
        std::cerr << "[Monitor] Cannot create snapshot directory; export disabled.\n";
        return;
    }
    m_Path = directory + L"\\snapshot.json";
    m_Session = Timestamp() * 65536ULL + GetCurrentProcessId();
    try
    {
        m_Worker = std::thread(&WorldMonitor::WriteLoop, this);
        std::cout << "[Monitor] JSON snapshot export enabled (1 Hz, latest-only).\n";
    }
    catch (const std::exception& error)
    {
        m_Path.clear();
        std::cerr << "[Monitor] Worker unavailable: " << error.what() << '\n';
        return;
    }

    try
    {
        StartDashboard(m_Path);
    }
    catch (const std::exception& error)
    {
        std::cerr << "[Monitor] Dashboard launch failed: " << error.what() << '\n';
    }
}

WorldMonitor::~WorldMonitor()
{
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Stop = true;
    }
    m_Ready.notify_one();
    if (m_Worker.joinable())
    {
        m_Worker.join();
    }
}

void WorldMonitor::Publish(const Game::World& world, bool paused, bool stopped, Monitoring::Interaction interaction)
{
    auto now = std::chrono::steady_clock::now();
    if (m_Path.empty() || (!stopped && now < m_Next))
    {
        return;
    }
    m_Next = now + std::chrono::seconds(1);
    // Capture a stable copy here, then serialize it on the writer thread.
    auto snapshot =
        std::unique_ptr<PendingSnapshot>(new PendingSnapshot{world, ++m_Sequence, Timestamp(), paused, stopped, interaction});
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Pending = std::move(snapshot);
    }
    m_Ready.notify_one();
}

void WorldMonitor::WriteLoop()
{
    bool failed = false;
    for (;;)
    {
        std::unique_ptr<PendingSnapshot> pending;
        {
            std::unique_lock<std::mutex> lock(m_Mutex);
            m_Ready.wait(
                lock,
                [this]
                {
                    return m_Stop || m_Pending;
                }
            );
            if (!m_Pending && m_Stop)
            {
                return;
            }
            pending.swap(m_Pending);
        }
        const auto snapshot = Monitoring::Snapshot(
            pending->world,
            m_Session,
            pending->sequence,
            pending->timestamp,
            pending->paused,
            pending->stopped,
            pending->interaction
        );
        auto temporary = m_Path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
        std::ofstream out(temporary.c_str(), std::ios::binary | std::ios::trunc);
        out.write(snapshot.data(), (std::streamsize)snapshot.size());
        out.flush();
        bool ok = out.good();
        out.close();
        ok = ok && !out.fail();
        // A reader may briefly hold the old file on Windows. Retry only on this worker.
        for (int retry = 0; ok && retry < 4; ++retry)
        {
            if (MoveFileExW(temporary.c_str(), m_Path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            {
                break;
            }
            if (retry == 3)
            {
                ok = false;
            }
            else
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
            }
        }
        if (!ok)
        {
            DeleteFileW(temporary.c_str());
        }
        if (!ok && !failed)
        {
            std::cerr << "[Monitor] Snapshot write failed; retaining previous snapshot.\n";
        }
        else if (ok && failed)
        {
            std::cout << "[Monitor] Snapshot export recovered.\n";
        }
        failed = !ok;
    }
}
