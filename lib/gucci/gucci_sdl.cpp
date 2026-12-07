#ifdef USE_SDL

#ifdef WIN32
#include <windows.h>
#else
#include <sys/time.h>
#include <sys/resource.h>
#endif

#include <list>
#include <iostream>

#include <SDL.h>   // ReImagined: SDL2 (was SDL 1.2)
#include <GL/gl.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "ri_vsync.h"          // ReImagined: UPLINK_NOVSYNC
#include "gucci.h"
#include "gucci_internal.h"
#ifdef _WIN32
#include <SDL_syswm.h>   // ReImagined: HWND for the D3D11 presenter
#include "gucci_d3d11.h"
#endif
#include "ri_render.h"        // ReImagined (render overhaul): batching renderer
#include "ri_backend_gl.h"

using namespace std;

#include "mmgr.h"

#define GciAbs(num) (((num)>0)?(num):-(num))


// ReImagined (render overhaul): Direct3D 11 presenter mode (Windows, GCI_D3D11; UPLINK_D3D11=0/1 overrides). The game
// still renders with GL, on a hidden GL window, into the scene target; each finished frame is
// read back and shown through a flip-model swap chain on the visible (non-GL) window.
static bool d3dPresent = false;
// ReImagined (render overhaul, step 2): nativeD3D = the game draws through the batching recorder
// straight into Direct3D 11, with no GL context at all (Windows default). batchGL = the same
// recorder over OpenGL (UPLINK_RENDERER=batch), so Linux CI can check the recorder.
static bool nativeD3D = false;
static bool batchGL = false;
static RiBackend *nativeBackend = NULL;
static int  nativeSharpMultiple = 0;
static SDL_Window *glWindow = NULL;
static unsigned char *d3dPixels = NULL;
static size_t d3dPixelsSize = 0;
#define GCI_GL_BGRA_EXT 0x80E1
static bool _gciHasFocus = true;        // ReImagined: window focus state
static SDL_Window   *window   = NULL;   // ReImagined: SDL2 window + GL context
static SDL_GLContext glcontext = NULL;
static int screenW = 0, screenH = 0;

static unsigned _GciGetAccurateTime ();

static bool _GciIsInitGraphicsLibrary = false;

// ============================================================================
// ReImagined (A1): resolution-independent UI scaling.
//
// The game still draws in "logical" pixels (the size passed to GciInitGraphics),
// but into an off-screen framebuffer of that size. GciSwapBuffers presents that
// buffer scaled into the real window: nearest-neighbour for whole multiples
// (pixel-crisp 2001 look), "sharp bilinear" (nearest up to the next whole
// multiple, then linear down) for fractional scales. Mouse coordinates are
// mapped back to logical pixels before the game sees them. Because every draw
// call lands in the logical-size buffer, glScissor / glReadPixels / glBitmap /
// glDrawPixels sites in the game need no changes.
//
// The colour buffers are renderbuffers, not textures, on purpose: the game
// binds texture name 1 directly (opengl_interface.cpp) and assumes its own
// first glGenTextures returns 1.

#ifndef APIENTRY
#define APIENTRY
#endif

#define GCI_GL_FRAMEBUFFER            0x8D40
#define GCI_GL_READ_FRAMEBUFFER       0x8CA8
#define GCI_GL_DRAW_FRAMEBUFFER       0x8CA9
#define GCI_GL_RENDERBUFFER           0x8D41
#define GCI_GL_COLOR_ATTACHMENT0      0x8CE0
#define GCI_GL_FRAMEBUFFER_COMPLETE   0x8CD5
#define GCI_GL_MAX_RENDERBUFFER_SIZE  0x84E8
#define GCI_GL_RGBA8                  0x8058

typedef void   (APIENTRY *GciGenObjectsT)      (GLsizei, GLuint *);
typedef void   (APIENTRY *GciDeleteObjectsT)   (GLsizei, const GLuint *);
typedef void   (APIENTRY *GciBindObjectT)      (GLenum, GLuint);
typedef void   (APIENTRY *GciRbStorageT)       (GLenum, GLenum, GLsizei, GLsizei);
typedef void   (APIENTRY *GciFbRenderbufferT)  (GLenum, GLenum, GLenum, GLuint);
typedef GLenum (APIENTRY *GciCheckFbStatusT)   (GLenum);
typedef void   (APIENTRY *GciBlitFramebufferT) (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);

static GciGenObjectsT      gciGenFramebuffers      = NULL;
static GciDeleteObjectsT   gciDeleteFramebuffers   = NULL;
static GciBindObjectT      gciBindFramebuffer      = NULL;
static GciGenObjectsT      gciGenRenderbuffers     = NULL;
static GciDeleteObjectsT   gciDeleteRenderbuffers  = NULL;
static GciBindObjectT      gciBindRenderbuffer     = NULL;
static GciRbStorageT       gciRenderbufferStorage  = NULL;
static GciFbRenderbufferT  gciFramebufferRenderbuffer = NULL;
static GciCheckFbStatusT   gciCheckFramebufferStatus  = NULL;
static GciBlitFramebufferT gciBlitFramebuffer      = NULL;

struct GciRenderTarget {
  GLuint fbo, rbo;
  int w, h;
};

static int  requestedWindowW = 0, requestedWindowH = 0;   // GciSetWindowSize
static bool integerScaling = true;                        // GciSetIntegerScaling
static bool scalingEnabled = true;                        // GciSetScalingEnabled
static bool sharpScaling = true;                          // GciSetSharpScaling (GW-5)
static int  renderScale = 1;                              // GW-5: scene is drawn at logical size * renderScale

static bool scalingActive = false;            // rendering goes through sceneTarget
static GciRenderTarget sceneTarget = { 0, 0, 0, 0 };      // logical size
static GciRenderTarget sharpTarget = { 0, 0, 0, 0 };      // logical size * whole multiple (fractional scales only)
static int  drawableW = 0, drawableH = 0;     // window back buffer, in pixels
static int  presentX = 0, presentY = 0;       // where the scene lands in the window (pixels, origin top left)
static int  presentW = 0, presentH = 0;

static void *_GciGLProc ( const char *core, const char *ext )
{
  void *p = SDL_GL_GetProcAddress ( core );
  if ( !p && ext ) p = SDL_GL_GetProcAddress ( ext );
  return p;
}

static bool _GciLoadFramebufferFunctions ()
{
  // Core since OpenGL 3.0; older drivers offer the same entry points as EXT_framebuffer_object
  // + EXT_framebuffer_blit. A driver without them (e.g. Windows' GDI OpenGL 1.1) gets no scaling.
  bool core30 = false;
  const char *version = (const char *) glGetString ( GL_VERSION );
  if ( version && atoi ( version ) >= 3 ) core30 = true;
  const char *extensions = (const char *) glGetString ( GL_EXTENSIONS );
  bool arbFbo  = extensions && strstr ( extensions, "GL_ARB_framebuffer_object" );
  bool extFbo  = extensions && strstr ( extensions, "GL_EXT_framebuffer_object" );
  bool extBlit = extensions && strstr ( extensions, "GL_EXT_framebuffer_blit" );
  if ( !core30 && !arbFbo && !( extFbo && extBlit ) ) return false;

  gciGenFramebuffers         = (GciGenObjectsT)      _GciGLProc ( "glGenFramebuffers",         "glGenFramebuffersEXT" );
  gciDeleteFramebuffers      = (GciDeleteObjectsT)   _GciGLProc ( "glDeleteFramebuffers",      "glDeleteFramebuffersEXT" );
  gciBindFramebuffer         = (GciBindObjectT)      _GciGLProc ( "glBindFramebuffer",         "glBindFramebufferEXT" );
  gciGenRenderbuffers        = (GciGenObjectsT)      _GciGLProc ( "glGenRenderbuffers",        "glGenRenderbuffersEXT" );
  gciDeleteRenderbuffers     = (GciDeleteObjectsT)   _GciGLProc ( "glDeleteRenderbuffers",     "glDeleteRenderbuffersEXT" );
  gciBindRenderbuffer        = (GciBindObjectT)      _GciGLProc ( "glBindRenderbuffer",        "glBindRenderbufferEXT" );
  gciRenderbufferStorage     = (GciRbStorageT)       _GciGLProc ( "glRenderbufferStorage",     "glRenderbufferStorageEXT" );
  gciFramebufferRenderbuffer = (GciFbRenderbufferT)  _GciGLProc ( "glFramebufferRenderbuffer", "glFramebufferRenderbufferEXT" );
  gciCheckFramebufferStatus  = (GciCheckFbStatusT)   _GciGLProc ( "glCheckFramebufferStatus",  "glCheckFramebufferStatusEXT" );
  gciBlitFramebuffer         = (GciBlitFramebufferT) _GciGLProc ( "glBlitFramebuffer",         "glBlitFramebufferEXT" );

  return gciGenFramebuffers && gciDeleteFramebuffers && gciBindFramebuffer &&
         gciGenRenderbuffers && gciDeleteRenderbuffers && gciBindRenderbuffer &&
         gciRenderbufferStorage && gciFramebufferRenderbuffer &&
         gciCheckFramebufferStatus && gciBlitFramebuffer;
}

