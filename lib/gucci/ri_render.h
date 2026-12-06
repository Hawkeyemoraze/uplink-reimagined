// ReImagined (render overhaul, step 2): the batching renderer behind the ri_* shim.
//
// When recording is on (ri_recording), every GL call the game makes goes to the functions
// below instead of OpenGL. They keep the fixed-function state the game relies on (colour,
// matrices, blending, scissor, line width and stipple, textures, raster position, attribute
// stack), turn glBegin/glEnd, glDrawPixels and text into triangles, and hand batches of
// triangles to a backend:
//
//   RiBackendD3D11  Direct3D 11 (Windows): the game draws natively, no OpenGL context at all.
//   RiBackendGL     OpenGL vertex arrays: the same recorder on any GL driver. Used on Linux
//                   (UPLINK_RENDERER=batch) so CI can check the recorder against the
//                   immediate-mode picture without a Windows machine.
//
// Coordinates handed to backends are scene pixels with the origin top left. See
// docs/reimagined/RENDERER.md.

#ifndef RI_RENDER_H
#define RI_RENDER_H

#include <stddef.h>

#ifndef GL_VERSION_1_1
// Callers include this after <GL/gl.h>; the backends may include it first.
typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef float GLfloat;
typedef double GLdouble;
typedef unsigned char GLubyte;
typedef unsigned short GLushort;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef void GLvoid;
#endif

extern bool ri_recording;           // true: GL calls go to the recorder

// ---- Backend interface -------------------------------------------------------------------

struct RiVertex {
    float x, y;                     // scene pixels, origin top left
    float u, v;
    unsigned int rgba;              // R in the low byte
};

enum RiBlend { RI_BLEND_NONE = 0, RI_BLEND_ALPHA, RI_BLEND_PREMUL, RI_BLEND_ADD, RI_BLEND_COUNT };

// Sampler bits
#define RI_SAMPLE_LINEAR  1
#define RI_SAMPLE_REPEAT  2
#define RI_SAMPLE_MIPS    4

struct RiDrawCall {
    int  tex;                       // backend texture, 0 = plain white
    int  sampler;                   // RI_SAMPLE_* bits
    int  blend;                     // RiBlend
    bool alphaTest;                 // discard texels with alpha 0 (1-bit glyphs without blending)
    bool scissor;
    int  sx, sy, sw, sh;            // scissor box, target pixels, origin top left
    int  first, count;              // vertices (triangle list)
};

class RiBackend {
public:
    virtual ~RiBackend () {}
    virtual const char *Name () = 0;

    // Textures hold RGBA8, row 0 at v = 0. Render targets can be drawn into and sampled.
    virtual int  CreateTexture ( int w, int h, bool renderTarget, bool mips ) = 0;
    virtual void UploadTexture ( int tex, int x, int y, int w, int h, const unsigned char *rgba ) = 0;
    virtual void DeleteTexture ( int tex ) = 0;

    // 0 = the scene. Row 0 of a render target is its top row (y = 0).
    virtual void SetTarget ( int tex ) = 0;
    virtual void Draw ( const RiVertex *v, int nv, const RiDrawCall *calls, int nc ) = 0;
    // Copies a rectangle of the scene (origin top left) into a texture, top row to row 0.
    virtual void CopySceneToTexture ( int tex, int sx, int sy, int w, int h ) = 0;
    // Reads a rectangle of the scene, top row first, RGBA.
    virtual bool ReadScene ( int x, int y, int w, int h, unsigned char *rgba ) = 0;
    virtual int  MaxTextureSize () = 0;
    // The device was lost (driver update, GPU switch); RiRender re-uploads after Recreate.
    virtual bool DeviceLost () { return false; }
    virtual bool Recreate () { return false; }
};

// ---- Lifetime ------------------------------------------------------------------------------

