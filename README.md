# WiFiSleepSwitch

WiFiSleepSwitch 是一个 Windows 专用的小工具，用于在系统进入睡眠/Modern Standby 前关闭 Native Wi-Fi 的软件无线电，并在恢复后重新开启。它通过 Windows WLAN API 的 `WlanSetInterface` + `wlan_intf_opcode_radio_state` 控制 Wi-Fi radio state，不会调用 `Disable-NetAdapter`，因此不会禁用网卡设备本身。

适用场景：

- 设备睡眠后 Wi-Fi 射频状态异常，需要在睡眠前主动关闭并在恢复后重开。
- 不希望通过禁用/启用网卡来处理 Wi-Fi 状态。
- 需要以 Windows Service 方式常驻，或在无法安装服务的设备上使用计划任务兜底。

## 工作方式

程序有三类运行模式：

| 模式 | 入口 | 用途 |
| --- | --- | --- |
| Windows Service | 直接运行 `WiFiSleepSwitch.exe`，由 SCM 启动 | 接收系统电源事件，在 `PBT_APMSUSPEND` 时关闭 Wi-Fi 软件无线电，在恢复事件后延迟重试开启 |
| CLI 探测/控制 | `WiFiSleepSwitch.exe --status` 等参数 | 查看、测试或手动切换 Wi-Fi 软件无线电状态 |
| 计划任务部署 | `scripts\Install-WiFiSleepSwitchScheduledTasks.ps1` | 通过系统事件日志、开机、登录、解锁事件触发 CLI 模拟服务逻辑 |

默认状态目录为：

```text
C:\ProgramData\WiFiSleepSwitch
```

该目录保存：

- `pending_enable.marker`：睡眠前写入的恢复标记。
- `service.log`：服务和模拟命令的运行日志。

当使用默认状态目录时，程序会拒绝 reparse point，并检查目录 ACL，避免普通用户可写；目录会被加固为 `SYSTEM` 和本机 `Administrators` 完全控制。

## 系统要求

- Windows 10/11 或支持 Native Wi-Fi API 的 Windows 版本。
- WLAN AutoConfig 服务（`WlanSvc`）。
- CMake `>= 3.20`。
- MSVC C++17 工具链。
- Ninja 或其他 CMake 支持的生成器。
- 安装服务或计划任务时需要管理员权限。

链接的 Windows 库：

- `Wlanapi`
- `Advapi32`
- `Ole32`

## 项目结构

```text
.
├── CMakeLists.txt
├── README.md
├── docs
│   └── ScheduledTaskDeployment.md
├── scripts
│   ├── Install-WiFiSleepSwitchScheduledTasks.ps1
│   └── Uninstall-WiFiSleepSwitchScheduledTasks.ps1
└── src
    ├── AppState.*
    ├── Cli.*
    ├── ResumeWorker.*
    ├── ServiceActions.cpp
    ├── ServiceRuntime.*
    ├── StateSecurity.*
    ├── WifiControl.cpp
    ├── WifiInternal.h
    ├── WifiQuery.cpp
    ├── WifiRadio.h
    └── main.cpp
```

## 构建

推荐从 Visual Studio Developer PowerShell 或已加载 MSVC 环境的终端执行：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

如果当前 PowerShell 没有加载 MSVC 环境，可以手动调用 `vcvars64.bat` 后再构建。路径请按本机 Visual Studio/Build Tools 安装位置调整：

```powershell
$vc = 'C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
$cmake = 'cmake'

cmd.exe /c "call `"$vc`" && `"$cmake`" -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && `"$cmake`" --build build"
```

构建产物：

```text
build\WiFiSleepSwitch.exe
```

## CLI 使用

查看帮助：

```cmd
build\WiFiSleepSwitch.exe --help
```

查看当前 WLAN 接口和每个 PHY 的软件/硬件无线电状态：

```cmd
build\WiFiSleepSwitch.exe --status
```

手动关闭或开启所有 WLAN PHY 的软件无线电：

```cmd
build\WiFiSleepSwitch.exe --off
build\WiFiSleepSwitch.exe --on
```

默认会在设置后验证目标状态。需要跳过验证时：

```cmd
build\WiFiSleepSwitch.exe --off --no-verify
build\WiFiSleepSwitch.exe --on --no-verify
```

