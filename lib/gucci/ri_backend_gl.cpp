// ReImagined (render overhaul, step 2): OpenGL backend for the batching recorder.
//
// Draws the recorder's triangle batches with GL 1.1 vertex arrays into the scene framebuffer
// that gucci_sdl.cpp presents. It exists so the recorder (the part the Direct3D 11 renderer
// shares) can be run and screenshot-compared on Linux CI (UPLINK_RENDERER=batch).

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <GL/gl.h>

#include <string.h>
#include <vector>

#include "ri_render.h"
#include "ri_backend_gl.h"

#ifndef APIENTRY
#define APIENTRY
#endif

#define RGL_FRAMEBUFFER          0x8D40
#define RGL_READ_FRAMEBUFFER     0x8CA8
#define RGL_DRAW_FRAMEBUFFER     0x8CA9
#define RGL_COLOR_ATTACHMENT0    0x8CE0
#define RGL_FRAMEBUFFER_COMPLETE 0x8CD5
#define RGL_GENERATE_MIPMAP      0x8191
#define RGL_CLAMP_TO_EDGE        0x812F

namespace {

typedef void   (APIENTRY *GenT)      ( GLsizei, GLuint * );
typedef void   (APIENTRY *DelT)      ( GLsizei, const GLuint * );
typedef void   (APIENTRY *BindT)     ( GLenum, GLuint );
typedef void   (APIENTRY *FbTexT)    ( GLenum, GLenum, GLenum, GLuint, GLint );
typedef GLenum (APIENTRY *StatusT)   ( GLenum );
typedef void   (APIENTRY *BlitT)     ( GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum );

class RiBackendGL : public RiBackend {
public:
    RiBackendGL ( void *(*getProc) ( const char * ), unsigned sceneFbo, int w, int h )
    : sceneFbo ( sceneFbo ), sceneW ( w ), sceneH ( h ), target ( 0 ), white ( 0 ), ok ( false )
    {
        genFb  = (GenT) Proc ( getProc, "glGenFramebuffers", "glGenFramebuffersEXT" );
        delFb  = (DelT) Proc ( getProc, "glDeleteFramebuffers", "glDeleteFramebuffersEXT" );
        bindFb = (BindT) Proc ( getProc, "glBindFramebuffer", "glBindFramebufferEXT" );
        fbTex  = (FbTexT) Proc ( getProc, "glFramebufferTexture2D", "glFramebufferTexture2DEXT" );
        status = (StatusT) Proc ( getProc, "glCheckFramebufferStatus", "glCheckFramebufferStatusEXT" );
        blit   = (BlitT) Proc ( getProc, "glBlitFramebuffer", "glBlitFramebufferEXT" );
        ok = genFb && delFb && bindFb && fbTex && status && blit;
        glGenTextures ( 1, &white );
        glBindTexture ( GL_TEXTURE_2D, white );
        unsigned char px [4] = { 255, 255, 255, 255 };
        glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
        glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
        glTexImage2D ( GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px );
        glBindTexture ( GL_TEXTURE_2D, 0 );
    }

    ~RiBackendGL ()
    {
        for ( size_t i = 0; i < texs.size (); ++i ) Free ( texs[i] );
        if ( white ) glDeleteTextures ( 1, &white );
    }

    bool Ok () const { return ok; }
    const char *Name () { return "OpenGL (vertex arrays)"; }

    int CreateTexture ( int w, int h, bool renderTarget, bool mips )
    {
        Tex t;
        t.w = w; t.h = h; t.rt = renderTarget; t.mips = mips; t.fbo = 0; t.sampler = -1;
        glGenTextures ( 1, &t.id );
        glBindTexture ( GL_TEXTURE_2D, t.id );
        glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
        glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
        if ( mips ) glTexParameteri ( GL_TEXTURE_2D, RGL_GENERATE_MIPMAP, GL_TRUE );
        glTexImage2D ( GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL );
        glBindTexture ( GL_TEXTURE_2D, 0 );
        for ( size_t i = 0; i < texs.size (); ++i )
            if ( texs[i].id == 0 ) { texs[i] = t; return (int) i + 1; }
        texs.push_back ( t );
        return (int) texs.size ();
    }

    void UploadTexture ( int tex, int x, int y, int w, int h, const unsigned char *rgba )
    {
        Tex *t = Get ( tex );
        if ( !t ) return;
        glBindTexture ( GL_TEXTURE_2D, t->id );
        glPixelStorei ( GL_UNPACK_ALIGNMENT, 1 );
        glTexSubImage2D ( GL_TEXTURE_2D, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba );
        glPixelStorei ( GL_UNPACK_ALIGNMENT, 4 );
        glBindTexture ( GL_TEXTURE_2D, 0 );
    }

