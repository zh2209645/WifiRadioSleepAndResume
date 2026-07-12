# WiFiSleepSwitch Scheduled Task Deployment

This document describes the scheduled-task deployment mode for target Windows 11 devices. The compiled executable is copied to the target machine manually before running the deployment script.

## Scope

The scheduled-task mode is intended for devices where installing the Windows Service is not desired. It registers tasks that call `WiFiSleepSwitch.exe` on sleep, Modern Standby, resume, boot, logon, and unlock events.

Important behavior:

- The suspend task calls `--simulate-suspend` without `--no-radio`, so it writes the pending marker and really turns the Native Wi-Fi software radio off.
- The resume and repair tasks call `--simulate-resume`, so they use the executable's delayed/retried restore path.
- The current executable is built with an always-enable-on-resume policy. Resume, boot, logon, and unlock repair tasks will try to enable Wi-Fi even if the marker is missing. This is intentional for recovery from hibernate, shutdown, and interrupted suspend paths.
- Scheduled tasks are event-log driven. They are best-effort for "before sleep" timing, especially on Modern Standby. The Windows Service remains the stronger option for a formal `PBT_APMSUSPEND` notification.

## Target Layout

Copy the compiled executable to:

```powershell
C:\Program Files\WiFiSleepSwitch\WiFiSleepSwitch.exe
```

The state and log directory is:

```powershell
C:\ProgramData\WiFiSleepSwitch
```

The deployment script hardens this directory to `SYSTEM` and local `Administrators`.

## Registered Tasks

The installer creates these tasks under `\WiFiSleepSwitch\`:

| Task | Trigger | Command |
| --- | --- | --- |
| `SuspendOff` | `Microsoft-Windows-Kernel-Power` event `42` or `506` | `WiFiSleepSwitch.exe --simulate-suspend --state-dir "C:\ProgramData\WiFiSleepSwitch"` |
| `ResumeRestore` | `Microsoft-Windows-Kernel-Power` event `107` or `507`, or `Microsoft-Windows-Power-Troubleshooter` event `1` | `WiFiSleepSwitch.exe --simulate-resume --delay-ms 5000 --state-dir "C:\ProgramData\WiFiSleepSwitch"` |
| `StartupLogonRepair` | boot, user logon, session unlock | `WiFiSleepSwitch.exe --simulate-resume --delay-ms 15000 --state-dir "C:\ProgramData\WiFiSleepSwitch"` |

The task settings explicitly allow battery execution:

- `DisallowStartIfOnBatteries=false`
- `StopIfGoingOnBatteries=false`
- `RunOnlyIfIdle=false`
- `RunOnlyIfNetworkAvailable=false`
- `StartWhenAvailable=true`
- restart on failure: 3 attempts at 1 minute intervals

## Deploy

Run in an elevated PowerShell session on the target device after copying the executable:

```powershell
Set-ExecutionPolicy -ExecutionPolicy RemoteSigned -Scope Process -Force
.\scripts\Install-WiFiSleepSwitchScheduledTasks.ps1
```

If the executable is copied to another path:

```powershell
.\scripts\Install-WiFiSleepSwitchScheduledTasks.ps1 `
  -ExePath "C:\Tools\WiFiSleepSwitch\WiFiSleepSwitch.exe" `
  -StateDir "C:\ProgramData\WiFiSleepSwitch"
```

The script is idempotent. Running it again overwrites the same task definitions.

## Manual Validation

Run these commands on the target device after deployment:

```powershell
$Exe = 'C:\Program Files\WiFiSleepSwitch\WiFiSleepSwitch.exe'

& $Exe --help
& $Exe --status
```

Trigger the tasks manually:

```powershell
schtasks.exe /Run /TN "\WiFiSleepSwitch\SuspendOff"
Start-Sleep -Seconds 5
& $Exe --status

schtasks.exe /Run /TN "\WiFiSleepSwitch\ResumeRestore"
Start-Sleep -Seconds 45
& $Exe --status
```

Validate battery execution:

1. Disconnect AC power.
2. Run the same manual `schtasks.exe /Run` commands.
3. Confirm the Wi-Fi software radio turns off and then restores.

Validate real sleep and Modern Standby:

```powershell
powercfg.exe /a
```

Then test the actual target-device states:

- Sleep or hibernate capable device: enter sleep or hibernate, resume, then run `& $Exe --status`.
- Modern Standby device: close the lid or press the power button, wait several minutes, resume, then run `& $Exe --status`.
- Shutdown or interrupted suspend recovery: run `schtasks.exe /Run /TN "\WiFiSleepSwitch\SuspendOff"`, confirm Wi-Fi is off, then restart or hibernate. After boot/logon/unlock, `StartupLogonRepair` should restore Wi-Fi.

Inspect recent power events:

```powershell
wevtutil.exe qe System /q:"*[System[Provider[@Name='Microsoft-Windows-Kernel-Power'] and (EventID=42 or EventID=107 or EventID=506 or EventID=507)]]" /c:30 /f:text
wevtutil.exe qe System /q:"*[System[Provider[@Name='Microsoft-Windows-Power-Troubleshooter'] and EventID=1]]" /c:20 /f:text
```

If a target model logs different Modern Standby event IDs, adjust the event subscriptions in `Install-WiFiSleepSwitchScheduledTasks.ps1` and redeploy.

## Uninstall

Remove only the scheduled tasks:

```powershell
.\scripts\Uninstall-WiFiSleepSwitchScheduledTasks.ps1
```

Remove tasks and state directory:

```powershell
.\scripts\Uninstall-WiFiSleepSwitchScheduledTasks.ps1 -RemoveStateDir
```

Remove tasks, state directory, and the manually copied program directory:

```powershell
.\scripts\Uninstall-WiFiSleepSwitchScheduledTasks.ps1 -RemoveStateDir -RemoveInstallDir
```

## References

- Microsoft `schtasks /Create` supports event-based `ONEVENT` triggers: https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/schtasks-create
- Task Scheduler XML settings include battery controls such as `DisallowStartIfOnBatteries` and `StopIfGoingOnBatteries`: https://learn.microsoft.com/en-us/windows/win32/taskschd/taskschedulerschema-settings-tasktype-element
- Windows Modern Standby sessions can be inspected with SleepStudy: https://learn.microsoft.com/en-us/windows-hardware/design/device-experiences/modern-standby-sleepstudy
