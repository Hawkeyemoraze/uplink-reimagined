// ReImagined (render overhaul, step 2): Direct3D 11 backend for the batching recorder.
//
// The game draws natively with Direct3D 11: the recorder (ri_render.cpp) hands over batches of
// triangles, this draws them into the scene render target (logical size * render scale), and
// GciSwapBuffers shows the scene in a DXGI flip-model swap chain (nearest for whole multiples,
// sharp pre-scale + linear for fractional ones, like the GL path). There is no OpenGL context,
// so nothing is copied from GL to D3D any more.
//
// One shader pair (texture * vertex colour, plus a variant that discards empty texels for
// 1-bit glyphs), four blend states, eight samplers, one dynamic vertex buffer. Shaders are
// compiled at start-up with d3dcompiler_47.dll, which ships with Windows 10 and 11. If any step
// fails, RiCreateBackendD3D11 returns NULL and gucci falls back to OpenGL.

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <d3dcompiler.h>
#include <float.h>
#include <string.h>
#include <stdio.h>
#include <vector>

#include "ri_render.h"
#include "ri_backend_gl.h"
#include "ri_vsync.h"          // ReImagined: UPLINK_NOVSYNC

namespace {

template <class T> void SafeRelease ( T *&p ) { if ( p ) { p->Release (); p = NULL; } }

const char *kShader =
    "cbuffer C : register(b0) { float2 scale; float2 pad; };\n"
    "struct VSIn { float2 pos : POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };\n"
    "struct PSIn { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 col : COLOR0; };\n"
    "PSIn vs ( VSIn i ) { PSIn o; o.pos = float4 ( i.pos.x * scale.x - 1.0, 1.0 - i.pos.y * scale.y, 0.0, 1.0 ); o.uv = i.uv; o.col = i.col; return o; }\n"
    "Texture2D t0 : register(t0);\n"
    "SamplerState s0 : register(s0);\n"
    "float4 ps ( PSIn i ) : SV_Target { return t0.Sample ( s0, i.uv ) * i.col; }\n"
    "float4 psTest ( PSIn i ) : SV_Target { float4 c = t0.Sample ( s0, i.uv ); if ( c.a <= 0.0 ) discard; return c * i.col; }\n"
    "float4 psOpaque ( PSIn i ) : SV_Target { return float4 ( t0.Sample ( s0, i.uv ).rgb, 1.0 ); }\n";

#define D3D_CHAIN_FLAGS DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT

class RiBackendD3D11 : public RiBackend {
public:
    RiBackendD3D11 ( HWND hwnd, int sceneW, int sceneH )
    : hwnd ( hwnd ), sceneW ( sceneW ), sceneH ( sceneH ), dev ( NULL ), ctx ( NULL ), chain ( NULL ),
      frameWait ( NULL ), backRtv ( NULL ), chainW ( 0 ), chainH ( 0 ), warp ( false ), level ( D3D_FEATURE_LEVEL_10_0 ),
      vs ( NULL ), ps ( NULL ), psTest ( NULL ), psOpaque ( NULL ), layout ( NULL ), vb ( NULL ), vbCap ( 0 ), vbPos ( 0 ),
      cb ( NULL ), raster ( NULL ), white ( NULL ), whiteSrv ( NULL ), staging ( NULL ), stagingW ( 0 ), stagingH ( 0 ),
      target ( 0 ), lost ( false )
    {
        memset ( samplers, 0, sizeof ( samplers ) );
        memset ( blends, 0, sizeof ( blends ) );
        memset ( &scene, 0, sizeof ( scene ) );
        memset ( &sharp, 0, sizeof ( sharp ) );
        ResetCache ();
    }

    ~RiBackendD3D11 () { Shutdown (); }

    bool Init ( int windowW, int windowH )
    {
        if ( !CreateDevice ( D3D_DRIVER_TYPE_HARDWARE ) ) {
            if ( !CreateDevice ( D3D_DRIVER_TYPE_WARP ) ) return false;
            warp = true;
        }
        if ( !CreateChain ( windowW, windowH ) ) return false;
        if ( !CreatePipeline () ) return false;
        if ( !MakeTex ( scene, sceneW, sceneH, true, false ) ) return false;
        float black [4] = { 0, 0, 0, 0 };
        ctx->ClearRenderTargetView ( scene.rtv, black );
        printf ( "Graphics: Direct3D 11 device on %s (feature level %x), scene %dx%d\n",
                 warp ? "WARP (software)" : "the GPU", (unsigned) level, sceneW, sceneH );
        fflush ( stdout );
        return true;
    }

