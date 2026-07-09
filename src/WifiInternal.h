#pragma once

#include "WifiRadio.h"

namespace wss {

struct WlanMemory {
    PVOID ptr = nullptr;
    ~WlanMemory() {
        if (ptr != nullptr) {
            WlanFreeMemory(ptr);
        }
    }
};

class WlanClient {
public:
    WlanClient() {
        error_ = WlanOpenHandle(2, nullptr, &negotiatedVersion_, &handle_);
    }

    ~WlanClient() {
        if (handle_ != nullptr) {
            WlanCloseHandle(handle_, nullptr);
        }
    }

    WlanClient(const WlanClient&) = delete;
    WlanClient& operator=(const WlanClient&) = delete;

    bool ok() const {
        return error_ == ERROR_SUCCESS;
    }

    DWORD error() const {
        return error_;
    }

    HANDLE handle() const {
        return handle_;
    }

private:
    HANDLE handle_ = nullptr;
    DWORD negotiatedVersion_ = 0;
    DWORD error_ = ERROR_SUCCESS;
};

bool VerifyTargets(const std::vector<RadioTarget>& targets, std::wstring& report);
bool SetTargets(HANDLE wlan, const std::vector<RadioTarget>& targets, std::wstring& report);

}
