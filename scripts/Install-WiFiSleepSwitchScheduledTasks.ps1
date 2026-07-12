#requires -RunAsAdministrator
[CmdletBinding()]
param(
    [string]$InstallDir = 'C:\Program Files\WiFiSleepSwitch',
    [string]$ExePath = '',
    [string]$StateDir = 'C:\ProgramData\WiFiSleepSwitch',
    [string]$TaskRoot = '\WiFiSleepSwitch',
    [int]$ResumeDelayMs = 5000,
    [int]$StartupRepairDelayMs = 15000,
    [int]$BootTriggerDelaySeconds = 20,
    [int]$LogonTriggerDelaySeconds = 5,
    [switch]$SkipStatusProbe
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if ([string]::IsNullOrWhiteSpace($ExePath)) {
    $ExePath = Join-Path $InstallDir 'WiFiSleepSwitch.exe'
}

function Assert-Administrator {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = New-Object Security.Principal.WindowsPrincipal($identity)
    if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw 'Run this script from an elevated PowerShell session.'
    }
}

function Escape-Xml {
    param([Parameter(Mandatory = $true)][string]$Value)
    return [Security.SecurityElement]::Escape($Value)
}

function Normalize-TaskRoot {
    param([Parameter(Mandatory = $true)][string]$Root)
    $trimmed = $Root.Trim()
    if ([string]::IsNullOrWhiteSpace($trimmed) -or $trimmed -eq '\') {
        throw 'TaskRoot must name a non-root task folder, for example \WiFiSleepSwitch.'
    }
    $trimmed = '\' + $trimmed.Trim('\')
    return $trimmed
}

function Join-TaskName {
    param(
        [Parameter(Mandatory = $true)][string]$Root,
        [Parameter(Mandatory = $true)][string]$Name
    )
    return "$($Root.TrimEnd('\'))\$Name"
}

