// ArEnSwitcher - converts mistyped English <-> Arabic (101) text with Ctrl+Q.
//
// A single, statically linked Win32 executable. It lives in the notification
// area, registers a global hotkey, and rewrites the current selection through
// the clipboard. No console window, no runtime dependencies.
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00

#include <windows.h>
#include <shellapi.h>

#include <string>
#include <vector>

#include "mapping.h"

#ifndef WM_INPUTLANGCHANGEREQUEST
#define WM_INPUTLANGCHANGEREQUEST 0x0050
#endif

namespace {

constexpr wchar_t kWindowClass[] = L"ArEnSwitcher.HiddenWindow";
constexpr wchar_t kAppName[] = L"ArEn Switcher";
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"ArEnSwitcher";
constexpr wchar_t kSettingsKey[] = L"Software\\ArEnSwitcher";
constexpr wchar_t kMutexName[] = L"ArEnSwitcher.SingleInstance.v1";

constexpr UINT kTrayCallback = WM_APP + 1;
constexpr UINT kHotkeyId = 0xA17;
constexpr UINT kTrayIconId = 1;

constexpr int kIconActive = 101;
constexpr int kIconPaused = 102;

constexpr UINT kMenuConvert = 1;
constexpr UINT kMenuPause = 2;
constexpr UINT kMenuSwitchLayout = 3;
constexpr UINT kMenuStartup = 4;
constexpr UINT kMenuExit = 5;

// Keep clipboard snapshots bounded so a huge (e.g. bitmap) clipboard cannot
// blow up the memory footprint.
constexpr size_t kMaxClipboardSnapshotBytes = 32u * 1024u * 1024u;

HINSTANCE g_instance = nullptr;
HWND g_window = nullptr;
HICON g_iconActive = nullptr;
HICON g_iconPaused = nullptr;
HANDLE g_singleInstanceMutex = nullptr;
HANDLE g_workerThread = nullptr;
volatile LONG g_busy = 0;
UINT g_taskbarCreatedMessage = 0;

bool g_paused = false;
bool g_hotkeyRegistered = false;
bool g_switchLayout = true;
bool g_shuttingDown = false;

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

std::wstring GetExecutablePath() {
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        DWORD length = GetModuleFileNameW(nullptr, buffer.data(),
                                          static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            return std::wstring();
        }
        if (length < buffer.size()) {
            return std::wstring(buffer.data(), length);
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::wstring BuildTooltip() {
    if (g_paused || !g_hotkeyRegistered) {
        return std::wstring(kAppName) + L" - Paused";
    }
    return std::wstring(kAppName) + L" - Active (Ctrl+Q)";
}

// ---------------------------------------------------------------------------
// Settings (HKCU\Software\ArEnSwitcher) and startup registration
// ---------------------------------------------------------------------------

bool ReadSwitchLayoutSetting() {
    DWORD value = 1;
    DWORD size = sizeof(value);
    DWORD type = 0;
    LONG result = RegGetValueW(HKEY_CURRENT_USER, kSettingsKey, L"SwitchLayout",
                               RRF_RT_REG_DWORD, &type, &value, &size);
    if (result != ERROR_SUCCESS) {
        return true;  // sensible default: follow the converted text
    }
    return value != 0;
}

void WriteSwitchLayoutSetting(bool enabled) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return;
    }
    DWORD value = enabled ? 1u : 0u;
    RegSetValueExW(key, L"SwitchLayout", 0, REG_DWORD,
                   reinterpret_cast<const BYTE*>(&value), sizeof(value));
    RegCloseKey(key);
}

bool IsStartupEnabled() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &key) !=
        ERROR_SUCCESS) {
        return false;
    }
    wchar_t buffer[1024] = {};
    DWORD size = sizeof(buffer);
    DWORD type = 0;
    LONG result = RegQueryValueExW(key, kRunValue, nullptr, &type,
                                   reinterpret_cast<LPBYTE>(buffer), &size);
    RegCloseKey(key);
    return result == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ);
}

