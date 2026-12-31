/* WinG (WING32.DLL) for Math.exe. The game draws in 640x480 8-bit WinG bitmaps (two pages), also with GDI text,
   and copies the changed rectangles to its window with WinGBitBlt inside WM_PAINT: its own mouse cursor is drawn in
   the bitmap before those copies and taken out after them. WinG on Windows NT was a DIB section in a memory DC, and
   so it is here; the window is a copy of ours (g_screen), shown scaled at the end of each WM_PAINT (present.c). */
#include "port.h"

static HDC g_page;                      /* the DC of the page shown last: its color table is the palette */
static BYTE g_screen[GAME_W * GAME_H];  /* what the game's window shows */

BOOL WINAPI WinGRecommendDIBFormat(BITMAPINFO *bi)
{
    if (!bi) return FALSE;
    ZeroMemory(&bi->bmiHeader, sizeof bi->bmiHeader);
    bi->bmiHeader.biSize = sizeof bi->bmiHeader;
    bi->bmiHeader.biWidth = 1;
    bi->bmiHeader.biHeight = -1;        /* top-down is the fast way */
    bi->bmiHeader.biPlanes = 1;
    bi->bmiHeader.biBitCount = 8;
    bi->bmiHeader.biCompression = BI_RGB;
    return TRUE;
}

HDC WINAPI WinGCreateDC(void)
{
    return CreateCompatibleDC(NULL);
}

HBITMAP WINAPI WinGCreateBitmap(HDC dc, const BITMAPINFO *bi, void **bits)
{
    void *p = NULL;
    HBITMAP bmp = CreateDIBSection(dc, bi, DIB_RGB_COLORS, &p, NULL, 0);
    if (bits) *bits = p;
    const BITMAPINFOHEADER *h = &bi->bmiHeader;
    log_line("WinGCreateBitmap %ldx%ld, %d bits: %p", h->biWidth, h->biHeight, h->biBitCount, (void *)bmp);
    return bmp;
}

UINT WINAPI WinGSetDIBColorTable(HDC dc, UINT start, UINT n, const RGBQUAD *colors)
{
    return SetDIBColorTable(dc, start, n, colors);
}

BOOL WINAPI WinGBitBlt(HDC dst, int dx, int dy, int w, int h, HDC src, int sx, int sy)
{
    DIBSECTION ds;
    BOOL page = GetObjectA(GetCurrentObject(src, OBJ_BITMAP), sizeof ds, &ds) == sizeof ds && ds.dsBm.bmBitsPixel == 8;
    if (!page || WindowFromDC(dst) != game_window()) {
        log_once(page ? "WinGBitBlt not to the game's window" : "WinGBitBlt not from an 8-bit page");
        return BitBlt(dst, dx, dy, w, h, src, sx, sy, SRCCOPY);
    }
    const BYTE *bits = ds.dsBm.bmBits;  /* top-down, as WinGRecommendDIBFormat asked (GetObject does not tell) */
    int pitch = ds.dsBm.bmWidthBytes;
    int left = max(0, max(-dx, -sx)), top = max(0, max(-dy, -sy));
    int right = min(w, min(GAME_W - dx, ds.dsBm.bmWidth - sx)), bottom = min(h, min(GAME_H - dy, ds.dsBm.bmHeight - sy));
    if (left >= right) return TRUE;
    GdiFlush();
    for (int y = top; y < bottom; y++)
        memcpy(g_screen + (dy + y) * GAME_W + dx + left, bits + (sy + y) * pitch + sx + left, right - left);
    g_page = src;
    return TRUE;
}

void wing_present(void)
{
    static RGBQUAD pal[256];
    if (film_playing()) {
        present_repaint(game_window());
        return;
    }
    if (g_page) GetDIBColorTable(g_page, 0, 256, pal);
    present_frame8(game_window(), g_screen, GAME_W, GAME_W, GAME_H, pal);
}
