// gcc -std=c11 -Wall -Wextra -O2 main.c desktop.c video/video.c -o luma.exe -mwindows -luser32 -lgdi32 -lole32 -loleaut32 -lmfplat -lmfreadwrite -lmfuuid -luuid
#include "desktop.h"
#include "video/video.h"

#include <wchar.h>

#define WINDOW_CLASS L"LumaWallpaperWindow"
#define VIDEO_TIMER 1

#define WM_APP_VIDEO_READY (WM_APP + 1)
#define WM_APP_FRAME_READY (WM_APP + 2)

static HANDLE g_decoder_thread;
static HANDLE g_request_event;
static HANDLE g_stop_event;

static CRITICAL_SECTION g_frame_lock;

static HWND g_hwnd;
static const wchar_t *g_video_path = L"test.mp4";

static VideoFrame g_frame = {0};
static VideoFrame g_pending_frame = {0};

static HRESULT g_decoder_error = S_OK;
static HRESULT g_pending_error = S_OK;

static LONGLONG g_previous_timestamp = -1;

static DWORD WINAPI decoder_thread_proc(void *parameter) {
    HWND hwnd = (HWND)parameter;
    VideoDecoder *decoder = NULL;

    HRESULT hr = video_open(&decoder, g_video_path);
    if (FAILED(hr)) {
        g_decoder_error = hr;
        PostMessageW(hwnd, WM_APP_VIDEO_READY, FALSE, 0);
        return 1;
    }

    PostMessageW(hwnd, WM_APP_VIDEO_READY, TRUE, 0);

    HANDLE events[] = {g_stop_event, g_request_event};

    for (;;) {
        DWORD result = WaitForMultipleObjects(2, events, FALSE, INFINITE);

        if (result == WAIT_OBJECT_0) {
            break;
        }

        if (result != WAIT_OBJECT_0 + 1) {
            break;
        }

        VideoFrame next = {0};
        VideoReadResult read_result = video_read_frame(decoder, &next);

        if (read_result == VIDEO_READ_END) {
            HRESULT hr = video_seek_start(decoder);

            if (SUCCEEDED(hr)) {
                read_result = video_read_frame(decoder, &next);

                if (read_result == VIDEO_READ_END) {
                    read_result = VIDEO_READ_ERROR;
                }
            } else {
                read_result = VIDEO_READ_ERROR;
            }
        }

        EnterCriticalSection(&g_frame_lock);

        if (read_result == VIDEO_READ_FRAME) {
            g_pending_frame = next;
        } else if (read_result == VIDEO_READ_ERROR) {
            g_pending_error = video_last_error(decoder);
        }

        LeaveCriticalSection(&g_frame_lock);

        PostMessageW(hwnd, WM_APP_FRAME_READY, (WPARAM)read_result, 0);
    }

    video_close(decoder);
    return 0;
}

static BOOL CALLBACK render_monitor(HMONITOR monitor, HDC target_dc, LPRECT clip_rect, LPARAM user_data) {
    (void)clip_rect;
    (void)user_data;

    MONITORINFO info = {
        .cbSize = sizeof(MONITORINFO)
    };

    if (!GetMonitorInfoW(monitor, &info)) {
        return TRUE;
    }

    RECT monitor_rect = info.rcMonitor;

    int width  = monitor_rect.right - monitor_rect.left;
    int height = monitor_rect.bottom - monitor_rect.top;

    BITMAPINFO bmi              = {0};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = (LONG)g_frame.width;
    bmi.bmiHeader.biHeight      = -(LONG)g_frame.height;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    SetStretchBltMode(target_dc, /*HALFTONE*/ COLORONCOLOR);
    SetBrushOrgEx(target_dc, 0, 0, NULL);

    StretchDIBits(target_dc, monitor_rect.left, monitor_rect.top, width, height, 0, 0, (int)g_frame.width, (int)g_frame.height, g_frame.pixels, &bmi, DIB_RGB_COLORS, SRCCOPY);

    return TRUE;
}

static void render_frame(HDC hdc) {
    if (!g_frame.pixels) {
        return;
    }

    EnumDisplayMonitors(hdc, NULL, render_monitor, 0);
}

