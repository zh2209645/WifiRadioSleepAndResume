#include "WifiInternal.h"

#include "AppState.h"

#include <cstddef>
#include <objbase.h>

namespace wss {
namespace {

bool QueryRadioState(
    HANDLE wlan,
    const GUID& interfaceGuid,
    std::vector<WLAN_PHY_RADIO_STATE>& phys,
    std::wstring& report) {
    DWORD dataSize = 0;
    WLAN_OPCODE_VALUE_TYPE opcodeType{};
    WlanMemory data;

    const DWORD err = WlanQueryInterface(
        wlan,
        &interfaceGuid,
        wlan_intf_opcode_radio_state,
        nullptr,
        &dataSize,
        &data.ptr,
        &opcodeType);

    if (err != ERROR_SUCCESS) {
        report += L"WlanQueryInterface(radio_state) failed: " + WinError(err) + L"\n";
        return false;
    }
    if (data.ptr == nullptr || dataSize < offsetof(WLAN_RADIO_STATE, PhyRadioState)) {
        report += L"WlanQueryInterface returned an empty radio-state payload.\n";
        return false;
    }

    auto* radio = static_cast<PWLAN_RADIO_STATE>(data.ptr);
    const size_t requiredSize =
        offsetof(WLAN_RADIO_STATE, PhyRadioState) +
        static_cast<size_t>(radio->dwNumberOfPhys) * sizeof(WLAN_PHY_RADIO_STATE);
    if (dataSize < requiredSize) {
        report += L"WlanQueryInterface returned a truncated radio-state payload.\n";
        return false;
    }

    phys.clear();
    for (DWORD i = 0; i < radio->dwNumberOfPhys; ++i) {
        phys.push_back(radio->PhyRadioState[i]);
    }
    return true;
}

}

std::wstring RadioStateName(DOT11_RADIO_STATE state) {
    switch (state) {
        case dot11_radio_state_on:
            return L"on";
        case dot11_radio_state_off:
            return L"off";
        default:
            return L"unknown";
    }
}

std::wstring InterfaceStateName(WLAN_INTERFACE_STATE state) {
    switch (state) {
        case wlan_interface_state_not_ready:
            return L"not_ready";
        case wlan_interface_state_connected:
            return L"connected";
        case wlan_interface_state_ad_hoc_network_formed:
            return L"ad_hoc_network_formed";
        case wlan_interface_state_disconnecting:
            return L"disconnecting";
        case wlan_interface_state_disconnected:
            return L"disconnected";
        case wlan_interface_state_associating:
            return L"associating";
        case wlan_interface_state_discovering:
            return L"discovering";
        case wlan_interface_state_authenticating:
            return L"authenticating";
        default:
            return L"unknown";
    }
}

std::wstring GuidString(const GUID& guid) {
    wchar_t buf[64]{};
    if (StringFromGUID2(guid, buf, static_cast<int>(sizeof(buf) / sizeof(buf[0]))) == 0) {
        return L"{unknown}";
    }
    return buf;
}

bool GetSnapshots(std::vector<InterfaceSnapshot>& snapshots, std::wstring& report) {
    snapshots.clear();

    WlanClient client;
    if (!client.ok()) {
        report += L"WlanOpenHandle failed: " + WinError(client.error()) + L"\n";
        return false;
    }

    WlanMemory listMem;
    PWLAN_INTERFACE_INFO_LIST list = nullptr;
    const DWORD err = WlanEnumInterfaces(client.handle(), nullptr, &list);
    listMem.ptr = list;

    if (err != ERROR_SUCCESS) {
        report += L"WlanEnumInterfaces failed: " + WinError(err) + L"\n";
        return false;
    }
    if (list == nullptr || list->dwNumberOfItems == 0) {
        report += L"No WLAN interface found.\n";
        return true;
    }

    bool ok = true;
    for (DWORD i = 0; i < list->dwNumberOfItems; ++i) {
        const WLAN_INTERFACE_INFO& info = list->InterfaceInfo[i];
        InterfaceSnapshot item;
        item.guid = info.InterfaceGuid;
        item.description = info.strInterfaceDescription;
        item.state = info.isState;
        if (!QueryRadioState(client.handle(), item.guid, item.phys, report)) {
            ok = false;
        }
        snapshots.push_back(item);
    }
    return ok;
}

std::wstring FormatSnapshots(const std::vector<InterfaceSnapshot>& snapshots) {
    std::wstring out;
    if (snapshots.empty()) {
        return L"No WLAN interface found.\n";
    }

    for (const auto& item : snapshots) {
        out += L"Interface: " + item.description + L"\n";
        out += L"  GUID: " + GuidString(item.guid) + L"\n";
        out += L"  State: " + InterfaceStateName(item.state) + L"\n";
        if (item.phys.empty()) {
            out += L"  PHY: none reported\n";
        }
        for (const auto& phy : item.phys) {
            out += L"  PHY " + std::to_wstring(phy.dwPhyIndex);
            out += L": software=" + RadioStateName(phy.dot11SoftwareRadioState);
            out += L" hardware=" + RadioStateName(phy.dot11HardwareRadioState);
            out += L"\n";
        }
    }
    return out;
}

std::vector<RadioTarget> TargetsFromSnapshots(
    const std::vector<InterfaceSnapshot>& snapshots,
    DOT11_RADIO_STATE overrideState) {
    std::vector<RadioTarget> targets;
    for (const auto& item : snapshots) {
        for (const auto& phy : item.phys) {
            RadioTarget target;
            target.guid = item.guid;
            target.description = item.description;
            target.phyIndex = phy.dwPhyIndex;
            target.softwareState = overrideState == dot11_radio_state_unknown
                ? phy.dot11SoftwareRadioState
                : overrideState;
            targets.push_back(target);
        }
    }
    return targets;
}

}
