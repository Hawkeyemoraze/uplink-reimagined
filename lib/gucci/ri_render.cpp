// ReImagined (render overhaul, step 2): the batching recorder. See ri_render.h and
// docs/reimagined/RENDERER.md.
//
// This file emulates the slice of fixed-function OpenGL the game uses. Rules that matter for
// a faithful picture:
//   * Vertices go through projection * modelview and the viewport exactly like GL, then are
//     kept in scene pixels with the origin top left.
//   * Aliased lines are drawn as quads that are one line width tall (x-major) or wide
//     (y-major), the shape GL's diamond-exit rule fills, half open at the far end. Smooth lines
//     (GL_LINE_SMOOTH with blending) get a one-pixel feathered edge. Stipple is applied per
//     pixel along the major axis, continuing along strips like GL.
//   * glDrawPixels becomes a textured quad at the raster position (cached by pixel pointer and
//     content hash); text comes from ri_text.cpp.
//   * glPushAttrib/glPopAttrib restore only the groups named in the mask.

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <GL/gl.h>

#include <math.h>
#include <string.h>
#include <stdio.h>
#include <vector>
#include <map>

#include "ri_render.h"

bool ri_recording = false;

#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif
#ifndef GL_BGR
#define GL_BGR 0x80E0
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_TEXTURE_BINDING_2D
#define GL_TEXTURE_BINDING_2D 0x8069
#endif