    const char *Name () { return warp ? "Direct3D 11 (WARP)" : "Direct3D 11"; }

    int CreateTexture ( int w, int h, bool renderTarget, bool mips )
    {
        if ( !dev ) return 0;
        Tex t;
        memset ( &t, 0, sizeof ( t ) );
        if ( !MakeTex ( t, w, h, renderTarget, mips ) ) return 0;
        for ( size_t i = 0; i < texs.size (); ++i )
            if ( !texs[i].tex ) { texs[i] = t; return (int) i + 1; }
        texs.push_back ( t );
        return (int) texs.size ();
    }

    void UploadTexture ( int tex, int x, int y, int w, int h, const unsigned char *rgba )
    {
        Tex *t = Get ( tex );
        if ( !t || w <= 0 || h <= 0 ) return;
        D3D11_BOX box = { (UINT) x, (UINT) y, 0, (UINT) ( x + w ), (UINT) ( y + h ), 1 };
        ctx->UpdateSubresource ( t->tex, 0, &box, rgba, (UINT) w * 4, 0 );
        if ( t->mips ) ctx->GenerateMips ( t->srv );
    }

    void DeleteTexture ( int tex )
    {
        Tex *t = Get ( tex );
        if ( !t ) return;
        if ( curSrv == t->srv ) { ID3D11ShaderResourceView *none = NULL; ctx->PSSetShaderResources ( 0, 1, &none ); curSrv = NULL; }
        FreeTex ( *t );
        if ( target == tex ) target = 0;
    }

    void SetTarget ( int tex ) { target = tex; }

    void Draw ( const RiVertex *v, int nv, const RiDrawCall *calls, int nc )
    {
        if ( lost || nv <= 0 ) return;
        Tex *t = target ? Get ( target ) : &scene;
        if ( !t || !t->rtv ) return;
        BindTarget ( t->rtv, t->w, t->h );
        int base = Upload ( v, nv );
        if ( base < 0 ) return;
        for ( int i = 0; i < nc; ++i ) {
            const RiDrawCall &c = calls[i];
            if ( c.count <= 0 ) continue;
            Tex *tx = c.tex ? Get ( c.tex ) : NULL;
            ID3D11ShaderResourceView *srv = tx ? tx->srv : whiteSrv;
            if ( srv == t->srv ) continue;          // never sample the target being drawn
            SetState ( srv, c.sampler & 7, c.blend, c.alphaTest ? psTest : ps );
            if ( c.scissor ) Scissor ( c.sx, c.sy, c.sx + c.sw, c.sy + c.sh );
            else             Scissor ( 0, 0, t->w, t->h );
            ctx->Draw ( (UINT) c.count, (UINT) ( base + c.first ) );
        }
    }

    void CopySceneToTexture ( int tex, int sx, int sy, int w, int h )
    {
        Tex *t = Get ( tex );
        if ( !t || lost ) return;
        if ( sx < 0 ) { w += sx; sx = 0; }
        if ( sy < 0 ) { h += sy; sy = 0; }
        if ( sx + w > sceneW ) w = sceneW - sx;
        if ( sy + h > sceneH ) h = sceneH - sy;
        if ( w > t->w ) w = t->w;
        if ( h > t->h ) h = t->h;
        if ( w <= 0 || h <= 0 ) return;
        D3D11_BOX box = { (UINT) sx, (UINT) sy, 0, (UINT) ( sx + w ), (UINT) ( sy + h ), 1 };
        ctx->CopySubresourceRegion ( t->tex, 0, 0, 0, 0, scene.tex, 0, &box );
    }

