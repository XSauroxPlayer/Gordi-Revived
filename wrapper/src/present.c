/* Shows the game's 640x480 8-bit picture scaled into its window, with Direct3D 11 and a flip swap chain; GDI when
   Direct3D 11 cannot start. The picture keeps its 4:3 shape ([display] aspect).
   Filters ([display] filter, F6 in the game for the next one), in present.hlsl: sharp = nearest-neighbour look
   without uneven pixels at any size (each pixel is a block, only the block edges are blended), nearest, smooth
   (bilinear), xbr (pixel art edges smoothed along their direction), crt (scanlines and grille of a monitor of the
   time). GDI has only nearest and smooth. */
#include "port.h"
#include <d3d11.h>
#include <dxgi1_2.h>
#include <stdlib.h>

/* the mode numbers of present.hlsl */
enum { FILTER_SHARP, FILTER_NEAREST, FILTER_SMOOTH, FILTER_XBR, FILTER_CRT, FILTER_COUNT };
static const char *const filter_names[FILTER_COUNT] = { "sharp", "nearest", "smooth", "xbr", "crt" };

static struct {
    int filter;
    BOOL stretch;                       /* [display] aspect=stretch */
    BOOL integer_scale;
    int window_scale;                   /* percent, 0 = as large as fits */
    BOOL vsync;
    BOOL gdi;                           /* [display] renderer=gdi */
} cfg = { FILTER_SHARP };

/* the last frame, 32-bit */
static DWORD *g_frame;
static int g_fw, g_fh;
static HWND g_last_hwnd;
volatile LONG g_frames;

void present_config(void)
{
    char buf[32];
    GetPrivateProfileStringA("display", "filter", "sharp", buf, sizeof buf, g_ini);
    cfg.filter = FILTER_SHARP;
    for (int i = 0; i < FILTER_COUNT; i++)
        if (!lstrcmpiA(buf, filter_names[i])) cfg.filter = i;
    GetPrivateProfileStringA("display", "aspect", "4:3", buf, sizeof buf, g_ini);
    cfg.stretch = !lstrcmpiA(buf, "stretch");
    cfg.integer_scale = GetPrivateProfileIntA("display", "integer_scale", 0, g_ini) != 0;
    cfg.window_scale = GetPrivateProfileIntA("display", "window_scale", 0, g_ini);
    cfg.vsync = GetPrivateProfileIntA("display", "vsync", 0, g_ini) != 0;
    GetPrivateProfileStringA("display", "renderer", "d3d11", buf, sizeof buf, g_ini);
    cfg.gdi = !lstrcmpiA(buf, "gdi");
    log_line("display: filter %s, aspect %s, integer scale %d, window scale %d%% (0 = fit), vsync %d, %s",
             filter_names[cfg.filter], cfg.stretch ? "stretch" : "4:3", cfg.integer_scale, cfg.window_scale, cfg.vsync,
             cfg.gdi ? "GDI" : "Direct3D 11");
}

/* F6 in the game: the next filter, kept in the ini */
void present_next_filter(void)
{
    cfg.filter = (cfg.filter + 1) % FILTER_COUNT;
    WritePrivateProfileStringA("display", "filter", filter_names[cfg.filter], g_ini);
    log_line("filter %s", filter_names[cfg.filter]);
    if (g_last_hwnd) present_repaint(g_last_hwnd);
}

void window_client_size(HMONITOR mon, int *cw, int *ch)
{
    int k = cfg.window_scale;           /* percent */
    if (k <= 0) {
        MONITORINFO mi = { sizeof mi };
        GetMonitorInfoA(mon, &mi);
        k = min((mi.rcWork.right - mi.rcWork.left) * 85 / GAME_W, (mi.rcWork.bottom - mi.rcWork.top) * 85 / GAME_H);
    }
    *cw = GAME_W * k / 100;
    *ch = GAME_H * k / 100;
}

/* picture rect in a client area of cw x ch */
static RECT fit(int cw, int ch)
{
    int w = cw, h = ch;
    int k = min(cw / GAME_W, ch / GAME_H);
    if (cfg.stretch) ;
    else if (cfg.integer_scale && k >= 1) {
        w = GAME_W * k;
        h = GAME_H * k;
    } else if (cw * GAME_H > ch * GAME_W) w = MulDiv(ch, GAME_W, GAME_H);
    else h = MulDiv(cw, GAME_H, GAME_W);
    RECT r = { (cw - w) / 2, (ch - h) / 2, (cw - w) / 2 + w, (ch - h) / 2 + h };
    return r;
}