    void DeleteTexture ( int tex )
    {
        Tex *t = Get ( tex );
        if ( t ) Free ( *t );
    }

    void SetTarget ( int tex ) { target = tex; }

    void Draw ( const RiVertex *v, int nv, const RiDrawCall *calls, int nc )
    {
        int tw = sceneW, th = sceneH;
        bool flipY = false;
        if ( target ) {
            Tex *t = Get ( target );
            if ( !t || !Fbo ( *t ) ) return;
            bindFb ( RGL_FRAMEBUFFER, t->fbo );
            tw = t->w; th = t->h;
            flipY = true;         // y = 0 must land on row 0 of the texture (the top, by contract)
        }
        else bindFb ( RGL_FRAMEBUFFER, sceneFbo );

        glPushAttrib ( GL_ALL_ATTRIB_BITS );
        glViewport ( 0, 0, tw, th );
        glMatrixMode ( GL_PROJECTION ); glPushMatrix (); glLoadIdentity ();
        if ( flipY ) glOrtho ( 0, tw, 0, th, -1, 1 );
        else         glOrtho ( 0, tw, th, 0, -1, 1 );
        glMatrixMode ( GL_MODELVIEW ); glPushMatrix (); glLoadIdentity ();
        glDisable ( GL_DEPTH_TEST ); glDisable ( GL_LIGHTING ); glDisable ( GL_LINE_SMOOTH );
        glEnable ( GL_TEXTURE_2D );
        glTexEnvi ( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
        glShadeModel ( GL_SMOOTH );
        glEnableClientState ( GL_VERTEX_ARRAY );
        glEnableClientState ( GL_TEXTURE_COORD_ARRAY );
        glEnableClientState ( GL_COLOR_ARRAY );
        glVertexPointer ( 2, GL_FLOAT, sizeof ( RiVertex ), &v[0].x );
        glTexCoordPointer ( 2, GL_FLOAT, sizeof ( RiVertex ), &v[0].u );
        glColorPointer ( 4, GL_UNSIGNED_BYTE, sizeof ( RiVertex ), &v[0].rgba );
        glAlphaFunc ( GL_GREATER, 0.0f );

        for ( int i = 0; i < nc; ++i ) {
            const RiDrawCall &c = calls[i];
            Tex *t = c.tex ? Get ( c.tex ) : NULL;
            glBindTexture ( GL_TEXTURE_2D, t ? t->id : white );
            if ( t && t->sampler != c.sampler ) {
                bool lin = ( c.sampler & RI_SAMPLE_LINEAR ) != 0;
                bool mip = ( c.sampler & RI_SAMPLE_MIPS ) != 0 && t->mips;
                glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, lin ? GL_LINEAR : GL_NEAREST );
                glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                                  mip ? GL_LINEAR_MIPMAP_LINEAR : ( lin ? GL_LINEAR : GL_NEAREST ) );
                GLint wrap = ( c.sampler & RI_SAMPLE_REPEAT ) ? GL_REPEAT : RGL_CLAMP_TO_EDGE;
                glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap );
                glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap );
                t->sampler = c.sampler;
            }
            switch ( c.blend ) {
                case RI_BLEND_ALPHA:  glEnable ( GL_BLEND ); glBlendFunc ( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA ); break;
                case RI_BLEND_PREMUL: glEnable ( GL_BLEND ); glBlendFunc ( GL_ONE, GL_ONE_MINUS_SRC_ALPHA ); break;
                case RI_BLEND_ADD:    glEnable ( GL_BLEND ); glBlendFunc ( GL_SRC_ALPHA, GL_ONE ); break;
                default:              glDisable ( GL_BLEND ); break;
            }
            if ( c.alphaTest ) glEnable ( GL_ALPHA_TEST ); else glDisable ( GL_ALPHA_TEST );
            if ( c.scissor ) {
                glEnable ( GL_SCISSOR_TEST );
                int y = flipY ? c.sy : th - ( c.sy + c.sh );
                glScissor ( c.sx, y, c.sw, c.sh );
            }
            else glDisable ( GL_SCISSOR_TEST );
            glDrawArrays ( GL_TRIANGLES, c.first, c.count );
        }

        glDisableClientState ( GL_VERTEX_ARRAY );
        glDisableClientState ( GL_TEXTURE_COORD_ARRAY );
        glDisableClientState ( GL_COLOR_ARRAY );
        glBindTexture ( GL_TEXTURE_2D, 0 );
        glMatrixMode ( GL_PROJECTION ); glPopMatrix ();
        glMatrixMode ( GL_MODELVIEW ); glPopMatrix ();
        glPopAttrib ();
        bindFb ( RGL_FRAMEBUFFER, sceneFbo );
    }

    void CopySceneToTexture ( int tex, int sx, int sy, int w, int h )
    {
        Tex *t = Get ( tex );
        if ( !t || !Fbo ( *t ) ) return;
        GLboolean sc = glIsEnabled ( GL_SCISSOR_TEST );
        glDisable ( GL_SCISSOR_TEST );
        bindFb ( RGL_READ_FRAMEBUFFER, sceneFbo );
        bindFb ( RGL_DRAW_FRAMEBUFFER, t->fbo );
        int y0 = sceneH - ( sy + h );
        // Flipped: the top scene row lands on row 0
        blit ( sx, y0, sx + w, y0 + h, 0, h, w, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST );
        bindFb ( RGL_FRAMEBUFFER, sceneFbo );
        if ( sc ) glEnable ( GL_SCISSOR_TEST );
    }

    bool ReadScene ( int x, int y, int w, int h, unsigned char *rgba )
    {
        bindFb ( RGL_READ_FRAMEBUFFER, sceneFbo );
        std::vector<unsigned char> tmp ( (size_t) w * h * 4 );
        glPixelStorei ( GL_PACK_ALIGNMENT, 1 );
        glReadPixels ( x, sceneH - ( y + h ), w, h, GL_RGBA, GL_UNSIGNED_BYTE, &tmp[0] );
        glPixelStorei ( GL_PACK_ALIGNMENT, 4 );
        for ( int row = 0; row < h; ++row )
            memcpy ( rgba + (size_t) row * w * 4, &tmp [ (size_t) ( h - 1 - row ) * w * 4 ], (size_t) w * 4 );
        bindFb ( RGL_FRAMEBUFFER, sceneFbo );
        return true;
    }

    int MaxTextureSize ()
    {
        GLint m = 2048;
        glGetIntegerv ( GL_MAX_TEXTURE_SIZE, &m );
        return m;
    }

    void SetScene ( unsigned fbo, int w, int h ) { sceneFbo = fbo; sceneW = w; sceneH = h; }