    bool ReadScene ( int x, int y, int w, int h, unsigned char *rgba )
    {
        if ( lost || !scene.tex || w <= 0 || h <= 0 ) return false;
        if ( !staging || stagingW < w || stagingH < h ) {
            SafeRelease ( staging );
            D3D11_TEXTURE2D_DESC d;
            memset ( &d, 0, sizeof ( d ) );
            d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1;
            d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1;
            d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if ( FAILED ( dev->CreateTexture2D ( &d, NULL, &staging ) ) ) { staging = NULL; return false; }
            stagingW = w; stagingH = h;
        }
        memset ( rgba, 0, (size_t) w * h * 4 );
        int cx = x, cy = y, cw = w, ch = h;
        if ( cx < 0 ) { cw += cx; cx = 0; }
        if ( cy < 0 ) { ch += cy; cy = 0; }
        if ( cx + cw > sceneW ) cw = sceneW - cx;
        if ( cy + ch > sceneH ) ch = sceneH - cy;
        if ( cw <= 0 || ch <= 0 ) return true;
        D3D11_BOX box = { (UINT) cx, (UINT) cy, 0, (UINT) ( cx + cw ), (UINT) ( cy + ch ), 1 };
        ctx->CopySubresourceRegion ( staging, 0, 0, 0, 0, scene.tex, 0, &box );
        D3D11_MAPPED_SUBRESOURCE m;
        if ( FAILED ( ctx->Map ( staging, 0, D3D11_MAP_READ, 0, &m ) ) ) return false;
        int ox = cx - x, oy = cy - y;
        for ( int row = 0; row < ch; ++row )
            memcpy ( rgba + ( (size_t) ( row + oy ) * w + ox ) * 4, (const unsigned char *) m.pData + (size_t) row * m.RowPitch, (size_t) cw * 4 );
        ctx->Unmap ( staging, 0 );
        return true;
    }

    int MaxTextureSize () { return level >= D3D_FEATURE_LEVEL_11_0 ? 16384 : 8192; }
    bool DeviceLost () { return lost; }

    bool Recreate ()
    {
        RECT rc;
        GetClientRect ( hwnd, &rc );
        Shutdown ();
        lost = false;
        if ( Init ( rc.right - rc.left, rc.bottom - rc.top ) ) return true;
        lost = true;            // try again next frame
        return false;
    }

    void Present ( int windowW, int windowH, int x, int y, int w, int h, bool nearest, int sharpMultiple )
    {
        if ( lost || !chain || windowW <= 0 || windowH <= 0 ) return;
        if ( windowW != chainW || windowH != chainH ) {
            ctx->OMSetRenderTargets ( 0, NULL, NULL );
            SafeRelease ( backRtv );
            ResetCache ();
            HRESULT hr = chain->ResizeBuffers ( 0, windowW, windowH, DXGI_FORMAT_UNKNOWN, D3D_CHAIN_FLAGS );
            if ( hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET ) { lost = true; return; }
            if ( FAILED ( hr ) ) return;
            chainW = windowW; chainH = windowH;
        }
        if ( !backRtv ) {
            ID3D11Texture2D *back = NULL;
            if ( FAILED ( chain->GetBuffer ( 0, __uuidof ( ID3D11Texture2D ), (void **) &back ) ) ) return;
            HRESULT hr = dev->CreateRenderTargetView ( back, NULL, &backRtv );
            back->Release ();
            if ( FAILED ( hr ) ) { backRtv = NULL; return; }
        }

        ID3D11ShaderResourceView *source = scene.srv;
        int sampler = nearest ? 0 : RI_SAMPLE_LINEAR;
        if ( !nearest && sharpMultiple > 1 ) {
            // Fractional enlargement: nearest up to the next whole multiple first, then linear down.
            int sw = sceneW * sharpMultiple, sh = sceneH * sharpMultiple;
            if ( sharp.w != sw || sharp.h != sh ) { FreeTex ( sharp ); if ( sw <= MaxTextureSize () && sh <= MaxTextureSize () ) MakeTex ( sharp, sw, sh, true, false ); }
            if ( sharp.rtv ) {
                BindTarget ( sharp.rtv, sw, sh );
                Blit ( scene.srv, 0, 0, sw, sh, sw, sh, 0 );
                source = sharp.srv;
            }
        }

        BindTarget ( backRtv, windowW, windowH );
        float black [4] = { 0, 0, 0, 1 };
        ctx->ClearRenderTargetView ( backRtv, black );
        Blit ( source, x, y, w, h, windowW, windowH, sampler );

        // Unbind so the scene can be a render target again
        ID3D11ShaderResourceView *none = NULL;
        ctx->PSSetShaderResources ( 0, 1, &none );
        curSrv = NULL;

        // Never block for long: some sessions (no active display, remote desktop, display asleep)
        // never reach a vertical blank, and a blocking Present would freeze the whole game.
        const bool noVsync = RiNoVsync ();     // frame-time measuring: no pacing, and wait for the GPU below
        if ( frameWait && !noVsync ) WaitForSingleObjectEx ( frameWait, 50, TRUE );
        HRESULT hr = chain->Present ( noVsync ? 0 : 1, DXGI_PRESENT_DO_NOT_WAIT );
        if ( noVsync ) WaitForGpu ();
        ResetCache ();                         // flip model unbinds the back buffer
        if ( hr == DXGI_ERROR_WAS_STILL_DRAWING ) { Sleep ( 1 ); return; }   // queue full: drop this frame
        if ( hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET ) lost = true;
    }

private:
    // Without vsync the CPU would race ahead of the GPU and the timings would only show recording cost. Wait until the
    // GPU has finished the frame (at most 200 ms) so "present" includes the real drawing time.
    void WaitForGpu ()
    {
        if ( !doneQuery ) {
            D3D11_QUERY_DESC q; q.Query = D3D11_QUERY_EVENT; q.MiscFlags = 0;
            if ( FAILED ( dev->CreateQuery ( &q, &doneQuery ) ) ) { doneQuery = NULL; return; }
        }
        ctx->End ( doneQuery );
        ctx->Flush ();
        DWORD start = GetTickCount ();
        while ( ctx->GetData ( doneQuery, NULL, 0, 0 ) == S_FALSE && GetTickCount () - start < 200 ) Sleep ( 0 );
    }

