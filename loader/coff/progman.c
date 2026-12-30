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

#include "progman.h"
#include "cursor.h"
#include "display.h"
#include "foreground.h"
#include "ipc_triggers.h"
#include "menu.h"
#include "pe_iat.h"
#include "spawn.h"
#include "tray.h"
#include "util.h"
#include "waitobj.h"
#include "window_visibility.h"

HWND g_fake_empty_workerw;
HWND g_fake_icon_workerw;
static HWND g_fake_progman;
static HWND g_fake_defview;
typedef HWND(WINAPI *FindWindowW_t)(LPCWSTR, LPCWSTR);
static FindWindowW_t real_FindWindowW;

static BOOL fake_progman_family_alive(void) {
  return g_fake_progman && IsWindow(g_fake_progman) && g_fake_empty_workerw &&
         IsWindow(g_fake_empty_workerw);
}

static void get_virtual_screen(int *x, int *y, int *w, int *h) {
  *x = GetSystemMetrics(SM_XVIRTUALSCREEN);
  *y = GetSystemMetrics(SM_YVIRTUALSCREEN);
  *w = GetSystemMetrics(SM_CXVIRTUALSCREEN);
  *h = GetSystemMetrics(SM_CYVIRTUALSCREEN);
  if (*w <= 0)
    *w = 1920;
  if (*h <= 0)
    *h = 1080;
}

static void create_fake_progman_family(void) {
  HINSTANCE hinst = GetModuleHandleW(NULL);
  WNDCLASSEXW wc = {0};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = DefWindowProcW;
  wc.hInstance = hinst;

  wc.lpszClassName = L"Progman";
  RegisterClassExW(&wc);
  wc.lpszClassName = L"WorkerW";
  RegisterClassExW(&wc);
  wc.lpszClassName = L"SHELLDLL_DefView";
  RegisterClassExW(&wc);

  g_fake_progman = CreateWindowExW(0, L"Progman", L"Program Manager", WS_POPUP,
                                   0, 0, 0, 0, NULL, NULL, hinst, NULL);
  g_fake_icon_workerw = CreateWindowExW(0, L"WorkerW", L"", WS_POPUP, 0, 0, 0,
                                        0, NULL, NULL, hinst, NULL);
  g_fake_defview =
      CreateWindowExW(0, L"SHELLDLL_DefView", L"", WS_CHILD, 0, 0, 0, 0,
                      g_fake_icon_workerw, NULL, hinst, NULL);

  int vx, vy, sw, sh;
  get_virtual_screen(&vx, &vy, &sw, &sh);
  g_fake_empty_workerw = CreateWindowExW(0, L"WorkerW", L"", WS_POPUP, vx, vy,
                                         sw, sh, NULL, NULL, hinst, NULL);

  create_fake_app_window();
}

/* Wallpaper Engine parents its wallpaper windows to WorkerW. On Windows that
 * window belongs to explorer.exe, which always pumps messages. Our stand-ins
 * live in-process, so they get a thread of their own that does nothing but pump
 * messages. If they were owned by whichever WE thread first called FindWindowW
 * (the main thread), a render thread destroying its wallpaper window would
 * block in DestroyWindow on a message to the main thread while the main thread
 * waits for that render thread: a deadlock that freezes WE's tray and UI. */
#define WP_PROGMAN_MSG_RECREATE (WM_APP + 1)

static DWORD g_progman_thread_id;
static HANDLE g_progman_ready;

static DWORD WINAPI progman_thread_proc(LPVOID arg) {
  (void)arg;
  create_fake_progman_family();
  SetEvent(g_progman_ready);

  MSG msg;
  while (GetMessageW(&msg, NULL, 0, 0) > 0) {
    if (msg.hwnd == NULL && msg.message == WP_PROGMAN_MSG_RECREATE) {
      if (!fake_progman_family_alive()) {
        create_fake_progman_family();
      }
      SetEvent(g_progman_ready);
      continue;
    }
    DispatchMessageW(&msg);
  }
  return 0;
}

static void ensure_fake_progman_family(void) {
  if (fake_progman_family_alive()) {
    return;
  }

  if (!g_progman_thread_id) {
    g_progman_ready = CreateEventW(NULL, FALSE, FALSE, NULL);
    HANDLE thread = CreateThread(NULL, 0, progman_thread_proc, NULL, 0,
                                 &g_progman_thread_id);
    if (!thread || !g_progman_ready) {
      debug_log("ensure_fake_progman_family: could not start pump thread, "
                "creating windows on the calling thread");
      if (thread) {
        CloseHandle(thread);
      }
      create_fake_progman_family();
      return;
    }
    CloseHandle(thread);
  } else {
    PostThreadMessageW(g_progman_thread_id, WP_PROGMAN_MSG_RECREATE, 0, 0);
  }

  if (WaitForSingleObject(g_progman_ready, 5000) != 0) {
    debug_log("ensure_fake_progman_family: timed out waiting for pump thread");
  }
}

void reassert_workerw_zorder(void) {
  if (g_fake_empty_workerw && g_fake_icon_workerw) {
    SetWindowPos(g_fake_empty_workerw, g_fake_icon_workerw, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  }
}

void resize_workerw_to_virtual_screen(void) {
  if (!g_fake_empty_workerw) {
    return;
  }
  int x, y, w, h;
  get_virtual_screen(&x, &y, &w, &h);
  SetWindowPos(g_fake_empty_workerw, NULL, x, y, w, h,
               SWP_NOZORDER | SWP_NOACTIVATE);
}

static HWND WINAPI fake_FindWindowW(LPCWSTR lpClassName, LPCWSTR lpWindowName) {
  if (lpClassName && !IS_INTRESOURCE(lpClassName) && !lpWindowName &&
      lstrcmpW(lpClassName, L"Progman") == 0) {
    ensure_fake_progman_family();
    reassert_workerw_zorder();
    char logbuf[80];
    wsprintfA(logbuf, "fake_FindWindowW: faking Progman, returning %p",
              g_fake_progman);
    debug_log(logbuf);
    return g_fake_progman;
  }

  return real_FindWindowW ? real_FindWindowW(lpClassName, lpWindowName) : NULL;
}

void install_progman_hook(void) {
  if (!running_as_wallpaper64()) {
    return;
  }

  FARPROC orig = patch_iat(GetModuleHandleW(NULL), "USER32.dll", "FindWindowW",
                           (FARPROC)(void *)fake_FindWindowW);
  real_FindWindowW = (FindWindowW_t)(void *)orig;
  debug_log(orig ? "install_progman_hook: patch_iat FindWindowW OK"
                 : "install_progman_hook: patch_iat FindWindowW NOT FOUND");

  if (!wp_tray_opts_passthrough()) {
    install_tray_hooks();
    install_menu_hooks();

    HANDLE menu_thread =
        CreateThread(NULL, 0, file_trigger_watcher_thread, NULL, 0, NULL);
    if (menu_thread) {
      CloseHandle(menu_thread);
    }
  }

  install_wait_hooks();
  install_spawn_hooks();
  install_cursor_hooks();
  install_foreground_hooks();
  install_window_visibility_hooks();
  install_display_watcher();
}