bool SetStartupEnabled(bool enabled) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }

    LONG result;
    if (enabled) {
        std::wstring command = L"\"" + GetExecutablePath() + L"\"";
        result = RegSetValueExW(
            key, kRunValue, 0, REG_SZ,
            reinterpret_cast<const BYTE*>(command.c_str()),
            static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    } else {
        result = RegDeleteValueW(key, kRunValue);
        if (result == ERROR_FILE_NOT_FOUND) {
            result = ERROR_SUCCESS;
        }
    }
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

// ---------------------------------------------------------------------------
// Clipboard snapshot / restore
// ---------------------------------------------------------------------------

struct SavedFormat {
    UINT format = 0;
    std::vector<BYTE> bytes;
};

struct ClipboardSnapshot {
    std::vector<SavedFormat> formats;
};

bool OpenClipboardWithRetry(int attempts = 12) {
    for (int i = 0; i < attempts; ++i) {
        if (OpenClipboard(g_window)) {
            return true;
        }
        Sleep(15);
    }
    return false;
}

bool IsUnsupportedClipboardFormat(UINT format) {
    switch (format) {
        case CF_BITMAP:
        case CF_METAFILEPICT:
        case CF_PALETTE:
        case CF_ENHMETAFILE:
        case CF_OWNERDISPLAY:
        case CF_DSPBITMAP:
        case CF_DSPMETAFILEPICT:
        case CF_DSPENHMETAFILE:
        case CF_LOCALE:
            return true;  // handle-based or owned data: unsafe to byte-copy
        default:
            break;
    }
    if (format >= CF_PRIVATEFIRST && format <= CF_PRIVATELAST) {
        return true;
    }
    if (format >= CF_GDIOBJFIRST && format <= CF_GDIOBJLAST) {
        return true;
    }
    return false;
}

bool CaptureClipboard(ClipboardSnapshot* snapshot) {
    snapshot->formats.clear();
    if (!OpenClipboardWithRetry()) {
        return false;
    }

    size_t total = 0;
    for (UINT format = EnumClipboardFormats(0); format != 0;
         format = EnumClipboardFormats(format)) {
        if (IsUnsupportedClipboardFormat(format)) {
            continue;
        }

        HANDLE handle = GetClipboardData(format);
        if (handle == nullptr) {
            continue;
        }
        SIZE_T size = GlobalSize(handle);
        if (size == 0 || total + size > kMaxClipboardSnapshotBytes) {
            continue;
        }
        void* data = GlobalLock(handle);
        if (data == nullptr) {
            continue;
        }

        SavedFormat saved;
        saved.format = format;
        saved.bytes.resize(size);
        memcpy(saved.bytes.data(), data, size);
        GlobalUnlock(handle);

        total += size;
        snapshot->formats.push_back(std::move(saved));
    }

    CloseClipboard();
    return true;
}

bool RestoreClipboard(const ClipboardSnapshot& snapshot) {
    if (!OpenClipboardWithRetry()) {
        return false;
    }

    EmptyClipboard();
    for (const SavedFormat& saved : snapshot.formats) {
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, saved.bytes.size());
        if (memory == nullptr) {
            continue;
        }
        void* target = GlobalLock(memory);
        if (target == nullptr) {
            GlobalFree(memory);
            continue;
        }
        memcpy(target, saved.bytes.data(), saved.bytes.size());
        GlobalUnlock(memory);
        if (SetClipboardData(saved.format, memory) == nullptr) {
            GlobalFree(memory);
        }
    }

    CloseClipboard();
    return true;
}

bool SetClipboardText(const std::wstring& text) {
    if (!OpenClipboardWithRetry()) {
        return false;
    }

    EmptyClipboard();
    bool ok = true;
    if (!text.empty()) {
        const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (memory == nullptr) {
            ok = false;
        } else {
            void* target = GlobalLock(memory);
            if (target == nullptr) {
                GlobalFree(memory);
                ok = false;
            } else {
                memcpy(target, text.c_str(), bytes);
                GlobalUnlock(memory);
                if (SetClipboardData(CF_UNICODETEXT, memory) == nullptr) {
                    GlobalFree(memory);
                    ok = false;
                }
            }
        }
    }

    CloseClipboard();
    return ok;
}