namespace {

// ---- matrices (column-major, like GL) ---------------------------------------------------

struct Mat { double m [16]; };

void Identity ( Mat &a )
{
    memset ( a.m, 0, sizeof ( a.m ) );
    a.m[0] = a.m[5] = a.m[10] = a.m[15] = 1.0;
}

Mat Mul ( const Mat &a, const Mat &b )
{
    Mat r;
    for ( int c = 0; c < 4; ++c )
        for ( int row = 0; row < 4; ++row ) {
            double s = 0;
            for ( int k = 0; k < 4; ++k ) s += a.m [k * 4 + row] * b.m [c * 4 + k];
            r.m [c * 4 + row] = s;
        }
    return r;
}

// ---- state -------------------------------------------------------------------------------

struct TexObj {
    int    handle;
    int    w, h;
    GLint  minF, magF, wrapS, wrapT;
    bool   mips;
    unsigned long long srcHash;            // what the last glTexImage2D uploaded (see riTexImage2D)
    std::vector<unsigned char> shadow;     // RGBA, kept to rebuild after a lost device
    TexObj () : handle ( 0 ), w ( 0 ), h ( 0 ), minF ( GL_NEAREST_MIPMAP_LINEAR ), magF ( GL_LINEAR ),
                wrapS ( GL_REPEAT ), wrapT ( GL_REPEAT ), mips ( false ), srcHash ( 0 ) {}
};

struct State {
    float  color [4];
    float  tc [2];
    bool   blend, scissorOn, tex2d, stipple, lineSmooth;
    GLenum bsrc, bdst;
    int    scissor [4];                  // GL box: x, y (from the bottom), w, h; scene pixels
    float  lineWidth;                    // scene pixels
    int    stippleFactor;
    unsigned short stipplePattern;
    GLuint boundTex;
    float  zoomX, zoomY;
    int    viewport [4];
    float  raster [4];                   // window x, y (from the bottom), z, w
    bool   rasterValid;
    float  rasterColor [4];
    float  clearColor [4];
    GLenum matrixMode;
    GLenum shade;
};

struct Atlas {
    int handle;
    int w, h;
    std::vector<unsigned char> shadow;
    float whiteU, whiteV;
};

struct PixCache {
    int w, h;
    unsigned long long hash;
    int handle;
    unsigned lastFrame;
};

struct PV { float x, y, u, v; float c [4]; };

RiBackend *be = NULL;
int sceneW = 0, sceneH = 0, rscale = 1;
int targetH = 0;

State st;
std::vector< std::pair<GLbitfield, State> > attribStack;

Mat proj, model, mvp;
std::vector<Mat> projStack, modelStack;
bool mvpDirty = true;

std::map<GLuint, TexObj> textures;
GLuint nextName = 1;
std::vector<Atlas> atlases;
std::map<int, int> atlasByHandle;        // backend handle -> atlas index
std::map<const void *, PixCache> pixcache;

std::vector<RiVertex> verts;
std::vector<RiDrawCall> calls;
float whiteU = 0.5f, whiteV = 0.5f;      // uv of a white texel in the current call's texture

bool inBegin = false;
GLenum primMode = GL_QUADS;
std::vector<PV> prim;
unsigned stippleCounter = 0;

int packAlign = 4;
int blurFull = 0, blurFullW = 0, blurFullH = 0, blurSmall = 0, blurSmallW = 0, blurSmallH = 0;
RiBackend *blurOwner = NULL;
void blurReset () { blurFull = blurSmall = 0; blurFullW = blurFullH = blurSmallW = blurSmallH = 0; }
unsigned frameNo = 0;
int statCalls = 0, statVerts = 0, frameCalls = 0, frameVerts = 0;

void ResetState ()
{
    State s;
    s.color[0] = s.color[1] = s.color[2] = s.color[3] = 1.0f;
    s.tc[0] = s.tc[1] = 0.0f;
    s.blend = s.scissorOn = s.tex2d = s.stipple = s.lineSmooth = false;
    s.bsrc = GL_ONE; s.bdst = GL_ZERO;
    s.scissor[0] = s.scissor[1] = 0; s.scissor[2] = sceneW; s.scissor[3] = sceneH;
    s.lineWidth = 1.0f;
    s.stippleFactor = 1; s.stipplePattern = 0xFFFF;
    s.boundTex = 0;
    s.zoomX = s.zoomY = 1.0f;
    s.viewport[0] = s.viewport[1] = 0; s.viewport[2] = sceneW; s.viewport[3] = sceneH;
    s.raster[0] = s.raster[1] = s.raster[2] = 0.0f; s.raster[3] = 1.0f;
    s.rasterValid = true;
    s.rasterColor[0] = s.rasterColor[1] = s.rasterColor[2] = s.rasterColor[3] = 1.0f;
    s.clearColor[0] = s.clearColor[1] = s.clearColor[2] = s.clearColor[3] = 0.0f;
    s.matrixMode = GL_MODELVIEW;
    s.shade = GL_SMOOTH;
    st = s;
    attribStack.clear ();
    Identity ( proj ); Identity ( model );
    projStack.clear (); modelStack.clear ();
    mvpDirty = true;
}

inline unsigned char ToByte ( float f )
{
    if ( f <= 0.0f ) return 0;
    if ( f >= 1.0f ) return 255;
    return (unsigned char) ( f * 255.0f + 0.5f );
}

inline unsigned int Pack ( const float c [4] )
{
    return (unsigned int) ToByte ( c[0] ) | ( (unsigned int) ToByte ( c[1] ) << 8 ) |
           ( (unsigned int) ToByte ( c[2] ) << 16 ) | ( (unsigned int) ToByte ( c[3] ) << 24 );
}

Mat &CurrentMatrix () { return st.matrixMode == GL_PROJECTION ? proj : model; }

// Object coordinates -> window x and y (origin top left). Returns false outside the clip volume.
bool Project ( float x, float y, float z, float &wx, float &wy )
{
    if ( mvpDirty ) { mvp = Mul ( proj, model ); mvpDirty = false; }
    const double *m = mvp.m;
    double cx = m[0] * x + m[4] * y + m[8]  * z + m[12];
    double cy = m[1] * x + m[5] * y + m[9]  * z + m[13];
    double cz = m[2] * x + m[6] * y + m[10] * z + m[14];
    double cw = m[3] * x + m[7] * y + m[11] * z + m[15];
    if ( cw == 0.0 ) cw = 1e-12;
    double nx = cx / cw, ny = cy / cw;
    wx = (float) ( ( nx + 1.0 ) * 0.5 * st.viewport[2] + st.viewport[0] );
    double wyUp = ( ny + 1.0 ) * 0.5 * st.viewport[3] + st.viewport[1];
    wy = (float) ( targetH - wyUp );
    return cx >= -cw && cx <= cw && cy >= -cw && cy <= cw && cz >= -cw && cz <= cw;
}

int BlendMode ()
{
    if ( !st.blend ) return RI_BLEND_NONE;
    if ( st.bsrc == GL_SRC_ALPHA && st.bdst == GL_ONE_MINUS_SRC_ALPHA ) return RI_BLEND_ALPHA;
    if ( st.bsrc == GL_ONE && st.bdst == GL_ONE_MINUS_SRC_ALPHA ) return RI_BLEND_PREMUL;
    if ( st.bsrc == GL_SRC_ALPHA && st.bdst == GL_ONE ) return RI_BLEND_ADD;
    if ( st.bsrc == GL_ONE && st.bdst == GL_ZERO ) return RI_BLEND_NONE;
    return RI_BLEND_ALPHA;
}

int SamplerOf ( const TexObj &t )
{
    int s = 0;
    if ( t.magF == GL_LINEAR ) s |= RI_SAMPLE_LINEAR;
    if ( t.wrapS == GL_REPEAT || t.wrapT == GL_REPEAT ) s |= RI_SAMPLE_REPEAT;
    bool mipFilter = t.minF != GL_LINEAR && t.minF != GL_NEAREST;
    if ( t.mips && mipFilter ) s |= RI_SAMPLE_MIPS;
    return s;
}

// The current scissor box in target pixels (origin top left). False if nothing can be drawn.
bool ScissorBox ( bool &on, int &x, int &y, int &w, int &h )
{
    on = st.scissorOn;
    if ( !on ) { x = y = 0; w = h = 0; return true; }
    x = st.scissor[0];
    w = st.scissor[2];
    h = st.scissor[3];
    y = targetH - ( st.scissor[1] + h );
    if ( x < 0 ) { w += x; x = 0; }
    if ( y < 0 ) { h += y; y = 0; }
    return w > 0 && h > 0;
}

// Atlas index of a backend texture, -1 if it is not a glyph atlas. Remembers the last answer
// (text and the shapes around it ask about the same texture over and over).
int lastAtlasHandle = 0, lastAtlasIndex = -1;
int AtlasIndex ( int handle )
{
    if ( handle != lastAtlasHandle ) {
        std::map<int, int>::iterator a = atlasByHandle.find ( handle );
        lastAtlasHandle = handle;
        lastAtlasIndex = a != atlasByHandle.end () ? a->second : -1;
    }
    return lastAtlasIndex;
}
void ForgetAtlasLookup () { lastAtlasHandle = 0; lastAtlasIndex = -1; }

// Makes the last draw call match the wanted state. False: nothing visible (empty scissor).
bool Want ( int tex, int sampler, int blend, bool alphaTest )
{
    bool on; int sx, sy, sw, sh;
    if ( !ScissorBox ( on, sx, sy, sw, sh ) ) return false;
    if ( !calls.empty () ) {
        RiDrawCall &c = calls.back ();
        bool sameRest = c.blend == blend && c.alphaTest == alphaTest && c.scissor == on &&
                        ( !on || ( c.sx == sx && c.sy == sy && c.sw == sw && c.sh == sh ) );
        if ( sameRest ) {
            if ( c.tex == tex && ( tex == 0 || c.sampler == sampler ) ) {
                if ( tex == 0 ) { whiteU = whiteV = 0.5f; }
                return true;
            }
            if ( tex == 0 ) {
                // Untextured shapes between glyphs: use the atlas's white texel, no new call.
                int a = AtlasIndex ( c.tex );
                if ( a >= 0 ) {
                    whiteU = atlases [a].whiteU;
                    whiteV = atlases [a].whiteV;
                    return true;
                }
            }
        }
    }
    RiDrawCall c;
    c.tex = tex; c.sampler = sampler; c.blend = blend; c.alphaTest = alphaTest;
    c.scissor = on; c.sx = sx; c.sy = sy; c.sw = sw; c.sh = sh;
    c.first = (int) verts.size (); c.count = 0;
    calls.push_back ( c );
    whiteU = whiteV = 0.5f;
    return true;
}

// Texture and sampler for primitives under the current state.
void CurrentTexture ( int &tex, int &sampler )
{
    tex = 0; sampler = 0;
    if ( !st.tex2d || !st.boundTex ) return;
    std::map<GLuint, TexObj>::iterator i = textures.find ( st.boundTex );
    if ( i == textures.end () || !i->second.handle ) return;
    tex = i->second.handle;
    sampler = SamplerOf ( i->second );
}

inline void Put ( float x, float y, float u, float v, unsigned int rgba )
{
    RiVertex r; r.x = x; r.y = y; r.u = u; r.v = v; r.rgba = rgba;
    verts.push_back ( r );
    calls.back ().count++;
}

inline void PutPV ( const PV &p, bool textured )
{
    if ( textured ) Put ( p.x, p.y, p.u, p.v, Pack ( p.c ) );
    else            Put ( p.x, p.y, whiteU, whiteV, Pack ( p.c ) );
}

// A triangle into the current call: Want () must have accepted the state first.
inline void PutTri ( const PV &a, const PV &b, const PV &c, bool textured )
{
    PutPV ( a, textured ); PutPV ( b, textured ); PutPV ( c, textured );
}

void Tri ( const PV &a, const PV &b, const PV &c, int tex, int sampler )
{
    if ( !Want ( tex, sampler, BlendMode (), false ) ) return;
    PutTri ( a, b, c, tex != 0 );
}

PV Lerp ( const PV &a, const PV &b, float t )
{
    PV r;
    r.x = a.x + ( b.x - a.x ) * t; r.y = a.y + ( b.y - a.y ) * t;
    r.u = a.u + ( b.u - a.u ) * t; r.v = a.v + ( b.v - a.v ) * t;
    for ( int i = 0; i < 4; ++i ) r.c[i] = a.c[i] + ( b.c[i] - a.c[i] ) * t;
    return r;
}

PV Offset ( const PV &p, float dx, float dy, float alphaScale )
{
    PV r = p;
    r.x += dx; r.y += dy;
    r.c[3] *= alphaScale;
    return r;
}

// One piece [t0, t1] of the line a-b.
void LinePiece ( const PV &a, const PV &b, float t0, float t1, float w, bool smooth, int tex, int sampler )
{
    PV p0 = Lerp ( a, b, t0 ), p1 = Lerp ( a, b, t1 );
    float dx = b.x - a.x, dy = b.y - a.y;
    if ( !smooth ) {
        float ox = 0, oy = 0;
        if ( fabsf ( dx ) >= fabsf ( dy ) ) oy = w * 0.5f;
        else                               ox = w * 0.5f;
        PV q0 = Offset ( p0, -ox, -oy, 1 ), q1 = Offset ( p1, -ox, -oy, 1 );
        PV q2 = Offset ( p1, ox, oy, 1 ),   q3 = Offset ( p0, ox, oy, 1 );
        Tri ( q0, q1, q2, tex, sampler );
        Tri ( q0, q2, q3, tex, sampler );
        return;
    }
    float len = sqrtf ( dx * dx + dy * dy );
    if ( len <= 0 ) return;
    float nx = -dy / len, ny = dx / len;
    float core = w * 0.5f - 0.5f;
    if ( core < 0 ) core = 0;
    float outer = w * 0.5f + 0.5f;
    PV ao = Offset ( p0, nx * outer, ny * outer, 0 ),  bo = Offset ( p1, nx * outer, ny * outer, 0 );
    PV ac = Offset ( p0, nx * core, ny * core, 1 ),    bc = Offset ( p1, nx * core, ny * core, 1 );
    PV ad = Offset ( p0, -nx * core, -ny * core, 1 ),  bd = Offset ( p1, -nx * core, -ny * core, 1 );
    PV ae = Offset ( p0, -nx * outer, -ny * outer, 0 ), be2 = Offset ( p1, -nx * outer, -ny * outer, 0 );
    Tri ( ao, bo, bc, tex, sampler ); Tri ( ao, bc, ac, tex, sampler );
    if ( core > 0 ) { Tri ( ac, bc, bd, tex, sampler ); Tri ( ac, bd, ad, tex, sampler ); }
    Tri ( ad, bd, be2, tex, sampler ); Tri ( ad, be2, ae, tex, sampler );
}

void Line ( const PV &a, const PV &b, int tex, int sampler )
{
    float dx = b.x - a.x, dy = b.y - a.y;
    if ( dx == 0 && dy == 0 ) return;
    bool smooth = st.lineSmooth && st.blend;
    float w = st.lineWidth;
    if ( !smooth ) { w = floorf ( w + 0.5f ); if ( w < 1 ) w = 1; }
    else if ( w < 1 ) w = 1;

    if ( !st.stipple || st.stipplePattern == 0xFFFF ) {
        LinePiece ( a, b, 0, 1, w, smooth, tex, sampler );
        return;
    }

    bool xmajor = fabsf ( dx ) >= fabsf ( dy );
    float s0 = xmajor ? a.x : a.y, s1 = xmajor ? b.x : b.y;
    float span = s1 - s0;
    int dir = span > 0 ? 1 : -1;
    int count;
    float firstC;
    if ( dir > 0 ) {
        int i0 = (int) ceilf ( s0 - 0.5f ), i1 = (int) ceilf ( s1 - 0.5f );
        count = i1 - i0; firstC = i0 + 0.5f;
    }
    else {
        int i0 = (int) floorf ( s0 - 0.5f ), i1 = (int) floorf ( s1 - 0.5f );
        count = i0 - i1; firstC = i0 + 0.5f;
    }
    int factor = st.stippleFactor < 1 ? 1 : st.stippleFactor;
    int runStart = -1;
    for ( int k = 0; k <= count; ++k ) {
        bool on = false;
        if ( k < count ) {
            on = ( ( st.stipplePattern >> ( ( stippleCounter / factor ) & 15 ) ) & 1 ) != 0;
            ++stippleCounter;
        }
        if ( on && runStart < 0 ) runStart = k;
        if ( !on && runStart >= 0 ) {
            float e0 = firstC + dir * ( runStart - 0.5f ), e1 = firstC + dir * ( k - 0.5f );
            float t0 = ( e0 - s0 ) / span, t1 = ( e1 - s0 ) / span;
            if ( t0 < 0 ) t0 = 0;
            if ( t1 > 1 ) t1 = 1;
            if ( t1 > t0 ) LinePiece ( a, b, t0, t1, w, smooth, tex, sampler );
            runStart = -1;
        }
    }
}

void Point ( const PV &p, int tex, int sampler )
{
    PV a = Offset ( p, -0.5f, -0.5f, 1 ), b = Offset ( p, 0.5f, -0.5f, 1 );
    PV c = Offset ( p, 0.5f, 0.5f, 1 ),   d = Offset ( p, -0.5f, 0.5f, 1 );
    Tri ( a, b, c, tex, sampler ); Tri ( a, c, d, tex, sampler );
}

void EmitPrimitive ()
{
    size_t n = prim.size ();
    if ( n == 0 ) return;
    int tex, sampler;
    CurrentTexture ( tex, sampler );
    switch ( primMode ) {
        case GL_POINTS:
            for ( size_t i = 0; i < n; ++i ) Point ( prim[i], tex, sampler );
            break;
        case GL_LINES:
            for ( size_t i = 0; i + 1 < n; i += 2 ) { stippleCounter = 0; Line ( prim[i], prim[i + 1], tex, sampler ); }
            break;
        case GL_LINE_STRIP:
        case GL_LINE_LOOP:
            stippleCounter = 0;
            for ( size_t i = 0; i + 1 < n; ++i ) Line ( prim[i], prim[i + 1], tex, sampler );
            if ( primMode == GL_LINE_LOOP && n > 2 ) Line ( prim[n - 1], prim[0], tex, sampler );
            break;
        default: {
            // Filled shapes: the state cannot change between glBegin and glEnd, so one check.
            if ( !Want ( tex, sampler, BlendMode (), false ) ) return;
            bool tx = tex != 0;
            switch ( primMode ) {
                case GL_TRIANGLES:
                    for ( size_t i = 0; i + 2 < n; i += 3 ) PutTri ( prim[i], prim[i + 1], prim[i + 2], tx );
                    break;
                case GL_TRIANGLE_STRIP:
                    for ( size_t i = 2; i < n; ++i ) {
                        if ( i & 1 ) PutTri ( prim[i - 1], prim[i - 2], prim[i], tx );
                        else         PutTri ( prim[i - 2], prim[i - 1], prim[i], tx );
                    }
                    break;
                case GL_TRIANGLE_FAN:
                case GL_POLYGON:
                    for ( size_t i = 2; i < n; ++i ) PutTri ( prim[0], prim[i - 1], prim[i], tx );
                    break;
                case GL_QUADS:
                    for ( size_t i = 0; i + 3 < n; i += 4 ) {
                        PutTri ( prim[i], prim[i + 1], prim[i + 2], tx );
                        PutTri ( prim[i], prim[i + 2], prim[i + 3], tx );
                    }
                    break;
                case GL_QUAD_STRIP:
                    for ( size_t i = 0; i + 3 < n; i += 2 ) {
                        PutTri ( prim[i], prim[i + 1], prim[i + 3], tx );
                        PutTri ( prim[i], prim[i + 3], prim[i + 2], tx );
                    }
                    break;
                default:
                    break;
            }
            break;
        }
    }
}

// Quad in target pixels with a texture (or white when tex == 0).
void Quad ( float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
            const float c [4], int tex, int sampler, int blend, bool alphaTest )
{
    if ( !Want ( tex, sampler, blend, alphaTest ) ) return;
    unsigned int rgba = Pack ( c );
    if ( tex == 0 ) { u0 = u1 = whiteU; v0 = v1 = whiteV; }
    Put ( x0, y0, u0, v0, rgba ); Put ( x1, y0, u1, v0, rgba ); Put ( x1, y1, u1, v1, rgba );
    Put ( x0, y0, u0, v0, rgba ); Put ( x1, y1, u1, v1, rgba ); Put ( x0, y1, u0, v1, rgba );
}

unsigned long long HashBytes ( const unsigned char *p, size_t n )
{
    unsigned long long h1 = 0x9E3779B97F4A7C15ULL, h2 = 0xC2B2AE3D27D4EB4FULL;
    size_t words = n / 16;
    const unsigned char *q = p;
    for ( size_t i = 0; i < words; ++i, q += 16 ) {
        unsigned long long a, b;
        memcpy ( &a, q, 8 ); memcpy ( &b, q + 8, 8 );
        h1 = ( h1 ^ a ) * 0x100000001B3ULL; h1 ^= h1 >> 29;
        h2 = ( h2 ^ b ) * 0x100000001B3ULL; h2 ^= h2 >> 31;
    }
    for ( size_t i = words * 16; i < n; ++i ) h1 = ( h1 ^ p[i] ) * 0x100000001B3ULL;
    return h1 ^ ( h2 * 31 ) ^ n;
}

int BytesPerPixel ( GLenum format )
{
    switch ( format ) {
        case GL_RGB: case GL_BGR:   return 3;
        case GL_LUMINANCE_ALPHA:    return 2;
        case GL_LUMINANCE: case GL_ALPHA: return 1;
        default:                    return 4;
    }
}

// Source pixels -> tightly packed RGBA. One loop per format (this runs on every changed upload).
void ToRGBA ( std::vector<unsigned char> &out, int w, int h, GLenum format, GLint internal, const void *data )
{
    size_t n = (size_t) w * h;
    out.resize ( n * 4 );
    if ( !n ) return;
    unsigned char *d = &out[0];
    if ( !data ) { memset ( d, 0, n * 4 ); return; }
    const unsigned char *s = (const unsigned char *) data;
    switch ( format ) {
        case GL_RGBA: memcpy ( d, s, n * 4 ); break;
        case GL_BGRA: for ( size_t i = 0; i < n; ++i, s += 4, d += 4 ) { d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; d[3] = s[3]; } break;
        case GL_RGB:  for ( size_t i = 0; i < n; ++i, s += 3, d += 4 ) { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255; } break;
        case GL_BGR:  for ( size_t i = 0; i < n; ++i, s += 3, d += 4 ) { d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; d[3] = 255; } break;
        case GL_LUMINANCE: for ( size_t i = 0; i < n; ++i, d += 4 ) { d[0] = d[1] = d[2] = s[i]; d[3] = 255; } break;
        case GL_LUMINANCE_ALPHA: for ( size_t i = 0; i < n; ++i, s += 2, d += 4 ) { d[0] = d[1] = d[2] = s[0]; d[3] = s[1]; } break;
        case GL_ALPHA: for ( size_t i = 0; i < n; ++i, d += 4 ) { d[0] = d[1] = d[2] = 255; d[3] = s[i]; } break;
        default: memset ( d, 255, n * 4 ); break;
    }
    bool dropAlpha = internal == GL_RGB || internal == 3 || internal == GL_RGB8;
    if ( dropAlpha && format != GL_RGB && format != GL_BGR && format != GL_LUMINANCE ) {
        unsigned char *a = &out[3];
        for ( size_t i = 0; i < n; ++i, a += 4 ) *a = 255;
    }
}

int PixelsTexture ( const void *data, int w, int h, GLenum format )
{
    unsigned long long hash = HashBytes ( (const unsigned char *) data, (size_t) w * h * BytesPerPixel ( format ) ) ^ format;
    PixCache &pc = pixcache [data];
    if ( pc.handle && pc.w == w && pc.h == h && pc.hash == hash ) { pc.lastFrame = frameNo; return pc.handle; }
    if ( pc.handle && ( pc.w != w || pc.h != h ) ) { RiRenderFlush (); be->DeleteTexture ( pc.handle ); pc.handle = 0; }
    if ( !pc.handle ) pc.handle = be->CreateTexture ( w, h, false, false );
    else RiRenderFlush ();                // pending draws use the old picture
    std::vector<unsigned char> rgba;
    ToRGBA ( rgba, w, h, format, GL_RGBA, data );
    if ( pc.handle ) be->UploadTexture ( pc.handle, 0, 0, w, h, &rgba[0] );
    pc.w = w; pc.h = h; pc.hash = hash; pc.lastFrame = frameNo;
    return pc.handle;
}

void UploadTexObj ( TexObj &t )
{
    if ( t.w <= 0 || t.h <= 0 ) return;
    t.handle = be->CreateTexture ( t.w, t.h, false, t.mips );
    if ( t.handle && !t.shadow.empty () ) be->UploadTexture ( t.handle, 0, 0, t.w, t.h, &t.shadow[0] );
}

void Rebuild ()
{
    // After a lost device: every backend object is gone. Recreate from the shadow copies.
    for ( std::map<GLuint, TexObj>::iterator i = textures.begin (); i != textures.end (); ++i )
        if ( i->second.handle ) UploadTexObj ( i->second );
    atlasByHandle.clear ();
    ForgetAtlasLookup ();
    for ( size_t i = 0; i < atlases.size (); ++i ) {
        Atlas &a = atlases[i];
        a.handle = be->CreateTexture ( a.w, a.h, false, false );
        if ( a.handle ) be->UploadTexture ( a.handle, 0, 0, a.w, a.h, &a.shadow[0] );
        atlasByHandle [a.handle] = (int) i;
    }
    pixcache.clear ();
    blurReset ();
}

} // namespace

