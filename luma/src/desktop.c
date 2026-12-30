#include "desktop.h"

#define PROGMAN_SPAWN_WORKER 0x052C

static int attach_modern(HWND wallpaper, HWND progman) {
    HWND defview = FindWindowExW(progman, NULL, L"SHELLDLL_DefView", NULL);
    if (!defview) {
        return 0;
    }

    HWND worker = FindWindowExW(progman, defview, L"WorkerW", NULL);
    if (!worker) {
        return 0;
    }

    LONG_PTR exstyle = GetWindowLongPtrW(wallpaper, GWL_EXSTYLE);
    SetWindowLongPtrW(wallpaper, GWL_EXSTYLE, exstyle | WS_EX_LAYERED);

    SetLayeredWindowAttributes(wallpaper, 0, 255, LWA_ALPHA);

    LONG_PTR style = GetWindowLongPtrW(wallpaper, GWL_STYLE);

    SetWindowLongPtrW(wallpaper, GWL_STYLE, (style & ~WS_POPUP) | WS_CHILD | WS_VISIBLE);

    SetLastError(ERROR_SUCCESS);

    HWND previous = SetParent(wallpaper, progman);
    if (!previous && GetLastError() != ERROR_SUCCESS) {
        return 0;
    }

    RECT rect;
    if (!GetClientRect(progman, &rect)) {
        return 0;
    }

    if (!SetWindowPos(wallpaper, defview, 0, 0, rect.right - rect.left, rect.bottom - rect.top, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED)) {
        return 0;
    }

    SetWindowPos(worker, HWND_BOTTOM,  0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    return 1;
}

typedef struct {
    HWND worker;
} LegacySearch;

static BOOL CALLBACK legacy_find_worker(HWND hwnd, LPARAM param) {
    LegacySearch* s = (LegacySearch*)param;

    HWND defview = FindWindowExW(hwnd, NULL, L"SHELLDLL_DefView", NULL);
    if (defview) {
        s->worker = FindWindowExW(NULL, hwnd, L"WorkerW", NULL);
        return FALSE;
    }

    return TRUE;
}

static int attach_legacy(HWND wallpaper) {
    LegacySearch s = { NULL };
    EnumWindows(legacy_find_worker, (LPARAM)&s);
    if (!s.worker) {
        return 0;
    }

    LONG_PTR style = GetWindowLongPtrW(wallpaper, GWL_STYLE);
    SetWindowLongPtrW(wallpaper, GWL_STYLE, (style & ~WS_POPUP) | WS_CHILD | WS_VISIBLE);

    SetLastError(ERROR_SUCCESS);

    HWND previous = SetParent(wallpaper, s.worker);
    if (!previous && GetLastError() != ERROR_SUCCESS) {
        return 0;
    }

    RECT rect;
    if (!GetClientRect(s.worker, &rect)) {
        return 0;
    }

    return SetWindowPos(wallpaper, HWND_BOTTOM, 0, 0, rect.right - rect.left, rect.bottom - rect.top, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED) != FALSE;
}

int desktop_attach(HWND wallpaper) {
    HWND progman = FindWindowW(L"Progman", NULL);
    if (!progman || !IsWindow(wallpaper)) {
        return 0;
    }

    DWORD_PTR result;

    SendMessageTimeoutW(progman, PROGMAN_SPAWN_WORKER, 0xD, 1, SMTO_ABORTIFHUNG, 1000, &result);
    SendMessageTimeoutW(progman, PROGMAN_SPAWN_WORKER, 0,   0, SMTO_ABORTIFHUNG, 1000, &result);

    LONG_PTR exstyle = GetWindowLongPtrW(progman, GWL_EXSTYLE);

    // Raised desktop
    if (exstyle & WS_EX_NOREDIRECTIONBITMAP) {
        return attach_modern(wallpaper, progman);
    }

    return attach_legacy(wallpaper);
}