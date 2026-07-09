#include "WifiInternal.h"

#include "AppState.h"

#include <chrono>
#include <thread>

namespace wss {
namespace {

bool CaptureCurrentTargets(std::vector<RadioTarget>& targets, std::wstring& report) {
    std::vector<InterfaceSnapshot> snapshots;
    if (!GetSnapshots(snapshots, report)) {
        return false;
    }
    targets = TargetsFromSnapshots(snapshots);
    return true;
}

bool RestoreTargets(const std::vector<RadioTarget>& targets, std::wstring& report) {
    if (targets.empty()) {
        return true;
    }

    WlanClient client;
    if (!client.ok()) {
        report += L"WlanOpenHandle failed while restoring: " + WinError(client.error()) + L"\n";
        return false;
    }

    bool ok = SetTargets(client.handle(), targets, report);
    std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    ok = VerifyTargets(targets, report) && ok;
    return ok;
}

bool AnySoftwareRadioOn(const std::vector<RadioTarget>& targets) {
    for (const auto& target : targets) {
        if (target.softwareState == dot11_radio_state_on) {
            return true;
        }
    }
    return false;
}

}

bool SetTargets(
    HANDLE wlan,
    const std::vector<RadioTarget>& targets,
    std::wstring& report) {
    bool ok = true;

    for (const auto& target : targets) {
        WLAN_PHY_RADIO_STATE desired{};
        desired.dwPhyIndex = target.phyIndex;
        desired.dot11SoftwareRadioState = target.softwareState;
        desired.dot11HardwareRadioState = dot11_radio_state_unknown;

        const DWORD err = WlanSetInterface(
            wlan,
            &target.guid,
            wlan_intf_opcode_radio_state,
            sizeof(desired),
            &desired,
            nullptr);

        if (err != ERROR_SUCCESS) {
            ok = false;
            report += L"Interface='" + target.description;
            report += L"' PHY=" + std::to_wstring(target.phyIndex);
            report += L" WlanSetInterface failed: " + WinError(err) + L"\n";
        }
    }
    return ok;
}

bool VerifyTargets(const std::vector<RadioTarget>& targets, std::wstring& report) {
    std::vector<InterfaceSnapshot> snapshots;
    if (!GetSnapshots(snapshots, report)) {
        return false;
    }

    bool ok = true;
    for (const auto& target : targets) {
        bool found = false;
        for (const auto& item : snapshots) {
            if (!IsEqualGUID(item.guid, target.guid)) {
                continue;
            }
            for (const auto& phy : item.phys) {
                if (phy.dwPhyIndex != target.phyIndex) {
                    continue;
                }
                found = true;
                if (phy.dot11SoftwareRadioState != target.softwareState) {
                    ok = false;
                    report += L"Interface='" + target.description;
                    report += L"' PHY=" + std::to_wstring(target.phyIndex);
                    report += L" software radio is ";
                    report += RadioStateName(phy.dot11SoftwareRadioState);
                    report += L", expected ";
                    report += RadioStateName(target.softwareState) + L".\n";
                }
                if (target.softwareState == dot11_radio_state_on &&
                    phy.dot11HardwareRadioState == dot11_radio_state_off) {
                    report += L"Interface='" + target.description;
                    report += L"' PHY=" + std::to_wstring(target.phyIndex);
                    report += L" hardware radio is off; software radio cannot make Wi-Fi usable until hardware/driver allows it.\n";
                }
            }
        }
        if (!found) {
            ok = false;
            report += L"Interface='" + target.description;
            report += L"' PHY=" + std::to_wstring(target.phyIndex);
            report += L" disappeared while verifying radio state.\n";
        }
    }
    return ok;
}

bool SetAllWifiSoftwareRadio(bool enable, bool verify, std::wstring& report) {
    std::vector<InterfaceSnapshot> snapshots;
    if (!GetSnapshots(snapshots, report)) {
        return false;
    }
    if (snapshots.empty()) {
        return true;
    }

    const DOT11_RADIO_STATE state = enable ? dot11_radio_state_on : dot11_radio_state_off;
    const std::vector<RadioTarget> targets = TargetsFromSnapshots(snapshots, state);
    if (targets.empty()) {
        report += L"No WLAN PHY radio state found.\n";
        return true;
    }

    WlanClient client;
    if (!client.ok()) {
        report += L"WlanOpenHandle failed: " + WinError(client.error()) + L"\n";
        return false;
    }

    bool ok = SetTargets(client.handle(), targets, report);
    if (verify) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        ok = VerifyTargets(targets, report) && ok;
    }
    return ok;
}

bool RunCycleTest(DWORD delayMs, std::wstring& report) {
    std::vector<RadioTarget> initial;
    if (!CaptureCurrentTargets(initial, report)) {
        return false;
    }
    if (initial.empty()) {
        report += L"No WLAN PHY radio state found. Nothing to cycle.\n";
        return true;
    }

    const DOT11_RADIO_STATE testState =
        AnySoftwareRadioOn(initial) ? dot11_radio_state_off : dot11_radio_state_on;
    std::vector<RadioTarget> toggled = initial;
    for (auto& target : toggled) {
        target.softwareState = testState;
    }

    WlanClient client;
    if (!client.ok()) {
        report += L"WlanOpenHandle failed: " + WinError(client.error()) + L"\n";
        return false;
    }

    report += L"Testing transition to software radio ";
    report += RadioStateName(testState) + L".\n";
    bool ok = SetTargets(client.handle(), toggled, report);
    std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    ok = VerifyTargets(toggled, report) && ok;

    if (delayMs > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
    }

    std::wstring restoreReport;
    const bool restored = RestoreTargets(initial, restoreReport);
    report += L"Restore result: ";
    report += restored ? L"OK\n" : L"FAILED\n";
    report += restoreReport;
    return ok && restored;
}

}