// ---- lifetime ------------------------------------------------------------------------------

void RiRenderStart ( RiBackend *backend, int w, int h, int renderScale )
{
    be = backend;
    sceneW = w; sceneH = h; rscale = renderScale < 1 ? 1 : renderScale;
    targetH = sceneH;
    textures.clear (); nextName = 1;
    atlases.clear (); atlasByHandle.clear (); pixcache.clear ();
    ForgetAtlasLookup ();
    verts.clear (); calls.clear ();
    verts.reserve ( 65536 );
    ResetState ();
    ri_recording = be != NULL;
    if ( be ) { printf ( "Graphics: batching renderer on %s\n", be->Name () ); fflush ( stdout ); }
}

void RiRenderStop ()
{
    if ( !be ) { ri_recording = false; return; }
    RiTextShutdown ();
    verts.clear (); calls.clear ();
    textures.clear (); atlases.clear (); atlasByHandle.clear (); pixcache.clear ();
    ForgetAtlasLookup ();
    delete be;
    be = NULL;
    ri_recording = false;
}

RiBackend *RiRenderBackend () { return be; }

void RiRenderSetSceneSize ( int w, int h, int renderScale )
{
    RiRenderFlush ();
    sceneW = w; sceneH = h; rscale = renderScale < 1 ? 1 : renderScale;
    targetH = sceneH;
    st.viewport[0] = st.viewport[1] = 0; st.viewport[2] = w; st.viewport[3] = h;
}

