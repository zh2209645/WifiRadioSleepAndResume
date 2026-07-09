#pragma once

#include <windows.h>

#include <string>

namespace wss {

inline constexpr wchar_t kServiceName[] = L"WiFiSleepSwitch";
inline constexpr wchar_t kDefaultStateDir[] = L"C:\\ProgramData\\WiFiSleepSwitch";
inline constexpr DWORD kInitialResumeDelayMs = 5000;
inline constexpr DWORD kRetryDelaysMs[] = {0, 5000, 10000, 20000, 30000};
inline constexpr bool kAlwaysEnableOnResume = true;

void SetStateDir(const std::wstring& dir);
const std::wstring& StateDir();
const std::wstring& MarkerFile();
const std::wstring& LogFile();
bool EnsureStateDir();
bool IsDefaultStateDir();

std::string WideToUtf8(const std::wstring& text);
std::wstring NowString();
std::wstring WinError(DWORD code);

void Log(const std::wstring& message);
bool WriteMarker();
bool DeleteMarker(std::wstring& report);
bool MarkerExists();
void Print(const std::wstring& text);

}
