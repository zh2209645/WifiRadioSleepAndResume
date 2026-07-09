#pragma once

#include <string>

namespace wss {

void StartResumeThread();
void QueueResumeWorker(const std::wstring& reason);
void StopResumeThread();

}