function Ensure-TaskFolder {
    param([Parameter(Mandatory = $true)][string]$Root)
    $folderName = $Root.Trim('\')
    $service = New-Object -ComObject Schedule.Service
    $service.Connect()
    $rootFolder = $service.GetFolder('\')
    try {
        $null = $rootFolder.GetFolder($folderName)
    } catch {
        $null = $rootFolder.CreateFolder($folderName)
    }
}

function Invoke-Schtasks {
    param([Parameter(Mandatory = $true)][string[]]$Arguments)
    $schtasks = Join-Path $env:WINDIR 'System32\schtasks.exe'
    & $schtasks @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "schtasks.exe failed with exit code ${LASTEXITCODE}: $($Arguments -join ' ')"
    }
}

function Protect-StateDirectory {
    param([Parameter(Mandatory = $true)][string]$Path)
    New-Item -ItemType Directory -Force -Path $Path | Out-Null
    & icacls.exe $Path /inheritance:r | Out-Null
    if ($LASTEXITCODE -ne 0) {
        throw "Failed to disable inheritance on $Path."
    }
    & icacls.exe $Path /grant:r 'SYSTEM:(OI)(CI)(F)' 'Administrators:(OI)(CI)(F)' | Out-Null
    if ($LASTEXITCODE -ne 0) {
        throw "Failed to grant protected ACL on $Path."
    }
}

function Ensure-WlanService {
    & sc.exe config WlanSvc start= auto | Out-Null
    try {
        Start-Service -Name WlanSvc -ErrorAction Stop
    } catch {
        $service = Get-Service -Name WlanSvc -ErrorAction Stop
        if ($service.Status -ne 'Running') {
            throw
        }
    }
}

function New-TaskXml {
    param(
        [Parameter(Mandatory = $true)][string]$Description,
        [Parameter(Mandatory = $true)][string]$TriggersXml,
        [Parameter(Mandatory = $true)][string]$Arguments
    )

    $commandXml = Escape-Xml $ExePath
    $argumentsXml = Escape-Xml $Arguments
    $descriptionXml = Escape-Xml $Description

    return @"
<Task version="1.4" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task">
  <RegistrationInfo>
    <Author>WiFiSleepSwitch</Author>
    <Description>$descriptionXml</Description>
  </RegistrationInfo>
  <Triggers>
$TriggersXml
  </Triggers>
  <Principals>
    <Principal id="Author">
      <UserId>S-1-5-18</UserId>
      <RunLevel>HighestAvailable</RunLevel>
    </Principal>
  </Principals>
  <Settings>
    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>
    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>
    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>
    <AllowHardTerminate>true</AllowHardTerminate>
    <StartWhenAvailable>true</StartWhenAvailable>
    <RunOnlyIfNetworkAvailable>false</RunOnlyIfNetworkAvailable>
    <RunOnlyIfIdle>false</RunOnlyIfIdle>
    <AllowStartOnDemand>true</AllowStartOnDemand>
    <Enabled>true</Enabled>
    <Hidden>false</Hidden>
    <WakeToRun>false</WakeToRun>
    <ExecutionTimeLimit>PT2M</ExecutionTimeLimit>
    <Priority>7</Priority>
    <RestartOnFailure>
      <Interval>PT1M</Interval>
      <Count>3</Count>
    </RestartOnFailure>
    <UseUnifiedSchedulingEngine>true</UseUnifiedSchedulingEngine>
  </Settings>
  <Actions Context="Author">
    <Exec>
      <Command>$commandXml</Command>
      <Arguments>$argumentsXml</Arguments>
    </Exec>
  </Actions>
</Task>
"@
}

function Register-WifiTask {
    param(
        [Parameter(Mandatory = $true)][string]$TaskName,
        [Parameter(Mandatory = $true)][string]$Description,
        [Parameter(Mandatory = $true)][string]$TriggersXml,
        [Parameter(Mandatory = $true)][string]$Arguments
    )

    $xml = New-TaskXml -Description $Description -TriggersXml $TriggersXml -Arguments $Arguments
    $tmp = Join-Path $env:TEMP "WiFiSleepSwitch-$TaskName.xml"
    Set-Content -LiteralPath $tmp -Value $xml -Encoding Unicode
    try {
        Invoke-Schtasks -Arguments @('/Create', '/TN', (Join-TaskName -Root $TaskRoot -Name $TaskName), '/XML', $tmp, '/F')
    } finally {
        Remove-Item -LiteralPath $tmp -Force -ErrorAction SilentlyContinue
    }
}

Assert-Administrator
$TaskRoot = Normalize-TaskRoot -Root $TaskRoot

if (-not (Test-Path -LiteralPath $ExePath -PathType Leaf)) {
    throw "Missing executable: $ExePath. Copy WiFiSleepSwitch.exe to the target path before deployment."
}

Protect-StateDirectory -Path $StateDir
Ensure-WlanService
Ensure-TaskFolder -Root $TaskRoot

if (-not $SkipStatusProbe) {
    & $ExePath --status
    if ($LASTEXITCODE -ne 0) {
        Write-Warning "The status probe returned exit code $LASTEXITCODE. Tasks will still be registered."
    }
}

$bootDelay = "PT${BootTriggerDelaySeconds}S"
$logonDelay = "PT${LogonTriggerDelaySeconds}S"
$suspendArgs = "--simulate-suspend --state-dir `"$StateDir`""
$resumeArgs = "--simulate-resume --delay-ms $ResumeDelayMs --state-dir `"$StateDir`""
$repairArgs = "--simulate-resume --delay-ms $StartupRepairDelayMs --state-dir `"$StateDir`""

$suspendTriggers = @'
    <EventTrigger>
      <Enabled>true</Enabled>
      <Subscription><![CDATA[
<QueryList>
  <Query Id="0" Path="System">
    <Select Path="System">*[System[Provider[@Name='Microsoft-Windows-Kernel-Power'] and (EventID=42 or EventID=506)]]</Select>
  </Query>
</QueryList>
      ]]></Subscription>
    </EventTrigger>
'@

$resumeTriggers = @'
    <EventTrigger>
      <Enabled>true</Enabled>
      <Delay>PT3S</Delay>
      <Subscription><![CDATA[
<QueryList>
  <Query Id="0" Path="System">
    <Select Path="System">*[System[(Provider[@Name='Microsoft-Windows-Kernel-Power'] and (EventID=107 or EventID=507)) or (Provider[@Name='Microsoft-Windows-Power-Troubleshooter'] and EventID=1)]]</Select>
  </Query>
</QueryList>
      ]]></Subscription>
    </EventTrigger>
'@

$repairTriggers = @"
    <BootTrigger>
      <Enabled>true</Enabled>
      <Delay>$bootDelay</Delay>
    </BootTrigger>
    <LogonTrigger>
      <Enabled>true</Enabled>
      <Delay>$logonDelay</Delay>
    </LogonTrigger>
    <SessionStateChangeTrigger>
      <Enabled>true</Enabled>
      <StateChange>SessionUnlock</StateChange>
    </SessionStateChangeTrigger>
"@

Register-WifiTask `
    -TaskName 'SuspendOff' `
    -Description 'Turn Native Wi-Fi software radio off when Windows enters sleep or Modern Standby.' `
    -TriggersXml $suspendTriggers `
    -Arguments $suspendArgs

Register-WifiTask `
    -TaskName 'ResumeRestore' `
    -Description 'Restore Native Wi-Fi software radio when Windows resumes from sleep or Modern Standby.' `
    -TriggersXml $resumeTriggers `
    -Arguments $resumeArgs

Register-WifiTask `
    -TaskName 'StartupLogonRepair' `
    -Description 'Repair Wi-Fi software radio state after boot, logon, unlock, hibernate, shutdown, or missed resume events.' `
    -TriggersXml $repairTriggers `
    -Arguments $repairArgs

Invoke-Schtasks -Arguments @('/Query', '/TN', (Join-TaskName -Root $TaskRoot -Name 'SuspendOff'))
Invoke-Schtasks -Arguments @('/Query', '/TN', (Join-TaskName -Root $TaskRoot -Name 'ResumeRestore'))
Invoke-Schtasks -Arguments @('/Query', '/TN', (Join-TaskName -Root $TaskRoot -Name 'StartupLogonRepair'))

Write-Host "WiFiSleepSwitch scheduled tasks installed under $TaskRoot."
Write-Host "Executable: $ExePath"
Write-Host "State directory: $StateDir"
