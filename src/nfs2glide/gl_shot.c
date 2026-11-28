/* Screenshots: the Page Down key saves the game picture as shown (the 4:3 image at
 * the size it is drawn on screen, gamma applied, no black bars) as a PNG in a "screenshots" folder in
 * the game folder: screenshots\nfs2se_YYYY-MM-DD_HH-MM-SS-mmm.png. Every build.
 *
 * The key is read with GetAsyncKeyState at each present, only while the game window is in front (it
 * works while the game reads the keyboard through DirectInput, as the call recorder's Scroll Lock did).
 * The back buffer region is copied to a staging texture just before Present, on the render thread; the
 * pixels are then encoded by Windows' own PNG encoder (WIC) on a worker thread, so the game does not
 * wait for the file. Windows 11 only, like the rest of nfs2glide. */
#define COBJMACROS
#include <stdlib.h>
#include "gl_internal.h"
#include <wincodec.h>
#include <stdio.h>
#include <string.h>

typedef struct { int w, h; uint8_t *bgr; wchar_t path[MAX_PATH]; } Shot;

static DWORD WINAPI shot_write(LPVOID arg)
{
    Shot *s = (Shot *)arg;
    IWICImagingFactory *f = NULL;
    IWICStream *st = NULL;
    IWICBitmapEncoder *enc = NULL;
    IWICBitmapFrameEncode *fr = NULL;
    IPropertyBag2 *pb = NULL;
    WICPixelFormatGUID pf = GUID_WICPixelFormat24bppBGR;
    HRESULT hr, ci = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    hr = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&f);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateStream(f, &st);
    if (SUCCEEDED(hr)) hr = IWICStream_InitializeFromFilename(st, s->path, GENERIC_WRITE);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateEncoder(f, &GUID_ContainerFormatPng, NULL, &enc);
    if (SUCCEEDED(hr)) hr = IWICBitmapEncoder_Initialize(enc, (IStream *)st, WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = IWICBitmapEncoder_CreateNewFrame(enc, &fr, &pb);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_Initialize(fr, pb);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_SetSize(fr, s->w, s->h);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_SetPixelFormat(fr, &pf);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_WritePixels(fr, s->h, s->w * 3, s->w * 3 * s->h, s->bgr);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_Commit(fr);
    if (SUCCEEDED(hr)) hr = IWICBitmapEncoder_Commit(enc);
    if (pb) IPropertyBag2_Release(pb);
    if (fr) IWICBitmapFrameEncode_Release(fr);
    if (enc) IWICBitmapEncoder_Release(enc);
    if (st) IWICStream_Release(st);
    if (f) IWICImagingFactory_Release(f);
    if (SUCCEEDED(ci)) CoUninitialize();
    glog("screenshot %ls: %s (0x%08lx)", s->path, SUCCEEDED(hr) ? "saved" : "FAILED", (unsigned long)hr);
    HeapFree(GetProcessHeap(), 0, s->bgr);
    HeapFree(GetProcessHeap(), 0, s);
    return 0;
}

/* Page Down pressed (edge) while the game window is in front */
int shot_wanted(HWND hwnd)
{
    static int was;
    int down = (GetAsyncKeyState(VK_NEXT) & 0x8000) != 0;
    int fire = down && !was && GetForegroundWindow() == hwnd;
    was = down;
#if NFS2_DEBUG
    {   /* debug, for before/after comparisons with a Glide recording: NFS2_SHOT_EVERY=n saves every n-th frame */
        static int every = -1, n;
        if (every < 0) { char b[16]; every = GetEnvironmentVariableA("NFS2_SHOT_EVERY", b, sizeof b) ? atoi(b) : 0; }
        if (every > 0 && ++n % every == 0) fire = 1;
    }
    {   extern int g_review_shot;       /* cockpit review (gl_api.c) */
        if (g_review_shot > 0) { g_review_shot = 0; fire = 1; }
    }
#endif
    return fire;
}

/* Copy the rectangle (x, y, w, h) of the back buffer and save it on a worker thread. */
void shot_take(ID3D11Device *dev, ID3D11DeviceContext *ctx, ID3D11Texture2D *bb, int x, int y, int w, int h)
{
    D3D11_TEXTURE2D_DESC d;
    ID3D11Texture2D *stg = NULL;
    D3D11_MAPPED_SUBRESOURCE m;
    D3D11_BOX box;
    Shot *s;
    SYSTEMTIME t;
    wchar_t dir[MAX_PATH];
    int r, c;
    HANDLE th;
    if (w <= 0 || h <= 0) return;
    ID3D11Texture2D_GetDesc(bb, &d);
    if (x < 0 || y < 0 || x + w > (int)d.Width || y + h > (int)d.Height) return;
    d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1;
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    if (FAILED(ID3D11Device_CreateTexture2D(dev, &d, NULL, &stg))) { glog("screenshot: no staging texture"); return; }
    box.left = x; box.top = y; box.front = 0; box.right = x + w; box.bottom = y + h; box.back = 1;
    ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)stg, 0, 0, 0, 0, (ID3D11Resource *)bb, 0, &box);
    s = (Shot *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *s);
    if (s) s->bgr = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)w * h * 3);
    if (!s || !s->bgr || FAILED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)stg, 0, D3D11_MAP_READ, 0, &m))) {
        if (s) { if (s->bgr) HeapFree(GetProcessHeap(), 0, s->bgr); HeapFree(GetProcessHeap(), 0, s); }
        ID3D11Texture2D_Release(stg);
        return;
    }
    for (r = 0; r < h; r++) {                   /* back buffer is R8G8B8A8 */
        const uint8_t *src = (const uint8_t *)m.pData + (size_t)r * m.RowPitch;
        uint8_t *dst = s->bgr + (size_t)r * w * 3;
        for (c = 0; c < w; c++) { dst[c * 3] = src[c * 4 + 2]; dst[c * 3 + 1] = src[c * 4 + 1]; dst[c * 3 + 2] = src[c * 4]; }
    }
    ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)stg, 0);
    ID3D11Texture2D_Release(stg);
    s->w = w; s->h = h;
    gl_dir_w(dir, MAX_PATH);
    wcscat(dir, L"screenshots");
    CreateDirectoryW(dir, NULL);
    GetLocalTime(&t);
    _snwprintf(s->path, MAX_PATH, L"%ls\\nfs2se_%04u-%02u-%02u_%02u-%02u-%02u-%03u.png", dir,
               t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    s->path[MAX_PATH - 1] = 0;
    th = CreateThread(NULL, 0, shot_write, s, 0, NULL);
    if (th) CloseHandle(th);
    else { HeapFree(GetProcessHeap(), 0, s->bgr); HeapFree(GetProcessHeap(), 0, s); }
}