static void request_next_frame(void) {
    SetEvent(g_request_event);
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);

            render_frame(hdc);

            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_TIMER:
            if (wparam == VIDEO_TIMER) {
                KillTimer(hwnd, VIDEO_TIMER);
                request_next_frame();
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_DESTROY:
            KillTimer(hwnd, VIDEO_TIMER);

            if (g_stop_event) {
                SetEvent(g_stop_event);
            }

            if (g_decoder_thread) {
                WaitForSingleObject(g_decoder_thread, INFINITE);
                CloseHandle(g_decoder_thread);
                g_decoder_thread = NULL;
            }

            PostQuitMessage(0);
            return 0;
        case WM_APP_VIDEO_READY:
            if (!wparam) {
                HRESULT hr = g_decoder_error;

                wchar_t message[128];
                swprintf(message, 128, L"Could not open video.\nHRESULT: 0x%08lX", (unsigned long)hr);

                MessageBoxW(hwnd, message, L"Luma", MB_ICONERROR);
                return 0;
            }

            request_next_frame();
            return 0;
        case WM_APP_FRAME_READY: {
            VideoReadResult result = (VideoReadResult)wparam;

            if (result == VIDEO_READ_FRAME) {
                EnterCriticalSection(&g_frame_lock);

                VideoFrame old_frame = g_frame;
                g_frame = g_pending_frame;
                g_pending_frame = (VideoFrame){0};

                LeaveCriticalSection(&g_frame_lock);

                video_frame_release(&old_frame);

                InvalidateRect(hwnd, NULL, FALSE);

                UINT interval = 16;

                if (g_previous_timestamp >= 0) {
                    LONGLONG delta = g_frame.timestamp - g_previous_timestamp;

                    if (delta > 0) {
                        interval = (UINT)(delta / 10000);
                        if (interval == 0) {
                            interval = 1;
                        }
                    }
                }

                g_previous_timestamp = g_frame.timestamp;

                SetTimer(hwnd, VIDEO_TIMER, interval, NULL);
            }
            else if (result == VIDEO_READ_END) {
                KillTimer(hwnd, VIDEO_TIMER);
                // We'll implement looping here next.
            }
            else {
                KillTimer(hwnd, VIDEO_TIMER);

                EnterCriticalSection(&g_frame_lock);
                HRESULT hr = g_pending_error;
                LeaveCriticalSection(&g_frame_lock);

                wchar_t message[128];
                swprintf(message, 128, L"Video decoding failed.\nHRESULT: 0x%08lX", (unsigned long)hr);

                MessageBoxW(hwnd, message, L"Luma", MB_ICONERROR);
            }

            return 0;
        }
    }

    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show_command) {
    (void)previous;
    (void)command_line;
    (void)show_command;

    WNDCLASSEXW wc   = {0};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = window_proc;
    wc.hInstance     = instance;
    wc.lpszClassName = WINDOW_CLASS;
    wc.hCursor       = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);

    if (!RegisterClassExW(&wc)) {
        MessageBoxW(NULL, L"Failed to register window class", L"Luma", MB_ICONERROR);
        return 1;
    }

    HWND hwnd = CreateWindowExW(0, WINDOW_CLASS, L"Luma", WS_POPUP, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), NULL, NULL, instance, NULL);
    if (!hwnd) {
        MessageBoxW(NULL, L"Failed to create wallpaper window", L"Luma", MB_ICONERROR);
        return 1;
    }

    if (!desktop_attach(hwnd)) {
        MessageBoxW(NULL, L"Failed to attach to the desktop", L"Luma", MB_ICONERROR);
        DestroyWindow(hwnd);
        return 1;
    }

    InitializeCriticalSection(&g_frame_lock);

    g_request_event = CreateEventW(
        NULL, FALSE, FALSE, NULL
    );

    g_stop_event = CreateEventW(
        NULL, TRUE, FALSE, NULL
    );

    if (!g_request_event || !g_stop_event) {
        MessageBoxW(hwnd, L"Could not create decoder events", L"Luma", MB_ICONERROR);
        return 1;
    }

    g_hwnd = hwnd;

    g_decoder_thread = CreateThread(NULL, 0, decoder_thread_proc, hwnd, 0, NULL);

    if (!g_decoder_thread) {
        MessageBoxW(hwnd, L"Could not create decoder thread", L"Luma", MB_ICONERROR);
        return 1;
    }

    InvalidateRect(hwnd, NULL, TRUE);
    UpdateWindow(hwnd);

    MSG msg;

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    video_frame_release(&g_frame);
    video_frame_release(&g_pending_frame);

    if (g_request_event)
        CloseHandle(g_request_event);

    if (g_stop_event)
        CloseHandle(g_stop_event);

    DeleteCriticalSection(&g_frame_lock);

    return (int)msg.wParam;
}