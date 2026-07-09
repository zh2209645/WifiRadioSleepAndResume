# WiFiSleepSwitch

C++ Windows Service that turns the Native Wi-Fi software radio off before suspend and restores it after resume. It uses `WlanSetInterface` with `wlan_intf_opcode_radio_state`; it does not call `Disable-NetAdapter`.

## Build

From this repository root:

```powershell
$vc = 'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
$cmake = 'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
cmd.exe /c "call `"$vc`" && `"$cmake`" -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && `"$cmake`" --build build"
```

The executable is `build\WiFiSleepSwitch.exe`.

## Probe Before Installing

```cmd
build\WiFiSleepSwitch.exe --status
build\WiFiSleepSwitch.exe --cycle-test --delay-ms 1000
build\WiFiSleepSwitch.exe --off
build\WiFiSleepSwitch.exe --on
```

`--cycle-test` captures the current software-radio state, toggles once, then restores the captured state.

## Service Logic Simulation

These commands test marker/log behavior without touching the Wi-Fi radio:

```cmd
build\WiFiSleepSwitch.exe --simulate-suspend --no-radio --state-dir .omo\service-sim-state
build\WiFiSleepSwitch.exe --simulate-resume --no-radio --delay-ms 10 --state-dir .omo\service-sim-state
```

## Install As A Service

Run from an elevated shell after building:

```cmd
mkdir "C:\Program Files\WiFiSleepSwitch"
copy build\WiFiSleepSwitch.exe "C:\Program Files\WiFiSleepSwitch\WiFiSleepSwitch.exe"
sc.exe create WiFiSleepSwitch binPath= "\"C:\Program Files\WiFiSleepSwitch\WiFiSleepSwitch.exe\"" start= auto obj= LocalSystem DisplayName= "Wi-Fi Sleep Switch"
sc.exe config WiFiSleepSwitch depend= WlanSvc
sc.exe failure WiFiSleepSwitch reset= 86400 actions= restart/5000/restart/15000/restart/60000
sc.exe start WiFiSleepSwitch
```

Logs and the pending marker default to `C:\ProgramData\WiFiSleepSwitch`.
On service start the directory is rejected if it is a reparse point or grants broad write access to standard users, then hardened to SYSTEM and Administrators full control.