void RiRenderFlush ()
{
    if ( !be || verts.empty () ) { verts.clear (); calls.clear (); return; }
    // Drop empty calls
    size_t out = 0;
    for ( size_t i = 0; i < calls.size (); ++i ) if ( calls[i].count > 0 ) calls[out++] = calls[i];
    calls.resize ( out );
    if ( !calls.empty () ) be->Draw ( &verts[0], (int) verts.size (), &calls[0], (int) calls.size () );
    frameCalls += (int) calls.size ();
    frameVerts += (int) verts.size ();
    verts.clear ();
    calls.clear ();
}

void RiRenderEndFrame ()
{
    if ( !be ) return;
    RiRenderFlush ();
    statCalls = frameCalls; statVerts = frameVerts;
    frameCalls = frameVerts = 0;
    ++frameNo;
    if ( ( frameNo & 63 ) == 0 ) {
        for ( std::map<const void *, PixCache>::iterator i = pixcache.begin (); i != pixcache.end (); ) {
            if ( frameNo - i->second.lastFrame > 600 ) {
                if ( i->second.handle ) be->DeleteTexture ( i->second.handle );
                pixcache.erase ( i++ );
            }
            else ++i;
        }
    }
    if ( be->DeviceLost () ) {
        printf ( "Graphics: the graphics device was lost, recreating it\n" ); fflush ( stdout );
        if ( be->Recreate () ) Rebuild ();
    }
}

