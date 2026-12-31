/* FINALE.AVI, the film at the end of the game: the game plays it with MCI commands (open, window, put, play, stop,
   close) and waits for the notification of each. Windows' player would draw it unscaled in the game's window; here
   the film (640x480, Microsoft RLE 8 bits, PCM sound) is decoded into a picture of ours and shown as the game's. */
#include "port.h"
#include <mmsystem.h>
#include <digitalv.h>
#include <stdlib.h>

#define FILM_ID 0x4731                  /* our MCI device number */

static struct {
    BYTE *file;                         /* the whole AVI */
    const BYTE **chunks;                /* the video chunks, header included */
    int frames, shown;                  /* shown: frames already decoded */
    DWORD us_per_frame;
    BYTE *sound;
    DWORD sound_bytes, bytes_per_s;
    HWAVEOUT wave;
    WAVEHDR hdr;
    DWORD start;
    BOOL playing;
    RGBQUAD pal[256];
    BYTE px[GAME_W * GAME_H];
} film;

BOOL film_playing(void) { return film.playing; }

static DWORD u32(const BYTE *p) { return *(const UNALIGNED DWORD *)p; }

static void film_close(void)
{
    if (film.wave) {
        waveOutReset(film.wave);
        waveOutUnprepareHeader(film.wave, &film.hdr, sizeof film.hdr);
        waveOutClose(film.wave);
    }
    free(film.file);
    free((void *)film.chunks);
    free(film.sound);
    ZeroMemory(&film, sizeof film);
}

