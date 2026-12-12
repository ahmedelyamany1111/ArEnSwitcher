# End-to-end verification of the shipped ArEnSwitcher.exe:
#   * global hotkey registration and a real synthetic Ctrl+Q
#   * clipboard-based copy/convert/paste and clipboard restoration
#   * pause/resume bypass
#   * startup registry toggle
#   * single-instance mutex
# A small Win32 harness window supplies a genuine focused edit control.
[CmdletBinding()]
param(
    [string]$ExePath = '',
    [string]$HarnessPath = ''
)

$ErrorActionPreference = 'Stop'

if ([System.Threading.Thread]::CurrentThread.ApartmentState -ne [System.Threading.ApartmentState]::STA) {
    $arguments = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-STA', '-File', $PSCommandPath)
    & powershell.exe @arguments
    exit $LASTEXITCODE
}

if (-not $ExePath) {
    $ExePath = Join-Path $PSScriptRoot '..\dist\ArEnSwitcher.exe'
}
if (-not $HarnessPath) {
    $HarnessPath = Join-Path $PSScriptRoot '..\build\test_harness.exe'
}

Add-Type -AssemblyName System.Windows.Forms

Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class Native {
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr FindWindow(string className, string windowName);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string className, string windowName);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr SendMessage(IntPtr hWnd, uint msg, IntPtr wParam, string lParam);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr SendMessage(IntPtr hWnd, uint msg, IntPtr wParam, StringBuilder lParam);

    [DllImport("user32.dll")]
    public static extern IntPtr SendMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern IntPtr GetForegroundWindow();

    [DllImport("user32.dll")]
    public static extern bool SetForegroundWindow(IntPtr hWnd);

    [DllImport("user32.dll")]
    public static extern void keybd_event(byte bVk, byte bScan, uint dwFlags, UIntPtr dwExtraInfo);

    [DllImport("user32.dll")]
    public static extern uint GetWindowThreadProcessId(IntPtr hWnd, IntPtr processId);

    [DllImport("user32.dll")]
    public static extern IntPtr GetKeyboardLayout(uint threadId);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool RegisterHotKey(IntPtr hWnd, int id, uint modifiers, uint virtualKey);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool UnregisterHotKey(IntPtr hWnd, int id);
}
"@

$script:passed = 0
$script:failed = 0

function Assert-That([string]$name, [bool]$condition, [string]$detail = '') {
    if ($condition) {
        $script:passed++
        Write-Host ("  PASS  {0}" -f $name)
    } else {
        $script:failed++
        Write-Host ("  FAIL  {0} {1}" -f $name, $detail)
    }
}

function Get-EditText([IntPtr]$edit) {
    $buffer = [System.Text.StringBuilder]::new(16384)
    [void][Native]::SendMessage($edit, 0x000D, [IntPtr]16384, $buffer)
    return $buffer.ToString()
}

function Get-ClipboardText() {
    for ($i = 0; $i -lt 20; $i++) {
        try { return [System.Windows.Forms.Clipboard]::GetText() }
        catch { Start-Sleep -Milliseconds 50 }
    }
    return $null
}

function Set-ClipboardText([string]$text) {
    for ($i = 0; $i -lt 20; $i++) {
        try { [System.Windows.Forms.Clipboard]::SetText($text); return }
        catch { Start-Sleep -Milliseconds 50 }
    }
    throw 'Could not set the clipboard.'
}

function Wait-EditText([IntPtr]$edit, [string]$expected, [int]$timeoutMs = 5000) {
    $deadline = [DateTime]::UtcNow.AddMilliseconds($timeoutMs)
    do {
        if ((Get-EditText $edit) -eq $expected) { return $true }
        Start-Sleep -Milliseconds 100
    } while ([DateTime]::UtcNow -lt $deadline)
    return $false
}

function Format-Codes([string]$text) {
    if ($null -eq $text) { return '(null)' }
    $parts = foreach ($character in $text.ToCharArray()) {
        'U+{0:X4}' -f [int]$character
    }
    return ($parts -join ' ')
}

function Select-All([IntPtr]$edit) {
    [void][Native]::SendMessage($edit, 0x00B1, [IntPtr]::Zero, [IntPtr](-1))
}

# Virtual-key based injection (layout independent), like a real key press.
function Send-CtrlQ {
    [Native]::keybd_event(0x11, 0, 0, [UIntPtr]::Zero)   # Ctrl down
    Start-Sleep -Milliseconds 40
    [Native]::keybd_event(0x51, 0, 0, [UIntPtr]::Zero)   # Q down
    Start-Sleep -Milliseconds 60
    [Native]::keybd_event(0x51, 0, 2, [UIntPtr]::Zero)   # Q up
    Start-Sleep -Milliseconds 40
    [Native]::keybd_event(0x11, 0, 2, [UIntPtr]::Zero)   # Ctrl up
}

$exePath = (Resolve-Path $ExePath).Path
$harnessPath = (Resolve-Path $HarnessPath).Path