RECT present_rect(HWND hwnd)
{
    RECT c;
    if (!GetClientRect(hwnd, &c) || IsRectEmpty(&c)) SetRect(&c, 0, 0, GAME_W, GAME_H);     /* minimised */
    return fit(c.right, c.bottom);
}

/* ---- tests: GORDI_FRAMES=n saves the shown picture every n seconds in GORDI_FRAMES_DIR as <ms>.bmp ---- */

static void save_frame(void)
{
    static DWORD every, next;
    static char dir[MAX_PATH];
    char path[MAX_PATH], v[16];
    if (!every) {
        double s = GetEnvironmentVariableA("GORDI_FRAMES", v, sizeof v) ? atof(v) : 0;
        every = s > 0 && GetEnvironmentVariableA("GORDI_FRAMES_DIR", dir, sizeof dir) ? max(1, (DWORD)(s * 1000)) : MAXDWORD;
        next = GetTickCount();
    }
    if (every == MAXDWORD || (LONG)(GetTickCount() - next) < 0) return;
    next = GetTickCount() + every;
    wsprintfA(path, "%s\\%06lu.bmp", dir, log_ms());
    HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    BITMAPFILEHEADER fh = { 0x4D42, sizeof fh + sizeof(BITMAPINFOHEADER) + g_fw * g_fh * 4, 0, 0,
                            sizeof fh + sizeof(BITMAPINFOHEADER) };
    BITMAPINFOHEADER ih = { sizeof ih, g_fw, -g_fh, 1, 32, BI_RGB };
    DWORD n;
    WriteFile(f, &fh, sizeof fh, &n, NULL);
    WriteFile(f, &ih, sizeof ih, &n, NULL);
    WriteFile(f, g_frame, g_fw * g_fh * 4, &n, NULL);
    CloseHandle(f);
}

/* ---- Direct3D 11 ---- */

/* the shaders (present.hlsl), compiled by the build */
#include "present_vs.h"
#include "present_ps.h"

typedef struct { float src_size[2], scale[2]; int mode, pad[3]; } Consts;

static BOOL d3d_failed;
static ID3D11Device *dev;
static ID3D11DeviceContext *ctx;
static IDXGIFactory2 *factory;
static ID3D11VertexShader *vs;
static ID3D11PixelShader *ps;
static ID3D11SamplerState *smp[2];
static ID3D11Buffer *cbuf;
static ID3D11Texture2D *tex;
static ID3D11ShaderResourceView *srv;
static int tex_w, tex_h;
static IDXGISwapChain1 *swap;
static ID3D11RenderTargetView *rtv;
static HWND swap_hwnd;
static int swap_w, swap_h;

#define RELEASE(p) do { if (p) { (p)->lpVtbl->Release(p); (p) = NULL; } } while (0)

static BOOL d3d_start(void)
{
    static const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    HRESULT hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                                   ARRAYSIZE(levels), D3D11_SDK_VERSION, &dev, NULL, &ctx);
    if (FAILED(hr)) {
        log_line("Direct3D 11 hardware device: 0x%08lx, trying WARP", hr);
        hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_WARP, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                               ARRAYSIZE(levels), D3D11_SDK_VERSION, &dev, NULL, &ctx);
    }
    if (FAILED(hr)) {
        log_line("Direct3D 11: 0x%08lx", hr);
        return FALSE;
    }
    IDXGIDevice *xdev = NULL;
    IDXGIAdapter *adapter = NULL;
    if (SUCCEEDED(ID3D11Device_QueryInterface(dev, &IID_IDXGIDevice, (void **)&xdev)) &&
        SUCCEEDED(IDXGIDevice_GetAdapter(xdev, &adapter))) {
        DXGI_ADAPTER_DESC ad;
        if (SUCCEEDED(IDXGIAdapter_GetDesc(adapter, &ad))) log_line("Direct3D 11 on %ls", ad.Description);
        IDXGIAdapter_GetParent(adapter, &IID_IDXGIFactory2, (void **)&factory);
    }
    RELEASE(adapter);
    RELEASE(xdev);
    if (!factory) {
        log_line("Direct3D 11: no DXGI 1.2 factory");
        return FALSE;
    }
    BOOL ok = SUCCEEDED(ID3D11Device_CreateVertexShader(dev, present_vs, sizeof present_vs, NULL, &vs)) &&
              SUCCEEDED(ID3D11Device_CreatePixelShader(dev, present_ps, sizeof present_ps, NULL, &ps));
    if (!ok) return FALSE;
    for (int i = 0; i < 2; i++) {
        D3D11_SAMPLER_DESC sd = { i ? D3D11_FILTER_MIN_MAG_MIP_LINEAR : D3D11_FILTER_MIN_MAG_MIP_POINT,
                                  D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_CLAMP,
                                  0, 1, D3D11_COMPARISON_NEVER, { 0 }, 0, D3D11_FLOAT32_MAX };
        if (FAILED(ID3D11Device_CreateSamplerState(dev, &sd, &smp[i]))) return FALSE;
    }
    D3D11_BUFFER_DESC bd = { sizeof(Consts), D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE };
    return SUCCEEDED(ID3D11Device_CreateBuffer(dev, &bd, NULL, &cbuf));
}