static BOOL film_open(const char *path)
{
    film_close();
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    DWORD size = GetFileSize(f, NULL), got = 0;
    film.file = malloc(size + 8);
    BOOL ok = film.file && ReadFile(f, film.file, size, &got, NULL) && got == size && size > 32;
    CloseHandle(f);
    if (!ok) return FALSE;
    film.chunks = malloc(sizeof *film.chunks * (size / 8 < 100000 ? size / 8 : 100000));
    film.sound = malloc(size);
    WAVEFORMATEX wf = { 0 };
    const BYTE *end = film.file + size, *type = NULL;
    /* lists are entered, so every chunk comes by in file order */
    for (const BYTE *p = film.file + 12; p + 8 <= end;) {
        DWORD n = u32(p + 4);
        if (!memcmp(p, "LIST", 4)) { p += 12; continue; }
        if (n > (DWORD)(end - p - 8)) break;
        if (!memcmp(p, "avih", 4)) film.us_per_frame = u32(p + 8);
        else if (!memcmp(p, "strh", 4)) type = p + 8;
        else if (!memcmp(p, "strf", 4) && type && !memcmp(type, "vids", 4)) {
            const BITMAPINFOHEADER *bi = (const BITMAPINFOHEADER *)(p + 8);
            if (bi->biWidth != GAME_W || bi->biHeight != GAME_H || bi->biBitCount != 8 || bi->biCompression != BI_RLE8) {
                log_line("film: %ldx%ld, %d bits, compression %lx: unknown", bi->biWidth, bi->biHeight, bi->biBitCount,
                         bi->biCompression);
                return FALSE;
            }
            memcpy(film.pal, p + 8 + bi->biSize, min(sizeof film.pal, n - bi->biSize));
        } else if (!memcmp(p, "strf", 4)) memcpy(&wf, p + 8, min(n, 16));
        else if ((!memcmp(p, "00dc", 4) || !memcmp(p, "00db", 4)) && film.frames < 100000)
            film.chunks[film.frames++] = p;
        else if (!memcmp(p, "01wb", 4)) {
            memcpy(film.sound + film.sound_bytes, p + 8, n);
            film.sound_bytes += n;
        }
        p += 8 + n + (n & 1);
    }
    if (!film.frames || !film.us_per_frame) return FALSE;
    film.bytes_per_s = wf.nAvgBytesPerSec;
    if (film.sound_bytes && waveOutOpen(&film.wave, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) film.wave = NULL;
    log_line("film: %s, %d frames of %lu us, %lu bytes of sound%s", path, film.frames, film.us_per_frame,
             film.sound_bytes, film.wave ? "" : " (no sound device)");
    return TRUE;
}

/* Microsoft RLE, 8 bits: rows from the bottom up, on top of the frame before */
static void decode(const BYTE *s, DWORD n)
{
    const BYTE *end = s + n;
    if (n == GAME_W * GAME_H) {         /* a frame stored as it is */
        for (int y = 0; y < GAME_H; y++) memcpy(film.px + (GAME_H - 1 - y) * GAME_W, s + y * GAME_W, GAME_W);
        return;
    }
    int x = 0, y = GAME_H - 1;
    while (s + 2 <= end && y >= 0) {
        BYTE count = s[0], v = s[1];
        s += 2;
        if (count) {
            for (; count; count--, x++) if (x < GAME_W) film.px[y * GAME_W + x] = v;
        } else if (v == 0) {            /* end of the row */
            x = 0;
            y--;
        } else if (v == 1) return;      /* end of the frame */
        else if (v == 2) {              /* move */
            if (s + 2 > end) return;
            x += s[0];
            y -= s[1];
            s += 2;
        } else {                        /* v pixels as they are, padded to 16 bits */
            if (s + v > end) return;
            for (int i = 0; i < v; i++, x++) if (x < GAME_W) film.px[y * GAME_W + x] = s[i];
            s += v + (v & 1);
        }
    }
}

static void notify(DWORD_PTR flags, const MCI_GENERIC_PARMS *p)
{
    if ((flags & MCI_NOTIFY) && p) PostMessageA((HWND)p->dwCallback, MM_MCINOTIFY, MCI_NOTIFY_SUCCESSFUL, FILM_ID);
}

static MCI_GENERIC_PARMS g_play;        /* who waits for the end */

void film_tick(void)
{
    if (!film.playing) return;
    DWORD ms = timeGetTime() - film.start;
    if (film.wave) {                    /* the sound is the clock; it ends a little before the pictures */
        MMTIME t = { TIME_BYTES };
        if (!(film.hdr.dwFlags & WHDR_DONE) && waveOutGetPosition(film.wave, &t, sizeof t) == MMSYSERR_NOERROR &&
            t.wType == TIME_BYTES && film.bytes_per_s) {
            ms = MulDiv(t.u.cb, 1000, film.bytes_per_s);
            film.start = timeGetTime() - ms;
        }
    }
    int due = (int)((ULONGLONG)ms * 1000 / film.us_per_frame) + 1;
    BOOL drawn = FALSE;
    for (; film.shown < due && film.shown < film.frames; film.shown++, drawn = TRUE)
        decode(film.chunks[film.shown] + 8, u32(film.chunks[film.shown] + 4));
    if (drawn) present_frame8(game_window(), film.px, GAME_W, GAME_W, GAME_H, film.pal);
    if (due > film.frames) {
        log_line("film: end");
        film.playing = FALSE;
        notify(MCI_NOTIFY, &g_play);
    }
}

static MCIERROR WINAPI my_mciSendCommandA(MCIDEVICEID id, UINT msg, DWORD_PTR flags, DWORD_PTR param)
{
    log_debug("MCI %u: %x flags %x", id, msg, (unsigned)flags);
    if (msg == MCI_OPEN && !(flags & MCI_OPEN_TYPE_ID)) {
        MCI_OPEN_PARMSA *o = (MCI_OPEN_PARMSA *)param;
        const char *path = flags & MCI_OPEN_ELEMENT ? o->lpstrElementName : o->lpstrDeviceType;
        const char *ext = path ? strrchr(path, '.') : NULL;
        if (ext && !lstrcmpiA(ext, ".avi") && film_open(path)) {
            o->wDeviceID = FILM_ID;
            notify(flags, (MCI_GENERIC_PARMS *)param);
            return 0;
        }
    }
    if (id != FILM_ID) return mciSendCommandA(id, msg, flags, param);
    switch (msg) {
    case MCI_PLAY:
        if (film.wave) {
            film.hdr.lpData = (LPSTR)film.sound;
            film.hdr.dwBufferLength = film.sound_bytes;
            waveOutPrepareHeader(film.wave, &film.hdr, sizeof film.hdr);
            waveOutWrite(film.wave, &film.hdr, sizeof film.hdr);
        }
        film.start = timeGetTime();
        film.shown = 0;
        film.playing = TRUE;
        g_play = *(MCI_GENERIC_PARMS *)param;
        return 0;                       /* notified at the end (film_tick) */
    case MCI_STOP:
        film.playing = FALSE;
        if (film.wave) waveOutReset(film.wave);
        break;
    case MCI_CLOSE:
        film_close();
        break;
    }
    notify(flags, (MCI_GENERIC_PARMS *)param);
    return 0;
}

void film_hook(void)
{
    hook_iat("WINMM.dll", "mciSendCommandA", my_mciSendCommandA);
}