std::wstring ReadClipboardText() {
    std::wstring text;
    if (!OpenClipboardWithRetry()) {
        return text;
    }

    HANDLE handle = GetClipboardData(CF_UNICODETEXT);
    if (handle != nullptr) {
        const wchar_t* data = static_cast<const wchar_t*>(GlobalLock(handle));
        if (data != nullptr) {
            text.assign(data);
            GlobalUnlock(handle);
        }
    } else {
        handle = GetClipboardData(CF_TEXT);
        if (handle != nullptr) {
            const char* data = static_cast<const char*>(GlobalLock(handle));
            if (data != nullptr) {
                const int needed =
                    MultiByteToWideChar(CP_ACP, 0, data, -1, nullptr, 0);
                if (needed > 1) {
                    text.resize(static_cast<size_t>(needed));
                    MultiByteToWideChar(CP_ACP, 0, data, -1, text.data(), needed);
                    text.resize(static_cast<size_t>(needed) - 1);  // drop NUL
                }
                GlobalUnlock(handle);
            }
        }
    }

    CloseClipboard();
    return text;
}

// ---------------------------------------------------------------------------
// Synthetic input
// ---------------------------------------------------------------------------

void SendKeyEvent(WORD virtualKey, bool keyUp) {
    INPUT input = {};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = virtualKey;
    input.ki.wScan =
        static_cast<WORD>(MapVirtualKeyW(virtualKey, MAPVK_VK_TO_VSC));
    input.ki.dwFlags = keyUp ? KEYEVENTF_KEYUP : 0;
    SendInput(1, &input, sizeof(input));
}

void SendCtrlChord(WORD virtualKey) {
    SendKeyEvent(VK_CONTROL, false);
    Sleep(12);
    SendKeyEvent(virtualKey, false);
    Sleep(18);
    SendKeyEvent(virtualKey, true);
    Sleep(12);
    SendKeyEvent(VK_CONTROL, true);
    Sleep(18);
}

bool IsModifierDown() {
    static const int keys[] = {VK_CONTROL, VK_LCONTROL, VK_RCONTROL, VK_SHIFT,
                               VK_LSHIFT,  VK_RSHIFT,   VK_MENU,   VK_LMENU,
                               VK_RMENU,   VK_LWIN,     VK_RWIN};
    for (int key : keys) {
        if ((GetAsyncKeyState(key) & 0x8000) != 0) {
            return true;
        }
    }
    return false;
}

// Holding Ctrl while pressing Q would otherwise leave the synthetic Ctrl+C /
// Ctrl+V chords half-pressed. Wait (briefly) for a clean keyboard state.
void WaitForModifiersReleased(DWORD timeoutMs) {
    const ULONGLONG start = GetTickCount64();
    while (IsModifierDown()) {
        if (GetTickCount64() - start >= timeoutMs) {
            return;
        }
        Sleep(12);
    }
}