static void drop_swap(void)
{
    if (ctx) ID3D11DeviceContext_OMSetRenderTargets(ctx, 0, NULL, NULL);
    RELEASE(rtv);
    RELEASE(swap);
    if (ctx) ID3D11DeviceContext_Flush(ctx);
    swap_hwnd = NULL;
    swap_w = swap_h = 0;
}

static BOOL make_rtv(void)
{
    ID3D11Texture2D *back = NULL;
    if (FAILED(IDXGISwapChain1_GetBuffer(swap, 0, &IID_ID3D11Texture2D, (void **)&back))) return FALSE;
    HRESULT hr = ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)back, NULL, &rtv);
    RELEASE(back);
    return SUCCEEDED(hr);
}

static BOOL d3d_target(HWND hwnd, int cw, int ch)
{
    if (swap && swap_hwnd != hwnd) drop_swap();
    if (!swap) {
        DXGI_SWAP_CHAIN_DESC1 d = { cw, ch, DXGI_FORMAT_B8G8R8A8_UNORM, FALSE, { 1, 0 }, DXGI_USAGE_RENDER_TARGET_OUTPUT, 2,
                                    DXGI_SCALING_STRETCH, DXGI_SWAP_EFFECT_FLIP_DISCARD, DXGI_ALPHA_MODE_IGNORE, 0 };
        HRESULT hr = IDXGIFactory2_CreateSwapChainForHwnd(factory, (IUnknown *)dev, hwnd, &d, NULL, NULL, &swap);
        if (FAILED(hr)) {
            log_line("swap chain for %p: 0x%08lx", (void *)hwnd, hr);
            return FALSE;
        }
        IDXGIFactory2_MakeWindowAssociation(factory, hwnd, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
        swap_hwnd = hwnd;
        swap_w = cw;
        swap_h = ch;
        log_debug("swap chain for %p, %dx%d", (void *)hwnd, cw, ch);
        return make_rtv();
    }
    if (cw != swap_w || ch != swap_h) {
        ID3D11DeviceContext_OMSetRenderTargets(ctx, 0, NULL, NULL);
        RELEASE(rtv);
        HRESULT hr = IDXGISwapChain1_ResizeBuffers(swap, 0, cw, ch, DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(hr)) {
            log_line("ResizeBuffers %dx%d: 0x%08lx", cw, ch, hr);
            drop_swap();
            return FALSE;
        }
        swap_w = cw;
        swap_h = ch;
        return make_rtv();
    }
    return rtv != NULL;
}

static BOOL d3d_upload(void)
{
    if (!tex || tex_w != g_fw || tex_h != g_fh) {
        RELEASE(srv);
        RELEASE(tex);
        D3D11_TEXTURE2D_DESC td = { g_fw, g_fh, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DYNAMIC,
                                    D3D11_BIND_SHADER_RESOURCE, D3D11_CPU_ACCESS_WRITE };
        if (FAILED(ID3D11Device_CreateTexture2D(dev, &td, NULL, &tex)) ||
            FAILED(ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)tex, NULL, &srv))) return FALSE;
        tex_w = g_fw;
        tex_h = g_fh;
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)tex, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return FALSE;
    for (int y = 0; y < g_fh; y++) memcpy((BYTE *)m.pData + y * m.RowPitch, g_frame + y * g_fw, g_fw * 4);
    ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)tex, 0);
    return TRUE;
}

