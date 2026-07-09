#pragma once

#include <windows.h>
#include <wlanapi.h>
#include <windot11.h>

#include <string>
#include <vector>

namespace wss {

struct InterfaceSnapshot {
    GUID guid{};
    std::wstring description;
    WLAN_INTERFACE_STATE state{};
    std::vector<WLAN_PHY_RADIO_STATE> phys;
};

struct RadioTarget {
    GUID guid{};
    std::wstring description;
    DWORD phyIndex = 0;
    DOT11_RADIO_STATE softwareState = dot11_radio_state_unknown;
};

std::wstring RadioStateName(DOT11_RADIO_STATE state);
std::wstring InterfaceStateName(WLAN_INTERFACE_STATE state);
std::wstring GuidString(const GUID& guid);
bool GetSnapshots(std::vector<InterfaceSnapshot>& snapshots, std::wstring& report);
std::wstring FormatSnapshots(const std::vector<InterfaceSnapshot>& snapshots);
std::vector<RadioTarget> TargetsFromSnapshots(
    const std::vector<InterfaceSnapshot>& snapshots,
    DOT11_RADIO_STATE overrideState = dot11_radio_state_unknown);

bool SetAllWifiSoftwareRadio(bool enable, bool verify, std::wstring& report);
bool RunCycleTest(DWORD delayMs, std::wstring& report);

}
