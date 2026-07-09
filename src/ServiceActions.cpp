#include "ServiceRuntime.h"

#include "AppState.h"
#include "ServiceShared.h"
#include "WifiRadio.h"

namespace wss {

void HandleSuspend(bool noRadio) {
    Log(L"Power event: PBT_APMSUSPEND. Preparing Wi-Fi software radio off.");
    if (!WriteMarker()) {
        Log(L"Failed to write pending marker.");
    }

    if (noRadio) {
        Log(L"No-radio mode: skipped Wi-Fi software radio off request.");
        return;
    }

    std::wstring report;
    const bool ok = SetAllWifiSoftwareRadio(false, false, report);
    Log(ok ? L"Wi-Fi software radio off request sent successfully."
           : L"Wi-Fi software radio off request failed. " + report);
}

bool ResumeWifiUntilSuccess(bool noRadio, DWORD initialDelayMs, std::wstring& report) {
    if (!WaitForStopOrTimeout(initialDelayMs)) {
        report += L"Stop requested before resume worker ran.\n";
        return false;
    }

    if (!kAlwaysEnableOnResume && !MarkerExists()) {
        report += L"No pending marker. Resume skipped.\n";
        Log(L"No pending marker. Skip Wi-Fi enable.");
        return true;
    }

    if (noRadio) {
        const bool deleted = DeleteMarker(report);
        report += L"No-radio mode: simulated Wi-Fi software radio on and deleted marker.\n";
        Log(L"No-radio mode: simulated Wi-Fi software radio on and deleted marker.");
        return deleted;
    }

    constexpr int attemptCount =
        static_cast<int>(sizeof(kRetryDelaysMs) / sizeof(kRetryDelaysMs[0]));

    for (int attempt = 1; attempt <= attemptCount; ++attempt) {
        const DWORD delay = kRetryDelaysMs[attempt - 1];
        if (!WaitForStopOrTimeout(delay)) {
            report += L"Stop requested during resume retry delay.\n";
            return false;
        }

        std::wstring attemptReport;
        const bool ok = SetAllWifiSoftwareRadio(true, true, attemptReport);
        if (ok) {
            DeleteMarker(attemptReport);
            report += L"Wi-Fi software radio on verified. Attempt=";
            report += std::to_wstring(attempt) + L"\n" + attemptReport;
            Log(L"Wi-Fi software radio on verified. Attempt=" + std::to_wstring(attempt));
            return true;
        }

        report += L"Attempt " + std::to_wstring(attempt) + L" failed.\n";
        report += attemptReport;
        Log(L"Wi-Fi software radio on failed. Attempt=" +
            std::to_wstring(attempt) + L". " + attemptReport);
    }

    Log(L"Wi-Fi software radio on failed after all retries.");
    return false;
}

}