void RiRenderStats ( int *drawCalls, int *vertices )
{
    if ( drawCalls ) *drawCalls = statCalls;
    if ( vertices ) *vertices = statVerts;
}

// ---- blur (GciBlurRegion) --------------------------------------------------------------------

bool RiRenderBlurRegion ( int x, int y, int w, int h )
{
    if ( !be ) return false;
    int k = rscale;
    int sx = x * k, sy = y * k, sw = w * k, sh = h * k;
    if ( sx < 0 ) { sw += sx; sx = 0; }
    if ( sy < 0 ) { sh += sy; sy = 0; }
    if ( sx + sw > sceneW ) sw = sceneW - sx;
    if ( sy + sh > sceneH ) sh = sceneH - sy;
    if ( sw < 8 || sh < 8 ) return false;
    int down = 4 * k;
    int dw = sw / down, dh = sh / down;
    if ( dw < 2 ) dw = 2;
    if ( dh < 2 ) dh = 2;

    if ( blurOwner != be ) { blurReset (); blurOwner = be; }
    int &fullTex = blurFull, &fullW = blurFullW, &fullH = blurFullH;
    int &smallTex = blurSmall, &smallW = blurSmallW, &smallH = blurSmallH;
    if ( be->DeviceLost () ) return false;

    RiRenderFlush ();
    if ( !fullTex || fullW < sw || fullH < sh ) {
        if ( fullTex ) be->DeleteTexture ( fullTex );
        fullW = sw > fullW ? sw : fullW; fullH = sh > fullH ? sh : fullH;
        fullTex = be->CreateTexture ( fullW, fullH, false, false );
    }
    if ( !smallTex || smallW < dw || smallH < dh ) {
        if ( smallTex ) be->DeleteTexture ( smallTex );
        smallW = dw > smallW ? dw : smallW; smallH = dh > smallH ? dh : smallH;
        smallTex = be->CreateTexture ( smallW, smallH, true, false );
    }
    if ( !fullTex || !smallTex ) return false;

    static const float taps [5][2] = { { 0, 0 }, { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } };
    std::vector<RiVertex> v;
    RiDrawCall c;
    c.sampler = RI_SAMPLE_LINEAR; c.blend = RI_BLEND_ALPHA; c.alphaTest = false;
    c.first = 0;

    // 1. The region at full resolution, 2. shrunk into the small target with offset taps.
    be->CopySceneToTexture ( fullTex, sx, sy, sw, sh );
    float u = (float) sw / fullW, vv = (float) sh / fullH;
    for ( int i = 0; i < 5; ++i ) {
        float dx = taps[i][0] * 0.35f, dy = taps[i][1] * 0.35f;
        float c4 [4] = { 1, 1, 1, 1.0f / ( i + 1 ) };
        unsigned int rgba = Pack ( c4 );
        RiVertex q [6] = {
            { dx, dy, 0, 0, rgba }, { dw + dx, dy, u, 0, rgba }, { dw + dx, dh + dy, u, vv, rgba },
            { dx, dy, 0, 0, rgba }, { dw + dx, dh + dy, u, vv, rgba }, { dx, dh + dy, 0, vv, rgba } };
        v.insert ( v.end (), q, q + 6 );
    }
    c.tex = fullTex; c.scissor = true; c.sx = 0; c.sy = 0; c.sw = dw; c.sh = dh; c.count = (int) v.size ();
    be->SetTarget ( smallTex );
    be->Draw ( &v[0], (int) v.size (), &c, 1 );
    be->SetTarget ( 0 );

    // 3. Stretched back over the region, clipped to it.
    v.clear ();
    float su = ( dw - 0.5f ) / smallW, sv = ( dh - 0.5f ) / smallH;
    for ( int i = 0; i < 5; ++i ) {
        float off = 1.5f * k;
        float dx = taps[i][0] * off, dy = taps[i][1] * off;
        float c4 [4] = { 1, 1, 1, 1.0f / ( i + 1 ) };
        unsigned int rgba = Pack ( c4 );
        float x0 = sx + dx, y0 = sy + dy, x1 = sx + sw + dx, y1 = sy + sh + dy;
        RiVertex q [6] = {
            { x0, y0, 0, 0, rgba }, { x1, y0, su, 0, rgba }, { x1, y1, su, sv, rgba },
            { x0, y0, 0, 0, rgba }, { x1, y1, su, sv, rgba }, { x0, y1, 0, sv, rgba } };
        v.insert ( v.end (), q, q + 6 );
    }
    c.tex = smallTex; c.scissor = true; c.sx = sx; c.sy = sy; c.sw = sw; c.sh = sh; c.count = (int) v.size ();
    be->Draw ( &v[0], (int) v.size (), &c, 1 );
    return true;
}