执行一次安全循环测试：先记录当前软件无线电状态，切换一次，等待指定时间，再恢复到原状态。

```cmd
build\WiFiSleepSwitch.exe --cycle-test --delay-ms 1000
```

可选参数说明：

| 参数 | 说明 |
| --- | --- |
| `--delay-ms N` | 延迟毫秒数，最大 `3600000` |
| `--state-dir PATH` | 覆盖状态目录，主要用于测试或计划任务部署 |
| `--no-radio` | 只执行 marker/log 逻辑，不实际控制 Wi-Fi radio |
| `--no-verify` | 手动 `--off`/`--on` 时跳过状态验证 |

## 服务逻辑模拟

以下命令用于验证 marker 和日志行为，不实际改变 Wi-Fi 状态：

```cmd
build\WiFiSleepSwitch.exe --simulate-suspend --no-radio --state-dir .omo\service-sim-state
build\WiFiSleepSwitch.exe --simulate-resume --no-radio --delay-ms 10 --state-dir .omo\service-sim-state
```

需要在自定义状态目录上执行真实 radio 操作时，移除 `--no-radio`：

```cmd
build\WiFiSleepSwitch.exe --simulate-suspend --state-dir "C:\ProgramData\WiFiSleepSwitch"
build\WiFiSleepSwitch.exe --simulate-resume --delay-ms 5000 --state-dir "C:\ProgramData\WiFiSleepSwitch"
```

## 安装为 Windows Service

服务模式是首选部署方式，因为它直接接收 Windows 服务控制管理器发送的电源事件，包括 `PBT_APMSUSPEND` 和恢复事件。

以管理员权限打开终端，先复制程序：

```cmd
mkdir "C:\Program Files\WiFiSleepSwitch"
copy build\WiFiSleepSwitch.exe "C:\Program Files\WiFiSleepSwitch\WiFiSleepSwitch.exe"
```

创建并启动服务：

```cmd
sc.exe create WiFiSleepSwitch binPath= "\"C:\Program Files\WiFiSleepSwitch\WiFiSleepSwitch.exe\"" start= auto obj= LocalSystem DisplayName= "Wi-Fi Sleep Switch"
sc.exe config WiFiSleepSwitch depend= WlanSvc
sc.exe failure WiFiSleepSwitch reset= 86400 actions= restart/5000/restart/15000/restart/60000
sc.exe start WiFiSleepSwitch
```

检查服务状态：

```cmd
sc.exe query WiFiSleepSwitch
type "C:\ProgramData\WiFiSleepSwitch\service.log"
```

服务行为：

- 启动时创建并检查 `C:\ProgramData\WiFiSleepSwitch`。
- 检测到挂起事件时写入 `pending_enable.marker` 并关闭 Wi-Fi 软件无线电。
- 检测到恢复事件时延迟执行恢复，并多次重试开启 Wi-Fi 软件无线电。
- 服务启动时如果发现遗留 marker，会主动排队执行恢复逻辑。

## 计划任务部署

如果目标设备不适合安装 Windows Service，可以使用计划任务模式。它通过系统事件日志、开机、登录和解锁事件调用 CLI 模拟服务逻辑。

先将程序复制到默认位置：

```powershell
New-Item -ItemType Directory -Force -Path 'C:\Program Files\WiFiSleepSwitch'
Copy-Item .\build\WiFiSleepSwitch.exe 'C:\Program Files\WiFiSleepSwitch\WiFiSleepSwitch.exe' -Force
```

以管理员权限运行：

```powershell
Set-ExecutionPolicy -ExecutionPolicy RemoteSigned -Scope Process -Force
.\scripts\Install-WiFiSleepSwitchScheduledTasks.ps1
```

使用自定义路径：

```powershell
.\scripts\Install-WiFiSleepSwitchScheduledTasks.ps1 `
  -ExePath "C:\Tools\WiFiSleepSwitch\WiFiSleepSwitch.exe" `
  -StateDir "C:\ProgramData\WiFiSleepSwitch"
```