static void _GciDestroyTarget ( GciRenderTarget *t )
{
  if ( t->fbo ) gciDeleteFramebuffers ( 1, &t->fbo );
  if ( t->rbo ) gciDeleteRenderbuffers ( 1, &t->rbo );
  t->fbo = t->rbo = 0;
  t->w = t->h = 0;
}

// Leaves the new framebuffer bound.
static bool _GciCreateTarget ( GciRenderTarget *t, int w, int h )
{
  GLint maxSize = 0;
  glGetIntegerv ( GCI_GL_MAX_RENDERBUFFER_SIZE, &maxSize );
  if ( w <= 0 || h <= 0 || w > maxSize || h > maxSize ) return false;

  while ( glGetError () != GL_NO_ERROR ) {}

  gciGenRenderbuffers ( 1, &t->rbo );
  gciBindRenderbuffer ( GCI_GL_RENDERBUFFER, t->rbo );
  gciRenderbufferStorage ( GCI_GL_RENDERBUFFER, GCI_GL_RGBA8, w, h );
  gciBindRenderbuffer ( GCI_GL_RENDERBUFFER, 0 );

  gciGenFramebuffers ( 1, &t->fbo );
  gciBindFramebuffer ( GCI_GL_FRAMEBUFFER, t->fbo );
  gciFramebufferRenderbuffer ( GCI_GL_FRAMEBUFFER, GCI_GL_COLOR_ATTACHMENT0, GCI_GL_RENDERBUFFER, t->rbo );

  if ( glGetError () != GL_NO_ERROR ||
       gciCheckFramebufferStatus ( GCI_GL_FRAMEBUFFER ) != GCI_GL_FRAMEBUFFER_COMPLETE ) {
    gciBindFramebuffer ( GCI_GL_FRAMEBUFFER, 0 );
    _GciDestroyTarget ( t );
    return false;
  }

  t->w = w;
  t->h = h;
  return true;
}

// Works out where the logical image goes in the window, and (re)creates the
// intermediate buffer used for fractional scales. Call with the scene target
// bound; leaves it bound.
static void _GciUpdatePresentation ()
{
  if ( !window ) return;

  if ( d3dPresent || nativeD3D ) SDL_GetWindowSize ( window, &drawableW, &drawableH );   // ReImagined: no GL drawable
  else SDL_GL_GetDrawableSize ( window, &drawableW, &drawableH );
  if ( drawableW <= 0 || drawableH <= 0 ) { drawableW = screenW; drawableH = screenH; }

  if ( !scalingActive ) {
    presentX = presentY = 0;
    presentW = drawableW;
    presentH = drawableH;
    return;
  }

  double fitX = (double) drawableW / (double) screenW;
  double fitY = (double) drawableH / (double) screenH;
  double scale = fitX < fitY ? fitX : fitY;
  if ( integerScaling && scale >= 1.0 ) scale = (double) (int) scale;

  presentW = (int) ( screenW * scale + 0.5 );
  presentH = (int) ( screenH * scale + 0.5 );
  if ( presentW < 1 ) presentW = 1;
  if ( presentH < 1 ) presentH = 1;
  if ( presentW > drawableW ) presentW = drawableW;
  if ( presentH > drawableH ) presentH = drawableH;
  // ReImagined: a window a pixel or two off the game's shape would show a dark line at the edge: fill it
  if ( !integerScaling && drawableW - presentW <= 2 ) presentW = drawableW;
  if ( !integerScaling && drawableH - presentH <= 2 ) presentH = drawableH;
  presentX = ( drawableW - presentW ) / 2;
  presentY = ( drawableH - presentH ) / 2;

  // Fractional enlargement: pre-scale by the next whole multiple with nearest
  // filtering so the final linear step only softens pixel edges, not whole glyphs.
  // GW-5: not needed when the scene is already drawn at a higher resolution.
  int multiple = 0;
  bool whole = ( presentW % screenW == 0 ) && ( presentH % screenH == 0 ) &&
               ( presentW / screenW == presentH / screenH );
  if ( !whole && scale > 1.0 && renderScale == 1 ) multiple = (int) scale + 1;
  if ( nativeD3D ) { nativeSharpMultiple = multiple; return; }   // ReImagined: the D3D11 backend pre-scales when presenting

  if ( sharpTarget.fbo && ( multiple == 0 || sharpTarget.w != screenW * multiple || sharpTarget.h != screenH * multiple ) )
    _GciDestroyTarget ( &sharpTarget );

  if ( multiple > 0 && !sharpTarget.fbo ) {
    // On failure (too large for the driver) the scene is simply stretched with linear filtering.
    _GciCreateTarget ( &sharpTarget, screenW * multiple, screenH * multiple );
    gciBindFramebuffer ( GCI_GL_FRAMEBUFFER, sceneTarget.fbo );
  }
}

// Called once the GL context exists.
static void _GciInitScaling ( bool windowed )
{
  scalingActive = false;

  if ( scalingEnabled && _GciLoadFramebufferFunctions () && _GciCreateTarget ( &sceneTarget, screenW, screenH ) ) {
    scalingActive = true;
    glViewport ( 0, 0, screenW, screenH );
    glClearColor ( 0.0f, 0.0f, 0.0f, 0.0f );
    glClear ( GL_COLOR_BUFFER_BIT );
    if ( windowed ) {
      SDL_SetWindowResizable ( window, SDL_TRUE );
      SDL_SetWindowMinimumSize ( window, 320, 240 );
    }
  }
  else if ( windowed ) {
    // No off-screen rendering on this driver: the window has to be the logical size.
    SDL_SetWindowSize ( window, screenW, screenH );
    SDL_SetWindowPosition ( window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED );
  }

  _GciUpdatePresentation ();

  // ReImagined (GW-5): sharp scaling. Draw the scene at the next whole multiple of the
  // logical size at or above the enlargement, so text, lines and edges are rendered at
  // (or above) the window's real resolution instead of being enlarged afterwards. The
  // projection stays in logical pixels; GciScissor / GciLineWidth / glPixelZoom and the
  // font sizes in gucci.cpp make the pixel-based calls match. Fixed for the session.
  renderScale = 1;
  if ( scalingActive && sharpScaling ) {
    double enlarge = (double) presentW / (double) screenW;
    int k = (int) enlarge;
    if ( enlarge - k > 0.02 ) ++k;
    if ( k > 4 ) k = 4;
    GLint maxSize = 0;
    glGetIntegerv ( GL_MAX_VIEWPORT_DIMS, &maxSize );     // first value: max width
    while ( k > 1 && ( screenW * k > maxSize || screenH * k > maxSize ) ) --k;
    if ( k > 1 ) {
      GciRenderTarget bigger = { 0, 0, 0, 0 };
      if ( _GciCreateTarget ( &bigger, screenW * k, screenH * k ) ) {
        _GciDestroyTarget ( &sceneTarget );
        sceneTarget = bigger;
        renderScale = k;
        gciBindFramebuffer ( GCI_GL_FRAMEBUFFER, sceneTarget.fbo );
        glViewport ( 0, 0, sceneTarget.w, sceneTarget.h );
        glClear ( GL_COLOR_BUFFER_BIT );
        _GciUpdatePresentation ();                         // drops the fractional pre-scale buffer
      }
      else {
        gciBindFramebuffer ( GCI_GL_FRAMEBUFFER, sceneTarget.fbo );
      }
    }
  }
  glPixelZoom ( (GLfloat) renderScale, (GLfloat) renderScale );

  if ( !scalingActive ) {
    // The game draws straight to the window, so it must lay out for the window's real size.
    screenW = drawableW;
    screenH = drawableH;
    glViewport ( 0, 0, screenW, screenH );
  }
}

static void _GciBlurShutdown ();                           // ReImagined (GW-8)

static void _GciShutdownScaling ()
{
  if ( scalingActive && !nativeD3D ) {   // ReImagined: no GL objects with the native renderer
    _GciBlurShutdown ();                                     // ReImagined (GW-8)
    gciBindFramebuffer ( GCI_GL_FRAMEBUFFER, 0 );
    _GciDestroyTarget ( &sharpTarget );
    _GciDestroyTarget ( &sceneTarget );
  }
  scalingActive = false;
}