// ---- helpers for ri_text.cpp ---------------------------------------------------------------

bool RiRasterFor ( int x, int y, float *wx, float *wy )
{
    return Project ( (float) x, (float) y, 0.0f, *wx, *wy );
}

void RiCurrentColour ( float rgba [4] )
{
    memcpy ( rgba, st.color, sizeof ( st.color ) );
}

int RiAtlasCreate ( int w, int h )
{
    if ( !be ) return -1;
    Atlas a;
    a.w = w; a.h = h;
    a.shadow.assign ( (size_t) w * h * 4, 0 );
    // A white 4x4 block in the bottom right corner: untextured shapes can share the atlas call.
    for ( int y = h - 4; y < h; ++y )
        for ( int x = w - 4; x < w; ++x ) memset ( &a.shadow [ ( (size_t) y * w + x ) * 4 ], 255, 4 );
    a.whiteU = ( w - 2.0f ) / w; a.whiteV = ( h - 2.0f ) / h;
    a.handle = be->CreateTexture ( w, h, false, false );
    if ( !a.handle ) return -1;
    be->UploadTexture ( a.handle, 0, 0, w, h, &a.shadow[0] );
    atlases.push_back ( a );
    atlasByHandle [a.handle] = (int) atlases.size () - 1;
    ForgetAtlasLookup ();
    return (int) atlases.size () - 1;
}

void RiAtlasUpload ( int id, int x, int y, int w, int h, const unsigned char *rgba )
{
    if ( !be || id < 0 || id >= (int) atlases.size () || w <= 0 || h <= 0 ) return;
    Atlas &a = atlases[id];
    for ( int row = 0; row < h; ++row )
        memcpy ( &a.shadow [ ( (size_t) ( y + row ) * a.w + x ) * 4 ], rgba + (size_t) row * w * 4, (size_t) w * 4 );
    be->UploadTexture ( a.handle, x, y, w, h, rgba );
}

void RiEmitGlyphQuad ( int id, float x0, float y0, float x1, float y1,
                       float u0, float v0, float u1, float v1, const float rgba [4], bool forceAlphaBlend, bool alphaTest )
{
    if ( !be || id < 0 || id >= (int) atlases.size () ) return;
    int blend = forceAlphaBlend ? RI_BLEND_ALPHA : BlendMode ();
    Quad ( x0, y0, x1, y1, u0, v0, u1, v1, rgba, atlases[id].handle, 0, blend, alphaTest );
}

// ---- GL emulation ----------------------------------------------------------------------------

void riBegin ( GLenum mode )
{
    inBegin = true;
    primMode = mode;
    prim.clear ();
}

void riEnd ()
{
    if ( !inBegin ) return;
    inBegin = false;
    EmitPrimitive ();
    prim.clear ();
}

void riVertex ( float x, float y, float z )
{
    if ( !inBegin ) return;
    PV p;
    Project ( x, y, z, p.x, p.y );
    p.u = st.tc[0]; p.v = st.tc[1];
    memcpy ( p.c, st.color, sizeof ( p.c ) );
    prim.push_back ( p );
}

void riColor ( float r, float g, float b, float a )
{
    st.color[0] = r; st.color[1] = g; st.color[2] = b; st.color[3] = a;
}

void riTexCoord ( float s, float t ) { st.tc[0] = s; st.tc[1] = t; }

void riEnable ( GLenum cap, bool on )
{
    switch ( cap ) {
        case GL_BLEND:        st.blend = on; break;
        case GL_SCISSOR_TEST: st.scissorOn = on; break;
        case GL_TEXTURE_2D:   st.tex2d = on; break;
        case GL_LINE_STIPPLE: st.stipple = on; break;
        case GL_LINE_SMOOTH:  st.lineSmooth = on; break;
        default: break;       // depth, lighting, fog, ...: the game turns them off and never uses them
    }
}

GLboolean riIsEnabled ( GLenum cap )
{
    switch ( cap ) {
        case GL_BLEND:        return st.blend;
        case GL_SCISSOR_TEST: return st.scissorOn;
        case GL_TEXTURE_2D:   return st.tex2d;
        case GL_LINE_STIPPLE: return st.stipple;
        case GL_LINE_SMOOTH:  return st.lineSmooth;
        default: return GL_FALSE;
    }
}

void riBlendFunc ( GLenum s, GLenum d ) { st.bsrc = s; st.bdst = d; }
void riLineWidth ( float w ) { st.lineWidth = w; }
void riLineStipple ( GLint factor, GLushort pattern ) { st.stippleFactor = factor; st.stipplePattern = pattern; }

void riScissor ( GLint x, GLint y, GLsizei w, GLsizei h )
{
    st.scissor[0] = x; st.scissor[1] = y; st.scissor[2] = w; st.scissor[3] = h;
}

void riViewport ( GLint x, GLint y, GLsizei w, GLsizei h )
{
    st.viewport[0] = x; st.viewport[1] = y; st.viewport[2] = w; st.viewport[3] = h;
}

void riMatrixMode ( GLenum mode ) { if ( mode == GL_PROJECTION || mode == GL_MODELVIEW ) st.matrixMode = mode; }
void riLoadIdentity () { Identity ( CurrentMatrix () ); mvpDirty = true; }

void riPushMatrix ()
{
    if ( st.matrixMode == GL_PROJECTION ) projStack.push_back ( proj );
    else modelStack.push_back ( model );
}

void riPopMatrix ()
{
    std::vector<Mat> &s = st.matrixMode == GL_PROJECTION ? projStack : modelStack;
    if ( s.empty () ) return;
    CurrentMatrix () = s.back ();
    s.pop_back ();
    mvpDirty = true;
}

void riOrtho ( double l, double r, double b, double t, double n, double f )
{
    Mat o;
    Identity ( o );
    o.m[0] = 2.0 / ( r - l ); o.m[5] = 2.0 / ( t - b ); o.m[10] = -2.0 / ( f - n );
    o.m[12] = -( r + l ) / ( r - l ); o.m[13] = -( t + b ) / ( t - b ); o.m[14] = -( f + n ) / ( f - n );
    CurrentMatrix () = Mul ( CurrentMatrix (), o );
    mvpDirty = true;
}

void riTranslate ( double x, double y, double z )
{
    Mat o;
    Identity ( o );
    o.m[12] = x; o.m[13] = y; o.m[14] = z;
    CurrentMatrix () = Mul ( CurrentMatrix (), o );
    mvpDirty = true;
}

void riPerspective ( double fovy, double aspect, double zNear, double zFar )
{
    double f = 1.0 / tan ( fovy * 3.14159265358979323846 / 360.0 );
    Mat o;
    memset ( o.m, 0, sizeof ( o.m ) );
    o.m[0] = f / aspect; o.m[5] = f;
    o.m[10] = ( zFar + zNear ) / ( zNear - zFar ); o.m[11] = -1.0;
    o.m[14] = 2.0 * zFar * zNear / ( zNear - zFar );
    CurrentMatrix () = Mul ( CurrentMatrix (), o );
    mvpDirty = true;
}