static BOOL d3d_show(HWND hwnd, int cw, int ch)
{
    if (d3d_failed || cfg.gdi) return FALSE;
    if (!dev && !d3d_start()) {
        log_line("Direct3D 11 unavailable: GDI");
        d3d_failed = TRUE;
        return FALSE;
    }
    if (!d3d_target(hwnd, cw, ch) || !d3d_upload()) return FALSE;
    RECT r = fit(cw, ch);
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)cbuf, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        Consts *c = m.pData;
        c->src_size[0] = (float)g_fw;
        c->src_size[1] = (float)g_fh;
        c->scale[0] = (float)(r.right - r.left) / g_fw;
        c->scale[1] = (float)(r.bottom - r.top) / g_fh;
        c->mode = cfg.filter;
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)cbuf, 0);
    }
    static const float black[4] = { 0, 0, 0, 1 };
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtv, NULL);
    ID3D11DeviceContext_ClearRenderTargetView(ctx, rtv, black);
    D3D11_VIEWPORT vp = { (float)r.left, (float)r.top, (float)(r.right - r.left), (float)(r.bottom - r.top), 0, 1 };
    ID3D11DeviceContext_RSSetViewports(ctx, 1, &vp);
    ID3D11DeviceContext_IASetInputLayout(ctx, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(ctx, vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(ctx, ps, NULL, 0);
    ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &srv);
    ID3D11DeviceContext_PSSetSamplers(ctx, 0, 2, smp);
    ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &cbuf);
    ID3D11DeviceContext_Draw(ctx, 3, 0);
    HRESULT hr = IDXGISwapChain1_Present(swap, cfg.vsync ? 1 : 0, 0);
    if (FAILED(hr)) {
        log_line("Present: 0x%08lx", hr);
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
            drop_swap();
            RELEASE(srv);
            RELEASE(tex);
            RELEASE(cbuf);
            RELEASE(smp[0]);
            RELEASE(smp[1]);
            RELEASE(ps);
            RELEASE(vs);
            RELEASE(factory);
            RELEASE(ctx);
            RELEASE(dev);
        }
        return FALSE;
    }
    return TRUE;
}

/* ---- GDI ---- */

static void gdi_show(HWND hwnd, int cw, int ch)
{
    RECT r = fit(cw, ch);
    HDC dc = GetDC(hwnd);
    HBRUSH black = GetStockObject(BLACK_BRUSH);
    RECT bars[4] = { { 0, 0, cw, r.top }, { 0, r.bottom, cw, ch }, { 0, r.top, r.left, r.bottom }, { r.right, r.top, cw, r.bottom } };
    for (int i = 0; i < 4; i++) if (!IsRectEmpty(&bars[i])) FillRect(dc, &bars[i], black);
    BITMAPINFOHEADER bi = { sizeof bi, g_fw, -g_fh, 1, 32, BI_RGB };
    SetStretchBltMode(dc, cfg.filter == FILTER_SMOOTH ? HALFTONE : COLORONCOLOR);
    SetBrushOrgEx(dc, 0, 0, NULL);
    StretchDIBits(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, 0, 0, g_fw, g_fh, g_frame, (BITMAPINFO *)&bi,
                  DIB_RGB_COLORS, SRCCOPY);
    ReleaseDC(hwnd, dc);
}

/* ---- frames ---- */

static void show(HWND hwnd)
{
    RECT rc;
    if (!g_frame || !IsWindow(hwnd) || !GetClientRect(hwnd, &rc) || rc.right <= 0 || rc.bottom <= 0) return;
    g_last_hwnd = hwnd;
    if (!d3d_show(hwnd, rc.right, rc.bottom)) gdi_show(hwnd, rc.right, rc.bottom);
}

void present_frame8(HWND hwnd, const BYTE *px, int pitch, int w, int h, const RGBQUAD pal[256])
{
    if (w != g_fw || h != g_fh) {
        free(g_frame);
        g_frame = malloc(w * h * 4);
        g_fw = w;
        g_fh = h;
        log_debug("frames %dx%d", w, h);
    }
    DWORD lut[256];
    for (int i = 0; i < 256; i++) lut[i] = 0xFF000000 | RGB(pal[i].rgbBlue, pal[i].rgbGreen, pal[i].rgbRed);
    for (int y = 0; y < h; y++) {
        const BYTE *s = px + y * pitch;
        DWORD *d = g_frame + y * w;
        for (int x = 0; x < w; x++) d[x] = lut[s[x]];
    }
    g_frames++;
    watchdog_frame();
    save_frame();
    show(hwnd);
}

void present_repaint(HWND hwnd)
{
    if (hwnd == g_last_hwnd) show(hwnd);
}

void present_window_gone(HWND hwnd)
{
    if (hwnd == swap_hwnd) drop_swap();
    if (hwnd == g_last_hwnd) g_last_hwnd = NULL;
}
