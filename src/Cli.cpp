#include "Cli.h"

#include "AppState.h"
#include "ServiceRuntime.h"
#include "WifiRadio.h"

#include <cerrno>
#include <cwchar>
#include <string>
#include <vector>

namespace wss {
namespace {

std::vector<std::wstring> Args(int argc, wchar_t** argv) {
    std::vector<std::wstring> args;
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }
    return args;
}

bool Same(const std::wstring& value, const wchar_t* expected) {
    return _wcsicmp(value.c_str(), expected) == 0;
}

bool HasArg(const std::vector<std::wstring>& args, const wchar_t* name) {
    for (const auto& arg : args) {
        if (Same(arg, name)) {
            return true;
        }
    }
    return false;
}

bool TakesValue(const std::wstring& arg) {
    return Same(arg, L"--delay-ms") || Same(arg, L"--state-dir");
}

bool ValidateKnownArgs(const std::vector<std::wstring>& args, std::wstring& error) {
    for (size_t i = 0; i < args.size(); ++i) {
        const std::wstring& arg = args[i];
        if (TakesValue(arg)) {
            ++i;
            continue;
        }
        if (!arg.empty() && arg.rfind(L"--", 0) == 0 &&
            !Same(arg, L"--help") &&
            !Same(arg, L"--status") &&
            !Same(arg, L"--off") &&
            !Same(arg, L"--on") &&
            !Same(arg, L"--cycle-test") &&
            !Same(arg, L"--simulate-suspend") &&
            !Same(arg, L"--simulate-resume") &&
            !Same(arg, L"--no-verify") &&
            !Same(arg, L"--no-radio")) {
            error = L"Unknown argument: " + arg + L"\n";
            return false;
        }
    }
    return true;
}

bool ReadStringArg(
    const std::vector<std::wstring>& args,
    const wchar_t* name,
    std::wstring& value,
    std::wstring& error) {
    for (size_t i = 0; i < args.size(); ++i) {
        if (!Same(args[i], name)) {
            continue;
        }
        if (i + 1 >= args.size() || args[i + 1].rfind(L"--", 0) == 0) {
            error = std::wstring(name) + L" requires a value.\n";
            return false;
        }
        value = args[i + 1];
        return true;
    }
    value.clear();
    return true;
}

bool ReadDwordArg(
    const std::vector<std::wstring>& args,
    const wchar_t* name,
    DWORD fallback,
    DWORD maxValue,
    DWORD& value,
    std::wstring& error) {
    std::wstring raw;
    if (!ReadStringArg(args, name, raw, error)) {
        return false;
    }
    if (raw.empty()) {
        value = fallback;
        return true;
    }

    errno = 0;
    wchar_t* end = nullptr;
    const unsigned long long parsed = wcstoull(raw.c_str(), &end, 10);
    if (errno != 0 || end == raw.c_str() || *end != L'\0' || parsed > maxValue) {
        error = std::wstring(name) + L" must be an integer from 0 to ";
        error += std::to_wstring(maxValue) + L".\n";
        return false;
    }
    value = static_cast<DWORD>(parsed);
    return true;
}

int PrimaryCommandCount(const std::vector<std::wstring>& args) {
    int count = 0;
    const wchar_t* commands[] = {
        L"--status",
        L"--off",
        L"--on",
        L"--cycle-test",
        L"--simulate-suspend",
        L"--simulate-resume",
    };
    for (const wchar_t* command : commands) {
        if (HasArg(args, command)) {
            ++count;
        }
    }
    return count;
}

}

void PrintHelp() {
    Print(
        L"WiFiSleepSwitch\n"
        L"\n"
        L"Service mode:\n"
        L"  WiFiSleepSwitch.exe\n"
        L"\n"
        L"Probe commands:\n"
        L"  --status\n"
        L"  --off [--no-verify]\n"
        L"  --on [--no-verify]\n"
        L"  --cycle-test [--delay-ms N]\n"
        L"\n"
        L"Service-logic simulation:\n"
        L"  --simulate-suspend [--no-radio] [--state-dir PATH]\n"
        L"  --simulate-resume [--no-radio] [--delay-ms N] [--state-dir PATH]\n");
}

int RunCli(int argc, wchar_t** argv) {
    const std::vector<std::wstring> args = Args(argc, argv);
    std::wstring error;
    if (!ValidateKnownArgs(args, error)) {
        Print(error);
        return 2;
    }

    std::wstring stateDir;
    if (!ReadStringArg(args, L"--state-dir", stateDir, error)) {
        Print(error);
        return 2;
    }
    if (!stateDir.empty()) {
        SetStateDir(stateDir);
    }

    if (args.empty() || HasArg(args, L"--help")) {
        PrintHelp();
        return 0;
    }
    if (PrimaryCommandCount(args) != 1) {
        Print(L"Specify exactly one primary command.\n");
        return 2;
    }

    if (HasArg(args, L"--status")) {
        std::vector<InterfaceSnapshot> snapshots;
        std::wstring report;
        const bool ok = GetSnapshots(snapshots, report);
        Print(FormatSnapshots(snapshots));
        if (!report.empty()) {
            Print(report);
        }
        return ok ? 0 : 1;
    }

    if (HasArg(args, L"--off") || HasArg(args, L"--on")) {
        const bool enable = HasArg(args, L"--on");
        const bool verify = !HasArg(args, L"--no-verify");
        std::wstring report;
        const bool ok = SetAllWifiSoftwareRadio(enable, verify, report);
        Print(ok ? L"OK\n" : L"FAILED\n");
        if (!report.empty()) {
            Print(report);
        }
        return ok ? 0 : 1;
    }

    if (HasArg(args, L"--cycle-test")) {
        DWORD delayMs = 1000;
        if (!ReadDwordArg(args, L"--delay-ms", 1000, 3600000, delayMs, error)) {
            Print(error);
            return 2;
        }
        std::wstring report;
        const bool ok = RunCycleTest(delayMs, report);
        Print(ok ? L"OK\n" : L"FAILED\n");
        if (!report.empty()) {
            Print(report);
        }
        return ok ? 0 : 1;
    }

    if (HasArg(args, L"--simulate-suspend")) {
        HandleSuspend(HasArg(args, L"--no-radio"));
        Print(L"OK\nmarker=");
        Print(MarkerExists() ? L"present\n" : L"absent\n");
        Print(L"log=" + LogFile() + L"\n");
        return 0;
    }

    if (HasArg(args, L"--simulate-resume")) {
        DWORD delayMs = 10;
        if (!ReadDwordArg(args, L"--delay-ms", 10, 3600000, delayMs, error)) {
            Print(error);
            return 2;
        }
        std::wstring report;
        const bool ok = ResumeWifiUntilSuccess(HasArg(args, L"--no-radio"), delayMs, report);
        Print(ok ? L"OK\n" : L"FAILED\n");
        Print(MarkerExists() ? L"marker=present\n" : L"marker=absent\n");
        Print(L"log=" + LogFile() + L"\n");
        if (!report.empty()) {
            Print(report);
        }
        return ok ? 0 : 1;
    }

    PrintHelp();
    return 1;
}

}