void riPushAttrib ( GLbitfield mask )
{
    attribStack.push_back ( std::make_pair ( mask, st ) );
}

void riPopAttrib ()
{
    if ( attribStack.empty () ) return;
    GLbitfield m = attribStack.back ().first;
    const State &s = attribStack.back ().second;
    if ( m & GL_CURRENT_BIT ) {
        memcpy ( st.color, s.color, sizeof ( st.color ) ); memcpy ( st.tc, s.tc, sizeof ( st.tc ) );
        memcpy ( st.raster, s.raster, sizeof ( st.raster ) ); st.rasterValid = s.rasterValid;
        memcpy ( st.rasterColor, s.rasterColor, sizeof ( st.rasterColor ) );
    }
    if ( m & GL_ENABLE_BIT ) {
        st.blend = s.blend; st.scissorOn = s.scissorOn; st.tex2d = s.tex2d;
        st.stipple = s.stipple; st.lineSmooth = s.lineSmooth;
    }
    if ( m & GL_COLOR_BUFFER_BIT ) {
        st.blend = s.blend; st.bsrc = s.bsrc; st.bdst = s.bdst;
        memcpy ( st.clearColor, s.clearColor, sizeof ( st.clearColor ) );
    }
    if ( m & GL_LINE_BIT ) {
        st.lineWidth = s.lineWidth; st.stippleFactor = s.stippleFactor; st.stipplePattern = s.stipplePattern;
        st.stipple = s.stipple; st.lineSmooth = s.lineSmooth;
    }
    if ( m & GL_SCISSOR_BIT ) { memcpy ( st.scissor, s.scissor, sizeof ( st.scissor ) ); st.scissorOn = s.scissorOn; }
    if ( m & GL_TEXTURE_BIT ) { st.boundTex = s.boundTex; st.tex2d = s.tex2d; }
    if ( m & GL_VIEWPORT_BIT ) memcpy ( st.viewport, s.viewport, sizeof ( st.viewport ) );
    if ( m & GL_PIXEL_MODE_BIT ) { st.zoomX = s.zoomX; st.zoomY = s.zoomY; }
    if ( m & GL_LIGHTING_BIT ) st.shade = s.shade;
    if ( m & GL_TRANSFORM_BIT ) st.matrixMode = s.matrixMode;
    attribStack.pop_back ();
}

void riRasterPos ( float x, float y )
{
    float wx, wy;
    st.rasterValid = Project ( x, y, 0.0f, wx, wy );
    st.raster[0] = wx; st.raster[1] = targetH - wy; st.raster[2] = 0; st.raster[3] = 1;
    memcpy ( st.rasterColor, st.color, sizeof ( st.color ) );
}

void riPixelZoom ( float x, float y ) { st.zoomX = x; st.zoomY = y; }

void riBitmap ( GLsizei, GLsizei, float, float, float xmove, float ymove, const GLubyte * )
{
    // Only the raster move: the game draws no bitmaps itself (text comes from ri_text.cpp).
    if ( st.rasterValid ) { st.raster[0] += xmove; st.raster[1] += ymove; }
}

void riDrawPixels ( GLsizei w, GLsizei h, GLenum format, GLenum type, const void *data )
{
    if ( !be || !st.rasterValid || !data || w <= 0 || h <= 0 || type != GL_UNSIGNED_BYTE ) return;
    if ( format != GL_RGBA && format != GL_RGB && format != GL_BGRA ) return;
    int tex = PixelsTexture ( data, w, h, format );
    if ( !tex ) return;
    float x0 = st.raster[0], x1 = x0 + w * st.zoomX;
    float yUp0 = st.raster[1], yUp1 = yUp0 + h * st.zoomY;
    float top = targetH - yUp1, bottom = targetH - yUp0;
    static const float white [4] = { 1, 1, 1, 1 };
    // Row 0 of the pixels is the bottom row.
    Quad ( x0, top, x1, bottom, 0, 1, 1, 0, white, tex, 0, BlendMode (), false );
}

void riReadPixels ( GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void *data )
{
    if ( !be || w <= 0 || h <= 0 || !data || type != GL_UNSIGNED_BYTE ) return;
    RiRenderFlush ();
    std::vector<unsigned char> rgba ( (size_t) w * h * 4 );
    int top = sceneH - ( y + h );
    if ( !be->ReadScene ( x, top, w, h, &rgba[0] ) ) { memset ( data, 0, (size_t) w * h * 3 ); return; }
    int bpp = ( format == GL_RGB || format == GL_BGR ) ? 3 : 4;
    size_t stride = (size_t) w * bpp;
    if ( packAlign > 1 ) stride = ( stride + packAlign - 1 ) / packAlign * packAlign;
    unsigned char *out = (unsigned char *) data;
    for ( int row = 0; row < h; ++row ) {
        const unsigned char *s = &rgba [ (size_t) ( h - 1 - row ) * w * 4 ];   // GL rows go bottom up
        unsigned char *d = out + row * stride;
        for ( int i = 0; i < w; ++i, s += 4, d += bpp ) {
            if ( format == GL_BGRA || format == GL_BGR ) { d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; }
            else { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; }
            if ( bpp == 4 ) d[3] = s[3];
        }
    }
}

void riPixelStorei ( GLenum pname, GLint param )
{
    if ( pname == GL_PACK_ALIGNMENT && ( param == 1 || param == 2 || param == 4 || param == 8 ) ) packAlign = param;
}

void riClearColor ( float r, float g, float b, float a )
{
    st.clearColor[0] = r; st.clearColor[1] = g; st.clearColor[2] = b; st.clearColor[3] = a;
}

void riClear ( GLbitfield mask )
{
    if ( !be || !( mask & GL_COLOR_BUFFER_BIT ) ) return;
    // glClear honours the scissor box, so it is a plain quad.
    Quad ( 0, 0, (float) sceneW, (float) targetH, 0, 0, 0, 0, st.clearColor, 0, 0, RI_BLEND_NONE, false );
}

void riGenTextures ( GLsizei n, GLuint *names )
{
    for ( GLsizei i = 0; i < n; ++i ) {
        while ( textures.count ( nextName ) ) ++nextName;
        names[i] = nextName;
        textures [nextName];       // reserve
        ++nextName;
    }
}

void riDeleteTextures ( GLsizei n, const GLuint *names )
{
    RiRenderFlush ();
    for ( GLsizei i = 0; i < n; ++i ) {
        std::map<GLuint, TexObj>::iterator t = textures.find ( names[i] );
        if ( t == textures.end () ) continue;
        if ( t->second.handle && be ) be->DeleteTexture ( t->second.handle );
        textures.erase ( t );
        if ( st.boundTex == names[i] ) st.boundTex = 0;
    }
}

GLboolean riIsTexture ( GLuint name )
{
    std::map<GLuint, TexObj>::iterator t = textures.find ( name );
    return t != textures.end () && t->second.handle != 0;
}

void riBindTexture ( GLenum, GLuint name )
{
    st.boundTex = name;
    if ( name ) textures [name];
}

