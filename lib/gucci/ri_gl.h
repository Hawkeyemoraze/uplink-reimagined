// ReImagined (render overhaul): immediate-mode GL shim.
//
// The game draws with about 830 glVertex / 720 glColor / 200 glBegin calls spread over 90+
// files. gucci_pixel.h is force-included into every game source; it redirects every GL call
// the game makes to the ri_* functions below. With OpenGL they forward to GL unchanged. With
// the batching renderer (ri_recording, see ri_render.h) they go to the recorder, which draws
// through Direct3D 11 on Windows (no GL context at all) or GL vertex arrays elsewhere.
//
// A GL call the game starts using must be added here, or it does nothing (or worse) under
// Direct3D 11. tools/dev/check-gl-shim.sh lists any that are missing.
//
// Not included on its own: gucci_pixel.h includes it after <GL/gl.h> and <GL/glu.h>.

#ifndef RI_GL_H
#define RI_GL_H

#ifdef __cplusplus

#include "ri_render.h"

#define RI_FWD(rec, gl) do { if ( ri_recording ) { rec; } else { gl; } } while ( 0 )

static inline void ri_Begin ( GLenum mode )                         { RI_FWD ( riBegin ( mode ), glBegin ( mode ) ); }
static inline void ri_End ()                                        { RI_FWD ( riEnd (), glEnd () ); }
static inline void ri_Vertex2i ( GLint x, GLint y )                 { RI_FWD ( riVertex ( (float) x, (float) y, 0 ), glVertex2i ( x, y ) ); }
static inline void ri_Vertex2f ( GLfloat x, GLfloat y )             { RI_FWD ( riVertex ( x, y, 0 ), glVertex2f ( x, y ) ); }
static inline void ri_Vertex2d ( GLdouble x, GLdouble y )           { RI_FWD ( riVertex ( (float) x, (float) y, 0 ), glVertex2d ( x, y ) ); }
static inline void ri_Vertex3i ( GLint x, GLint y, GLint z )        { RI_FWD ( riVertex ( (float) x, (float) y, (float) z ), glVertex3i ( x, y, z ) ); }
static inline void ri_Color4f ( GLfloat r, GLfloat g, GLfloat b, GLfloat a ) { RI_FWD ( riColor ( r, g, b, a ), glColor4f ( r, g, b, a ) ); }
static inline void ri_Color4fv ( const GLfloat *v )                 { RI_FWD ( riColor ( v[0], v[1], v[2], v[3] ), glColor4fv ( v ) ); }
static inline void ri_Color3f ( GLfloat r, GLfloat g, GLfloat b )   { RI_FWD ( riColor ( r, g, b, 1.0f ), glColor3f ( r, g, b ) ); }
static inline void ri_Color3d ( GLdouble r, GLdouble g, GLdouble b ) { RI_FWD ( riColor ( (float) r, (float) g, (float) b, 1.0f ), glColor3d ( r, g, b ) ); }
static inline void ri_Color3ub ( GLubyte r, GLubyte g, GLubyte b )  { RI_FWD ( riColor ( r / 255.0f, g / 255.0f, b / 255.0f, 1.0f ), glColor3ub ( r, g, b ) ); }
static inline void ri_TexCoord2f ( GLfloat s, GLfloat t )           { RI_FWD ( riTexCoord ( s, t ), glTexCoord2f ( s, t ) ); }
static inline void ri_LineStipple ( GLint factor, GLushort pattern ) { RI_FWD ( riLineStipple ( factor, pattern ), glLineStipple ( factor, pattern ) ); }
static inline void ri_BlendFunc ( GLenum s, GLenum d )              { RI_FWD ( riBlendFunc ( s, d ), glBlendFunc ( s, d ) ); }
static inline void ri_Viewport ( GLint x, GLint y, GLsizei w, GLsizei h ) { RI_FWD ( riViewport ( x, y, w, h ), glViewport ( x, y, w, h ) ); }
static inline void ri_RasterPos2i ( GLint x, GLint y )              { RI_FWD ( riRasterPos ( (float) x, (float) y ), glRasterPos2i ( x, y ) ); }
static inline void ri_RasterPos2f ( GLfloat x, GLfloat y )          { RI_FWD ( riRasterPos ( x, y ), glRasterPos2f ( x, y ) ); }
static inline void ri_Enable ( GLenum cap )                         { RI_FWD ( riEnable ( cap, true ), glEnable ( cap ) ); }
static inline void ri_Disable ( GLenum cap )                        { RI_FWD ( riEnable ( cap, false ), glDisable ( cap ) ); }
static inline GLboolean ri_IsEnabled ( GLenum cap )                 { return ri_recording ? riIsEnabled ( cap ) : glIsEnabled ( cap ); }
static inline void ri_PushAttrib ( GLbitfield mask )                { RI_FWD ( riPushAttrib ( mask ), glPushAttrib ( mask ) ); }
static inline void ri_PopAttrib ()                                  { RI_FWD ( riPopAttrib (), glPopAttrib () ); }
static inline void ri_MatrixMode ( GLenum mode )                    { RI_FWD ( riMatrixMode ( mode ), glMatrixMode ( mode ) ); }
static inline void ri_LoadIdentity ()                               { RI_FWD ( riLoadIdentity (), glLoadIdentity () ); }
static inline void ri_PushMatrix ()                                 { RI_FWD ( riPushMatrix (), glPushMatrix () ); }
static inline void ri_PopMatrix ()                                  { RI_FWD ( riPopMatrix (), glPopMatrix () ); }
static inline void ri_Ortho ( GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f ) { RI_FWD ( riOrtho ( l, r, b, t, n, f ), glOrtho ( l, r, b, t, n, f ) ); }
static inline void ri_Translatef ( GLfloat x, GLfloat y, GLfloat z ) { RI_FWD ( riTranslate ( x, y, z ), glTranslatef ( x, y, z ) ); }
static inline void ri_PixelZoom ( GLfloat x, GLfloat y )            { RI_FWD ( riPixelZoom ( x, y ), glPixelZoom ( x, y ) ); }
static inline void ri_DrawPixels ( GLsizei w, GLsizei h, GLenum format, GLenum type, const GLvoid *data ) { RI_FWD ( riDrawPixels ( w, h, format, type, data ), glDrawPixels ( w, h, format, type, data ) ); }
static inline void ri_ReadPixels ( GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, GLvoid *data ) { RI_FWD ( riReadPixels ( x, y, w, h, format, type, data ), glReadPixels ( x, y, w, h, format, type, data ) ); }
static inline void ri_ReadBuffer ( GLenum mode )                    { if ( !ri_recording ) glReadBuffer ( mode ); }
static inline void ri_PixelStorei ( GLenum pname, GLint param )     { RI_FWD ( riPixelStorei ( pname, param ), glPixelStorei ( pname, param ) ); }
static inline void ri_PixelTransferi ( GLenum pname, GLint param )  { if ( !ri_recording ) glPixelTransferi ( pname, param ); }
static inline void ri_Bitmap ( GLsizei w, GLsizei h, GLfloat xo, GLfloat yo, GLfloat xm, GLfloat ym, const GLubyte *bits ) { RI_FWD ( riBitmap ( w, h, xo, yo, xm, ym, bits ), glBitmap ( w, h, xo, yo, xm, ym, bits ) ); }
static inline void ri_ClearColor ( GLclampf r, GLclampf g, GLclampf b, GLclampf a ) { RI_FWD ( riClearColor ( r, g, b, a ), glClearColor ( r, g, b, a ) ); }
static inline void ri_Clear ( GLbitfield mask )                     { RI_FWD ( riClear ( mask ), glClear ( mask ) ); }
static inline void ri_GenTextures ( GLsizei n, GLuint *names )      { RI_FWD ( riGenTextures ( n, names ), glGenTextures ( n, names ) ); }
static inline void ri_DeleteTextures ( GLsizei n, const GLuint *names ) { RI_FWD ( riDeleteTextures ( n, names ), glDeleteTextures ( n, names ) ); }
static inline GLboolean ri_IsTexture ( GLuint name )                { return ri_recording ? riIsTexture ( name ) : glIsTexture ( name ); }
static inline void ri_BindTexture ( GLenum target, GLuint name )    { RI_FWD ( riBindTexture ( target, name ), glBindTexture ( target, name ) ); }
static inline void ri_TexParameteri ( GLenum target, GLenum pname, GLint param ) { RI_FWD ( riTexParameteri ( target, pname, param ), glTexParameteri ( target, pname, param ) ); }
static inline void ri_TexImage2D ( GLenum target, GLint level, GLint internal, GLsizei w, GLsizei h, GLint border, GLenum format, GLenum type, const GLvoid *data )
{ RI_FWD ( riTexImage2D ( target, level, internal, w, h, border, format, type, data, false ), glTexImage2D ( target, level, internal, w, h, border, format, type, data ) ); }
static inline GLint ri_gluBuild2DMipmaps ( GLenum target, GLint internal, GLsizei w, GLsizei h, GLenum format, GLenum type, const void *data )
{
    if ( ri_recording ) { riTexImage2D ( target, 0, internal, w, h, 0, format, type, data, true ); return 0; }
    return gluBuild2DMipmaps ( target, internal, w, h, format, type, data );
}
static inline void ri_TexEnvi ( GLenum target, GLenum pname, GLint param )   { if ( !ri_recording ) glTexEnvi ( target, pname, param ); }   // always GL_MODULATE
static inline void ri_TexEnvf ( GLenum target, GLenum pname, GLfloat param ) { if ( !ri_recording ) glTexEnvf ( target, pname, param ); }
static inline void ri_GetFloatv ( GLenum pname, GLfloat *out )      { RI_FWD ( riGetFloatv ( pname, out ), glGetFloatv ( pname, out ) ); }
static inline void ri_GetIntegerv ( GLenum pname, GLint *out )      { RI_FWD ( riGetIntegerv ( pname, out ), glGetIntegerv ( pname, out ) ); }
static inline const GLubyte *ri_GetString ( GLenum name )           { return ri_recording ? riGetString ( name ) : glGetString ( name ); }
static inline GLenum ri_GetError ()                                 { return ri_recording ? (GLenum) GL_NO_ERROR : glGetError (); }
static inline void ri_Finish ()                                     { RI_FWD ( RiRenderFlush (), glFinish () ); }
static inline void ri_Flush ()                                      { RI_FWD ( RiRenderFlush (), glFlush () ); }
static inline void ri_Hint ( GLenum target, GLenum mode )           { if ( !ri_recording ) glHint ( target, mode ); }
static inline void ri_ShadeModel ( GLenum mode )                    { RI_FWD ( riShadeModel ( mode ), glShadeModel ( mode ) ); }
static inline void ri_gluPerspective ( GLdouble fovy, GLdouble aspect, GLdouble n, GLdouble f ) { RI_FWD ( riPerspective ( fovy, aspect, n, f ), gluPerspective ( fovy, aspect, n, f ) ); }