bool IsBlockedWindow(HWND window) {
    if (window == nullptr || window == g_window) {
        return true;
    }
    wchar_t className[256] = {};
    GetClassNameW(window, className, 256);
    static const wchar_t* kBlockedClasses[] = {
        L"ConsoleWindowClass",           // classic conhost
        L"CASCADIA_HOSTING_WINDOW_CLASS",  // Windows Terminal
        L"VirtualConsole",                 // ConEmu
        L"mintty",                         // Git Bash
        L"PuTTY",
    };
    for (const wchar_t* blocked : kBlockedClasses) {
        if (_wcsicmp(className, blocked) == 0) {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// The conversion pipeline
// ---------------------------------------------------------------------------

// Prefer a layout the user already has installed (e.g. Arabic 101 under an
// Egyptian language entry). Only load a new one when the layout is missing.
HKL ResolveKeyboardLayout(const wchar_t* layoutId, LANGID layoutLanguage) {
    const int count = GetKeyboardLayoutList(0, nullptr);
    if (count > 0) {
        std::vector<HKL> layouts(static_cast<size_t>(count));
        if (GetKeyboardLayoutList(count, layouts.data()) > 0) {
            for (HKL layout : layouts) {
                const DWORD_PTR value = reinterpret_cast<DWORD_PTR>(layout);
                if (LOWORD(value) == layoutLanguage) {
                    return layout;
                }
            }
        }
    }
    return LoadKeyboardLayoutW(layoutId, 0);
}

void DoConversion() {
    if (g_paused || !g_hotkeyRegistered) {
        return;
    }

    const HWND target = GetForegroundWindow();
    if (IsBlockedWindow(target)) {
        return;  // consoles would receive a literal Ctrl+C interrupt
    }

    ClipboardSnapshot original;
    if (!CaptureClipboard(&original)) {
        return;  // without a restorable snapshot we must not touch the clipboard
    }

    const UINT beforeSequence = GetClipboardSequenceNumber();

    WaitForModifiersReleased(900);

    SendCtrlChord('C');

    // Wait until the target application has committed the selection to the
    // clipboard. Apps differ in latency, so poll rather than sleep blindly.
    std::wstring selection;
    bool clipboardChanged = false;
    const DWORD waitStart = GetTickCount();
    for (;;) {
        if (GetClipboardSequenceNumber() != beforeSequence) {
            clipboardChanged = true;
            selection = ReadClipboardText();
            if (!selection.empty()) {
                break;
            }
        }
        if (GetTickCount() - waitStart > 1200) {
            break;
        }
        Sleep(20);
    }

    if (!clipboardChanged) {
        return;  // nothing was copied; original clipboard is still intact
    }
    if (selection.empty()) {
        RestoreClipboard(original);  // selection was not text (or copy failed)
        return;
    }

    aren::Direction direction;
    const std::wstring converted = aren::Convert(selection, &direction);
    if (converted == selection) {
        RestoreClipboard(original);
        return;
    }

    if (GetForegroundWindow() != target) {
        RestoreClipboard(original);  // user switched away; never paste blindly
        return;
    }

    if (!SetClipboardText(converted)) {
        RestoreClipboard(original);
        return;
    }
    const UINT convertedSequence = GetClipboardSequenceNumber();

    Sleep(20);
    SendCtrlChord('V');

    // Give the target a moment to read the clipboard, then put the user's
    // original clipboard back (unless the target replaced it itself).
    Sleep(350);
    if (GetClipboardSequenceNumber() == convertedSequence) {
        RestoreClipboard(original);
    }

    if (g_switchLayout) {
        HWND destination = GetForegroundWindow();
        if (destination != nullptr && !IsBlockedWindow(destination)) {
            const wchar_t* layoutId = direction == aren::Direction::EnglishToArabic
                                          ? L"00000401"
                                          : L"00000409";
            const LANGID layoutLanguage = direction == aren::Direction::EnglishToArabic
                                              ? 0x0401  // Arabic (101)
                                              : 0x0409; // US English
            HKL layout = ResolveKeyboardLayout(layoutId, layoutLanguage);
            if (layout != nullptr) {
                PostMessageW(destination, WM_INPUTLANGCHANGEREQUEST, 0,
                             reinterpret_cast<LPARAM>(layout));
            }
        }
    }
}

DWORD WINAPI WorkerProc(LPVOID) {
    DoConversion();
    InterlockedExchange(&g_busy, 0);
    return 0;
}

void StartConversion() {
    if (g_paused || !g_hotkeyRegistered) {
        return;
    }
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) {
        return;  // a conversion is already running
    }

    if (g_workerThread != nullptr) {
        CloseHandle(g_workerThread);
        g_workerThread = nullptr;
    }
    g_workerThread = CreateThread(nullptr, 0, WorkerProc, nullptr, 0, nullptr);
    if (g_workerThread == nullptr) {
        InterlockedExchange(&g_busy, 0);
    }
}

// ---------------------------------------------------------------------------
// Tray icon and menu
// ---------------------------------------------------------------------------

void FillTrayData(NOTIFYICONDATAW* data) {
    ZeroMemory(data, sizeof(*data));
    data->cbSize = sizeof(*data);
    data->hWnd = g_window;
    data->uID = kTrayIconId;
}

void AddTrayIcon() {
    NOTIFYICONDATAW data;
    FillTrayData(&data);
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data.uCallbackMessage = kTrayCallback;
    data.hIcon = g_paused ? g_iconPaused : g_iconActive;
    const std::wstring tooltip = BuildTooltip();
    wcsncpy(data.szTip, tooltip.c_str(), ARRAYSIZE(data.szTip) - 1);
    Shell_NotifyIconW(NIM_ADD, &data);
}

void UpdateTrayIcon() {
    NOTIFYICONDATAW data;
    FillTrayData(&data);
    data.uFlags = NIF_ICON | NIF_TIP;
    data.hIcon = g_paused ? g_iconPaused : g_iconActive;
    const std::wstring tooltip = BuildTooltip();
    wcsncpy(data.szTip, tooltip.c_str(), ARRAYSIZE(data.szTip) - 1);
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

void RemoveTrayIcon() {
    NOTIFYICONDATAW data;
    FillTrayData(&data);
    Shell_NotifyIconW(NIM_DELETE, &data);
}

void ShowTrayMenu() {
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }

    AppendMenuW(menu, MF_STRING, kMenuConvert,
                g_paused ? L"Convert selection now (paused)"
                         : L"Convert selection now\tCtrl+Q");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuPause,
                g_paused ? L"Resume" : L"Pause");
    AppendMenuW(menu, MF_STRING | (g_switchLayout ? MF_CHECKED : MF_UNCHECKED),
                kMenuSwitchLayout, L"Switch input language after conversion");
    AppendMenuW(menu, MF_STRING | (IsStartupEnabled() ? MF_CHECKED : MF_UNCHECKED),
                kMenuStartup, L"Run on Windows Startup");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExit, L"Exit");

    SetForegroundWindow(g_window);
    POINT cursor = {};
    GetCursorPos(&cursor);
    TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_LEFTALIGN | TPM_TOPALIGN,
                     cursor.x, cursor.y, g_window, nullptr);
    DestroyMenu(menu);
    PostMessageW(g_window, WM_NULL, 0, 0);
}