void riTexParameteri ( GLenum, GLenum pname, GLint param )
{
    if ( !st.boundTex ) return;
    TexObj &t = textures [st.boundTex];
    switch ( pname ) {
        case GL_TEXTURE_MIN_FILTER: t.minF = param; break;
        case GL_TEXTURE_MAG_FILTER: t.magF = param; break;
        case GL_TEXTURE_WRAP_S:     t.wrapS = param; break;
        case GL_TEXTURE_WRAP_T:     t.wrapT = param; break;
        default: break;
    }
}

void riTexImage2D ( GLenum, GLint level, GLint internal, GLsizei w, GLsizei h, GLint,
                    GLenum format, GLenum type, const void *data, bool mips )
{
    if ( !be || level != 0 || !st.boundTex || w <= 0 || h <= 0 || type != GL_UNSIGNED_BYTE ) return;
    TexObj &t = textures [st.boundTex];
    bool wantMips = mips || ( t.minF != GL_LINEAR && t.minF != GL_NEAREST );
    // Some screens (the gateway map, imagebutton_drawtextured) upload the same picture into the
    // same texture every frame. Skip the conversion, the upload and the mipmaps when nothing changed:
    // hashing is far cheaper, and the batch is not split by a flush.
    unsigned long long hash = 0;
    if ( data ) {
        hash = HashBytes ( (const unsigned char *) data, (size_t) w * h * BytesPerPixel ( format ) );
        hash ^= ( (unsigned long long) format << 32 ) ^ ( (unsigned long long) (unsigned) internal << 48 ) ^ 1;
    }
    if ( hash && t.handle && t.w == w && t.h == h && t.mips == wantMips && t.srcHash == hash ) return;
    RiRenderFlush ();              // draws already recorded use the old picture
    if ( t.handle && ( t.w != w || t.h != h || t.mips != wantMips ) ) { be->DeleteTexture ( t.handle ); t.handle = 0; }
    t.w = w; t.h = h; t.mips = wantMips; t.srcHash = hash;
    ToRGBA ( t.shadow, w, h, format, internal, data );
    if ( !t.handle ) t.handle = be->CreateTexture ( w, h, false, wantMips );
    if ( t.handle ) be->UploadTexture ( t.handle, 0, 0, w, h, &t.shadow[0] );
}

void riGetFloatv ( GLenum pname, GLfloat *out )
{
    switch ( pname ) {
        case GL_CURRENT_COLOR:           memcpy ( out, st.color, sizeof ( st.color ) ); break;
        case GL_CURRENT_RASTER_POSITION: memcpy ( out, st.raster, sizeof ( st.raster ) ); break;
        case GL_CURRENT_RASTER_COLOR:    memcpy ( out, st.rasterColor, sizeof ( st.rasterColor ) ); break;
        case GL_COLOR_CLEAR_VALUE:       memcpy ( out, st.clearColor, sizeof ( st.clearColor ) ); break;
        case GL_LINE_WIDTH:              out[0] = st.lineWidth; break;
        default:                         out[0] = 0; break;
    }
}

void riGetIntegerv ( GLenum pname, GLint *out )
{
    switch ( pname ) {
        case GL_VIEWPORT:         memcpy ( out, st.viewport, sizeof ( st.viewport ) ); break;
        case GL_SCISSOR_BOX:      memcpy ( out, st.scissor, sizeof ( st.scissor ) ); break;
        case GL_MAX_TEXTURE_SIZE: out[0] = be ? be->MaxTextureSize () : 2048; break;
        case GL_MAX_VIEWPORT_DIMS: out[0] = out[1] = be ? be->MaxTextureSize () : 2048; break;
        case GL_TEXTURE_BINDING_2D: out[0] = (GLint) st.boundTex; break;
        case GL_PACK_ALIGNMENT:   out[0] = packAlign; break;
        case GL_UNPACK_ALIGNMENT: out[0] = 4; break;
        case GL_MATRIX_MODE:      out[0] = (GLint) st.matrixMode; break;
        default:                  out[0] = 0; break;
    }
}

const GLubyte *riGetString ( GLenum name )
{
    static char renderer [128];
    switch ( name ) {
        case GL_VENDOR:   return (const GLubyte *) "Uplink ReImagined";
        case GL_RENDERER:
            snprintf ( renderer, sizeof ( renderer ), "batching renderer on %s", be ? be->Name () : "nothing" );
            return (const GLubyte *) renderer;
        case GL_VERSION:  return (const GLubyte *) "1.1 (ReImagined batching renderer)";
        case GL_EXTENSIONS: return (const GLubyte *) "";
        default: return (const GLubyte *) "";
    }
}

void riShadeModel ( GLenum mode ) { st.shade = mode; }

// ---- image scaling without GLU ---------------------------------------------------------------

void RiScaleImageRGBA ( const unsigned char *src, int sw, int sh, unsigned char *dst, int dw, int dh )
{
    if ( !src || !dst || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0 ) return;
    // Separable area average: each destination pixel averages the source area it covers.
    std::vector<float> tmp ( (size_t) dw * sh * 4 );
    double fx = (double) sw / dw;
    for ( int y = 0; y < sh; ++y )
        for ( int x = 0; x < dw; ++x ) {
            double a = x * fx, b = ( x + 1 ) * fx;
            double acc [4] = { 0, 0, 0, 0 }, wsum = 0;
            for ( int sx = (int) a; sx < sw && sx < b; ++sx ) {
                double lo = sx > a ? sx : a, hi = sx + 1 < b ? sx + 1 : b;
                double wgt = hi - lo;
                if ( wgt <= 0 ) continue;
                const unsigned char *p = src + ( (size_t) y * sw + sx ) * 4;
                for ( int c = 0; c < 4; ++c ) acc[c] += p[c] * wgt;
                wsum += wgt;
            }
            float *o = &tmp [ ( (size_t) y * dw + x ) * 4 ];
            for ( int c = 0; c < 4; ++c ) o[c] = (float) ( wsum > 0 ? acc[c] / wsum : 0 );
        }
    double fy = (double) sh / dh;
    for ( int y = 0; y < dh; ++y ) {
        double a = y * fy, b = ( y + 1 ) * fy;
        for ( int x = 0; x < dw; ++x ) {
            double acc [4] = { 0, 0, 0, 0 }, wsum = 0;
            for ( int sy = (int) a; sy < sh && sy < b; ++sy ) {
                double lo = sy > a ? sy : a, hi = sy + 1 < b ? sy + 1 : b;
                double wgt = hi - lo;
                if ( wgt <= 0 ) continue;
                const float *p = &tmp [ ( (size_t) sy * dw + x ) * 4 ];
                for ( int c = 0; c < 4; ++c ) acc[c] += p[c] * wgt;
                wsum += wgt;
            }
            unsigned char *o = dst + ( (size_t) y * dw + x ) * 4;
            for ( int c = 0; c < 4; ++c ) {
                double v = wsum > 0 ? acc[c] / wsum : 0;
                o[c] = (unsigned char) ( v < 0 ? 0 : v > 255 ? 255 : v + 0.5 );
            }
        }
    }
}
