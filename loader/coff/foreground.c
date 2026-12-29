/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Ethan Alexander
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "foreground.h"
#include "pe_iat.h"
#include "util.h"

/* Wallpaper Engine's "other application focused" rule looks at
 * GetForegroundWindow, but native windows don't exist inside Wine. The portal
 * tells us whether one has focus, and while one does we present a stand-in
 * window as the foreground window.
 *
 * The stand-in is never really shown, because the compositor would manage it
 * like any other window. Only Wallpaper Engine is told that it is visible. */

#define ACTIVE_WINDOW_POLL_MS 100
#define EVENT_OBJECT_FOCUS 0x8005

typedef VOID(WINAPI *WinEventProc_t)(HANDLE, DWORD, HWND, LONG, LONG, DWORD,
                                     DWORD);
typedef HANDLE(WINAPI *SetWinEventHook_t)(DWORD, DWORD, HMODULE, WinEventProc_t,
                                          DWORD, DWORD, DWORD);
typedef HWND(WINAPI *GetForegroundWindow_t)(VOID);
typedef BOOL(WINAPI *IsWindowVisible_t)(HWND);

static SetWinEventHook_t real_SetWinEventHook;
static GetForegroundWindow_t real_GetForegroundWindow;
static IsWindowVisible_t real_IsWindowVisible;

static HWND g_fake_app_window;
static volatile LONG g_native_window_active;
static WinEventProc_t volatile g_focus_event_proc;

void create_fake_app_window(void) {
  if (g_fake_app_window && IsWindow(g_fake_app_window)) {
    return;
  }

  HINSTANCE hinst = GetModuleHandleW(NULL);
  WNDCLASSEXW wc = {0};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = DefWindowProcW;
  wc.hInstance = hinst;
  wc.lpszClassName = L"WallpiperApp";
  RegisterClassExW(&wc);

  g_fake_app_window = CreateWindowExW(0, L"WallpiperApp", L"", WS_POPUP, 0, 0,
                                      1, 1, NULL, NULL, hinst, NULL);
}

static HWND WINAPI fake_GetForegroundWindow(VOID) {
  if (g_native_window_active && g_fake_app_window) {
    return g_fake_app_window;
  }
  return real_GetForegroundWindow ? real_GetForegroundWindow() : NULL;
}

static BOOL WINAPI fake_IsWindowVisible(HWND hwnd) {
  if (hwnd && hwnd == g_fake_app_window) {
    return TRUE;
  }
  return real_IsWindowVisible ? real_IsWindowVisible(hwnd) : FALSE;
}

/* WE re-evaluates its playback rules when this hook reports an event. It skips
 * events from its own process, so keep the callback to invoke it directly. */
static HANDLE WINAPI fake_SetWinEventHook(DWORD event_min, DWORD event_max,
                                          HMODULE module, WinEventProc_t proc,
                                          DWORD pid, DWORD tid, DWORD flags) {
  if (event_min <= EVENT_OBJECT_FOCUS && EVENT_OBJECT_FOCUS <= event_max) {
    g_focus_event_proc = proc;
  }
  return real_SetWinEventHook
             ? real_SetWinEventHook(event_min, event_max, module, proc, pid,
                                    tid, flags)
             : NULL;
}

static BOOL get_active_window_file_path(char *out, DWORD out_len) {
  char unix_path[MAX_PATH];
  DWORD len = GetEnvironmentVariableA("WALLPIPER_ACTIVE_WINDOW_FILE", unix_path,
                                      sizeof(unix_path));
  if (len == 0 || len >= sizeof(unix_path)) {
    return FALSE;
  }
  int n = wsprintfA(out, "Z:%s", unix_path);
  return n > 0 && (DWORD)n < out_len;
}

static BOOL read_active_window(const char *path, INT32 out[3]) {
  HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                         NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE) {
    return FALSE;
  }
  DWORD read_bytes = 0;
  BOOL ok = ReadFile(h, out, 3 * sizeof(INT32), &read_bytes, NULL);
  CloseHandle(h);
  return ok && read_bytes == 3 * sizeof(INT32);
}

static DWORD WINAPI active_window_poll_thread(LPVOID param) {
  (void)param;

  char path[MAX_PATH + 2];
  if (!get_active_window_file_path(path, sizeof(path))) {
    debug_log("active_window_poll_thread: WALLPIPER_ACTIVE_WINDOW_FILE not set");
    return 0;
  }
  debug_log("active_window_poll_thread: started");

  INT32 last[3] = {0, 0, 0};
  for (;;) {
    Sleep(ACTIVE_WINDOW_POLL_MS);

    INT32 now[3];
    if (!g_fake_app_window || !read_active_window(path, now) ||
        (now[0] == last[0] && now[1] == last[1] && now[2] == last[2])) {
      continue;
    }

    /* WE's rules are per monitor, so keep the stand-in where the real window
     * is. */
    if (now[0]) {
      SetWindowPos(g_fake_app_window, NULL, now[1], now[2], 0, 0,
                   SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    InterlockedExchange(&g_native_window_active, now[0] != 0);

    if (now[0] != last[0]) {
      debug_log(now[0] ? "active_window_poll_thread: native window focused"
                       : "active_window_poll_thread: no native window focused");
    }
    last[0] = now[0];
    last[1] = now[1];
    last[2] = now[2];

    WinEventProc_t proc = g_focus_event_proc;
    if (proc) {
      proc(NULL, EVENT_OBJECT_FOCUS, g_fake_app_window, 0, 0,
           GetCurrentThreadId(), GetTickCount());
    }
  }
}

void install_foreground_hooks(void) {
  HMODULE exe = GetModuleHandleW(NULL);
  real_GetForegroundWindow = (GetForegroundWindow_t)(void *)patch_iat(
      exe, "USER32.dll", "GetForegroundWindow",
      (FARPROC)(void *)fake_GetForegroundWindow);
  real_IsWindowVisible = (IsWindowVisible_t)(void *)patch_iat(
      exe, "USER32.dll", "IsWindowVisible",
      (FARPROC)(void *)fake_IsWindowVisible);
  real_SetWinEventHook = (SetWinEventHook_t)(void *)patch_iat(
      exe, "USER32.dll", "SetWinEventHook",
      (FARPROC)(void *)fake_SetWinEventHook);
  debug_log(real_GetForegroundWindow && real_IsWindowVisible &&
                    real_SetWinEventHook
                ? "install_foreground_hooks: OK"
                : "install_foreground_hooks: some imports NOT FOUND");

  HANDLE thread =
      CreateThread(NULL, 0, active_window_poll_thread, NULL, 0, NULL);
  if (thread) {
    CloseHandle(thread);
  }
}
