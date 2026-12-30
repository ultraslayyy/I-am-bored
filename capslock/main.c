// gcc main.c -o capslock.exe -O2 -mwindows -luser32 -lshell32 -static
#include <windows.h>

static HHOOK keyboard_hook = NULL;
static HWND main_window = NULL;
static int enabled = 1;
static NOTIFYICONDATAA tray_icon;

static LRESULT CALLBACK keyboard_proc(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION && enabled) {
        KBDLLHOOKSTRUCT *key = (KBDLLHOOKSTRUCT *)lparam;

        if (key->vkCode == VK_CAPITAL) {
            return 1;
        }
    }

    return CallNextHookEx(keyboard_hook, code, wparam, lparam);
}

static void show_context_menu(HWND hwnd) {
    HMENU menu = CreatePopupMenu();
    if (!menu) {
        return;
    }

    AppendMenuA(menu, MF_STRING,    1001, enabled ? "Enable caps lock" : "Disable caps lock");
    AppendMenuA(menu, MF_SEPARATOR, 0,    NULL);
    AppendMenuA(menu, MF_STRING,    1002, "Exit");

    POINT point;
    GetCursorPos(&point);

    SetForegroundWindow(hwnd);

    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, point.x, point.y, 0, hwnd, NULL);

    DestroyMenu(menu);
    PostMessageA(hwnd, WM_NULL, 0, 0);
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
        case (WM_APP + 1): // WM_TRAYICON
            if (lparam == WM_RBUTTONUP || lparam == WM_CONTEXTMENU) {
                show_context_menu(hwnd);
            }
            break;
        case WM_COMMAND:
            switch (LOWORD(wparam)) {
                case 1001:
                    enabled = !enabled;
                    break;
                case 1002:
                    DestroyWindow(hwnd);
                    break;
            }
            break;
        case WM_DESTROY:
            Shell_NotifyIconA(NIM_DELETE, &tray_icon);

            if (keyboard_hook) {
                UnhookWindowsHookEx(keyboard_hook);
                keyboard_hook = NULL;
            }

            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show) {
    WNDCLASSA wc     = {0};
    wc.lpfnWndProc   = window_proc;
    wc.hInstance     = instance;
    wc.lpszClassName = "CapsLockThingy";

    if (!RegisterClassA(&wc)) {
        return 1;
    }

    main_window = CreateWindowExA(0, wc.lpszClassName, "Caps Lock Thingy", WS_OVERLAPPED, 0, 0, 0, 0, NULL, NULL, instance, NULL);
    if (!main_window) {
        return 1;
    }

    keyboard_hook = SetWindowsHookExA(WH_KEYBOARD_LL, keyboard_proc, instance, 0);
    if (keyboard_hook == NULL) {
        DestroyWindow(main_window);
        return 1;
    }

    tray_icon.cbSize = sizeof(tray_icon);
    tray_icon.hWnd = main_window;
    tray_icon.uID = 1;
    tray_icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    tray_icon.uCallbackMessage = WM_APP + 1; // WM_TRAYICON
    tray_icon.hIcon = LoadIconA(NULL, IDI_APPLICATION);

    lstrcpynA(tray_icon.szTip, "Caps Lock Thingy", sizeof(tray_icon.szTip));

    if (!Shell_NotifyIconA(NIM_ADD, &tray_icon)) {
        DestroyWindow(main_window);
        return 1;
    }

    MSG msg;

    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    UnhookWindowsHookEx(keyboard_hook);

    return 0;
}