private:
    struct Tex { GLuint id, fbo; int w, h; bool rt, mips; int sampler; };

    static void *Proc ( void *(*getProc) ( const char * ), const char *a, const char *b )
    {
        void *p = getProc ( a );
        if ( !p ) p = getProc ( b );
        return p;
    }

    Tex *Get ( int tex )
    {
        if ( tex <= 0 || tex > (int) texs.size () || texs [tex - 1].id == 0 ) return NULL;
        return &texs [tex - 1];
    }

    bool Fbo ( Tex &t )
    {
        if ( t.fbo ) return true;
        genFb ( 1, &t.fbo );
        bindFb ( RGL_FRAMEBUFFER, t.fbo );
        fbTex ( RGL_FRAMEBUFFER, RGL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.id, 0 );
        bool good = status ( RGL_FRAMEBUFFER ) == RGL_FRAMEBUFFER_COMPLETE;
        bindFb ( RGL_FRAMEBUFFER, sceneFbo );
        if ( !good ) { delFb ( 1, &t.fbo ); t.fbo = 0; }
        return good;
    }

    void Free ( Tex &t )
    {
        if ( t.fbo ) delFb ( 1, &t.fbo );
        if ( t.id ) glDeleteTextures ( 1, &t.id );
        t.id = t.fbo = 0;
    }

    GenT genFb; DelT delFb; BindT bindFb; FbTexT fbTex; StatusT status; BlitT blit;
    unsigned sceneFbo;
    int sceneW, sceneH;
    int target;
    GLuint white;
    bool ok;
    std::vector<Tex> texs;
};

} // namespace

RiBackend *RiCreateBackendGL ( void *(*getProc) ( const char * ), unsigned sceneFbo, int w, int h )
{
    RiBackendGL *b = new RiBackendGL ( getProc, sceneFbo, w, h );
    if ( !b->Ok () ) { delete b; return NULL; }
    return b;
}

void RiBackendGLSetScene ( RiBackend *b, unsigned sceneFbo, int w, int h )
{
    if ( b ) static_cast<RiBackendGL *> ( b )->SetScene ( sceneFbo, w, h );
}