static void _GciPresentScene ()
{
  GLboolean scissor = glIsEnabled ( GL_SCISSOR_TEST );     // blits and clears honour the scissor box
  if ( scissor ) glDisable ( GL_SCISSOR_TEST );

  GLuint source = sceneTarget.fbo;
  int sourceW = sceneTarget.w, sourceH = sceneTarget.h;
  GLenum filter = GL_NEAREST;

  bool whole = ( presentW % sourceW == 0 ) && ( presentH % sourceH == 0 ) &&
               ( presentW / sourceW == presentH / sourceH );
  if ( !whole ) {
    filter = GL_LINEAR;
    if ( sharpTarget.fbo ) {
      gciBindFramebuffer ( GCI_GL_READ_FRAMEBUFFER, sceneTarget.fbo );
      gciBindFramebuffer ( GCI_GL_DRAW_FRAMEBUFFER, sharpTarget.fbo );
      gciBlitFramebuffer ( 0, 0, sourceW, sourceH, 0, 0, sharpTarget.w, sharpTarget.h, GL_COLOR_BUFFER_BIT, GL_NEAREST );
      source = sharpTarget.fbo;
      sourceW = sharpTarget.w;
      sourceH = sharpTarget.h;
    }
  }

#ifdef _WIN32
  if ( d3dPresent ) {
    // ReImagined: blit into a window-sized target, read it back, present through D3D11.
    static GciRenderTarget presentTarget = { 0, 0, 0, 0 };
    if ( presentTarget.w != drawableW || presentTarget.h != drawableH ) {
      _GciDestroyTarget ( &presentTarget );
      _GciCreateTarget ( &presentTarget, drawableW, drawableH );
    }
    if ( presentTarget.fbo ) {
      gciBindFramebuffer ( GCI_GL_READ_FRAMEBUFFER, source );
      gciBindFramebuffer ( GCI_GL_DRAW_FRAMEBUFFER, presentTarget.fbo );
      glClear ( GL_COLOR_BUFFER_BIT );
      int bot = drawableH - presentY - presentH;
      gciBlitFramebuffer ( 0, 0, sourceW, sourceH, presentX, bot, presentX + presentW, bot + presentH,
                           GL_COLOR_BUFFER_BIT, filter );
      size_t need = (size_t) drawableW * drawableH * 4;
      if ( need > d3dPixelsSize ) { delete [] d3dPixels; d3dPixels = new unsigned char [ need ]; d3dPixelsSize = need; }
      gciBindFramebuffer ( GCI_GL_READ_FRAMEBUFFER, presentTarget.fbo );
      glPixelStorei ( GL_PACK_ALIGNMENT, 1 );
      glReadPixels ( 0, 0, drawableW, drawableH, GCI_GL_BGRA_EXT, GL_UNSIGNED_BYTE, d3dPixels );
      GciD3D11Present ( d3dPixels, drawableW, drawableH );
    }
    gciBindFramebuffer ( GCI_GL_FRAMEBUFFER, sceneTarget.fbo );
    if ( scissor ) glEnable ( GL_SCISSOR_TEST );
    return;
  }
#endif
  gciBindFramebuffer ( GCI_GL_READ_FRAMEBUFFER, source );
  gciBindFramebuffer ( GCI_GL_DRAW_FRAMEBUFFER, 0 );
  if ( presentW != drawableW || presentH != drawableH )
    glClear ( GL_COLOR_BUFFER_BIT );                       // letterbox bars
  int bottom = drawableH - presentY - presentH;            // GL's origin is bottom left
  gciBlitFramebuffer ( 0, 0, sourceW, sourceH,
                       presentX, bottom, presentX + presentW, bottom + presentH,
                       GL_COLOR_BUFFER_BIT, filter );

  SDL_GL_SwapWindow ( window );

  gciBindFramebuffer ( GCI_GL_FRAMEBUFFER, sceneTarget.fbo );
  if ( scissor ) glEnable ( GL_SCISSOR_TEST );
}

// Window coordinates (as SDL reports mouse positions) to logical pixels.
static void _GciWindowToLogical ( int *x, int *y )
{
  if ( !window || !scalingActive || presentW <= 0 || presentH <= 0 ) return;

  int windowW = 0, windowH = 0;
  SDL_GetWindowSize ( window, &windowW, &windowH );
  if ( windowW <= 0 || windowH <= 0 ) return;

  // Mouse positions are in window units, which differ from pixels on some HiDPI setups.
  double px = ( *x + 0.5 ) * drawableW / windowW;
  double py = ( *y + 0.5 ) * drawableH / windowH;

  int lx = (int) ( ( px - presentX ) * screenW / presentW );
  int ly = (int) ( ( py - presentY ) * screenH / presentH );
  if ( px < presentX ) lx = 0;
  if ( py < presentY ) ly = 0;
  if ( lx > screenW - 1 ) lx = screenW - 1;
  if ( ly > screenH - 1 ) ly = screenH - 1;
  *x = lx;
  *y = ly;
}

static void _GciGetMouse ( int *x, int *y )
{
  SDL_GetMouseState ( x, y );
  _GciWindowToLogical ( x, y );
}

void GciSetWindowSize ( int width, int height )
{
  requestedWindowW = width;
  requestedWindowH = height;
}

void GciSetIntegerScaling ( bool integerOnly )
{
  integerScaling = integerOnly;
}

void GciSetScalingEnabled ( bool enabled )
{
  scalingEnabled = enabled;
}

// ReImagined (GW-5)
void GciSetSharpScaling ( bool sharp )
{
  sharpScaling = sharp;
}

int GciGetRenderScale ()
{
  return renderScale;
}

void GciScissor ( GLint x, GLint y, GLsizei width, GLsizei height )
{
  if ( ri_recording ) { riScissor ( x * renderScale, y * renderScale, width * renderScale, height * renderScale ); return; }   // ReImagined
  glScissor ( x * renderScale, y * renderScale, width * renderScale, height * renderScale );
}

void GciLineWidth ( GLfloat width )
{
  if ( ri_recording ) { riLineWidth ( width * renderScale ); return; }   // ReImagined
  glLineWidth ( width * renderScale );
}

// ReImagined (GW-8): frosted glass, see GciBlurRegion in gucci.h.
//
// Plain OpenGL 1.1 textures plus the framebuffer objects scaling already needs, no
// shaders: copy the region out of the scene, shrink it into a small scratch buffer
// (several offset taps, so the shrink averages instead of skipping pixels), copy that
// back to a texture and stretch it over the region with linear filtering and a few
// more offset taps. Textures are power-of-two sized, so drivers without
// non-power-of-two support work too.

static GLuint blurTexFull = 0, blurTexSmall = 0;
static int    blurTexFullSize [2] = { 0, 0 }, blurTexSmallSize [2] = { 0, 0 };
static GciRenderTarget blurScratch = { 0, 0, 0, 0 };
static bool   blurFailed = false;

static int _GciPow2 ( int v )
{
  int p = 1;
  while ( p < v ) p <<= 1;
  return p;
}

static bool _GciBlurTexture ( GLuint *tex, int size [2], int w, int h )
{
  int pw = _GciPow2 ( w ), ph = _GciPow2 ( h );
  if ( *tex && size [0] >= pw && size [1] >= ph ) {
    glBindTexture ( GL_TEXTURE_2D, *tex );
    return true;
  }
  if ( *tex ) glDeleteTextures ( 1, tex );
  if ( size [0] > pw ) pw = size [0];
  if ( size [1] > ph ) ph = size [1];
  GLint maxTex = 0;
  glGetIntegerv ( GL_MAX_TEXTURE_SIZE, &maxTex );
  if ( pw > maxTex || ph > maxTex ) { *tex = 0; return false; }
  while ( glGetError () != GL_NO_ERROR ) {}
  glGenTextures ( 1, tex );
  glBindTexture ( GL_TEXTURE_2D, *tex );
  glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
  glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
  glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP );
  glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP );
  glTexImage2D ( GL_TEXTURE_2D, 0, GL_RGB, pw, ph, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL );
  if ( glGetError () != GL_NO_ERROR ) { glDeleteTextures ( 1, tex ); *tex = 0; return false; }
  size [0] = pw;
  size [1] = ph;
  return true;
}

static void _GciBlurShutdown ()
{
  if ( blurTexFull ) glDeleteTextures ( 1, &blurTexFull );
  if ( blurTexSmall ) glDeleteTextures ( 1, &blurTexSmall );
  blurTexFull = blurTexSmall = 0;
  blurTexFullSize [0] = blurTexFullSize [1] = blurTexSmallSize [0] = blurTexSmallSize [1] = 0;
  if ( blurScratch.fbo ) _GciDestroyTarget ( &blurScratch );
}

// Draws the texture's [0,u]x[0,v] corner over (x, y, w, h) in the current pixel
// projection, averaging taps offset by +-off pixels.
static void _GciBlurTaps ( int x, int y, int w, int h, float u, float v, float off )
{
  static const float taps [5][2] = { { 0, 0 }, { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } };
  for ( int i = 0; i < 5; ++i ) {
    // Each tap blends in with weight 1 / (i + 1), which leaves all taps equally weighted.
    glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f / ( i + 1 ) );
    float dx = taps [i][0] * off, dy = taps [i][1] * off;
    glBegin ( GL_QUADS );
      glTexCoord2f ( 0, 0 ); glVertex2f ( x + dx,     y + dy );
      glTexCoord2f ( u, 0 ); glVertex2f ( x + w + dx, y + dy );
      glTexCoord2f ( u, v ); glVertex2f ( x + w + dx, y + h + dy );
      glTexCoord2f ( 0, v ); glVertex2f ( x + dx,     y + h + dy );
    glEnd ();
  }
}

