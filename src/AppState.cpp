#include "AppState.h"

#include "StateSecurity.h"

#include <filesystem>

namespace wss {
namespace {

std::wstring g_stateDir = kDefaultStateDir;
std::wstring g_markerFile = std::wstring(kDefaultStateDir) + L"\\pending_enable.marker";
std::wstring g_logFile = std::wstring(kDefaultStateDir) + L"\\service.log";

std::wstring JoinPath(const std::wstring& dir, const wchar_t* fileName) {
    if (dir.empty()) {
        return fileName;
    }
    if (dir.back() == L'\\' || dir.back() == L'/') {
        return dir + fileName;
    }
    return dir + L"\\" + fileName;
}

bool WriteTextFile(const std::wstring& path, const std::wstring& payload) {
    if (!EnsureStateDir()) {
        return false;
    }

    HANDLE file = CreateFileW(
        path.c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    const std::string utf8 = WideToUtf8(payload);
    DWORD written = 0;
    const BOOL ok = WriteFile(
        file,
        utf8.data(),
        static_cast<DWORD>(utf8.size()),
        &written,
        nullptr);
    CloseHandle(file);
    return ok == TRUE && static_cast<size_t>(written) == utf8.size();
}

}

void SetStateDir(const std::wstring& dir) {
    if (dir.empty()) {
        return;
    }
    g_stateDir = dir;
    g_markerFile = JoinPath(g_stateDir, L"pending_enable.marker");
    g_logFile = JoinPath(g_stateDir, L"service.log");
}

const std::wstring& StateDir() {
    return g_stateDir;
}

const std::wstring& MarkerFile() {
    return g_markerFile;
}

const std::wstring& LogFile() {
    return g_logFile;
}

bool IsDefaultStateDir() {
    return _wcsicmp(g_stateDir.c_str(), kDefaultStateDir) == 0;
}

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }

    const int len = WideCharToMultiByte(
        CP_UTF8,
        0,
        text.data(),
        static_cast<int>(text.size()),
        nullptr,
        0,
        nullptr,
        nullptr);

    if (len <= 0) {
        return {};
    }

    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(
        CP_UTF8,
        0,
        text.data(),
        static_cast<int>(text.size()),
        out.data(),
        len,
        nullptr,
        nullptr);
    return out;
}

std::wstring NowString() {
    SYSTEMTIME st{};
    GetLocalTime(&st);

    wchar_t buf[64]{};
    swprintf_s(
        buf,
        L"%04u-%02u-%02u %02u:%02u:%02u",
        st.wYear,
        st.wMonth,
        st.wDay,
        st.wHour,
        st.wMinute,
        st.wSecond);
    return buf;
}

std::wstring WinError(DWORD code) {
    LPWSTR buffer = nullptr;
    const DWORD len = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER |
            FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,
        code,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPWSTR>(&buffer),
        0,
        nullptr);

    std::wstring msg;
    if (len > 0 && buffer != nullptr) {
        msg.assign(buffer, len);
        LocalFree(buffer);
    }

    wchar_t num[32]{};
    swprintf_s(num, L"0x%08X", code);
    return std::wstring(num) + L" " + msg;
}

bool EnsureStateDir() {
    if (IsDefaultStateDir()) {
        std::wstring report;
        const bool ok = EnsureTrustedDefaultStateDir(g_stateDir, report);
        if (!ok && !report.empty()) {
            Print(L"State directory security failure: " + report + L"\n");
        }
        return ok;
    }

    std::error_code ec;
    if (!std::filesystem::create_directories(g_stateDir, ec) &&
        !std::filesystem::exists(g_stateDir)) {
        return false;
    }
    return (GetFileAttributesW(g_stateDir.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) == 0;
}

void Log(const std::wstring& message) {
    if (!EnsureStateDir()) {
        return;
    }

    HANDLE file = CreateFileW(
        g_logFile.c_str(),
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

    if (file == INVALID_HANDLE_VALUE) {
        return;
    }

    const std::string line = WideToUtf8(NowString() + L"  " + message + L"\r\n");
    DWORD written = 0;
    WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    CloseHandle(file);
}

bool WriteMarker() {
    return WriteTextFile(g_markerFile, NowString() + L"\r\n");
}

bool DeleteMarker(std::wstring& report) {
    if (!EnsureStateDir()) {
        report += L"State directory is not trusted.\n";
        return false;
    }
    if (DeleteFileW(g_markerFile.c_str()) == TRUE) {
        return true;
    }
    const DWORD err = GetLastError();
    if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
        return true;
    }
    report += L"Delete marker failed: " + WinError(err) + L"\n";
    return false;
}

bool MarkerExists() {
    const DWORD attr = GetFileAttributesW(g_markerFile.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

void Print(const std::wstring& text) {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out == INVALID_HANDLE_VALUE || out == nullptr) {
        return;
    }

    DWORD mode = 0;
    DWORD written = 0;
    if (GetConsoleMode(out, &mode) == TRUE) {
        WriteConsoleW(out, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
        return;
    }

    const std::string utf8 = WideToUtf8(text);
    WriteFile(out, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
}

}
