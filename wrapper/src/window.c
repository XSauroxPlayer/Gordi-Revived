/* The game's window. The game believes in a 640x480 client area; the window is a borderless one over the monitor or a
   normal one of any size ([display] mode, Alt+Enter), and the picture is scaled into it (present.c). So the size the
   game is told, the mouse coordinates and the areas to paint are translated here. The game's changes of the screen
   mode are never done. */
#include "port.h"

static HWND g_wnd;
static WNDPROC g_proc;                  /* the game's window procedure */
static BOOL g_borderless;
static RECT g_normal;                   /* the window's place in window mode */

HWND game_window(void) { return g_wnd; }

/* ---- coordinates ---- */

static int scale(int v, int num, int den)   /* v * num / den, rounded down */
{
    LONGLONG n = (LONGLONG)v * num;
    if (den <= 0) return v;
    return (int)(n >= 0 ? n / den : -((-n + den - 1) / den));
}

POINT window_to_game(POINT p)
{
    RECT r = present_rect(g_wnd);
    POINT g = { scale(p.x - r.left, GAME_W, r.right - r.left), scale(p.y - r.top, GAME_H, r.bottom - r.top) };
    return g;
}

POINT window_from_game(POINT g)
{
    RECT r = present_rect(g_wnd);
    int w = r.right - r.left, h = r.bottom - r.top;
    POINT p = { r.left + (g.x * w + w / 2) / GAME_W, r.top + (g.y * h + h / 2) / GAME_H };
    return p;
}

/* The game goes from screen to client coordinates itself (ScreenToClient): it gets the place on the screen that gives
   the right pixel then. */
static BOOL WINAPI my_GetCursorPos(POINT *p)
{
    if (!g_wnd) return GetCursorPos(p);
    if (!test_cursor(p)) {
        if (!GetCursorPos(p)) return FALSE;
        ScreenToClient(g_wnd, p);
        *p = window_to_game(*p);
    }
    return ClientToScreen(g_wnd, p);
}

static BOOL WINAPI my_SetCursorPos(int x, int y)
{
    POINT p = { x, y };
    if (!g_wnd) return TRUE;
    ScreenToClient(g_wnd, &p);
    if (test_set_cursor(p)) return TRUE;
    p = window_from_game(p);
    ClientToScreen(g_wnd, &p);
    return SetCursorPos(p.x, p.y);
}

/* The game swaps the mouse buttons for the whole system and swaps them back, only to know how they are. */
static BOOL WINAPI my_SwapMouseButton(BOOL swap)
{
    return GetSystemMetrics(SM_SWAPBUTTON) != 0;
}

/* ---- painting ---- */

static BOOL WINAPI my_RedrawWindow(HWND hwnd, const RECT *r, HRGN rgn, UINT flags)
{
    return hwnd == g_wnd ? RedrawWindow(hwnd, NULL, NULL, flags) : RedrawWindow(hwnd, r, rgn, flags);
}

static BOOL WINAPI my_GetUpdateRect(HWND hwnd, RECT *r, BOOL erase)
{
    BOOL any = GetUpdateRect(hwnd, r, erase);
    if (hwnd == g_wnd && any && r) SetRect(r, 0, 0, GAME_W, GAME_H);
    return any;
}

static HDC WINAPI my_BeginPaint(HWND hwnd, PAINTSTRUCT *ps)
{
    HDC dc = BeginPaint(hwnd, ps);
    if (hwnd == g_wnd) SetRect(&ps->rcPaint, 0, 0, GAME_W, GAME_H);
    return dc;
}

static BOOL WINAPI my_EndPaint(HWND hwnd, const PAINTSTRUCT *ps)
{
    BOOL ok = EndPaint(hwnd, ps);
    if (hwnd == g_wnd) wing_present();
    return ok;
}

/* ---- the message loop ---- */

/* The game waits by asking for messages without a pause, a core at 100%. */
static BOOL WINAPI my_PeekMessageA(MSG *m, HWND hwnd, UINT first, UINT last, UINT remove)
{
    film_tick();
    BOOL any = PeekMessageA(m, hwnd, first, last, remove);
    if (!any) Sleep(1);
    return any;
}

/* ---- the screen mode ---- */

static LONG WINAPI my_ChangeDisplaySettingsA(DEVMODEA *dm, DWORD flags)
{
    log_debug("ChangeDisplaySettings: not done");
    return DISP_CHANGE_SUCCESSFUL;
}

/* ---- the window ---- */

static void place(HWND hwnd)
{
    MONITORINFO mi = { sizeof mi };
    GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi);
    if (g_borderless) {
        SetWindowLongA(hwnd, GWL_STYLE, WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX | WS_VISIBLE);
        SetWindowPos(hwnd, NULL, test_place_x(mi.rcMonitor.left), mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE);
    } else {
        SetWindowLongA(hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPos(hwnd, NULL, g_normal.left, g_normal.top, g_normal.right - g_normal.left,
                     g_normal.bottom - g_normal.top, SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE);
    }
}

