#include "ResumeWorker.h"

#include "AppState.h"
#include "ServiceRuntime.h"
#include "ServiceShared.h"

#include <condition_variable>
#include <mutex>
#include <thread>

namespace wss {
namespace {

std::mutex g_resumeMutex;
std::condition_variable g_resumeCv;
std::thread g_resumeThread;
bool g_resumeStop = false;
bool g_resumePending = false;
unsigned long long g_resumeGeneration = 0;
std::wstring g_resumeReason;

void ResumeThreadMain() {
    for (;;) {
        unsigned long long generation = 0;
        std::wstring reason;
        {
            std::unique_lock<std::mutex> lock(g_resumeMutex);
            g_resumeCv.wait(lock, [] { return g_resumeStop || g_resumePending; });
            if (g_resumeStop) {
                return;
            }
            generation = g_resumeGeneration;
            reason = g_resumeReason;
            g_resumePending = false;
        }

        if (!WaitForStopOrTimeout(kInitialResumeDelayMs)) {
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(g_resumeMutex);
            if (g_resumeStop) {
                return;
            }
            if (generation != g_resumeGeneration) {
                Log(L"Resume worker superseded by newer resume event. Reason=" + reason);
                continue;
            }
        }

        std::wstring report;
        ResumeWifiUntilSuccess(false, 0, report);
        if (!report.empty()) {
            Log(L"Resume worker report: " + report);
        }
    }
}

}

void StartResumeThread() {
    std::lock_guard<std::mutex> lock(g_resumeMutex);
    if (!g_resumeThread.joinable()) {
        g_resumeStop = false;
        g_resumeThread = std::thread(ResumeThreadMain);
    }
}

void QueueResumeWorker(const std::wstring& reason) {
    StartResumeThread();
    {
        std::lock_guard<std::mutex> lock(g_resumeMutex);
        ++g_resumeGeneration;
        g_resumeReason = reason;
        g_resumePending = true;
    }
    Log(L"Power event: " + reason + L". Queue Wi-Fi software radio on.");
    g_resumeCv.notify_one();
}

void StopResumeThread() {
    {
        std::lock_guard<std::mutex> lock(g_resumeMutex);
        g_resumeStop = true;
        g_resumePending = false;
    }
    g_resumeCv.notify_all();
    if (g_stopEvent != nullptr) {
        SetEvent(g_stopEvent);
    }
    if (g_resumeThread.joinable()) {
        g_resumeThread.join();
    }
}

}