bool GciBlurRegion ( int x, int y, int w, int h )
{
  if ( ri_recording ) return RiRenderBlurRegion ( x, y, w, h );    // ReImagined (render overhaul)
  if ( !scalingActive || blurFailed || !sceneTarget.fbo ) return false;

  // Region in scene pixels, GL origin bottom left, clipped to the scene.
  int k = renderScale;
  int sx = x * k, sw = w * k, sh = h * k;
  int sy = sceneTarget.h - ( y + h ) * k;
  if ( sx < 0 ) { sw += sx; sx = 0; }
  if ( sy < 0 ) { sh += sy; sy = 0; }
  if ( sx + sw > sceneTarget.w ) sw = sceneTarget.w - sx;
  if ( sy + sh > sceneTarget.h ) sh = sceneTarget.h - sy;
  if ( sw < 8 || sh < 8 ) return false;

  // Shrink by 4 logical pixels: with the taps that gives a soft blur of about 8 px.
  int down = 4 * k;
  int dw = sw / down, dh = sh / down;
  if ( dw < 2 ) dw = 2;
  if ( dh < 2 ) dh = 2;

  glPushAttrib ( GL_ALL_ATTRIB_BITS );
  glMatrixMode ( GL_PROJECTION ); glPushMatrix ();
  glMatrixMode ( GL_MODELVIEW );  glPushMatrix (); glLoadIdentity ();
  glDisable ( GL_SCISSOR_TEST );
  glDisable ( GL_DEPTH_TEST );
  glDisable ( GL_LIGHTING );
  glEnable ( GL_TEXTURE_2D );
  glTexEnvi ( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
  glEnable ( GL_BLEND );
  glBlendFunc ( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );

  bool ok = false;
  while ( glGetError () != GL_NO_ERROR ) {}

  // 1. The region, at full resolution.
  if ( _GciBlurTexture ( &blurTexFull, blurTexFullSize, sw, sh ) ) {
    glCopyTexSubImage2D ( GL_TEXTURE_2D, 0, 0, 0, sx, sy, sw, sh );

    // 2. Shrunk into the scratch buffer.
    bool scratch = blurScratch.fbo && blurScratch.w >= dw && blurScratch.h >= dh;
    if ( !scratch ) {
      int pw = _GciPow2 ( dw ), ph = _GciPow2 ( dh );
      if ( blurScratch.fbo ) {
        if ( blurScratch.w > pw ) pw = blurScratch.w;
        if ( blurScratch.h > ph ) ph = blurScratch.h;
        _GciDestroyTarget ( &blurScratch );
      }
      scratch = _GciCreateTarget ( &blurScratch, pw, ph );    // leaves it bound on success
    }
    else {
      gciBindFramebuffer ( GCI_GL_FRAMEBUFFER, blurScratch.fbo );
    }

    if ( scratch ) {
      glViewport ( 0, 0, dw, dh );
      glMatrixMode ( GL_PROJECTION ); glLoadIdentity (); glOrtho ( 0, dw, 0, dh, -1, 1 );
      glMatrixMode ( GL_MODELVIEW );
      glBindTexture ( GL_TEXTURE_2D, blurTexFull );
      _GciBlurTaps ( 0, 0, dw, dh, (float) sw / blurTexFullSize [0], (float) sh / blurTexFullSize [1], 0.35f );

      // 3. Back into a texture, 4. stretched over the region in the scene.
      if ( _GciBlurTexture ( &blurTexSmall, blurTexSmallSize, dw, dh ) ) {
        glCopyTexSubImage2D ( GL_TEXTURE_2D, 0, 0, 0, 0, 0, dw, dh );
        gciBindFramebuffer ( GCI_GL_FRAMEBUFFER, sceneTarget.fbo );
        glViewport ( 0, 0, sceneTarget.w, sceneTarget.h );
        glMatrixMode ( GL_PROJECTION ); glLoadIdentity (); glOrtho ( 0, sceneTarget.w, 0, sceneTarget.h, -1, 1 );
        glMatrixMode ( GL_MODELVIEW );
        // Half a small texel in from each edge so the clamp does not smear the border.
        float u = ( dw - 0.5f ) / blurTexSmallSize [0], v = ( dh - 0.5f ) / blurTexSmallSize [1];
        glScissor ( sx, sy, sw, sh );                // the offset taps must not spill outside
        glEnable ( GL_SCISSOR_TEST );
        _GciBlurTaps ( sx, sy, sw, sh, u, v, 1.5f * k );
        ok = ( glGetError () == GL_NO_ERROR );
      }
    }
  }

  gciBindFramebuffer ( GCI_GL_FRAMEBUFFER, sceneTarget.fbo );
  glMatrixMode ( GL_PROJECTION ); glPopMatrix ();
  glMatrixMode ( GL_MODELVIEW );  glPopMatrix ();
  glPopAttrib ();                                    // viewport, blend, texture, scissor

  if ( !ok ) blurFailed = true;                      // do not keep trying on a driver that cannot
  return ok;
}

#ifdef _WIN32
// ReImagined (render overhaul, step 2): set up the native Direct3D 11 renderer on the (non-GL)
// window: device and swap chain, the render scale (same rule as _GciInitScaling), the scene
// render target, and the recorder. False leaves nothing behind, and the caller falls back to GL.
static bool _GciStartNative ( bool windowed )
{
  SDL_SysWMinfo wm;
  SDL_VERSION ( &wm.version );
  if ( !SDL_GetWindowWMInfo ( window, &wm ) ) return false;
  scalingActive = true;
  renderScale = 1;
  _GciUpdatePresentation ();
  int k = 1;
  if ( sharpScaling ) {
    double enlarge = (double) presentW / (double) screenW;
    k = (int) enlarge;
    if ( enlarge - k > 0.02 ) ++k;
    if ( k > 4 ) k = 4;
    if ( k < 1 ) k = 1;
  }
  RiBackend *b = NULL;
  for ( ; k >= 1; --k ) {       // a smaller render scale if the GPU cannot hold the larger scene
    b = RiCreateBackendD3D11 ( wm.info.win.window, drawableW, drawableH, screenW * k, screenH * k );
    if ( b ) break;
  }
  if ( !b ) { scalingActive = false; return false; }
  renderScale = k;
  sceneTarget.w = screenW * k;
  sceneTarget.h = screenH * k;
  nativeBackend = b;
  RiRenderStart ( b, sceneTarget.w, sceneTarget.h, renderScale );
  riPixelZoom ( (GLfloat) renderScale, (GLfloat) renderScale );
  if ( windowed ) {
    SDL_SetWindowResizable ( window, SDL_TRUE );
    SDL_SetWindowMinimumSize ( window, 320, 240 );
  }
  _GciUpdatePresentation ();
  return true;
}
#endif

// ReImagined (render overhaul): true when a GL context exists (not the native Direct3D 11 renderer).
bool GciHasGLContext ()
{
  return glcontext != NULL;
}

// ReImagined: the OS's own pointer shapes (arrows, move, resize, hand, text beam), made once each.
static SDL_Cursor *gciCursors [GCI_CURSOR_COUNT] = { NULL };
static int gciCursorShape = GCI_CURSOR_ARROW;

void GciSetCursorShape ( int shape )
{
  if ( shape < 0 || shape >= GCI_CURSOR_COUNT || shape == gciCursorShape ) return;
  gciCursorShape = shape;
  if ( !gciCursors [shape] ) {
    static const SDL_SystemCursor ids [GCI_CURSOR_COUNT] = {
      SDL_SYSTEM_CURSOR_ARROW, SDL_SYSTEM_CURSOR_SIZEALL, SDL_SYSTEM_CURSOR_SIZEWE, SDL_SYSTEM_CURSOR_SIZENS,
      SDL_SYSTEM_CURSOR_SIZENWSE, SDL_SYSTEM_CURSOR_SIZENESW, SDL_SYSTEM_CURSOR_HAND, SDL_SYSTEM_CURSOR_IBEAM };
    gciCursors [shape] = SDL_CreateSystemCursor ( ids [shape] );
  }
  if ( gciCursors [shape] ) SDL_SetCursor ( gciCursors [shape] );
}

int GciGetCursorShape ()
{
  return gciCursorShape;
}

bool GciIsScalingActive ()
{
  return scalingActive;
}

void GciGetRenderSize ( int *width, int *height )
{
  if ( width ) *width = screenW;
  if ( height ) *height = screenH;
}

float GciGetPresentationScale ()
{
  if ( !scalingActive || screenW <= 0 ) return 1.0f;
  return (float) presentW / (float) screenW;
}

float GciGetDisplayScale ()
{
  // Windows reports 96 dpi * the display scale chosen in Settings (per-monitor
  // DPI awareness is requested in GciInitGraphicsLibrary). Elsewhere SDL derives
  // the value from the desktop settings or the panel size, so snap it to the
  // usual quarter steps.
  int display = window ? SDL_GetWindowDisplayIndex ( window ) : 0;
  if ( display < 0 ) display = 0;
  float ddpi = 0.0f, hdpi = 0.0f, vdpi = 0.0f;
  if ( SDL_GetDisplayDPI ( display, &ddpi, &hdpi, &vdpi ) != 0 || hdpi <= 0.0f ) return 1.0f;
  float scale = hdpi / 96.0f;
  scale = (float) ( (int) ( scale * 4.0f + 0.5f ) ) / 4.0f;
  if ( scale < 1.0f ) scale = 1.0f;
  if ( scale > 4.0f ) scale = 4.0f;
  return scale;
}

bool GciGetUsableDesktopSize ( int *width, int *height )
{
  SDL_Rect r;
  if ( SDL_GetDisplayUsableBounds ( 0, &r ) != 0 || r.w <= 0 || r.h <= 0 ) return false;
  if ( width ) *width = r.w;
  if ( height ) *height = r.h;
  return true;
}

// ============================================================================


static int sdlKeyToGucci(int key)
{
  switch (key) {
  case SDLK_F1: return GCI_KEY_F1;
  case SDLK_F2: return GCI_KEY_F2;
  case SDLK_F3: return GCI_KEY_F3;
  case SDLK_F4: return GCI_KEY_F4;
  case SDLK_F5: return GCI_KEY_F5;
  case SDLK_F6: return GCI_KEY_F6;
  case SDLK_F7: return GCI_KEY_F7;
  case SDLK_F8: return GCI_KEY_F8;
  case SDLK_F9: return GCI_KEY_F9;
  case SDLK_F10: return GCI_KEY_F10;
  case SDLK_F11: return GCI_KEY_F11;
  case SDLK_F12: return GCI_KEY_F12;
  default: return 1000 + key;
  }
}

// ReImagined (A12): wheel and held-button state, see GciTakeMouseWheel
static int gciWheelAccum = 0;
static int gciButtonsHeld = 0;

static int sdlButtonToGucci(int button)
{
  switch (button) {
  case SDL_BUTTON_LEFT: return GCI_LEFT_BUTTON;
  case SDL_BUTTON_MIDDLE: return GCI_MIDDLE_BUTTON;
  case SDL_BUTTON_RIGHT: return GCI_RIGHT_BUTTON;
  default: return GCI_UNKNOWN;
  }
}

static int sdlMouseEventToGucci(int eventType)
{
  switch (eventType) {
  case SDL_MOUSEBUTTONDOWN: return GCI_DOWN;
  case SDL_MOUSEBUTTONUP: return GCI_UP;
  default: return GCI_UNKNOWN;
  }
}

char *GciInitGraphicsLibrary ( int graphics_flags )
{
  bool debugging = (graphics_flags & GCI_DEBUGSTART) != 0;

  if ( debugging ) printf ( "Initialising SDL..." );
  // ReImagined (A1): per-monitor DPI awareness, so Windows never bitmap-stretches the
  // window and sizes are real pixels. Scaling is done by the game itself (see above).
  SDL_SetHint ( "SDL_WINDOWS_DPI_AWARENESS", "permonitorv2" );
  //if ((SDL_Init(SDL_INIT_VIDEO|SDL_INIT_TIMER)==-1)) { 
#ifdef _DEBUG
  if ((SDL_Init(SDL_INIT_VIDEO|SDL_INIT_NOPARACHUTE)==-1)) { 
#else
  if ((SDL_Init(SDL_INIT_VIDEO)==-1)) { 
#endif
    //printf("Could not initialize SDL: %s.\n", SDL_GetError());
    //exit(-1);
    char message[] = "Could not initialize SDL: %s.";
    char *errorMessage = NULL;
    const char *sdlErrorMessage = SDL_GetError ();
	size_t sizeErrorMessage = sizeof ( message ) + strlen ( sdlErrorMessage ) + 1;
    errorMessage = new char [ sizeErrorMessage ];
	snprintf ( errorMessage, sizeErrorMessage, message, sdlErrorMessage );
	errorMessage [ sizeErrorMessage - 1 ] = '\0';
	return errorMessage;
  }
  if ( debugging ) printf ( "done\n ");

  _GciIsInitGraphicsLibrary = true;
  return NULL;
}

char *GciInitGraphics( const char *caption, int graphics_flags, int screenWidth, int screenHeight, 
		      int screenDepth, int screenRefresh, int argc, char *argv[] )
{
  bool debugging = (graphics_flags & GCI_DEBUGSTART) != 0;
  bool runFullScreen = (graphics_flags & GCI_FULLSCREEN) != 0;

  if (graphics_flags & GCI_DOUBLE) {
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    //sdlFlags |= SDL_DOUBLEBUF;
  }

  SDL_DisplayMode desktop;
  if ( SDL_GetDesktopDisplayMode ( 0, &desktop ) != 0 ) {
    desktop.format = SDL_PIXELFORMAT_RGB888;
  }

  if (screenDepth == -1)
    screenDepth = SDL_BITSPERPIXEL ( desktop.format );

  if (graphics_flags & GCI_RGB) {
    switch(screenDepth) {
    case 16:
      SDL_GL_SetAttribute( SDL_GL_RED_SIZE, 5 );
      SDL_GL_SetAttribute( SDL_GL_GREEN_SIZE, 5 );
      SDL_GL_SetAttribute( SDL_GL_BLUE_SIZE, 5 );
      break;
    default:
      SDL_GL_SetAttribute( SDL_GL_RED_SIZE, 8 );
      SDL_GL_SetAttribute( SDL_GL_GREEN_SIZE, 8 );
      SDL_GL_SetAttribute( SDL_GL_BLUE_SIZE, 8 );
      screenDepth = 32;
      break;
    }
    SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 16 );
  }

  // Uplink renders with the fixed-function pipeline (glBegin/glBitmap/glDrawPixels),
  // so ask for a compatibility context.
  SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY );

  Uint32 winFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI;
  const char *rendererEnv = getenv ( "UPLINK_RENDERER" );   // ReImagined (render overhaul)
  batchGL = rendererEnv && strcmp ( rendererEnv, "batch" ) == 0;   // the recorder over OpenGL (any platform)
#ifdef _WIN32
  // ReImagined (render overhaul): GCI_D3D11 = draw natively with Direct3D 11 (no GL context). The
  // older presenter (GL drawing copied into D3D11 each frame) stays reachable for comparisons with
  // UPLINK_RENDERER=present. UPLINK_RENDERER=gl|d3d11|present|batch and UPLINK_D3D11=0/1 override.
  const char *d3dEnv = getenv ( "UPLINK_D3D11" );
  bool wantNative = ( graphics_flags & GCI_D3D11 ) != 0;
  bool wantD3D = false;
  if ( d3dEnv && d3dEnv [0] == '0' ) wantNative = false;
  if ( d3dEnv && d3dEnv [0] == '1' ) wantNative = true;
  if ( rendererEnv && strcmp ( rendererEnv, "gl" ) == 0 )      wantNative = false;
  if ( batchGL )                                                wantNative = false;
  if ( rendererEnv && strcmp ( rendererEnv, "d3d11" ) == 0 )   wantNative = true;
  if ( rendererEnv && strcmp ( rendererEnv, "present" ) == 0 ) { wantNative = false; wantD3D = true; }
  if ( wantNative && scalingEnabled ) {
    nativeD3D = true;
    winFlags &= ~SDL_WINDOW_OPENGL;
  }
  else if ( wantD3D && scalingEnabled ) {
    d3dPresent = true;
    winFlags &= ~SDL_WINDOW_OPENGL;
  }
#endif
  // ReImagined: borderless "desktop fullscreen" keeps the desktop mode (fast alt-tab, no
  // monitor resync on Windows 11); the caller passes the desktop size as the screen size.
  if (runFullScreen) winFlags |= ( graphics_flags & GCI_BORDERLESS ) ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_FULLSCREEN;

  if ( debugging ) printf ( "SDL is now opening a %dx%d window in %d depth ...", screenWidth, screenHeight, screenDepth );
  // ReImagined (A1): the window can be larger than the logical screen (GciSetWindowSize).
  int windowWidth  = requestedWindowW > 0 ? requestedWindowW : screenWidth;
  int windowHeight = requestedWindowH > 0 ? requestedWindowH : screenHeight;
  window = SDL_CreateWindow ( caption, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              windowWidth, windowHeight, winFlags );
  if (window != NULL) {
#ifdef _WIN32
    if ( nativeD3D ) {
      // ReImagined (render overhaul): no GL context; the backend owns the device and swap chain.
      screenW = screenWidth;
      screenH = screenHeight;
      if ( !_GciStartNative ( !runFullScreen ) ) {
        printf ( "Graphics: Direct3D 11 could not start, using OpenGL\n" ); fflush ( stdout );
        SDL_DestroyWindow ( window );
        nativeD3D = false;
        window = SDL_CreateWindow ( caption, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                    windowWidth, windowHeight, winFlags | SDL_WINDOW_OPENGL );
        if ( window ) glcontext = SDL_GL_CreateContext ( window );
      }
    }
    else if ( d3dPresent ) {
      // hidden GL window just hosts the context
      printf ( "Graphics: starting the Direct3D 11 presenter\n" ); fflush ( stdout );
      glWindow = SDL_CreateWindow ( "gl", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 64, 64,
                                    SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN );
      if ( glWindow ) glcontext = SDL_GL_CreateContext ( glWindow );
      SDL_SysWMinfo wm;
      SDL_VERSION ( &wm.version );
      int dw = 0, dh = 0;
      SDL_GetWindowSize ( window, &dw, &dh );
      if ( !glcontext || !SDL_GetWindowWMInfo ( window, &wm ) || !GciD3D11Init ( wm.info.win.window, dw, dh ) ) {
        // could not set the presenter up: fall back to the normal GL window
        printf ( "Graphics: Direct3D 11 presenter could not start, using the OpenGL window\n" ); fflush ( stdout );
        if ( glcontext ) { SDL_GL_DeleteContext ( glcontext ); glcontext = NULL; }
        if ( glWindow ) { SDL_DestroyWindow ( glWindow ); glWindow = NULL; }
        SDL_DestroyWindow ( window );
        d3dPresent = false;
        window = SDL_CreateWindow ( caption, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                    windowWidth, windowHeight, winFlags | SDL_WINDOW_OPENGL );
        if ( window ) glcontext = SDL_GL_CreateContext ( window );
      }
    }
    else
#endif
    glcontext = SDL_GL_CreateContext ( window );
    if (glcontext == NULL && !nativeD3D) {
      if ( window ) SDL_DestroyWindow ( window );
      window = NULL;
    }
  }
  if (window == NULL) {
    char message[] = "Could not initialize SDL Video: %s.";
    char *errorMessage = NULL;
    const char *sdlErrorMessage = SDL_GetError ();
	size_t sizeErrorMessage = sizeof ( message ) + strlen ( sdlErrorMessage ) + 1;
    errorMessage = new char [ sizeErrorMessage ];
	snprintf ( errorMessage, sizeErrorMessage, message, sdlErrorMessage );
	errorMessage [ sizeErrorMessage - 1 ] = '\0';
	return errorMessage;
  }
  screenW = screenWidth;
  screenH = screenHeight;
  if ( !nativeD3D ) {                       // ReImagined: the native renderer set itself up above
    SDL_GL_SetSwapInterval ( RiNoVsync () ? 0 : 1 );   // ReImagined: UPLINK_NOVSYNC
    _GciInitScaling ( !runFullScreen );       // ReImagined (A1)
  }
#ifdef _WIN32
  if ( d3dPresent && !scalingActive ) {
    // ReImagined: this GL driver has no off-screen buffers (e.g. Windows' GDI OpenGL 1.1), so the
    // presenter would have nothing to show. Go back to a normal GL window.
    printf ( "Graphics: no off-screen rendering, Direct3D 11 presenter off\n" ); fflush ( stdout );
    GciD3D11Shutdown ();
    d3dPresent = false;
    if ( glcontext ) { SDL_GL_DeleteContext ( glcontext ); glcontext = NULL; }
    if ( glWindow )  { SDL_DestroyWindow ( glWindow ); glWindow = NULL; }
    SDL_DestroyWindow ( window );
    window = SDL_CreateWindow ( caption, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                windowWidth, windowHeight, winFlags | SDL_WINDOW_OPENGL );
    if ( window ) glcontext = SDL_GL_CreateContext ( window );
    if ( !window || !glcontext ) {
      if ( window ) { SDL_DestroyWindow ( window ); window = NULL; }
      static char fallbackError [] = "Could not initialize SDL Video after turning the Direct3D 11 presenter off.";
      char *errorMessage = new char [ sizeof ( fallbackError ) ];
      memcpy ( errorMessage, fallbackError, sizeof ( fallbackError ) );
      return errorMessage;
    }
    screenW = screenWidth;
    screenH = screenHeight;
    SDL_GL_SetSwapInterval ( RiNoVsync () ? 0 : 1 );   // ReImagined: UPLINK_NOVSYNC
    _GciInitScaling ( !runFullScreen );
  }
  if ( d3dPresent ) printf ( "Graphics: Direct3D 11 presenter on\n" ); fflush ( stdout );
  if ( nativeD3D ) { printf ( "Graphics: Direct3D 11 renderer on (render scale %d)\n", renderScale ); fflush ( stdout ); }
#endif
  // ReImagined (render overhaul): the batching recorder over OpenGL, for checking it on any platform
  if ( batchGL && !nativeD3D && scalingActive && glcontext ) {
    RiBackend *b = RiCreateBackendGL ( SDL_GL_GetProcAddress, sceneTarget.fbo, sceneTarget.w, sceneTarget.h );
    if ( b ) {
      RiRenderStart ( b, sceneTarget.w, sceneTarget.h, renderScale );
      riPixelZoom ( (GLfloat) renderScale, (GLfloat) renderScale );
    }
    else { printf ( "Graphics: batching renderer could not start on OpenGL\n" ); fflush ( stdout ); }
  }
  if ( debugging ) printf ( "done\n ");

  if ( debugging ) printf ( "SDL is now changing the window caption and diverse settings ...");

  // SDL2 delivers printable characters through SDL_TEXTINPUT; key repeat is on by default.
  SDL_StartTextInput ();

  if ( debugging ) printf ( "done\n ");

  return NULL;
}