// ---------------------------------------------------------------------------
// State changes and shutdown
// ---------------------------------------------------------------------------

bool RegisterHotkey() {
    g_hotkeyRegistered =
        RegisterHotKey(g_window, kHotkeyId, MOD_CONTROL | MOD_NOREPEAT, 'Q') != FALSE;
    return g_hotkeyRegistered;
}

void SetPaused(bool paused) {
    if (paused) {
        if (g_hotkeyRegistered) {
            UnregisterHotKey(g_window, kHotkeyId);
            g_hotkeyRegistered = false;
        }
        g_paused = true;
    } else {
        if (!g_hotkeyRegistered && !RegisterHotkey()) {
            MessageBoxW(g_window,
                        L"Ctrl+Q is already registered by another application.\n"
                        L"Close it and choose Resume again.",
                        kAppName, MB_OK | MB_ICONWARNING);
            g_paused = true;
            UpdateTrayIcon();
            return;
        }
        g_paused = false;
    }
    UpdateTrayIcon();
}

void Shutdown() {
    if (g_shuttingDown) {
        return;
    }
    g_shuttingDown = true;

    if (g_hotkeyRegistered) {
        UnregisterHotKey(g_window, kHotkeyId);
        g_hotkeyRegistered = false;
    }
    RemoveTrayIcon();

    if (g_workerThread != nullptr) {
        WaitForSingleObject(g_workerThread, 3000);
        CloseHandle(g_workerThread);
        g_workerThread = nullptr;
    }

    DestroyWindow(g_window);
    g_window = nullptr;
}