安装脚本会在 `\WiFiSleepSwitch\` 下创建：

| 任务 | 触发条件 | 行为 |
| --- | --- | --- |
| `SuspendOff` | `Microsoft-Windows-Kernel-Power` 事件 `42` 或 `506` | 执行 `--simulate-suspend`，写 marker 并关闭 Wi-Fi 软件无线电 |
| `ResumeRestore` | Kernel-Power 事件 `107`/`507` 或 Power-Troubleshooter 事件 `1` | 执行延迟恢复 |
| `StartupLogonRepair` | 开机、用户登录、会话解锁 | 执行恢复修复，用于 hibernate、shutdown 或遗漏恢复事件后的兜底 |

详细说明见 [docs/ScheduledTaskDeployment.md](docs/ScheduledTaskDeployment.md)。

## 验证部署

基础验证：

```powershell
$Exe = 'C:\Program Files\WiFiSleepSwitch\WiFiSleepSwitch.exe'

& $Exe --help
& $Exe --status
```

验证计划任务：

```powershell
schtasks.exe /Run /TN "\WiFiSleepSwitch\SuspendOff"
Start-Sleep -Seconds 5
& $Exe --status

schtasks.exe /Run /TN "\WiFiSleepSwitch\ResumeRestore"
Start-Sleep -Seconds 45
& $Exe --status
```

查看日志：

```powershell
Get-Content 'C:\ProgramData\WiFiSleepSwitch\service.log' -Tail 100
```

查看最近的电源事件：

```powershell
wevtutil.exe qe System /q:"*[System[Provider[@Name='Microsoft-Windows-Kernel-Power'] and (EventID=42 or EventID=107 or EventID=506 or EventID=507)]]" /c:30 /f:text
wevtutil.exe qe System /q:"*[System[Provider[@Name='Microsoft-Windows-Power-Troubleshooter'] and EventID=1]]" /c:20 /f:text
```

查看设备支持的睡眠状态：

```powershell
powercfg.exe /a
```

## 卸载

停止并删除 Windows Service：

```cmd
sc.exe stop WiFiSleepSwitch
sc.exe delete WiFiSleepSwitch
```

删除计划任务：

```powershell
.\scripts\Uninstall-WiFiSleepSwitchScheduledTasks.ps1
```

删除计划任务和状态目录：

```powershell
.\scripts\Uninstall-WiFiSleepSwitchScheduledTasks.ps1 -RemoveStateDir
```

删除计划任务、状态目录和安装目录：

```powershell
.\scripts\Uninstall-WiFiSleepSwitchScheduledTasks.ps1 -RemoveStateDir -RemoveInstallDir
```

手动删除安装目录：

```powershell
Remove-Item 'C:\Program Files\WiFiSleepSwitch' -Recurse -Force
```

## 故障排查

`--status` 显示 `No WLAN interface found.`

- 确认设备存在 WLAN 网卡。
- 确认 `WlanSvc` 正在运行：

```powershell
Get-Service WlanSvc
Start-Service WlanSvc
```

开启软件无线电后 Wi-Fi 仍不可用

- 查看 `--status` 输出中的 `hardware=off`。如果硬件无线电为 off，软件无线电无法单独恢复可用 Wi-Fi。
- 检查飞行模式、BIOS/固件开关、厂商热键或驱动策略。

服务启动失败或日志目录不可用

- 检查 `C:\ProgramData\WiFiSleepSwitch` 是否为 reparse point。
- 检查目录 ACL 是否被改成普通用户可写。
- 可删除该目录后重新启动服务，让程序重新创建并加固目录。

计划任务没有触发

- 先用 `schtasks.exe /Run` 手动运行任务，排除命令路径和权限问题。
- 用 `wevtutil.exe` 检查目标设备实际记录的睡眠/恢复事件 ID。
- 如果某个机型使用不同的 Modern Standby 事件，需要调整 `scripts\Install-WiFiSleepSwitchScheduledTasks.ps1` 中的事件订阅后重新部署。

## 注意事项

- 本项目只控制 Wi-Fi 软件无线电状态，不负责连接指定 SSID。
- `--off` 会影响所有枚举到的 WLAN PHY。
- 计划任务模式是 best-effort；如果需要更可靠的睡眠前通知，优先使用 Windows Service。
- 使用自定义 `--state-dir` 时，程序只创建目录并拒绝 reparse point；默认目录的完整 ACL 加固只适用于 `C:\ProgramData\WiFiSleepSwitch`。
