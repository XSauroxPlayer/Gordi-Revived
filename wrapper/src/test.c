/* Test runs on a PC someone is using (tools/run_test.ps1).

   GORDI_TEST_BACKGROUND=1: the game's window is never activated, cloaked and placed past the monitors, in window
   mode; the person at the PC keeps the foreground, the keyboard and the mouse. The game is not told that it has lost
   the focus, and reads the test's mouse buttons and cursor.
   GORDI_TEST_MUTE=1: no sound, inside the process (Windows' volume mixer would remember a muted program in the
   registry): every buffer the process sends to Windows (IAudioRenderClient, which every API renders through) is
   marked silent.
   GORDI_INPUT: events separated by spaces, run by a thread of ours from the moment the game's window exists:
     <seconds>:key:<name>[:<ms held>]   <seconds>:down:<name>   <seconds>:up:<name>   <seconds>:type:<text>
     <seconds>:move:<x>,<y>   <seconds>:at:<x>,<y>[,right]   (the cursor at x, y of the game's picture, then a click)
     <seconds>:click[:right]   (at the cursor's place)
     <seconds>:press   <seconds>:release   (the left button held between the two: a drag)
     <seconds>:close   (as Alt+F4: WM_SYSCOMMAND SC_CLOSE)
     <seconds>:film:<name>   (the game's own film routine, which the story calls only at its end)
     <seconds>:focus:off   <seconds>:focus:on   (as Alt+Tab away and back: the window's messages)
   GORDI_TRACE: addresses of the game's code (hexadecimal, separated by spaces); each passage is logged with the
   registers and the top of the stack (int3 put there, then a single step over the original byte).
   names: esc enter space tab back up down left right shift ctrl alt f1..f12, a letter or a digit. */
#include "port.h"
#include <objbase.h>
#include <mmsystem.h>
#include <intrin.h>
#include <dwmapi.h>
#include <stdio.h>
#include <stdlib.h>

BOOL g_test_background;
static BOOL g_mute;
static char g_input[8192];
static HWND g_game_wnd;
static volatile BYTE g_keys[256];
static volatile LONG g_focus_off;
static POINT g_cursor = { 320, 240 };   /* the test's cursor in the game's pixels */

/* ---- the window ---- */

/* Nothing of a background test may show on the monitors. The windows are placed past them (test_place_x) and cloaked:
   Windows composes them as usual but never shows them, wherever they are. */
static void cloak(HWND w)
{
    BOOL on = TRUE;
    HRESULT hr = DwmSetWindowAttribute(w, DWMWA_CLOAK, &on, sizeof on);
    if (FAILED(hr)) log_line("test: window %p not cloaked (%08lx)", w, hr);
}

static BOOL CALLBACK guard_window(HWND w, LPARAM lp)
{
    DWORD pid, cloaked = 0;
    RECT r;
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(w)) return TRUE;
    if (!GetWindowRect(w, &r) || IsRectEmpty(&r) || !MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) return TRUE;
    DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
    char cls[64] = "";
    GetClassNameA(w, cls, sizeof cls);
    ShowWindowAsync(w, SW_HIDE);
    log_line("test: WINDOW ON THE MONITOR: %p %s style %08lx at %ld,%ld %ldx%ld, cloaked %lu; the run ends here", w, cls,
             GetWindowLongA(w, GWL_STYLE), r.left, r.top, r.right - r.left, r.bottom - r.top, cloaked);
    TerminateProcess(GetCurrentProcess(), 0xE1);
    return FALSE;
}

/* The last defence: a window of ours over a monitor ends the run at once. */
static DWORD WINAPI guard_thread(void *arg)
{
    for (;; Sleep(5)) EnumWindows(guard_window, 0);
}

/* The activation messages the game does not get. */
#define WM_TEST_FILM (WM_APP + 77)

/* Math.exe 0040d340: plays a film, name as a Pascal string in eax; returns when it ends or a key is pressed */
static void play_film(const char *name)
{
    static char pname[256];
    pname[0] = (char)lstrlenA(name);
    lstrcpynA(pname + 1, name, 255);
    log_line("test: film %s", name);
    __asm {
        push ebx
        push esi
        push edi
        lea eax, pname
        mov ecx, 0x40d340
        call ecx
        pop edi
        pop esi
        pop ebx
    }
    log_line("test: film routine back");
}