// ---------------------------------------------------------------------------
// Window procedure
// ---------------------------------------------------------------------------

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_HOTKEY:
            if (wParam == kHotkeyId) {
                StartConversion();
            }
            return 0;

        case kTrayCallback: {
            const UINT event = LOWORD(lParam);
            if (event == WM_RBUTTONUP || event == WM_CONTEXTMENU) {
                ShowTrayMenu();
            } else if (event == WM_LBUTTONDBLCLK) {
                StartConversion();
            }
            return 0;
        }

        case WM_COMMAND: {
            const UINT command = LOWORD(wParam);
            switch (command) {
                case kMenuConvert:
                    StartConversion();
                    break;
                case kMenuPause:
                    SetPaused(!g_paused);
                    break;
                case kMenuSwitchLayout:
                    g_switchLayout = !g_switchLayout;
                    WriteSwitchLayoutSetting(g_switchLayout);
                    break;
                case kMenuStartup: {
                    const bool enable = !IsStartupEnabled();
                    if (!SetStartupEnabled(enable)) {
                        MessageBoxW(window,
                                    L"Could not update the Windows startup entry.",
                                    kAppName, MB_OK | MB_ICONERROR);
                    }
                    break;
                }
                case kMenuExit:
                    PostMessageW(window, WM_CLOSE, 0, 0);
                    break;
                default:
                    break;
            }
            return 0;
        }

        case WM_CLOSE:
            Shutdown();
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;

        case WM_QUERYENDSESSION:
            return TRUE;

        case WM_ENDSESSION:
            if (wParam != 0) {
                Shutdown();
            }
            return 0;

        default:
            if (message == g_taskbarCreatedMessage && g_taskbarCreatedMessage != 0) {
                AddTrayIcon();  // Explorer restarted
                return 0;
            }
            break;
    }

    return DefWindowProcW(window, message, wParam, lParam);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    g_instance = instance;

    g_singleInstanceMutex =
        CreateMutexW(nullptr, FALSE, kMutexName);
    if (g_singleInstanceMutex != nullptr &&
        GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(g_singleInstanceMutex);
        return 0;  // another instance already owns the tray icon and hotkey
    }

    g_iconActive = LoadIconW(instance, MAKEINTRESOURCEW(kIconActive));
    g_iconPaused = LoadIconW(instance, MAKEINTRESOURCEW(kIconPaused));
    if (g_iconActive == nullptr) {
        g_iconActive = LoadIconW(nullptr, IDI_APPLICATION);
    }
    if (g_iconPaused == nullptr) {
        g_iconPaused = g_iconActive;
    }

    WNDCLASSEXW windowClass = {};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = kWindowClass;
    windowClass.hIcon = g_iconActive;
    if (RegisterClassExW(&windowClass) == 0) {
        return 1;
    }

    g_taskbarCreatedMessage = RegisterWindowMessageW(L"TaskbarCreated");

    g_window = CreateWindowExW(0, kWindowClass, kAppName, WS_POPUP,
                               0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (g_window == nullptr) {
        return 1;
    }

    g_switchLayout = ReadSwitchLayoutSetting();

    AddTrayIcon();

    if (!RegisterHotkey()) {
        g_paused = true;
        UpdateTrayIcon();
        MessageBoxW(nullptr,
                    L"Ctrl+Q could not be registered because another application "
                    L"is already using it.\n\n"
                    L"ArEn Switcher is running in the tray but paused. Close the "
                    L"other application, then choose Resume from the tray menu.",
                    kAppName, MB_OK | MB_ICONWARNING);
    } else {
        UpdateTrayIcon();
    }

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    if (!g_shuttingDown) {
        Shutdown();
    }
    if (g_singleInstanceMutex != nullptr) {
        CloseHandle(g_singleInstanceMutex);
        g_singleInstanceMutex = nullptr;
    }
    return 0;
}