extern int gci_defaultfont; // The default Gucci style

void GciFallbackDrawText ( int x, int y, char *text, int STYLE )
{
  static bool inside = false;

  if (!inside) {
    inside = true;
    GciDrawText(x, y, text, gci_defaultfont);
    inside = false;
  }
  else {
    // We recursed back here, not even the
    // default font is supported!
    abort();
  }
}

int GciFallbackTextWidth ( char *text, int STYLE )
{
  static bool inside = false;

  if (!inside) {
    inside = true;
    int result = GciTextWidth(text, gci_defaultfont);
    inside = false;
	return inside;
  }
  else {
    // We recursed back here, not even the 
    // default font is supported!
    abort();
    return 0;
  }
}

#define GUCCI_FUNC(Function) \
static Gci##Function##FuncT *gci##Function##HandlerP = 0; \
void Gci##Function##Func( Gci##Function##FuncT * f) \
{ \
    gci##Function##HandlerP = f; \
}

GUCCI_FUNC(Display);
GUCCI_FUNC(Motion);
GUCCI_FUNC(PassiveMotion);
GUCCI_FUNC(Keyboard);
GUCCI_FUNC(Idle);
GUCCI_FUNC(Reshape);
GUCCI_FUNC(Mouse);
GUCCI_FUNC(Special);