BOOL test_message(UINT msg, WPARAM wp, LRESULT *result)
{
    if (msg == WM_TEST_FILM && g_test_background) {
        play_film((const char *)wp);
        *result = 0;
        return TRUE;
    }
    if (!g_test_background) return FALSE;
    *result = msg == WM_MOUSEACTIVATE ? MA_NOACTIVATE : msg == WM_NCACTIVATE;
    if (msg == WM_MOUSEACTIVATE) return TRUE;
    return !g_focus_off && ((msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE) || (msg == WM_ACTIVATEAPP && !wp) ||
                            msg == WM_KILLFOCUS || (msg == WM_NCACTIVATE && !wp));
}

static BOOL WINAPI my_ShowWindow(HWND hwnd, int cmd)
{
    return ShowWindow(hwnd, cmd == SW_HIDE || cmd == SW_MINIMIZE ? cmd : SW_SHOWNA);
}

/* How far right the game's window goes in background tests: past every monitor, so the person at the PC never sees it.
   The frames are taken from the game's picture, not from the screen. */
int test_place_x(int x)
{
    int right = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    if (!g_test_background || x >= right) return x;
    return x + GetSystemMetrics(SM_CXVIRTUALSCREEN) + 64;
}

static SHORT WINAPI my_GetAsyncKeyState(int vk) { return vk >= 0 && vk < 256 && g_keys[vk] ? (SHORT)0x8000 : 0; }

/* the game's message boxes would take the foreground: logged and answered */
static int WINAPI my_MessageBoxA(HWND hwnd, LPCSTR text, LPCSTR caption, UINT type)
{
    log_line("test: message box \"%s\": \"%s\" type %x from %p (answered OK/No)", caption ? caption : "",
             text ? text : "", type, _ReturnAddress());
    return (type & 0xf) == MB_YESNO || (type & 0xf) == MB_YESNOCANCEL ? IDNO : IDOK;
}

BOOL test_cursor(POINT *p)
{
    if (g_test_background) *p = g_cursor;
    return g_test_background;
}

BOOL test_set_cursor(POINT p)
{
    if (g_test_background) g_cursor = p;
    return g_test_background;
}

/* ---- the input thread ---- */

static void post_mouse(UINT msg)
{
    POINT p = window_from_game(g_cursor);
    PostMessageA(g_game_wnd, msg, g_keys[VK_LBUTTON] ? MK_LBUTTON : g_keys[VK_RBUTTON] ? MK_RBUTTON : 0,
                 MAKELPARAM(p.x, p.y));
}

static void button(BOOL right, BOOL down)
{
    g_keys[right ? VK_RBUTTON : VK_LBUTTON] = (BYTE)down;
    post_mouse(right ? (down ? WM_RBUTTONDOWN : WM_RBUTTONUP) : (down ? WM_LBUTTONDOWN : WM_LBUTTONUP));
}

static void click(BOOL right)
{
    button(right, TRUE);
    Sleep(120);
    button(right, FALSE);
}

static int key_code(const char *name)
{
    static const struct { const char *name; int vk; } keys[] = {
        { "left", VK_LEFT }, { "right", VK_RIGHT }, { "up", VK_UP }, { "down", VK_DOWN }, { "shift", VK_LSHIFT },
        { "space", VK_SPACE }, { "enter", VK_RETURN }, { "esc", VK_ESCAPE }, { "tab", VK_TAB }, { "ctrl", VK_LCONTROL },
        { "alt", VK_LMENU }, { "back", VK_BACK }, { "+", VK_ADD },
    };
    for (int i = 0; i < ARRAYSIZE(keys); i++)
        if (!lstrcmpiA(name, keys[i].name)) return keys[i].vk;
    if ((name[0] == 'f' || name[0] == 'F') && atoi(name + 1) >= 1 && atoi(name + 1) <= 12) return VK_F1 + atoi(name + 1) - 1;
    if (name[0] && !name[1]) return (BYTE)(ULONG_PTR)CharUpperA((LPSTR)(ULONG_PTR)(BYTE)name[0]);
    return 0;
}

static void post_key(int vk, BOOL down)
{
    UINT sc = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
    BOOL ext = vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN;
    g_keys[vk] = (BYTE)down;
    LPARAM lp = 1 | (sc << 16) | (ext ? 1 << 24 : 0) | (!down ? 3u << 30 : 0);
    UINT msg = vk == VK_LMENU || g_keys[VK_LMENU] ? (down ? WM_SYSKEYDOWN : WM_SYSKEYUP) : (down ? WM_KEYDOWN : WM_KEYUP);
    PostMessageA(g_game_wnd, msg, vk, lp);
}

