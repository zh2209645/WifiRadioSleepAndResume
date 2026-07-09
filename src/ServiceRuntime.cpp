#include "ServiceRuntime.h"

#include "AppState.h"
#include "ResumeWorker.h"
#include "ServiceShared.h"
#include "WifiRadio.h"

#include <chrono>
#include <thread>

namespace wss {
namespace {

SERVICE_STATUS_HANDLE g_statusHandle = nullptr;
SERVICE_STATUS g_status = {};

void ReportServiceStatus(
    DWORD currentState,
    DWORD win32ExitCode = NO_ERROR,
    DWORD waitHint = 0) {
    static DWORD checkpoint = 1;

    g_status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_status.dwCurrentState = currentState;
    g_status.dwWin32ExitCode = win32ExitCode;
    g_status.dwWaitHint = waitHint;

    if (currentState == SERVICE_RUNNING) {
        g_status.dwControlsAccepted =
            SERVICE_ACCEPT_STOP |
            SERVICE_ACCEPT_SHUTDOWN |
            SERVICE_ACCEPT_POWEREVENT;
    } else {
        g_status.dwControlsAccepted = 0;
    }

    if (currentState == SERVICE_RUNNING || currentState == SERVICE_STOPPED) {
        g_status.dwCheckPoint = 0;
    } else {
        g_status.dwCheckPoint = checkpoint++;
    }

    if (g_statusHandle != nullptr) {
        SetServiceStatus(g_statusHandle, &g_status);
    }
}

DWORD WINAPI ServiceControlHandlerEx(
    DWORD control,
    DWORD eventType,
    LPVOID eventData,
    LPVOID context) {
    UNREFERENCED_PARAMETER(eventData);
    UNREFERENCED_PARAMETER(context);

    switch (control) {
        case SERVICE_CONTROL_STOP:
        case SERVICE_CONTROL_SHUTDOWN:
            Log(control == SERVICE_CONTROL_STOP
                    ? L"Service stop requested."
                    : L"System shutdown requested.");
            ReportServiceStatus(SERVICE_STOP_PENDING, NO_ERROR, 3000);
            if (g_stopEvent != nullptr) {
                SetEvent(g_stopEvent);
            }
            return NO_ERROR;

        case SERVICE_CONTROL_POWEREVENT:
            switch (eventType) {
                case PBT_APMSUSPEND:
                    HandleSuspend(false);
                    return NO_ERROR;
                case PBT_APMRESUMEAUTOMATIC:
                    QueueResumeWorker(L"PBT_APMRESUMEAUTOMATIC");
                    return NO_ERROR;
                case PBT_APMRESUMESUSPEND:
                    QueueResumeWorker(L"PBT_APMRESUMESUSPEND");
                    return NO_ERROR;
                case PBT_APMRESUMECRITICAL:
                    QueueResumeWorker(L"PBT_APMRESUMECRITICAL");
                    return NO_ERROR;
                default:
                    return NO_ERROR;
            }

        case SERVICE_CONTROL_INTERROGATE:
            return NO_ERROR;

        default:
            return ERROR_CALL_NOT_IMPLEMENTED;
    }
}

void WINAPI ServiceMain(DWORD argc, LPWSTR* argv) {
    UNREFERENCED_PARAMETER(argc);
    UNREFERENCED_PARAMETER(argv);

    g_statusHandle = RegisterServiceCtrlHandlerExW(
        kServiceName,
        ServiceControlHandlerEx,
        nullptr);

    if (g_statusHandle == nullptr) {
        return;
    }

    ReportServiceStatus(SERVICE_START_PENDING, NO_ERROR, 3000);
    if (!EnsureStateDir()) {
        Log(L"State directory security validation failed.");
        ReportServiceStatus(SERVICE_STOPPED, ERROR_ACCESS_DENIED, 0);
        return;
    }

    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (g_stopEvent == nullptr) {
        const DWORD err = GetLastError();
        Log(L"CreateEvent failed: " + WinError(err));
        ReportServiceStatus(SERVICE_STOPPED, err, 0);
        return;
    }

    StartResumeThread();
    Log(L"Service started.");
    ReportServiceStatus(SERVICE_RUNNING, NO_ERROR, 0);

    if (MarkerExists()) {
        QueueResumeWorker(L"service start with pending marker");
    }

    WaitForSingleObject(g_stopEvent, INFINITE);
    StopResumeThread();
    Log(L"Service stopped.");

    if (g_stopEvent != nullptr) {
        CloseHandle(g_stopEvent);
        g_stopEvent = nullptr;
    }
    ReportServiceStatus(SERVICE_STOPPED, NO_ERROR, 0);
}

}

HANDLE g_stopEvent = nullptr;

bool WaitForStopOrTimeout(DWORD delayMs) {
    if (delayMs == 0) {
        return true;
    }
    if (g_stopEvent != nullptr) {
        return WaitForSingleObject(g_stopEvent, delayMs) == WAIT_TIMEOUT;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
    return true;
}

int RunService() {
    SERVICE_TABLE_ENTRYW table[] = {
        {const_cast<LPWSTR>(kServiceName), ServiceMain},
        {nullptr, nullptr},
    };

    if (!StartServiceCtrlDispatcherW(table)) {
        const DWORD err = GetLastError();
        if (err == ERROR_FAILED_SERVICE_CONTROLLER_CONNECT) {
            Print(L"Run with --help for CLI probe commands, or install as a Windows service.\n");
        } else {
            Print(L"StartServiceCtrlDispatcher failed: " + WinError(err) + L"\n");
        }
        return 1;
    }
    return 0;
}

}
