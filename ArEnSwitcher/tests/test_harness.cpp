// Test-only window with a multiline edit control. Not part of the shipped app.
// It gives the integration test a real, focusable selection target so the
// Ctrl+C / Ctrl+V pipeline can be exercised exactly as a user would.
#define WIN32_LEAN_AND_MEAN

#include <windows.h>

namespace {

HWND g_edit = nullptr;

constexpr UINT kMsgFocus = WM_APP + 1;
constexpr UINT kMsgEdit = WM_APP + 3;

LRESULT CALLBACK HarnessProc(HWND window, UINT message, WPARAM wParam,
                             LPARAM lParam) {
    switch (message) {
        case WM_CREATE:
            g_edit = CreateWindowExW(
                WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE |
                    ES_AUTOVSCROLL | ES_AUTOHSCROLL | WS_VSCROLL,
                0, 0, 0, 0, window, nullptr,
                reinterpret_cast<LPCREATESTRUCT>(lParam)->hInstance, nullptr);
            return 0;

        case WM_SIZE:
            MoveWindow(g_edit, 0, 0, LOWORD(lParam), HIWORD(lParam), TRUE);
            return 0;

        case kMsgFocus:
            SetForegroundWindow(window);
            SetFocus(g_edit);
            return 0;

        case kMsgEdit:
            return reinterpret_cast<LRESULT>(g_edit);

        case WM_CLOSE:
            DestroyWindow(window);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    WNDCLASSEXW windowClass = {};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = HarnessProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = L"ArEnSwitcher.TestHarness";
    windowClass.hCursor = LoadCursorW(nullptr, IDC_IBEAM);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    if (RegisterClassExW(&windowClass) == 0) {
        return 1;
    }

    HWND window = CreateWindowExW(
        WS_EX_TOPMOST, L"ArEnSwitcher.TestHarness",
        L"ArEnSwitcher Integration Harness", WS_OVERLAPPEDWINDOW, 120, 120, 720,
        260, nullptr, nullptr, instance, nullptr);
    if (window == nullptr) {
        return 1;
    }

    ShowWindow(window, SW_SHOW);
    UpdateWindow(window);
    SetForegroundWindow(window);
    SetFocus(g_edit);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}
