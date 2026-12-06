// ReImagined (render overhaul, step 1): immediate-mode GL shim.
//
// The game draws with about 830 glVertex / 720 glColor / 200 glBegin calls spread over 90+
// files. gucci_pixel.h is force-included into every game source; it now also redirects these
// calls to the ri_* functions below. With the GL backend (the only one so far) they are
// inline forwarders, so output is identical. A later step replaces them with a batching
// backend (OpenGL core or Direct3D 11) without touching the screens again.
//
// Not included on its own: gucci_pixel.h includes it after <GL/gl.h>.

#ifndef RI_GL_H
#define RI_GL_H

#ifdef __cplusplus

static inline void ri_Begin ( GLenum mode )                         { glBegin ( mode ); }
static inline void ri_End ()                                        { glEnd (); }
static inline void ri_Vertex2i ( GLint x, GLint y )                 { glVertex2i ( x, y ); }
static inline void ri_Vertex2f ( GLfloat x, GLfloat y )             { glVertex2f ( x, y ); }
static inline void ri_Vertex2d ( GLdouble x, GLdouble y )           { glVertex2d ( x, y ); }
static inline void ri_Vertex3i ( GLint x, GLint y, GLint z )        { glVertex3i ( x, y, z ); }
static inline void ri_Color4f ( GLfloat r, GLfloat g, GLfloat b, GLfloat a ) { glColor4f ( r, g, b, a ); }
static inline void ri_Color3f ( GLfloat r, GLfloat g, GLfloat b )   { glColor3f ( r, g, b ); }
static inline void ri_Color3d ( GLdouble r, GLdouble g, GLdouble b ) { glColor3d ( r, g, b ); }
static inline void ri_Color3ub ( GLubyte r, GLubyte g, GLubyte b )  { glColor3ub ( r, g, b ); }
static inline void ri_LineStipple ( GLint factor, GLushort pattern ) { glLineStipple ( factor, pattern ); }
static inline void ri_BlendFunc ( GLenum s, GLenum d )              { glBlendFunc ( s, d ); }
static inline void ri_Viewport ( GLint x, GLint y, GLsizei w, GLsizei h ) { glViewport ( x, y, w, h ); }
static inline void ri_RasterPos2i ( GLint x, GLint y )              { glRasterPos2i ( x, y ); }
static inline void ri_RasterPos2f ( GLfloat x, GLfloat y )          { glRasterPos2f ( x, y ); }

#define glBegin       ri_Begin
#define glEnd         ri_End
#define glVertex2i    ri_Vertex2i
#define glVertex2f    ri_Vertex2f
#define glVertex2d    ri_Vertex2d
#define glVertex3i    ri_Vertex3i
#define glColor4f     ri_Color4f
#define glColor3f     ri_Color3f
#define glColor3d     ri_Color3d
#define glColor3ub    ri_Color3ub
#define glLineStipple ri_LineStipple
#define glBlendFunc   ri_BlendFunc
#define glViewport    ri_Viewport
#define glRasterPos2i ri_RasterPos2i
#define glRasterPos2f ri_RasterPos2f

#endif // __cplusplus

#endif // RI_GL_H