static void toggle_mode(HWND hwnd)
{
    if (!g_borderless) GetWindowRect(hwnd, &g_normal);
    g_borderless = !g_borderless;
    WritePrivateProfileStringA("display", "mode", g_borderless ? "borderless" : "window", g_ini);
    place(hwnd);
    RECT r;
    GetWindowRect(hwnd, &r);
    log_line("Alt+Enter: %s, %ldx%ld at %ld,%ld", g_borderless ? "borderless" : "window", r.right - r.left, r.bottom - r.top,
             r.left, r.top);
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    LRESULT r;
    if (!g_wnd) g_wnd = hwnd;
    if (test_message(msg, wp, &r)) return r;
    switch (msg) {
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) lp = MAKELPARAM(GAME_W, GAME_H);
        break;
    case WM_KEYDOWN:
        if (wp == VK_F6) {
            if (!(lp & (1 << 30))) present_next_filter();
            return 0;
        }
        break;
    case WM_SYSKEYDOWN:
        if (wp == VK_RETURN) {
            if (!(lp & (1 << 30))) toggle_mode(hwnd);
            return 0;
        }
        break;
    case WM_SYSCHAR:
        if (wp == VK_RETURN) return 0;  /* no beep for Alt+Enter */
        break;
    case WM_DISPLAYCHANGE:
        if (g_borderless) place(hwnd);
        break;
    case WM_DESTROY:
        present_window_gone(hwnd);
        break;
    }
    if (msg >= WM_MOUSEMOVE && msg <= WM_MBUTTONDBLCLK) {
        POINT p = { (short)LOWORD(lp), (short)HIWORD(lp) };
        p = window_to_game(p);
        lp = MAKELPARAM(p.x, p.y);
    }
    return CallWindowProcA(g_proc, hwnd, msg, wp, lp);
}

static ATOM WINAPI my_RegisterClassA(const WNDCLASSA *wc)
{
    WNDCLASSA c = *wc;
    log_debug("class %s, style %x", HIWORD(c.lpszClassName) ? c.lpszClassName : "#", c.style);
    if (!g_proc) {
        g_proc = c.lpfnWndProc;
        c.lpfnWndProc = window_proc;
        c.hbrBackground = GetStockObject(BLACK_BRUSH);
    }
    return RegisterClassA(&c);
}

static HWND WINAPI my_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h,
                                      HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    if (g_wnd || (style & WS_CHILD)) return CreateWindowExA(ex, cls, title, style, x, y, w, h, parent, menu, inst, param);
    POINT origin = { 0, 0 };
    HMONITOR mon = MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = { sizeof mi };
    GetMonitorInfoA(mon, &mi);
    int cw, ch;
    window_client_size(mon, &cw, &ch);
    RECT r = { 0, 0, cw, ch };
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForSystem());
    w = r.right - r.left;
    h = r.bottom - r.top;
    x = test_place_x(mi.rcWork.left + max(0, (mi.rcWork.right - mi.rcWork.left - w) / 2));
    y = mi.rcWork.top + max(0, (mi.rcWork.bottom - mi.rcWork.top - h) / 2);
    SetRect(&g_normal, x, y, x + w, y + h);
    style = WS_OVERLAPPEDWINDOW;
    if (g_borderless) {
        style = WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX;
        x = mi.rcMonitor.left;
        y = mi.rcMonitor.top;
        w = mi.rcMonitor.right - x;
        h = mi.rcMonitor.bottom - y;
    }
    if (g_test_background) ex |= WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    HWND hwnd = CreateWindowExA(ex, cls, title, style, x, y, w, h, parent, menu, inst, param);
    log_line("window \"%s\" %dx%d at %d,%d, %s: %p", title, w, h, x, y, g_borderless ? "borderless" : "window", hwnd);
    if (hwnd) test_window(hwnd);
    return hwnd;
}

void window_hook(void)
{
    char mode[16];
    GetPrivateProfileStringA("display", "mode", "borderless", mode, sizeof mode, g_ini);
    g_borderless = !g_test_background && lstrcmpiA(mode, "window");
    hook_iat("USER32.dll", "ChangeDisplaySettingsA", my_ChangeDisplaySettingsA);
    hook_iat("USER32.dll", "RegisterClassA", my_RegisterClassA);
    hook_iat("USER32.dll", "CreateWindowExA", my_CreateWindowExA);
    hook_iat("USER32.dll", "GetCursorPos", my_GetCursorPos);
    hook_iat("USER32.dll", "SetCursorPos", my_SetCursorPos);
    hook_iat("USER32.dll", "SwapMouseButton", my_SwapMouseButton);
    hook_iat("USER32.dll", "RedrawWindow", my_RedrawWindow);
    hook_iat("USER32.dll", "GetUpdateRect", my_GetUpdateRect);
    hook_iat("USER32.dll", "BeginPaint", my_BeginPaint);
    hook_iat("USER32.dll", "EndPaint", my_EndPaint);
    hook_iat("USER32.dll", "PeekMessageA", my_PeekMessageA);
}
