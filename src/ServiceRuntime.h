#pragma once

#include <windows.h>

#include <string>

namespace wss {

void HandleSuspend(bool noRadio);
bool ResumeWifiUntilSuccess(bool noRadio, DWORD initialDelayMs, std::wstring& report);
int RunService();

}
