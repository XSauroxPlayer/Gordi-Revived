/* Gordi and the Math Invaders - Revived: shared declarations of our WING32.DLL */
#pragma once
#define COBJMACROS
#include <windows.h>
#include "log.h"

#define GAME_W 640                      /* the game's picture, 8 bits a pixel */
#define GAME_H 480

extern char g_game_dir[MAX_PATH];       /* folder of Math.exe, no trailing backslash */
extern char g_ini[MAX_PATH];            /* GordiRevived.ini next to the game */

/* main.c */
int hook_iat(const char *dll, const char *fn, void *repl);  /* every import of dll!fn in Math.exe; how many */
BOOL env_on(const char *name);          /* an environment variable set to something other than 0 */
int ini_int(const char *section, const char *key, int def);

/* window.c: the game's window, larger than the 640x480 the game believes in */
void window_hook(void);
HWND game_window(void);
POINT window_to_game(POINT client);     /* client coordinates <-> pixels of the game's picture */
POINT window_from_game(POINT game);

/* wing.c */
void wing_present(void);                /* shows what the game has copied to its window */

/* film.c: FINALE.AVI, played by the game with MCI commands */
void film_hook(void);
void film_tick(void);                   /* from the message loop: shows the frame that is due */
BOOL film_playing(void);

/* present.c: shows an 8-bit picture scaled into a window with Direct3D 11 (GDI if that fails) */
void present_config(void);
void present_frame8(HWND hwnd, const BYTE *px, int pitch, int w, int h, const RGBQUAD pal[256]);
void present_next_filter(void);         /* F6: the next [display] filter */
void present_repaint(HWND hwnd);        /* shows the last frame again */
void present_window_gone(HWND hwnd);    /* the window is destroyed: let go of its swap chain */
RECT present_rect(HWND hwnd);           /* where the picture is in the window's client area */
void window_client_size(HMONITOR mon, int *cw, int *ch);    /* the picture's size in window mode */

/* test.c: background test runs (GORDI_TEST_BACKGROUND=1, GORDI_TEST_MUTE=1, GORDI_INPUT=...) */
extern BOOL g_test_background;
void test_init(void);
void test_hook(void);
void test_window(HWND w);               /* the game's window exists: hidden from the user, the test input may start */
int test_place_x(int x);                /* background tests: windows go past every monitor */
BOOL test_message(UINT msg, WPARAM wp, LRESULT *result);    /* TRUE: the game is not told (loss of focus) */
BOOL test_cursor(POINT *p);             /* tests: the cursor in the game's pixels */
BOOL test_set_cursor(POINT p);

/* watchdog.c: GORDI_WATCHDOG, where the main thread hangs */
extern volatile LONG g_frames;          /* frames shown */
void watchdog_init(void);
void watchdog_frame(void);