static void press(int vk, int ms)
{
    post_key(vk, TRUE);
    Sleep(ms);
    post_key(vk, FALSE);
}

static DWORD WINAPI input_thread(void *arg)
{
    DWORD start = GetTickCount();
    char *ctx = NULL;
    for (char *ev = strtok_s(g_input, " ", &ctx); ev; ev = strtok_s(NULL, " ", &ctx)) {
        char kind[16] = "", what[64] = "";
        double at = 0;
        int ms = 120;
        if (sscanf(ev, "%lf:%15[a-z]:%63[^ ]", &at, kind, what) < 2) {
            log_line("test: bad input event '%s'", ev);
            continue;
        }
        DWORD due = start + (DWORD)(at * 1000);
        while ((LONG)(GetTickCount() - due) < 0) Sleep(10);
        if (!lstrcmpA(kind, "move") || !lstrcmpA(kind, "at")) {
            char which[16] = "";
            sscanf(what, "%ld,%ld,%15s", &g_cursor.x, &g_cursor.y, which);
            post_mouse(WM_MOUSEMOVE);
            if (kind[0] == 'a') {
                Sleep(150);
                click(!lstrcmpA(which, "right"));
            }
            log_line("test: %s %ld,%ld %s", kind, g_cursor.x, g_cursor.y, which);
        } else if (!lstrcmpA(kind, "close")) {        /* as Alt+F4: what DefWindowProc does with it */
            PostMessageA(g_game_wnd, WM_SYSCOMMAND, SC_CLOSE, 0);
            log_line("test: close");
        } else if (!lstrcmpA(kind, "click")) {
            click(!lstrcmpA(what, "right"));
            log_line("test: click %s", what);
        } else if (!lstrcmpA(kind, "press") || !lstrcmpA(kind, "release")) {
            button(FALSE, kind[0] == 'p');
            log_line("test: %s", kind);
        } else if (!lstrcmpA(kind, "film")) {
            static char film[64];
            lstrcpynA(film, what, sizeof film);
            PostMessageA(g_game_wnd, WM_TEST_FILM, (WPARAM)film, 0);
        } else if (!lstrcmpA(kind, "focus")) {
            HWND hwnd = g_game_wnd;
            if (!lstrcmpA(what, "off")) {
                g_focus_off = 1;
                PostMessageW(hwnd, WM_NCACTIVATE, FALSE, 0);
                PostMessageW(hwnd, WM_ACTIVATE, WA_INACTIVE, 0);
                PostMessageW(hwnd, WM_ACTIVATEAPP, FALSE, 0);
                PostMessageW(hwnd, WM_KILLFOCUS, 0, 0);
            } else {
                g_focus_off = 0;
                if (IsIconic(hwnd)) ShowWindowAsync(hwnd, SW_SHOWNOACTIVATE);   /* the click on the taskbar */
                PostMessageW(hwnd, WM_ACTIVATEAPP, TRUE, 0);
                PostMessageW(hwnd, WM_NCACTIVATE, TRUE, 0);
                PostMessageW(hwnd, WM_ACTIVATE, WA_ACTIVE, 0);
                PostMessageW(hwnd, WM_SETFOCUS, 0, 0);
            }
            log_line("test: focus %s", what);
        } else if (!lstrcmpA(kind, "key") || !lstrcmpA(kind, "down") || !lstrcmpA(kind, "up")) {
            char name[16] = "";
            sscanf(what, "%15[^:]:%d", name, &ms);
            int vk = key_code(name);
            if (!vk) {
                log_line("test: unknown key '%s'", name);
                continue;
            }
            if (kind[0] == 'k') press(vk, ms);
            else post_key(vk, kind[0] == 'd');
            log_line("test: %s %s", kind, what);
        } else if (!lstrcmpA(kind, "type")) {
            for (char *c = what; *c; c++) {
                char one[2] = { *c, 0 };
                int vk = key_code(one);
                if (vk) press(vk, 60);
                Sleep(60);
            }
            log_line("test: typed %s", what);
        } else log_line("test: unknown event '%s'", ev);
    }
    return 0;
}

