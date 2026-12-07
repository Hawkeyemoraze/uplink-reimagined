// ReImagined (render overhaul): optional Direct3D 11 presenter (Windows only).
//
// The game still draws with OpenGL, but into an off-screen target. In presenter mode (opt-in,
// environment variable UPLINK_D3D11=1) the finished frame is read back and shown through a
// DXGI flip-model swap chain, the same path Windows' compositor expects from modern apps. A
// GL-only window can flicker or flash black under overlays (volume OSD, alt-tab, notifications);
// a flip-model D3D11 window does not.

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include "ri_vsync.h"          // ReImagined: UPLINK_NOVSYNC
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <string.h>
#include <stdio.h>
#include <vector>

#include "gucci_d3d11.h"

static ID3D11Device        *dev    = NULL;
static ID3D11DeviceContext *ctx    = NULL;
static IDXGISwapChain1     *chain  = NULL;
static HANDLE               frameWait = NULL;   // frame-latency waitable object: paces to the display without ever blocking for long
#define D3D_CHAIN_FLAGS DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT
static ID3D11Texture2D     *upload = NULL;
static int bufW = 0, bufH = 0;
static std::vector<unsigned char> flipped;
static bool usingWarp = false;

template <class T> static void SafeRelease ( T *&p ) { if ( p ) { p->Release (); p = NULL; } }

static bool CreateDevice ( D3D_DRIVER_TYPE type )
{
  D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
  D3D_FEATURE_LEVEL got;
  HRESULT hr = D3D11CreateDevice ( NULL, type, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                   levels, 3, D3D11_SDK_VERSION, &dev, &got, &ctx );
  return SUCCEEDED ( hr );
}

bool GciD3D11Init ( void *hwnd, int w, int h )
{
  if ( !hwnd || w <= 0 || h <= 0 ) return false;
  if ( !CreateDevice ( D3D_DRIVER_TYPE_HARDWARE ) ) {
    if ( !CreateDevice ( D3D_DRIVER_TYPE_WARP ) ) return false;
    usingWarp = true;
  }

  IDXGIDevice *dxgiDevice = NULL;
  IDXGIAdapter *adapter = NULL;
  IDXGIFactory2 *factory = NULL;
  bool ok = false;
  if ( SUCCEEDED ( dev->QueryInterface ( __uuidof ( IDXGIDevice ), (void **) &dxgiDevice ) ) &&
       SUCCEEDED ( dxgiDevice->GetAdapter ( &adapter ) ) &&
       SUCCEEDED ( adapter->GetParent ( __uuidof ( IDXGIFactory2 ), (void **) &factory ) ) ) {
    DXGI_SWAP_CHAIN_DESC1 d;
    memset ( &d, 0, sizeof ( d ) );
    d.Width = w;
    d.Height = h;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = 2;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    d.Scaling = DXGI_SCALING_STRETCH;
    d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    d.Flags = D3D_CHAIN_FLAGS;
    ok = SUCCEEDED ( factory->CreateSwapChainForHwnd ( dev, (HWND) hwnd, &d, NULL, NULL, &chain ) );
    if ( ok ) factory->MakeWindowAssociation ( (HWND) hwnd, DXGI_MWA_NO_ALT_ENTER );   // no exclusive-fullscreen toggle
    if ( ok ) {
      IDXGISwapChain2 *chain2 = NULL;
      if ( SUCCEEDED ( chain->QueryInterface ( __uuidof ( IDXGISwapChain2 ), (void **) &chain2 ) ) ) {
        chain2->SetMaximumFrameLatency ( 1 );
        frameWait = chain2->GetFrameLatencyWaitableObject ();
        chain2->Release ();
      }
    }
  }
  SafeRelease ( factory );
  SafeRelease ( adapter );
  SafeRelease ( dxgiDevice );
  if ( !ok ) { GciD3D11Shutdown (); return false; }
  bufW = w;
  bufH = h;
  printf ( "Graphics: Direct3D 11 device on %s\n", usingWarp ? "WARP (software)" : "the GPU" ); fflush ( stdout );
  return true;
}

static bool Resize ( int w, int h )
{
  SafeRelease ( upload );
  if ( FAILED ( chain->ResizeBuffers ( 0, w, h, DXGI_FORMAT_UNKNOWN, D3D_CHAIN_FLAGS ) ) ) return false;
  bufW = w;
  bufH = h;
  return true;
}

// pixels: w * h BGRA, bottom row first (as glReadPixels returns them).
bool GciD3D11Present ( const unsigned char *pixels, int w, int h )
{
  if ( !chain || !pixels || w <= 0 || h <= 0 ) return false;
  if ( w != bufW || h != bufH ) { if ( !Resize ( w, h ) ) return false; }

  if ( !upload ) {
    D3D11_TEXTURE2D_DESC t;
    memset ( &t, 0, sizeof ( t ) );
    t.Width = w;
    t.Height = h;
    t.MipLevels = 1;
    t.ArraySize = 1;
    t.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    t.SampleDesc.Count = 1;
    t.Usage = D3D11_USAGE_DEFAULT;
    if ( FAILED ( dev->CreateTexture2D ( &t, NULL, &upload ) ) ) return false;
  }

  size_t pitch = (size_t) w * 4;
  flipped.resize ( pitch * h );
  for ( int y = 0; y < h; ++y )
    memcpy ( &flipped [ (size_t) y * pitch ], pixels + (size_t) ( h - 1 - y ) * pitch, pitch );
  ctx->UpdateSubresource ( upload, 0, NULL, &flipped [ 0 ], (UINT) pitch, 0 );

  ID3D11Texture2D *back = NULL;
  if ( FAILED ( chain->GetBuffer ( 0, __uuidof ( ID3D11Texture2D ), (void **) &back ) ) ) return false;
  ctx->CopyResource ( back, upload );
  back->Release ();

  // Never block for long: some sessions (no active display, remote desktop, display asleep)
  // never reach a vertical blank, and a blocking Present would freeze the whole game.
  if ( frameWait && !RiNoVsync () ) WaitForSingleObjectEx ( frameWait, 50, TRUE );   // ReImagined: UPLINK_NOVSYNC
  HRESULT hr = chain->Present ( RiNoVsync () ? 0 : 1, DXGI_PRESENT_DO_NOT_WAIT );
  if ( hr == DXGI_ERROR_WAS_STILL_DRAWING ) { Sleep ( 1 ); return true; }   // queue full: drop this frame
  if ( hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET ) return false;   // caller falls back
  return true;
}

void GciD3D11Shutdown ()
{
  SafeRelease ( upload );
  if ( frameWait ) { CloseHandle ( frameWait ); frameWait = NULL; }
  SafeRelease ( chain );
  SafeRelease ( ctx );
  SafeRelease ( dev );
  bufW = bufH = 0;
}

#endif // _WIN32