# Strings are built from code points so the script never depends on encoding.
$arabicHello = -join (@(0x0627, 0x062B, 0x0645, 0x0645, 0x062E) | ForEach-Object { [char]$_ })

$app = $null
$harness = $null
$runKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$initialStartup = $null

try {
    Get-Process -Name 'ArEnSwitcher' -ErrorAction SilentlyContinue | Stop-Process -Force
    Get-Process -Name 'test_harness' -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 300

    $initialStartup = (Get-ItemProperty -Path $runKey -Name 'ArEnSwitcher' -ErrorAction SilentlyContinue).ArEnSwitcher

    Write-Host "Launching $exePath"
    $app = Start-Process -FilePath $exePath -PassThru
    Start-Sleep -Milliseconds 1500

    $appWindow = [Native]::FindWindow('ArEnSwitcher.HiddenWindow', [NullString]::Value)
    Assert-That 'application window exists' ($appWindow -ne [IntPtr]::Zero)
    if ($appWindow -eq [IntPtr]::Zero) { throw 'Application did not start.' }

    # A second registration of the same chord must fail while the app holds it.
    $probe = [Native]::RegisterHotKey([IntPtr]::Zero, 4321, 0x0002 -bor 0x4000, 0x51)
    if ($probe) { [void][Native]::UnregisterHotKey([IntPtr]::Zero, 4321) }
    Assert-That 'Ctrl+Q registered globally' (-not $probe)

    $harness = Start-Process -FilePath $harnessPath -PassThru
    Start-Sleep -Milliseconds 1000
    $harnessWindow = [Native]::FindWindow('ArEnSwitcher.TestHarness', [NullString]::Value)
    Assert-That 'harness window exists' ($harnessWindow -ne [IntPtr]::Zero)
    if ($harnessWindow -eq [IntPtr]::Zero) { throw 'Harness did not start.' }

    $edit = [Native]::FindWindowEx($harnessWindow, [IntPtr]::Zero, 'Edit', [NullString]::Value)
    Assert-That 'harness edit control exists' ($edit -ne [IntPtr]::Zero)

    for ($i = 0; $i -lt 10; $i++) {
        [void][Native]::SendMessage($harnessWindow, 0x8001, [IntPtr]::Zero, [IntPtr]::Zero)
        Start-Sleep -Milliseconds 150
        if ([Native]::GetForegroundWindow() -eq $harnessWindow) { break }
    }
    Assert-That 'harness owns the foreground' ([Native]::GetForegroundWindow() -eq $harnessWindow)
    if ([Native]::GetForegroundWindow() -ne $harnessWindow) {
        throw 'Refusing to inject input while the harness is not foreground.'
    }

    $script:harnessThread = [Native]::GetWindowThreadProcessId($harnessWindow, [IntPtr]::Zero)

    function Get-LayoutCode {
        return (([int64][Native]::GetKeyboardLayout($script:harnessThread)) -band 0xFFFF)
    }

    function Wait-LayoutCode([int64]$code, [int]$timeoutMs = 3000) {
        $deadline = [DateTime]::UtcNow.AddMilliseconds($timeoutMs)
        do {
            if ((Get-LayoutCode) -eq $code) { return $true }
            Start-Sleep -Milliseconds 100
        } while ([DateTime]::UtcNow -lt $deadline)
        return $false
    }

    # --- 1. Real Ctrl+Q through the registered global hotkey -----------------
    Write-Host 'Test 1: English -> Arabic via real Ctrl+Q'
    Set-ClipboardText 'ORIGINAL-CLIPBOARD'
    [void][Native]::SendMessage($edit, 0x000C, [IntPtr]::Zero, 'hello')
    Select-All $edit
    Send-CtrlQ

    $converted = Wait-EditText $edit $arabicHello 6000
    $actual = Get-EditText $edit
    Assert-That 'selected text converted to Arabic' $converted ("(got {0})" -f (Format-Codes $actual))

    $clipboardRestored = $false
    $deadline = [DateTime]::UtcNow.AddSeconds(4)
    do {
        if ((Get-ClipboardText) -eq 'ORIGINAL-CLIPBOARD') { $clipboardRestored = $true; break }
        Start-Sleep -Milliseconds 100
    } while ([DateTime]::UtcNow -lt $deadline)
    Assert-That 'original clipboard restored after paste' $clipboardRestored
    Assert-That 'input language switched to Arabic (101)' (Wait-LayoutCode 0x0401)

    # --- 2. Arabic -> English through the hotkey message ---------------------
    Write-Host 'Test 2: Arabic -> English'
    Set-ClipboardText 'SECOND-CLIPBOARD'
    [void][Native]::SendMessage($edit, 0x000C, [IntPtr]::Zero, $arabicHello)
    Select-All $edit
    [void][Native]::PostMessage($appWindow, 0x0312, [IntPtr]0xA17, [IntPtr]::Zero)

    $backToEnglish = Wait-EditText $edit 'hello' 6000
    Assert-That 'Arabic converted back to English' $backToEnglish ("(got {0})" -f (Format-Codes (Get-EditText $edit)))

    $clipboardRestored = $false
    $deadline = [DateTime]::UtcNow.AddSeconds(4)
    do {
        if ((Get-ClipboardText) -eq 'SECOND-CLIPBOARD') { $clipboardRestored = $true; break }
        Start-Sleep -Milliseconds 100
    } while ([DateTime]::UtcNow -lt $deadline)
    Assert-That 'clipboard restored again' $clipboardRestored
    Assert-That 'input language switched to English (US)' (Wait-LayoutCode 0x0409)

    # --- 3. Pause / resume ---------------------------------------------------
    Write-Host 'Test 3: pause and resume'
    [void][Native]::PostMessage($appWindow, 0x0111, [IntPtr]2, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 300

    Set-ClipboardText 'PAUSED-CLIPBOARD'
    [void][Native]::SendMessage($edit, 0x000C, [IntPtr]::Zero, 'hello')
    Select-All $edit
    [void][Native]::PostMessage($appWindow, 0x0312, [IntPtr]0xA17, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 1500
    Assert-That 'paused app does not convert' ((Get-EditText $edit) -eq 'hello')
    Assert-That 'paused app leaves clipboard alone' ((Get-ClipboardText) -eq 'PAUSED-CLIPBOARD')

    [void][Native]::PostMessage($appWindow, 0x0111, [IntPtr]2, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 300

    $probe = [Native]::RegisterHotKey([IntPtr]::Zero, 4321, 0x0002 -bor 0x4000, 0x51)
    if ($probe) { [void][Native]::UnregisterHotKey([IntPtr]::Zero, 4321) }
    Assert-That 'resume re-registers Ctrl+Q' (-not $probe)

    Set-ClipboardText 'RESUMED-CLIPBOARD'
    [void][Native]::SendMessage($edit, 0x000C, [IntPtr]::Zero, 'hello')
    Select-All $edit
    [void][Native]::PostMessage($appWindow, 0x0312, [IntPtr]0xA17, [IntPtr]::Zero)
    Assert-That 'conversion works after resume' (Wait-EditText $edit $arabicHello 6000)

    # --- 4. Startup toggle ---------------------------------------------------
    Write-Host 'Test 4: startup registry toggle'
    $expectedValue = '"{0}"' -f $exePath

    [void][Native]::PostMessage($appWindow, 0x0111, [IntPtr]4, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 400
    $afterEnable = (Get-ItemProperty -Path $runKey -Name 'ArEnSwitcher' -ErrorAction SilentlyContinue).ArEnSwitcher
    Assert-That 'startup entry added' ($afterEnable -eq $expectedValue) ("(got '{0}')" -f $afterEnable)

    [void][Native]::PostMessage($appWindow, 0x0111, [IntPtr]4, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 400
    $afterDisable = (Get-ItemProperty -Path $runKey -Name 'ArEnSwitcher' -ErrorAction SilentlyContinue).ArEnSwitcher
    Assert-That 'startup entry removed' ($null -eq $afterDisable) ("(got '{0}')" -f $afterDisable)

    # --- 5. Single instance --------------------------------------------------
    Write-Host 'Test 5: single instance'
    $second = Start-Process -FilePath $exePath -PassThru
    Start-Sleep -Milliseconds 1200
    $second.Refresh()
    Assert-That 'second launch exits immediately' ($second.HasExited)
    $instances = @(Get-Process -Name 'ArEnSwitcher' -ErrorAction SilentlyContinue)
    Assert-That 'exactly one instance is running' ($instances.Count -eq 1) ("(count {0})" -f $instances.Count)

    # --- 6. Clean shutdown ---------------------------------------------------
    Write-Host 'Test 6: clean exit'
    [void][Native]::PostMessage($appWindow, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 1000
    $app.Refresh()
    Assert-That 'exits via WM_CLOSE' ($app.HasExited)
}
finally {
    if ($app -and -not $app.HasExited) { Stop-Process -Id $app.Id -Force -ErrorAction SilentlyContinue }
    if ($harness -and -not $harness.HasExited) { Stop-Process -Id $harness.Id -Force -ErrorAction SilentlyContinue }

    $current = (Get-ItemProperty -Path $runKey -Name 'ArEnSwitcher' -ErrorAction SilentlyContinue).ArEnSwitcher
    if ($null -eq $initialStartup) {
        if ($null -ne $current) {
            Remove-ItemProperty -Path $runKey -Name 'ArEnSwitcher' -ErrorAction SilentlyContinue
        }
    } elseif ($current -ne $initialStartup) {
        Set-ItemProperty -Path $runKey -Name 'ArEnSwitcher' -Value $initialStartup
    }
}

Write-Host ''
Write-Host ("{0} passed, {1} failed" -f $script:passed, $script:failed)
if ($script:failed -gt 0) { exit 1 }

