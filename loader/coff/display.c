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

#include "display.h"
#include "progman.h"
#include "util.h"

/* Windows broadcasts WM_DISPLAYCHANGE to every top-level window when a monitor
 * is plugged in or removed, and Wallpaper Engine rebuilds its wallpaper windows
 * in response. Wine only delivers the message to its own desktop window, so
 * without help a monitor plugged in after startup never gets a wallpaper. Watch
 * the monitor layout and send the message ourselves. */

#define DISPLAY_POLL_MS 500
#define MAX_WATCHED_MONITORS 16
#define DISPLAY_BITS_PER_PIXEL 32

typedef struct {
  int count;
  RECT rects[MAX_WATCHED_MONITORS];
} monitor_layout_t;

static INT_PTR CALLBACK collect_monitor(HMONITOR monitor, HDC hdc, LPRECT rect,
                                        LPARAM param) {
  (void)monitor;
  (void)hdc;
  monitor_layout_t *layout = (monitor_layout_t *)param;
  if (layout->count >= MAX_WATCHED_MONITORS) {
    return FALSE;
  }
  layout->rects[layout->count++] = *rect;
  return TRUE;
}

static void read_layout(monitor_layout_t *out) {
  out->count = 0;
  EnumDisplayMonitors(NULL, NULL, collect_monitor, (LPARAM)out);
}

static BOOL layouts_equal(const monitor_layout_t *a,
                          const monitor_layout_t *b) {
  if (a->count != b->count) {
    return FALSE;
  }
  for (int i = 0; i < a->count; i++) {
    const RECT *x = &a->rects[i];
    const RECT *y = &b->rects[i];
    if (x->left != y->left || x->top != y->top || x->right != y->right ||
        x->bottom != y->bottom) {
      return FALSE;
    }
  }
  return TRUE;
}

static INT_PTR CALLBACK post_display_change(HWND hwnd, LPARAM param) {
  DWORD pid = 0;
  GetWindowThreadProcessId(hwnd, &pid);
  if (pid == GetCurrentProcessId()) {
    PostMessageW(hwnd, WM_DISPLAYCHANGE, DISPLAY_BITS_PER_PIXEL, param);
  }
  return TRUE;
}

static DWORD WINAPI display_watch_thread(LPVOID param) {
  (void)param;

  monitor_layout_t announced;
  monitor_layout_t previous;
  read_layout(&announced);
  previous = announced;

  for (;;) {
    Sleep(DISPLAY_POLL_MS);

    /* Plugging in a monitor changes the layout in several steps, so wait until
     * two polls agree. No monitors at all is a passing state too. */
    monitor_layout_t now;
    read_layout(&now);
    BOOL settled = layouts_equal(&now, &previous);
    previous = now;
    if (!settled || now.count == 0 || layouts_equal(&now, &announced)) {
      continue;
    }
    announced = now;

    char logbuf[96];
    wsprintfA(logbuf, "display_watch_thread: layout changed, %d monitor(s)",
              now.count);
    debug_log(logbuf);

    resize_workerw_to_virtual_screen();
    EnumWindows(post_display_change,
                MAKELPARAM((WORD)GetSystemMetrics(SM_CXSCREEN),
                           (WORD)GetSystemMetrics(SM_CYSCREEN)));
  }
}

void install_display_watcher(void) {
  HANDLE thread = CreateThread(NULL, 0, display_watch_thread, NULL, 0, NULL);
  if (thread) {
    CloseHandle(thread);
  }
}