static bool gciRedisplay = true;
static bool displayDamaged = false;
static bool finished = false;

bool GciLayerDamaged()
{
  return displayDamaged;
}

static double lastSwapMs = 0.0;   // ReImagined (render overhaul): for the perf mode

float GciGetLastSwapMs ()
{
  return (float) lastSwapMs;
}

const char *GciRendererName ()
{
  if ( nativeD3D && nativeBackend ) return nativeBackend->Name ();
  if ( d3dPresent ) return "OpenGL shown through the Direct3D 11 presenter";
  if ( ri_recording ) return "batching recorder on OpenGL";
  return "OpenGL";
}

static void _GciSwapBuffers ();

void GciSwapBuffers()
{
  Uint64 t0 = SDL_GetPerformanceCounter ();
  _GciSwapBuffers ();
  lastSwapMs = (double) ( SDL_GetPerformanceCounter () - t0 ) * 1000.0 / (double) SDL_GetPerformanceFrequency ();
}

static void _GciSwapBuffers ()
{
  if ( ri_recording ) RiRenderEndFrame ();   // ReImagined (render overhaul): submit the frame's batches
#ifdef _WIN32
  if ( nativeD3D && nativeBackend ) {
    int sw = screenW * renderScale, sh = screenH * renderScale;
    bool whole = presentW % sw == 0 && presentH % sh == 0 && presentW / sw == presentH / sh;
    RiD3D11Present ( nativeBackend, drawableW, drawableH, presentX, presentY, presentW, presentH,
                     whole, whole ? 0 : nativeSharpMultiple );
    displayDamaged = false;
    return;
  }
#endif
  // ReImagined (A1): scale the logical-size scene into the window
  if ( scalingActive ) _GciPresentScene ();
  else SDL_GL_SwapWindow ( window );
  displayDamaged = false;
}

void GciPostRedisplay()
{
  gciRedisplay = displayDamaged = true;
}

class Callback {
public:
  Callback(unsigned duration, GciCallbackT *callback, int value)
    : callback(callback), value(value)
  {
    expiryTime = SDL_GetTicks() + duration;
  };

  bool expired() {
    return SDL_GetTicks() > expiryTime;
  };

  void invoke();

private:
  GciCallbackT *callback;
  int value;
  unsigned expiryTime;
};

typedef list<Callback *> TimerList;
static TimerList timerEvents;

static void GciProcessTimerEvents()
{
  for (TimerList::iterator i = timerEvents.begin(); i != timerEvents.end(); ) {
    Callback *c = *i;
    if (c->expired()) {
      i = timerEvents.erase(i);
      c->invoke();
      delete c;
    }
    else
      i++;
  }
}