void RiRenderStart ( RiBackend *backend, int sceneW, int sceneH, int renderScale );
void RiRenderStop ();                           // deletes the backend
RiBackend *RiRenderBackend ();
void RiRenderSetSceneSize ( int sceneW, int sceneH, int renderScale );
void RiRenderFlush ();                          // submit everything recorded so far
void RiRenderEndFrame ();                       // flush, recover from a lost device
bool RiRenderBlurRegion ( int x, int y, int w, int h );     // logical pixels, see GciBlurRegion
void RiRenderStats ( int *drawCalls, int *vertices );       // last flushed frame

// Text (ri_text.cpp): FTGL-compatible glyph placement, drawn from a glyph atlas.
void *RiTextCreateFont ( const char *filename, int pointSize, bool smooth );
void  RiTextDeleteFont ( void *font );
void  RiTextDraw ( void *font, int x, int y, const char *utf8, bool shadow );
void  RiTextShutdown ();

// Recorder internals used by ri_text.cpp
bool RiRasterFor ( int x, int y, float *wx, float *wyDown );   // window position of a raster pos; false if clipped
void RiCurrentColour ( float rgba [4] );
int  RiAtlasCreate ( int w, int h );
void RiAtlasUpload ( int tex, int x, int y, int w, int h, const unsigned char *rgba );
void RiEmitGlyphQuad ( int tex, float x0, float y0, float x1, float y1,
                       float u0, float v0, float u1, float v1, const float rgba [4], bool forceAlphaBlend, bool alphaTest );

// ---- GL emulation (called by the shim in ri_gl.h when ri_recording) ------------------------

void riBegin ( GLenum mode );
void riEnd ();
void riVertex ( float x, float y, float z );
void riColor ( float r, float g, float b, float a );
void riTexCoord ( float s, float t );
void riEnable ( GLenum cap, bool on );
GLboolean riIsEnabled ( GLenum cap );
void riBlendFunc ( GLenum s, GLenum d );
void riLineWidth ( float scenePixels );
void riLineStipple ( GLint factor, GLushort pattern );
void riScissor ( GLint x, GLint y, GLsizei w, GLsizei h );   // scene pixels, origin bottom left (GL)
void riViewport ( GLint x, GLint y, GLsizei w, GLsizei h );
void riMatrixMode ( GLenum mode );
void riLoadIdentity ();
void riPushMatrix ();
void riPopMatrix ();
void riOrtho ( double l, double r, double b, double t, double n, double f );
void riTranslate ( double x, double y, double z );
void riPerspective ( double fovy, double aspect, double zNear, double zFar );
void riPushAttrib ( GLbitfield mask );
void riPopAttrib ();
void riRasterPos ( float x, float y );
void riPixelZoom ( float x, float y );
void riBitmap ( GLsizei w, GLsizei h, float xorig, float yorig, float xmove, float ymove, const GLubyte *bits );
void riDrawPixels ( GLsizei w, GLsizei h, GLenum format, GLenum type, const void *data );
void riReadPixels ( GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void *data );
void riPixelStorei ( GLenum pname, GLint param );
void riClearColor ( float r, float g, float b, float a );
void riClear ( GLbitfield mask );
void riGenTextures ( GLsizei n, GLuint *names );
void riDeleteTextures ( GLsizei n, const GLuint *names );
GLboolean riIsTexture ( GLuint name );
void riBindTexture ( GLenum target, GLuint name );
void riTexParameteri ( GLenum target, GLenum pname, GLint param );
void riTexImage2D ( GLenum target, GLint level, GLint internal, GLsizei w, GLsizei h, GLint border,
                    GLenum format, GLenum type, const void *data, bool mips );
void riGetFloatv ( GLenum pname, GLfloat *out );
void riGetIntegerv ( GLenum pname, GLint *out );
const GLubyte *riGetString ( GLenum name );
void riShadeModel ( GLenum mode );

// Image scaling without GLU (no GL context in the native renderer). Area-weighted, RGBA8.
void RiScaleImageRGBA ( const unsigned char *src, int sw, int sh, unsigned char *dst, int dw, int dh );

#endif
