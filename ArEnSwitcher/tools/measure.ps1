# Launches the built app, reports its idle memory footprint, then closes it
# cleanly through WM_CLOSE (the same path as the tray "Exit" command).
[CmdletBinding()]
param(
    [string]$ExePath = ''
)

$ErrorActionPreference = 'Stop'

if (-not $ExePath) {
    $ExePath = Join-Path $PSScriptRoot '..\dist\ArEnSwitcher.exe'
}

Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class Win32Probe {
    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern IntPtr FindWindow(string className, string windowName);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
}
"@

$ExePath = (Resolve-Path $ExePath).Path
$process = Start-Process -FilePath $ExePath -PassThru
Start-Sleep -Seconds 3

$live = Get-Process -Id $process.Id -ErrorAction SilentlyContinue
if (-not $live) {
    throw 'The process exited immediately (is another instance already running?).'
}

[pscustomobject]@{
    Process          = $live.ProcessName
    PID              = $live.Id
    ExecutableMB     = [math]::Round((Get-Item $ExePath).Length / 1MB, 2)
    WorkingSetMB     = [math]::Round($live.WorkingSet64 / 1MB, 2)
    PeakWorkingSetMB = [math]::Round($live.PeakWorkingSet64 / 1MB, 2)
    PrivateMB        = [math]::Round($live.PrivateMemorySize64 / 1MB, 2)
    Handles          = $live.HandleCount
    Threads          = $live.Threads.Count
} | Format-List

$window = [Win32Probe]::FindWindow('ArEnSwitcher.HiddenWindow', [NullString]::Value)
if ($window -eq [IntPtr]::Zero) {
    throw 'Hidden window not found.'
}
[Win32Probe]::PostMessage($window, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
Start-Sleep -Seconds 2

$remaining = Get-Process -Id $process.Id -ErrorAction SilentlyContinue
if ($remaining) {
    Write-Host 'Process did not exit cleanly; forcing stop.'
    Stop-Process -Id $process.Id -Force
} else {
    Write-Host 'Process exited cleanly via WM_CLOSE.'
}