void test_window(HWND w)
{
    g_game_wnd = w;
    if (g_test_background) {
        cloak(w);
        SetWindowPos(w, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    if (g_input[0]) CloseHandle(CreateThread(NULL, 0, input_thread, NULL, 0, NULL));
}

/* ---- the sound ---- */

#define AUDCLNT_BUFFERFLAGS_SILENT 2   /* audioclient.h */
#define VCALL(obj, slot, type) ((type)(*(void ***)(obj))[slot])
enum { RENDER_GET_BUFFER = 3, RENDER_RELEASE_BUFFER = 4 };    /* IAudioRenderClient */

static const GUID CLSID_DeviceEnumerator = { 0xbcde0395, 0xe52f, 0x467c, { 0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e } };
static const GUID IID_DeviceEnumerator = { 0xa95664d2, 0x9614, 0x4f35, { 0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6 } };
static const GUID IID_AudioClient = { 0x1cb9ad4c, 0xdbfa, 0x4c32, { 0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2 } };
static const GUID IID_RenderClient = { 0xf294acfc, 0x3146, 0x4483, { 0xa7, 0xbf, 0xad, 0xdc, 0xa7, 0xc2, 0x60, 0xe2 } };

static HRESULT (WINAPI *real_GetBuffer)(void *client, UINT32 frames, BYTE **data);
static HRESULT (WINAPI *real_ReleaseBuffer)(void *client, UINT32 frames, DWORD flags);
static BYTE *g_audio_data;              /* the last buffer given out (one audio thread) */
static LONG g_audio_buffers, g_audio_audible;

static HRESULT WINAPI my_GetBuffer(void *client, UINT32 frames, BYTE **data)
{
    HRESULT hr = real_GetBuffer(client, frames, data);
    g_audio_data = SUCCEEDED(hr) && data ? *data : NULL;
    return hr;
}

/* Silenced, after a look at whether there was sound in it (at least 2 bytes a frame). */
static HRESULT WINAPI my_ReleaseBuffer(void *client, UINT32 frames, DWORD flags)
{
    if (g_audio_data && frames && !(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
        BOOL audible = FALSE;
        for (UINT32 i = 0; i < frames * 2 && !audible; i++) audible = g_audio_data[i] != 0;
        LONG n = ++g_audio_buffers, a = g_audio_audible += audible;
        static BOOL heard;
        if (audible && !heard) {
            heard = TRUE;
            log_line("test: the game's first sound");
        }
        if (n % 2000 == 0) {
            log_line("test: sound in %ld of the last 2000 buffers", a);
            g_audio_audible = 0;
        }
    }
    g_audio_data = NULL;
    return real_ReleaseBuffer(client, frames, flags | AUDCLNT_BUFFERFLAGS_SILENT);
}

/* A render client of our own shows audioses.dll's vtable, which every render client of the process shares. Run on a
   thread of its own: COM is not for DllMain. */
static DWORD WINAPI silence_output(void *arg)
{
    IUnknown *en = NULL, *dev = NULL, *ac = NULL, *rc = NULL;
    WAVEFORMATEX *fmt = NULL;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    HRESULT hr = CoCreateInstance(&CLSID_DeviceEnumerator, NULL, CLSCTX_ALL, &IID_DeviceEnumerator, (void **)&en);
    if (SUCCEEDED(hr))   /* IMMDeviceEnumerator::GetDefaultAudioEndpoint(eRender, eConsole) */
        hr = VCALL(en, 4, HRESULT (WINAPI *)(void *, int, int, void **))(en, 0, 0, (void **)&dev);
    if (SUCCEEDED(hr))   /* IMMDevice::Activate */
        hr = VCALL(dev, 3, HRESULT (WINAPI *)(void *, const GUID *, DWORD, void *, void **))(dev, &IID_AudioClient,
                                                                                         CLSCTX_ALL, NULL, (void **)&ac);
    if (SUCCEEDED(hr))   /* IAudioClient::GetMixFormat */
        hr = VCALL(ac, 8, HRESULT (WINAPI *)(void *, WAVEFORMATEX **))(ac, &fmt);
    if (SUCCEEDED(hr))   /* IAudioClient::Initialize (shared, 1 s) */
        hr = VCALL(ac, 3, HRESULT (WINAPI *)(void *, int, DWORD, LONGLONG, LONGLONG, const WAVEFORMATEX *,
                                              const GUID *))(ac, 0, 0, 10000000, 0, fmt, NULL);
    if (SUCCEEDED(hr))   /* IAudioClient::GetService */
        hr = VCALL(ac, 14, HRESULT (WINAPI *)(void *, const GUID *, void **))(ac, &IID_RenderClient, (void **)&rc);
    if (SUCCEEDED(hr)) {
        void **vtbl = *(void ***)rc;
        DWORD old;
        if (vtbl[RENDER_RELEASE_BUFFER] != my_ReleaseBuffer &&
            VirtualProtect(&vtbl[RENDER_GET_BUFFER], 2 * sizeof *vtbl, PAGE_READWRITE, &old)) {
            real_GetBuffer = vtbl[RENDER_GET_BUFFER];
            real_ReleaseBuffer = vtbl[RENDER_RELEASE_BUFFER];
            vtbl[RENDER_GET_BUFFER] = my_GetBuffer;
            vtbl[RENDER_RELEASE_BUFFER] = my_ReleaseBuffer;
            VirtualProtect(&vtbl[RENDER_GET_BUFFER], 2 * sizeof *vtbl, old, &old);
        }
    }
    if (fmt) CoTaskMemFree(fmt);
    if (rc) rc->lpVtbl->Release(rc);
    if (ac) ac->lpVtbl->Release(ac);
    if (dev) dev->lpVtbl->Release(dev);
    if (en) en->lpVtbl->Release(en);
    log_line("test: the process's sound output is silenced (%08lx)", hr);
    CoUninitialize();
    return 0;
}

void test_hook(void)
{
    if (!g_test_background) return;
    hook_iat("USER32.dll", "ShowWindow", my_ShowWindow);
    hook_iat("USER32.dll", "GetAsyncKeyState", my_GetAsyncKeyState);
    hook_iat("USER32.dll", "MessageBoxA", my_MessageBoxA);
}

/* ---- the trace ---- */

static struct { BYTE *at, was; } g_trace[32];
static int g_ntrace;
static __declspec(thread) BYTE *t_step;     /* the address being stepped over */

static void trace_put(BYTE *at, BYTE b)
{
    DWORD old;
    VirtualProtect(at, 1, PAGE_EXECUTE_READWRITE, &old);
    *at = b;
    VirtualProtect(at, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 1);
}

static LONG CALLBACK trace_veh(EXCEPTION_POINTERS *e)
{
    CONTEXT *c = e->ContextRecord;
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_SINGLE_STEP && t_step) {
        trace_put(t_step, 0xcc);
        t_step = NULL;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_BREAKPOINT) return EXCEPTION_CONTINUE_SEARCH;
    for (int i = 0; i < g_ntrace; i++) {
        BYTE *at = g_trace[i].at;
        if (e->ExceptionRecord->ExceptionAddress != at) continue;
        const DWORD *s = (const DWORD *)c->Esp;
        log_line("trace %p | eax %08lx ebx %08lx ecx %08lx edx %08lx esi %08lx edi %08lx | %08lx %08lx %08lx %08lx %08lx",
                at, c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, s[0], s[1], s[2], s[3], s[4]);
        trace_put(at, g_trace[i].was);
        c->Eip = (DWORD)(ULONG_PTR)at;
        c->EFlags |= 0x100;
        t_step = at;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void trace_init(void)
{
    char v[512];
    if (!GetEnvironmentVariableA("GORDI_TRACE", v, sizeof v)) return;
    AddVectoredExceptionHandler(1, trace_veh);
    for (char *p = v, *end; g_ntrace < 32; p = end) {
        BYTE *at = (BYTE *)(ULONG_PTR)strtoul(p, &end, 16);
        if (end == p) break;
        g_trace[g_ntrace].at = at;
        g_trace[g_ntrace++].was = *at;
        trace_put(at, 0xcc);
    }
}

void test_init(void)
{
    g_test_background = env_on("GORDI_TEST_BACKGROUND");
    g_mute = env_on("GORDI_TEST_MUTE");
    trace_init();
    GetEnvironmentVariableA("GORDI_INPUT", g_input, sizeof g_input);
    if (g_test_background || g_mute) log_line("test: background %d, mute %d", g_test_background, g_mute);
    /* no "stopped working" box from Windows on the person's screen if the game crashes in a test */
    if (g_test_background) SetErrorMode(GetErrorMode() | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    if (g_test_background) CloseHandle(CreateThread(NULL, 0, guard_thread, NULL, 0, NULL));
    if (g_mute) CloseHandle(CreateThread(NULL, 0, silence_output, NULL, 0, NULL));
}