void Callback::invoke()
{
  (*callback)(value);
};

void GciTimerFunc(unsigned int millis, GciCallbackT *callback, int value)
{
  timerEvents.push_back(new Callback(millis, callback, value));
}

void GciMainLoop()
{
  finished = false;

  unsigned lastFrameTime = _GciGetAccurateTime();
  unsigned frameRate = 35;
  unsigned framePeriod = 1000 / frameRate;

  while (!finished) {
//     unsigned now = _GciGetAccurateTime();
//     unsigned frameDuration = now - lastFrameTime;

//     if (frameDuration > framePeriod) {
//       lastFrameTime = now;
    if (gciDisplayHandlerP)
	(*gciDisplayHandlerP)();

    SDL_Event event;

    /* Check for events */
    while(SDL_PollEvent(&event) && !finished){  /* Loop until there are no events left on the queue */
      switch(event.type){  /* Process the appropiate event type */
      case SDL_TEXTINPUT: {
	// Printable characters. ReImagined (D1-core): text fields now hold UTF-8, so the
	// bytes of a multi-byte character are forwarded one by one (the field has a
	// complete character once the last byte arrives; backspace removes whole characters).
	int x, y;
	_GciGetMouse(&x, &y);                   // ReImagined (A1): logical coordinates
	const unsigned char *t = (const unsigned char *) event.text.text;
	while (*t) {
	  unsigned cp = 0; int extra = 0;
	  const unsigned char *start = t;
	  if (*t < 0x80)              { cp = *t; extra = 0; }
	  else if ((*t & 0xE0) == 0xC0) { cp = *t & 0x1F; extra = 1; }
	  else if ((*t & 0xF0) == 0xE0) { cp = *t & 0x0F; extra = 2; }
	  else                          { cp = *t & 0x07; extra = 3; }
	  ++t;
	  while (extra-- > 0 && (*t & 0xC0) == 0x80) { cp = (cp << 6) | (*t & 0x3F); ++t; }
	  if (cp >= 0x80 && cp != 0xFFFD && gciKeyboardHandlerP) {
	    for (const unsigned char *b = start; b < t; ++b)
	      (*gciKeyboardHandlerP)(*b, x, y);
	  }
	  else if (cp > 0 && cp < 0x80 && gciKeyboardHandlerP)
	    (*gciKeyboardHandlerP)((unsigned char) cp, x, y);
	}
      }
	break;
      case SDL_KEYDOWN: {
	// Control keys that SDL 1.2 used to report as "unicode" characters.
	int x, y;
	_GciGetMouse(&x, &y);                   // ReImagined (A1): logical coordinates
	int ascii = 0;
	switch (event.key.keysym.sym) {
	  case SDLK_RETURN: case SDLK_KP_ENTER: ascii = 13; break;
	  case SDLK_BACKSPACE: ascii = 8;   break;
	  case SDLK_TAB:       ascii = 9;   break;
	  case SDLK_ESCAPE:    ascii = 27;  break;
	  case SDLK_DELETE:    ascii = 127; break;
	  default: break;
	}
	// ReImagined (A2): editing keys. Ctrl without Alt, because AltGr is Ctrl+Alt on Windows.
	int editKey = 0;
	SDL_Keymod mod = SDL_GetModState ();
	bool ctrl = (mod & KMOD_CTRL) && !(mod & KMOD_ALT);
	bool shift = (mod & KMOD_SHIFT) != 0;
	switch (event.key.keysym.sym) {
	  case SDLK_LEFT:   editKey = GCI_KEY_LEFT;  break;
	  case SDLK_RIGHT:  editKey = GCI_KEY_RIGHT; break;
	  case SDLK_UP:     editKey = GCI_KEY_UP;    break;
	  case SDLK_DOWN:   editKey = GCI_KEY_DOWN;  break;
	  case SDLK_HOME:   editKey = GCI_KEY_HOME;  break;
	  case SDLK_END:    editKey = GCI_KEY_END;   break;
	  case SDLK_a:      if (ctrl) editKey = GCI_KEY_SELECTALL; break;
	  case SDLK_c:      if (ctrl) editKey = GCI_KEY_COPY;  break;
	  case SDLK_x:      if (ctrl) editKey = GCI_KEY_CUT;   break;
	  case SDLK_v:      if (ctrl) editKey = GCI_KEY_PASTE; break;
	  case SDLK_INSERT: if (ctrl) editKey = GCI_KEY_COPY; else if (shift) editKey = GCI_KEY_PASTE; break;
	  case SDLK_DELETE: if (shift) editKey = GCI_KEY_CUT; break;
	  default: break;
	}
	if (editKey) {
	  if (gciSpecialHandlerP)
	    (*gciSpecialHandlerP)(editKey, x, y);
	}
	else if (ascii) {
	  if (gciKeyboardHandlerP)
	    (*gciKeyboardHandlerP)((unsigned char) ascii, x, y);
	}
	else if (event.key.keysym.sym >= SDLK_F1 && event.key.keysym.sym <= SDLK_F12) {
	  if (gciSpecialHandlerP)
	    (*gciSpecialHandlerP)(sdlKeyToGucci(event.key.keysym.sym), x, y);
	}
      }
	break;
      case SDL_MOUSEMOTION: {
	// ReImagined (A1): window position -> logical pixels
	int mx = event.motion.x, my = event.motion.y;
	_GciWindowToLogical(&mx, &my);
	if (gciMotionHandlerP) {
	  /* I have a feeling we should only call this if 
	     a mouse button is depressed */
	  	  (*gciMotionHandlerP)(mx, my);
	}
	if (gciPassiveMotionHandlerP) {
	  (*gciPassiveMotionHandlerP)(mx, my);
	}
      }
	break;
      case SDL_MOUSEWHEEL:
	// ReImagined (A12)
	gciWheelAccum += event.wheel.y;
	break;
      case SDL_MOUSEBUTTONDOWN:
      case SDL_MOUSEBUTTONUP:
	{ // ReImagined (A12): remember held buttons
	  int gb = sdlButtonToGucci(event.button.button);
	  if (gb >= 1 && gb <= 3) {
	    if (event.button.type == SDL_MOUSEBUTTONDOWN) gciButtonsHeld |= (1 << gb);
	    else gciButtonsHeld &= ~(1 << gb);
	  }
	}
	if (gciMouseHandlerP) {
	  // ReImagined (A1): window position -> logical pixels
	  int mx = event.button.x, my = event.button.y;
	  _GciWindowToLogical(&mx, &my);
	  (*gciMouseHandlerP)(sdlButtonToGucci(event.button.button),
			      sdlMouseEventToGucci(event.button.type),
			      mx,
			      my);
	}
	break;
      case SDL_QUIT:
	finished = true;
	break;
      case SDL_WINDOWEVENT:
	// ReImagined (A1): the window was resized or moved to another display
	if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
	  _GciUpdatePresentation ();
	// ReImagined: focus tracking, so an unfocused game idles instead of spinning (overlay/alt-tab glitches)
	if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)  _gciHasFocus = false;
	if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) { _gciHasFocus = true; displayDamaged = true; }
	if (getenv ( "UPLINK_GFXLOG" ))   // ReImagined: set UPLINK_GFXLOG=1 to log window events to gfxlog.txt
	  { FILE *lf = fopen ( "gfxlog.txt", "a" ); if (lf) { fprintf ( lf, "%u window event %d (%d,%d)\n", (unsigned) SDL_GetTicks(), (int) event.window.event, event.window.data1, event.window.data2 ); fclose ( lf ); } }
	if (event.window.event == SDL_WINDOWEVENT_EXPOSED ||
	    event.window.event == SDL_WINDOWEVENT_RESIZED ||
	    event.window.event == SDL_WINDOWEVENT_RESTORED ||
	    event.window.event == SDL_WINDOWEVENT_SHOWN ||
	    event.window.event == SDL_WINDOWEVENT_MAXIMIZED)
	  displayDamaged = true;
	break;
      default: /* Report an unhandled event */
	break;
      }
    }

	if ( !finished ) {
		/* Let other processes run */
		// ReImagined: yield the CPU while unfocused (~20 fps) so overlays/alt-tab stay smooth
		if ( !_gciHasFocus ) SDL_Delay(50);

		GciProcessTimerEvents();

		if (gciIdleHandlerP)
		  (*gciIdleHandlerP)();

	//     if (!gciRedisplay) {
	// 	    SDL_WaitEvent(&event);
	// 	    SDL_PushEvent(&event);
	//     }
	}
  }
}

