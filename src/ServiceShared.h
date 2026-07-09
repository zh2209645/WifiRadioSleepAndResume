#pragma once

#include <windows.h>

namespace wss {

extern HANDLE g_stopEvent;
bool WaitForStopOrTimeout(DWORD delayMs);

}
