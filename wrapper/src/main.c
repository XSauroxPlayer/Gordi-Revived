/* Entry point of our WING32.DLL. Math.exe imports WinG from it: Windows loads it from the game folder before any code
   of the game runs. This DLL
     - is WinG (wing.c) and shows the game's 640x480 picture scaled with Direct3D 11 (present.c);
     - puts that picture in a borderless or normal window, and never changes the screen mode (window.c);
     - plays the film at the end (film.c);
     - gives the game its command line: English, and no search for the CD drive (everything is in the game folder).
   Nothing is written outside the game folder. Math.exe is unchanged, on disk and in memory. */
#include "port.h"
#include <mmsystem.h>
#include <stdlib.h>

char g_game_dir[MAX_PATH], g_ini[MAX_PATH];

BOOL env_on(const char *name)
{
    char v[8];
    DWORD n = GetEnvironmentVariableA(name, v, sizeof v);
    return n && !(n == 1 && v[0] == '0');
}

int ini_int(const char *section, const char *key, int def)
{
    return GetPrivateProfileIntA(section, key, def, g_ini);
}

/* ---- imports ---- */

/* Math.exe has no table of import names beside the addresses (Delphi): once Windows has filled the addresses in, the
   names are only in the file. This is the file mapped as an image that Windows leaves alone. */
static const BYTE *g_names;

int hook_iat(const char *dll, const char *fn, void *repl)
{
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    if (!g_names) return 0;
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(g_names + ((const IMAGE_DOS_HEADER *)g_names)->e_lfanew);
    DWORD imports = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    int n = 0;
    for (const IMAGE_IMPORT_DESCRIPTOR *d = (const IMAGE_IMPORT_DESCRIPTOR *)(g_names + imports); d->Name; d++) {
        if (lstrcmpiA((const char *)g_names + d->Name, dll)) continue;     /* a DLL has more than one entry */
        const IMAGE_THUNK_DATA *name = (const IMAGE_THUNK_DATA *)(g_names + d->FirstThunk);
        IMAGE_THUNK_DATA *addr = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; name->u1.AddressOfData; name++, addr++) {
            if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal) ||
                lstrcmpA((const char *)((const IMAGE_IMPORT_BY_NAME *)(g_names + name->u1.AddressOfData))->Name, fn))
                continue;
            DWORD old;
            VirtualProtect(addr, sizeof *addr, PAGE_READWRITE, &old);
            addr->u1.Function = (ULONG_PTR)repl;
            VirtualProtect(addr, sizeof *addr, old, &old);
            n++;
        }
    }
    if (!n) log_line("hook: %s!%s not imported", dll, fn);
    return n;
}

static void map_names(const char *exe)
{
    HANDLE f = CreateFileA(exe, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    HANDLE m = CreateFileMappingA(f, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    if (m) g_names = MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0);
    if (!g_names) log_line("the exe's import names: error %lu", GetLastError());
    if (m) CloseHandle(m);
    CloseHandle(f);
}

/* ---- the game's command line and files ---- */

/* The game wants its data files on a CD: a CD-ROM drive without free space. Elsewhere it shows "CD Error !" and turns
   its debug mode on. Nothing else in it asks for these two. */
static BOOL WINAPI my_GetDiskFreeSpaceA(LPCSTR root, LPDWORD per_cluster, LPDWORD per_sector, LPDWORD free_clusters,
                                        LPDWORD clusters)
{
    (void)root;
    *per_cluster = 1;
    *per_sector = 2048;
    *free_clusters = 0;
    *clusters = 333000;
    return TRUE;
}

static UINT WINAPI my_GetDriveTypeA(LPCSTR root)
{
    (void)root;
    return DRIVE_CDROM;
}

/* The language, as the CD's launcher passed it. */
static LPSTR WINAPI my_GetCommandLineA(void)
{
    static char line[2048];
    if (!line[0]) {
        lstrcpynA(line, GetCommandLineA(), sizeof line - 32);
        if (!strstr(line, "/lng:")) lstrcatA(line, " /lng:eng");
        log_line("command line: %s", line);
    }
    return line;
}

static HANDLE WINAPI my_CreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD how,
                                    DWORD attr, HANDLE tmpl)
{
    HANDLE f = CreateFileA(name, access, share, sa, how, attr, tmpl);
    log_debug("file %s, access %lx, how %lu: %s", name, access, how, f == INVALID_HANDLE_VALUE ? "no" : "ok");
    return f;
}

/* A bare name would be a file in the Windows folder. */
static BOOL WINAPI my_WritePrivateProfileStringA(LPCSTR section, LPCSTR key, LPCSTR value, LPCSTR file)
{
    char path[MAX_PATH];
    if (file && !strchr(file, '\\')) {
        wsprintfA(path, "%s\\%s", g_game_dir, file);
        file = path;
    }
    log_debug("ini %s [%s] %s = %s", file, section, key ? key : "", value ? value : "");
    return WritePrivateProfileStringA(section, key, value, file);
}

/* ---- crashes ---- */

static LONG WINAPI on_crash(EXCEPTION_POINTERS *e)
{
    HMODULE m = NULL;
    char name[MAX_PATH] = "?";
    const EXCEPTION_RECORD *r = e->ExceptionRecord;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           r->ExceptionAddress, &m))
        GetModuleFileNameA(m, name, sizeof name);
    log_line("CRASH: exception 0x%08lX at %p (%s+0x%lx), access %lu at %p", r->ExceptionCode, r->ExceptionAddress,
             strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name, (DWORD)((BYTE *)r->ExceptionAddress - (BYTE *)m),
             r->NumberParameters >= 2 ? (DWORD)r->ExceptionInformation[0] : 0,
             r->NumberParameters >= 2 ? (void *)r->ExceptionInformation[1] : NULL);
    if (g_test_background) TerminateProcess(GetCurrentProcess(), r->ExceptionCode);
    return EXCEPTION_CONTINUE_SEARCH;
}

/* ---- start ---- */

static void start(void)
{
    char exe[MAX_PATH], path[MAX_PATH], v[16];
    GetModuleFileNameA(NULL, exe, MAX_PATH);
    lstrcpyA(g_game_dir, exe);
    *strrchr(g_game_dir, '\\') = 0;
    wsprintfA(g_ini, "%s\\GordiRevived.ini", g_game_dir);
    g_log_level = GetEnvironmentVariableA("GORDI_LOG_LEVEL", v, sizeof v) ? atoi(v) : ini_int("debug", "log_level", 1);
    wsprintfA(path, "%s\\GordiRevived.log", g_game_dir);
    if (g_log_level > 0) log_open(path);
    log_line("Gordi and the Math Invaders - Revived, %s", g_game_dir);
    SetUnhandledExceptionFilter(on_crash);
    SetCurrentDirectoryA(g_game_dir);

    /* a sharp picture on scaled displays (the system would stretch a 96 dpi window) */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    timeBeginPeriod(1);
    SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED);

    map_names(exe);
    test_init();
    present_config();
    window_hook();
    film_hook();
    test_hook();
    hook_iat("KERNEL32.dll", "GetDiskFreeSpaceA", my_GetDiskFreeSpaceA);
    hook_iat("KERNEL32.dll", "GetDriveTypeA", my_GetDriveTypeA);
    hook_iat("KERNEL32.dll", "GetCommandLineA", my_GetCommandLineA);
    hook_iat("KERNEL32.dll", "WritePrivateProfileStringA", my_WritePrivateProfileStringA);
    if (g_log_level >= 2) hook_iat("KERNEL32.dll", "CreateFileA", my_CreateFileA);
    watchdog_init();
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        start();
    }
    return TRUE;
}