void GciRestoreScreenSize()
{
  if ( _GciIsInitGraphicsLibrary && SDL_WasInit(SDL_INIT_VIDEO) ) {
    // A try to remove some exit crashes
    int value = 0;
    if ( SDL_GL_GetAttribute(SDL_GL_DOUBLEBUFFER,&value) == 0 )
		if ( value != 0 && window && !d3dPresent && !nativeD3D )
			SDL_GL_SwapWindow ( window );
    if ( ri_recording ) RiRenderStop ();      // ReImagined (render overhaul): deletes the backend too
    nativeBackend = NULL;

    if ( glcontext ) _GciShutdownScaling ();   // ReImagined (A1)
    if ( glcontext ) { SDL_GL_DeleteContext ( glcontext ); glcontext = NULL; }
#ifdef _WIN32
    if ( d3dPresent ) { GciD3D11Shutdown (); d3dPresent = false; delete [] d3dPixels; d3dPixels = NULL; d3dPixelsSize = 0; }
    if ( glWindow )  { SDL_DestroyWindow ( glWindow ); glWindow = NULL; }
#endif
    if ( window )    { SDL_DestroyWindow ( window ); window = NULL; }
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
  }
  _GciIsInitGraphicsLibrary = false;
  finished = true;
}

void GciStoreScreenSize ()
{
}

bool GciSetScreenSize ( int width, int height,
                        int bpp, int refresh )
{
  return true;
}

void GciResizeGlut ( int width, int height )
{
}

void GciRestoreGlut()
{
}

static unsigned _GciGetAccurateTime ()
{

#ifdef WIN32

	static bool supportsHighResTime = false;
	static bool initted = false;

	static LARGE_INTEGER frequency;
	static LARGE_INTEGER firstPerformanceCount;
	static DWORD firstTickCount = 0;

	if ( !initted ) {
		initted = true;

		if ( QueryPerformanceFrequency ( &frequency ) && 
		     QueryPerformanceCounter ( &firstPerformanceCount ) ) {

			supportsHighResTime = true;
		}
		else {
			firstTickCount = GetTickCount();
		}
	}

	if ( supportsHighResTime ) {
		LARGE_INTEGER performanceCount;
		QueryPerformanceCounter ( &performanceCount );

		return (unsigned) ( 1000 * ( performanceCount.QuadPart - firstPerformanceCount.QuadPart ) / frequency.QuadPart );
	}
	else {
		return GetTickCount() - firstTickCount;
	}

	/*
	//return 1000 * ( (float) clock () / (float) CLOCKS_PER_SEC );

	LARGE_INTEGER lpFrequency;
	LARGE_INTEGER lpPerformanceCount;
	if ( QueryPerformanceFrequency ( &lpFrequency ) != 0 && QueryPerformanceCounter ( &lpPerformanceCount ) != 0 ) {

		return (unsigned) ( ( lpPerformanceCount.QuadPart * 1000 ) / lpFrequency.QuadPart );

	}

	return GetTickCount ();
	*/

#else

	// Linux version

	static bool initted = false; 
	static struct timeval startTime; 
	struct timeval tv; 
  
	if (!initted) { 
		initted = true; 
		gettimeofday(&startTime, NULL); 
		return 0; 
	} 

	gettimeofday(&tv, NULL); 
  
	long diff_usec = tv.tv_usec - startTime.tv_usec; 
	if (diff_usec < 0) { 
		diff_usec += 1000000; 
		tv.tv_sec --; 
	} 
	long diff_sec = tv.tv_sec - startTime.tv_sec; 

	return 1000 * diff_sec + diff_usec / 1000; 

#endif

}


// ReImagined (A12): mouse wheel notches and held buttons, polled by the world map.
int GciTakeMouseWheel () { int w = gciWheelAccum; gciWheelAccum = 0; return w; }
bool GciMouseButtonHeld ( int button ) { return button >= 1 && button <= 3 && ( gciButtonsHeld & ( 1 << button ) ) != 0; }

// ReImagined (A2): modifier keys held right now, and the system clipboard (UTF-8).
int GciGetKeyModifiers ()
{
	SDL_Keymod mod = SDL_GetModState ();
	int result = 0;
	if ( mod & KMOD_SHIFT ) result |= GCI_MOD_SHIFT;
	if ( ( mod & KMOD_CTRL ) && !( mod & KMOD_ALT ) ) result |= GCI_MOD_CTRL;
	if ( mod & KMOD_ALT ) result |= GCI_MOD_ALT;
	return result;
}

char *GciGetClipboardText ()
{
	if ( !SDL_HasClipboardText () ) return NULL;
	char *sdlText = SDL_GetClipboardText ();
	if ( !sdlText ) return NULL;
	char *result = new char [strlen ( sdlText ) + 1];
	strcpy ( result, sdlText );
	SDL_free ( sdlText );
	return result;
}

void GciSetClipboardText ( const char *text )
{
	if ( text ) SDL_SetClipboardText ( text );
}

// ReImagined: desktop size of the primary display, for borderless fullscreen.
bool GciGetDesktopSize ( int *width, int *height )
{
	SDL_DisplayMode desktop;
	if ( SDL_GetDesktopDisplayMode ( 0, &desktop ) != 0 || desktop.w <= 0 || desktop.h <= 0 )
		return false;
	if ( width ) *width = desktop.w;
	if ( height ) *height = desktop.h;
	return true;
}

// ReImagined: SDL2 display-mode enumeration (replaces SDL_ListModes).
static void _GciCollectModes ( DArray<GciScreenMode *> *out )
{
	int n = SDL_GetNumDisplayModes ( 0 );
	for ( int i = 0; i < n; ++i ) {
		SDL_DisplayMode m;
		if ( SDL_GetDisplayMode ( 0, i, &m ) != 0 ) continue;
		bool dup = false;
		for ( int j = 0; j < out->Size (); ++j )
			if ( out->ValidIndex ( j ) && out->GetData ( j )->w == m.w && out->GetData ( j )->h == m.h ) { dup = true; break; }
		if ( dup ) continue;
		GciScreenMode *newMode = new GciScreenMode;
		newMode->w = m.w;
		newMode->h = m.h;
		out->PutData ( newMode );
	}
}

GciScreenModeList *GciListScreenModes() {

	GciScreenModeList *resolutions = new DArray<GciScreenMode *>;
	DArray<GciScreenMode *> all;
	_GciCollectModes ( &all );
	for ( int i = 0; i < all.Size (); ++i ) {
		if ( !all.ValidIndex ( i ) ) continue;
		GciScreenMode *m = all.GetData ( i );
		// We don't need the really small resolutions
		if ( m->w >= 640 && m->h >= 480 ) resolutions->PutData ( m );
		else delete m;
	}
	return resolutions;
}

GciScreenMode *GciGetClosestScreenMode ( int width, int height ) {

	GciScreenMode *newMode = new GciScreenMode;
	newMode->w = width;
	newMode->h = height;

	DArray<GciScreenMode *> all;
	_GciCollectModes ( &all );

	int curdeltaW = -1, curdeltaH = -1;
	for ( int i = 0; i < all.Size (); ++i ) {
		if ( !all.ValidIndex ( i ) ) continue;
		GciScreenMode *m = all.GetData ( i );
		int deltaW = GciAbs ( width - m->w );
		int deltaH = GciAbs ( height - m->h );
		if ( curdeltaW == -1 || curdeltaH == -1 || ( deltaW + deltaH ) < ( curdeltaW + curdeltaH ) ) {
			curdeltaW = deltaW;
			curdeltaH = deltaH;
			newMode->w = m->w;
			newMode->h = m->h;
		}
		delete m;
	}

	return newMode;
}

void GciDeleteScreenModeArrayData(GciScreenModeList *modes) {

	if (modes == NULL) return;

	for ( int i = 0; i < modes->Size(); ++i )
		if ( modes->ValidIndex( i ) )
			if ( modes->GetData( i ) )
				delete modes->GetData( i );
	modes->Empty();
}

void GciSaveScreenshot( const char * file ) {

	SDL_Surface *temp;
	unsigned char *pixels;
	int i;

	if ( !window ) return;
	int w = screenW * renderScale;          // ReImagined (GW-5): the whole scene, at its drawn resolution
	int h = screenH * renderScale;

	temp = SDL_CreateRGBSurface(0, w, h, 24,
#if SDL_BYTEORDER == SDL_LIL_ENDIAN
	0x000000FF, 0x0000FF00, 0x00FF0000, 0
#else
	0x00FF0000, 0x0000FF00, 0x000000FF, 0
#endif
	);
	if (temp == NULL)
		return;

	pixels = (unsigned char *)malloc(3 * w * h);
	if (pixels == NULL)
	{
		SDL_FreeSurface(temp);
		return;
	}

	if ( ri_recording ) { riPixelStorei ( GL_PACK_ALIGNMENT, 1 ); riReadPixels ( 0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels ); }   // ReImagined
	else { glPixelStorei ( GL_PACK_ALIGNMENT, 1 ); glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels); }

	for (i=0; i<h; i++)
		memcpy(((char *) temp->pixels) + temp->pitch * i, pixels + 3*w * (h-i-1), w*3);
	free(pixels);

	SDL_SaveBMP(temp, file);
	SDL_FreeSurface(temp);
	return;
}

bool GciAppVisible ()
{

	if ( !window ) return false;
	Uint32 flags = SDL_GetWindowFlags ( window );
	return ( flags & SDL_WINDOW_SHOWN ) && !( flags & SDL_WINDOW_MINIMIZED );

}

#endif // USE_SDL