    struct Tex {
        ID3D11Texture2D *tex;
        ID3D11ShaderResourceView *srv;
        ID3D11RenderTargetView *rtv;
        int w, h;
        bool mips;
    };

    bool CreateDevice ( D3D_DRIVER_TYPE type )
    {
        D3D_FEATURE_LEVEL levels [] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
        HRESULT hr = D3D11CreateDevice ( NULL, type, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                         levels, 4, D3D11_SDK_VERSION, &dev, &level, &ctx );
        if ( hr == E_INVALIDARG )      // runtimes without 11.1
            hr = D3D11CreateDevice ( NULL, type, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                     levels + 1, 3, D3D11_SDK_VERSION, &dev, &level, &ctx );
        return SUCCEEDED ( hr );
    }

    bool CreateChain ( int w, int h )
    {
        if ( w <= 0 ) w = 1;
        if ( h <= 0 ) h = 1;
        IDXGIDevice *dxgiDevice = NULL;
        IDXGIAdapter *adapter = NULL;
        IDXGIFactory2 *factory = NULL;
        bool ok = false;
        if ( SUCCEEDED ( dev->QueryInterface ( __uuidof ( IDXGIDevice ), (void **) &dxgiDevice ) ) &&
             SUCCEEDED ( dxgiDevice->GetAdapter ( &adapter ) ) &&
             SUCCEEDED ( adapter->GetParent ( __uuidof ( IDXGIFactory2 ), (void **) &factory ) ) ) {
            DXGI_SWAP_CHAIN_DESC1 d;
            memset ( &d, 0, sizeof ( d ) );
            d.Width = w; d.Height = h;
            d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            d.SampleDesc.Count = 1;
            d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            d.BufferCount = 2;
            d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
            d.Scaling = DXGI_SCALING_STRETCH;
            d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
            d.Flags = D3D_CHAIN_FLAGS;
            ok = SUCCEEDED ( factory->CreateSwapChainForHwnd ( dev, hwnd, &d, NULL, NULL, &chain ) );
            if ( ok ) factory->MakeWindowAssociation ( hwnd, DXGI_MWA_NO_ALT_ENTER );   // no exclusive-fullscreen toggle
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
        if ( ok ) { chainW = w; chainH = h; }
        return ok;
    }

    bool CompileShaders ( ID3DBlob **vsBlob, ID3DBlob **psBlob, ID3DBlob **psTestBlob, ID3DBlob **psOpaqueBlob )
    {
        static HMODULE dll = NULL;
        static pD3DCompile compile = NULL;
        if ( !compile ) {
            const char *names [] = { "d3dcompiler_47.dll", "d3dcompiler_46.dll", "d3dcompiler_43.dll" };
            for ( int i = 0; i < 3 && !compile; ++i ) {
                dll = LoadLibraryA ( names[i] );
                if ( dll ) compile = (pD3DCompile) GetProcAddress ( dll, "D3DCompile" );
            }
            if ( !compile ) { printf ( "Graphics: no HLSL compiler (d3dcompiler_47.dll)\n" ); return false; }
        }
        size_t len = strlen ( kShader );
        struct Job { const char *entry, *target; ID3DBlob **out; } jobs [4] = {
            { "vs", "vs_4_0", vsBlob }, { "ps", "ps_4_0", psBlob }, { "psTest", "ps_4_0", psTestBlob }, { "psOpaque", "ps_4_0", psOpaqueBlob } };
        for ( int i = 0; i < 4; ++i ) {
            ID3DBlob *errors = NULL;
            HRESULT hr = compile ( kShader, len, "ri_shader", NULL, NULL, jobs[i].entry, jobs[i].target,
                                   D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, jobs[i].out, &errors );
            if ( FAILED ( hr ) ) {
                printf ( "Graphics: shader %s failed: %s\n", jobs[i].entry, errors ? (const char *) errors->GetBufferPointer () : "?" );
                SafeRelease ( errors );
                return false;
            }
            SafeRelease ( errors );
        }
        return true;
    }

    bool CreatePipeline ()
    {
        ID3DBlob *vsBlob = NULL, *psBlob = NULL, *psTestBlob = NULL, *psOpaqueBlob = NULL;
        bool ok = CompileShaders ( &vsBlob, &psBlob, &psTestBlob, &psOpaqueBlob );
        if ( ok ) {
            ok = SUCCEEDED ( dev->CreateVertexShader ( vsBlob->GetBufferPointer (), vsBlob->GetBufferSize (), NULL, &vs ) ) &&
                 SUCCEEDED ( dev->CreatePixelShader ( psBlob->GetBufferPointer (), psBlob->GetBufferSize (), NULL, &ps ) ) &&
                 SUCCEEDED ( dev->CreatePixelShader ( psTestBlob->GetBufferPointer (), psTestBlob->GetBufferSize (), NULL, &psTest ) ) &&
                 SUCCEEDED ( dev->CreatePixelShader ( psOpaqueBlob->GetBufferPointer (), psOpaqueBlob->GetBufferSize (), NULL, &psOpaque ) );
        }
        if ( ok ) {
            D3D11_INPUT_ELEMENT_DESC el [3] = {
                { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,   0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,   0, 8,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "COLOR",    0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
            ok = SUCCEEDED ( dev->CreateInputLayout ( el, 3, vsBlob->GetBufferPointer (), vsBlob->GetBufferSize (), &layout ) );
        }
        SafeRelease ( vsBlob ); SafeRelease ( psBlob ); SafeRelease ( psTestBlob ); SafeRelease ( psOpaqueBlob );
        if ( !ok ) return false;

        D3D11_BUFFER_DESC bd;
        memset ( &bd, 0, sizeof ( bd ) );
        bd.ByteWidth = 16; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if ( FAILED ( dev->CreateBuffer ( &bd, NULL, &cb ) ) ) return false;

        for ( int s = 0; s < 8; ++s ) {
            D3D11_SAMPLER_DESC sd;
            memset ( &sd, 0, sizeof ( sd ) );
            if ( s & RI_SAMPLE_MIPS )        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            else if ( s & RI_SAMPLE_LINEAR ) sd.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
            else                             sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
            D3D11_TEXTURE_ADDRESS_MODE a = ( s & RI_SAMPLE_REPEAT ) ? D3D11_TEXTURE_ADDRESS_WRAP : D3D11_TEXTURE_ADDRESS_CLAMP;
            sd.AddressU = sd.AddressV = sd.AddressW = a;
            sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
            sd.MaxAnisotropy = 1;
            sd.MinLOD = 0;
            sd.MaxLOD = ( s & RI_SAMPLE_MIPS ) ? FLT_MAX : 0;
            if ( FAILED ( dev->CreateSamplerState ( &sd, &samplers[s] ) ) ) return false;
        }

        for ( int b = 0; b < RI_BLEND_COUNT; ++b ) {
            D3D11_BLEND_DESC bs;
            memset ( &bs, 0, sizeof ( bs ) );
            D3D11_RENDER_TARGET_BLEND_DESC &r = bs.RenderTarget[0];
            r.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
            r.BlendOp = r.BlendOpAlpha = D3D11_BLEND_OP_ADD;
            r.BlendEnable = b != RI_BLEND_NONE;
            switch ( b ) {
                case RI_BLEND_ALPHA:  r.SrcBlend = r.SrcBlendAlpha = D3D11_BLEND_SRC_ALPHA; r.DestBlend = r.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; break;
                case RI_BLEND_PREMUL: r.SrcBlend = r.SrcBlendAlpha = D3D11_BLEND_ONE;       r.DestBlend = r.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; break;
                case RI_BLEND_ADD:    r.SrcBlend = r.SrcBlendAlpha = D3D11_BLEND_SRC_ALPHA; r.DestBlend = r.DestBlendAlpha = D3D11_BLEND_ONE; break;
                default:              r.SrcBlend = r.SrcBlendAlpha = D3D11_BLEND_ONE;       r.DestBlend = r.DestBlendAlpha = D3D11_BLEND_ZERO; break;
            }
            if ( FAILED ( dev->CreateBlendState ( &bs, &blends[b] ) ) ) return false;
        }

        D3D11_RASTERIZER_DESC rd;
        memset ( &rd, 0, sizeof ( rd ) );
        rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE;
        rd.DepthClipEnable = TRUE; rd.ScissorEnable = TRUE;
        if ( FAILED ( dev->CreateRasterizerState ( &rd, &raster ) ) ) return false;

        D3D11_TEXTURE2D_DESC td;
        memset ( &td, 0, sizeof ( td ) );
        td.Width = td.Height = 1; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        unsigned int px = 0xFFFFFFFF;
        D3D11_SUBRESOURCE_DATA init = { &px, 4, 0 };
        if ( FAILED ( dev->CreateTexture2D ( &td, &init, &white ) ) ) return false;
        if ( FAILED ( dev->CreateShaderResourceView ( white, NULL, &whiteSrv ) ) ) return false;
        return true;
    }

    bool MakeTex ( Tex &t, int w, int h, bool rt, bool mips )
    {
        memset ( &t, 0, sizeof ( t ) );
        if ( w <= 0 || h <= 0 || w > MaxTextureSize () || h > MaxTextureSize () ) return false;
        D3D11_TEXTURE2D_DESC d;
        memset ( &d, 0, sizeof ( d ) );
        d.Width = w; d.Height = h;
        d.MipLevels = mips ? 0 : 1;
        d.ArraySize = 1;
        d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DEFAULT;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE | ( rt || mips ? D3D11_BIND_RENDER_TARGET : 0 );
        d.MiscFlags = mips ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0;
        // Start transparent black, like glTexImage2D with no data on most drivers
        std::vector<unsigned char> zero;
        D3D11_SUBRESOURCE_DATA init = { NULL, (UINT) w * 4, 0 };
        if ( !mips && !rt ) { zero.assign ( (size_t) w * h * 4, 0 ); init.pSysMem = &zero[0]; }
        if ( FAILED ( dev->CreateTexture2D ( &d, init.pSysMem ? &init : NULL, &t.tex ) ) ) { t.tex = NULL; return false; }
        if ( FAILED ( dev->CreateShaderResourceView ( t.tex, NULL, &t.srv ) ) ) { FreeTex ( t ); return false; }
        if ( rt && FAILED ( dev->CreateRenderTargetView ( t.tex, NULL, &t.rtv ) ) ) { FreeTex ( t ); return false; }
        t.w = w; t.h = h; t.mips = mips;
        if ( t.rtv ) { float clear [4] = { 0, 0, 0, 0 }; ctx->ClearRenderTargetView ( t.rtv, clear ); }
        return true;
    }

    void FreeTex ( Tex &t )
    {
        SafeRelease ( t.rtv );
        SafeRelease ( t.srv );
        SafeRelease ( t.tex );
        t.w = t.h = 0;
    }

    Tex *Get ( int tex )
    {
        if ( tex <= 0 || tex > (int) texs.size () || !texs [tex - 1].tex ) return NULL;
        return &texs [tex - 1];
    }

    void ResetCache ()
    {
        curRtv = NULL; curSrv = NULL; curSampler = -1; curBlend = -1; curPs = NULL; curW = curH = -1; pipelineSet = false;
        curScissor.left = curScissor.top = curScissor.right = curScissor.bottom = -1;
    }

    void BindTarget ( ID3D11RenderTargetView *rtv, int w, int h )
    {
        if ( !pipelineSet ) {
            ctx->IASetInputLayout ( layout );
            ctx->IASetPrimitiveTopology ( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
            UINT stride = sizeof ( RiVertex ), offset = 0;
            ctx->IASetVertexBuffers ( 0, 1, &vb, &stride, &offset );
            ctx->VSSetShader ( vs, NULL, 0 );
            ctx->VSSetConstantBuffers ( 0, 1, &cb );
            ctx->RSSetState ( raster );
            pipelineSet = true;
        }
        if ( rtv != curRtv ) {
            ID3D11ShaderResourceView *none = NULL;
            ctx->PSSetShaderResources ( 0, 1, &none );     // a texture bound for reading cannot be the target
            curSrv = NULL;
            ctx->OMSetRenderTargets ( 1, &rtv, NULL );
            curRtv = rtv;
        }
        if ( w != curW || h != curH ) {
            D3D11_VIEWPORT vp = { 0, 0, (float) w, (float) h, 0, 1 };
            ctx->RSSetViewports ( 1, &vp );
            D3D11_MAPPED_SUBRESOURCE m;
            if ( SUCCEEDED ( ctx->Map ( cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m ) ) ) {
                float c [4] = { 2.0f / w, 2.0f / h, 0, 0 };
                memcpy ( m.pData, c, sizeof ( c ) );
                ctx->Unmap ( cb, 0 );
            }
            curW = w; curH = h;
        }
    }

    void SetState ( ID3D11ShaderResourceView *srv, int sampler, int blend, ID3D11PixelShader *shader )
    {
        if ( srv != curSrv ) { ctx->PSSetShaderResources ( 0, 1, &srv ); curSrv = srv; }
        if ( sampler != curSampler ) { ctx->PSSetSamplers ( 0, 1, &samplers [sampler] ); curSampler = sampler; }
        if ( blend != curBlend ) {
            float f [4] = { 0, 0, 0, 0 };
            ctx->OMSetBlendState ( blends [blend], f, 0xFFFFFFFF );
            curBlend = blend;
        }
        if ( shader != curPs ) { ctx->PSSetShader ( shader, NULL, 0 ); curPs = shader; }
    }

    // Copies vertices into the dynamic buffer; returns the first vertex, or -1.
    void Scissor ( LONG l, LONG t, LONG r, LONG b )
    {
        if ( l == curScissor.left && t == curScissor.top && r == curScissor.right && b == curScissor.bottom ) return;
        curScissor.left = l; curScissor.top = t; curScissor.right = r; curScissor.bottom = b;
        ctx->RSSetScissorRects ( 1, &curScissor );
    }
    int Upload ( const RiVertex *v, int nv )
    {
        if ( nv > vbCap ) {
            int cap = vbCap ? vbCap : 65536;
            while ( cap < nv ) cap *= 2;
            SafeRelease ( vb );
            D3D11_BUFFER_DESC bd;
            memset ( &bd, 0, sizeof ( bd ) );
            bd.ByteWidth = (UINT) ( cap * sizeof ( RiVertex ) );
            bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_VERTEX_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            if ( FAILED ( dev->CreateBuffer ( &bd, NULL, &vb ) ) ) { vb = NULL; vbCap = 0; return -1; }
            vbCap = cap; vbPos = 0;
            UINT stride = sizeof ( RiVertex ), offset = 0;
            ctx->IASetVertexBuffers ( 0, 1, &vb, &stride, &offset );
        }
        D3D11_MAP mode = D3D11_MAP_WRITE_NO_OVERWRITE;
        if ( vbPos + nv > vbCap ) { mode = D3D11_MAP_WRITE_DISCARD; vbPos = 0; }
        D3D11_MAPPED_SUBRESOURCE m;
        if ( FAILED ( ctx->Map ( vb, 0, mode, 0, &m ) ) ) return -1;
        memcpy ( (RiVertex *) m.pData + vbPos, v, (size_t) nv * sizeof ( RiVertex ) );
        ctx->Unmap ( vb, 0 );
        int base = vbPos;
        vbPos += nv;
        return base;
    }

    // Textured, opaque rectangle into the bound target (present and the sharp pre-scale).
    void Blit ( ID3D11ShaderResourceView *srv, int x, int y, int w, int h, int tw, int th, int sampler )
    {
        unsigned int c = 0xFFFFFFFF;
        float x0 = (float) x, y0 = (float) y, x1 = (float) ( x + w ), y1 = (float) ( y + h );
        RiVertex q [6] = { { x0, y0, 0, 0, c }, { x1, y0, 1, 0, c }, { x1, y1, 1, 1, c },
                           { x0, y0, 0, 0, c }, { x1, y1, 1, 1, c }, { x0, y1, 0, 1, c } };
        int base = Upload ( q, 6 );
        if ( base < 0 ) return;
        SetState ( srv, sampler, RI_BLEND_NONE, psOpaque );
        Scissor ( 0, 0, tw, th );
        ctx->Draw ( 6, (UINT) base );
    }

    void Shutdown ()
    {
        if ( ctx ) { ctx->ClearState (); ctx->Flush (); }
        for ( size_t i = 0; i < texs.size (); ++i ) FreeTex ( texs[i] );
        texs.clear ();
        FreeTex ( scene );
        FreeTex ( sharp );
        SafeRelease ( staging ); stagingW = stagingH = 0;
        SafeRelease ( whiteSrv ); SafeRelease ( white );
        SafeRelease ( raster );
        for ( int i = 0; i < RI_BLEND_COUNT; ++i ) SafeRelease ( blends[i] );
        for ( int i = 0; i < 8; ++i ) SafeRelease ( samplers[i] );
        SafeRelease ( cb );
        SafeRelease ( vb ); vbCap = vbPos = 0;
        SafeRelease ( layout );
        SafeRelease ( psOpaque ); SafeRelease ( psTest ); SafeRelease ( ps ); SafeRelease ( vs );
        SafeRelease ( backRtv );
        SafeRelease ( doneQuery );
        if ( frameWait ) { CloseHandle ( frameWait ); frameWait = NULL; }
        SafeRelease ( chain );
        SafeRelease ( ctx );
        SafeRelease ( dev );
        ResetCache ();
        target = 0;
    }

    HWND hwnd;
    int sceneW, sceneH;
    ID3D11Device *dev;
    ID3D11DeviceContext *ctx;
    IDXGISwapChain1 *chain;
    HANDLE frameWait;
    ID3D11Query *doneQuery = NULL;      // ReImagined: GPU completion (UPLINK_NOVSYNC)
    ID3D11RenderTargetView *backRtv;
    int chainW, chainH;
    bool warp;
    D3D_FEATURE_LEVEL level;
    ID3D11VertexShader *vs;
    ID3D11PixelShader *ps, *psTest, *psOpaque;
    ID3D11InputLayout *layout;
    ID3D11Buffer *vb;
    int vbCap, vbPos;
    ID3D11Buffer *cb;
    ID3D11SamplerState *samplers [8];
    ID3D11BlendState *blends [RI_BLEND_COUNT];
    ID3D11RasterizerState *raster;
    ID3D11Texture2D *white;
    ID3D11ShaderResourceView *whiteSrv;
    ID3D11Texture2D *staging;
    int stagingW, stagingH;
    Tex scene, sharp;
    std::vector<Tex> texs;
    int target;
    bool lost;
    // state cache
    ID3D11RenderTargetView *curRtv;
    ID3D11ShaderResourceView *curSrv;
    int curSampler, curBlend, curW, curH;
    D3D11_RECT curScissor;
    ID3D11PixelShader *curPs;
    bool pipelineSet;
};

} // namespace

RiBackend *RiCreateBackendD3D11 ( void *hwnd, int windowW, int windowH, int sceneW, int sceneH )
{
    RiBackendD3D11 *b = new RiBackendD3D11 ( (HWND) hwnd, sceneW, sceneH );
    if ( !b->Init ( windowW, windowH ) ) { delete b; return NULL; }
    return b;
}

void RiD3D11Present ( RiBackend *b, int windowW, int windowH, int x, int y, int w, int h, bool nearest, int sharpMultiple )
{
    if ( b ) static_cast<RiBackendD3D11 *> ( b )->Present ( windowW, windowH, x, y, w, h, nearest, sharpMultiple );
}

#endif // _WIN32