#undef RI_FWD

#define glBegin             ri_Begin
#define glEnd               ri_End
#define glVertex2i          ri_Vertex2i
#define glVertex2f          ri_Vertex2f
#define glVertex2d          ri_Vertex2d
#define glVertex3i          ri_Vertex3i
#define glColor4f           ri_Color4f
#define glColor4fv          ri_Color4fv
#define glColor3f           ri_Color3f
#define glColor3d           ri_Color3d
#define glColor3ub          ri_Color3ub
#define glTexCoord2f        ri_TexCoord2f
#define glLineStipple       ri_LineStipple
#define glBlendFunc         ri_BlendFunc
#define glViewport          ri_Viewport
#define glRasterPos2i       ri_RasterPos2i
#define glRasterPos2f       ri_RasterPos2f
#define glEnable            ri_Enable
#define glDisable           ri_Disable
#define glIsEnabled         ri_IsEnabled
#define glPushAttrib        ri_PushAttrib
#define glPopAttrib         ri_PopAttrib
#define glMatrixMode        ri_MatrixMode
#define glLoadIdentity      ri_LoadIdentity
#define glPushMatrix        ri_PushMatrix
#define glPopMatrix         ri_PopMatrix
#define glOrtho             ri_Ortho
#define glTranslatef        ri_Translatef
#define glPixelZoom         ri_PixelZoom
#define glDrawPixels        ri_DrawPixels
#define glReadPixels        ri_ReadPixels
#define glReadBuffer        ri_ReadBuffer
#define glPixelStorei       ri_PixelStorei
#define glPixelTransferi    ri_PixelTransferi
#define glBitmap            ri_Bitmap
#define glClearColor        ri_ClearColor
#define glClear             ri_Clear
#define glGenTextures       ri_GenTextures
#define glDeleteTextures    ri_DeleteTextures
#define glIsTexture         ri_IsTexture
#define glBindTexture       ri_BindTexture
#define glTexParameteri     ri_TexParameteri
#define glTexImage2D        ri_TexImage2D
#define gluBuild2DMipmaps   ri_gluBuild2DMipmaps
#define glTexEnvi           ri_TexEnvi
#define glTexEnvf           ri_TexEnvf
#define glGetFloatv         ri_GetFloatv
#define glGetIntegerv       ri_GetIntegerv
#define glGetString         ri_GetString
#define glGetError          ri_GetError
#define glFinish            ri_Finish
#define glFlush             ri_Flush
#define glHint              ri_Hint
#define glShadeModel        ri_ShadeModel
#define gluPerspective      ri_gluPerspective

#endif // __cplusplus

#endif // RI_GL_H
