#requires -RunAsAdministrator
[CmdletBinding()]
param(
    [string]$InstallDir = 'C:\Program Files\WiFiSleepSwitch',
    [string]$StateDir = 'C:\ProgramData\WiFiSleepSwitch',
    [string]$TaskRoot = '\WiFiSleepSwitch',
    [switch]$RemoveStateDir,
    [switch]$RemoveInstallDir
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Assert-Administrator {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = New-Object Security.Principal.WindowsPrincipal($identity)
    if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw 'Run this script from an elevated PowerShell session.'
    }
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

function Remove-WifiTask {
    param(
        [Parameter(Mandatory = $true)][string]$Root,
        [Parameter(Mandatory = $true)][string]$Name
    )
    $schtasks = Join-Path $env:WINDIR 'System32\schtasks.exe'
    & $schtasks /Delete /TN (Join-TaskName -Root $Root -Name $Name) /F
    if ($LASTEXITCODE -ne 0) {
        Write-Warning "Task $Name was not deleted. It may already be absent."
    }
}

function Remove-TaskFolderIfEmpty {
    param([Parameter(Mandatory = $true)][string]$Root)
    $folderName = $Root.Trim('\')
    $service = New-Object -ComObject Schedule.Service
    $service.Connect()
    $rootFolder = $service.GetFolder('\')
    try {
        $folder = $rootFolder.GetFolder($folderName)
        if ($folder.GetTasks(0).Count -eq 0 -and $folder.GetFolders(0).Count -eq 0) {
            $rootFolder.DeleteFolder($folderName, 0)
        }
    } catch {
    }
}

Assert-Administrator
$TaskRoot = Normalize-TaskRoot -Root $TaskRoot

Remove-WifiTask -Root $TaskRoot -Name 'SuspendOff'
Remove-WifiTask -Root $TaskRoot -Name 'ResumeRestore'
Remove-WifiTask -Root $TaskRoot -Name 'StartupLogonRepair'
Remove-TaskFolderIfEmpty -Root $TaskRoot

if ($RemoveStateDir -and (Test-Path -LiteralPath $StateDir)) {
    Remove-Item -LiteralPath $StateDir -Recurse -Force
    Write-Host "Removed state directory: $StateDir"
}

if ($RemoveInstallDir -and (Test-Path -LiteralPath $InstallDir)) {
    Remove-Item -LiteralPath $InstallDir -Recurse -Force
    Write-Host "Removed install directory: $InstallDir"
}

Write-Host "WiFiSleepSwitch scheduled tasks removed from $TaskRoot."
