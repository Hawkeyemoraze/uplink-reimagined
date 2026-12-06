// ReImagined (GW-5): sharp scaling support for pixel-based GL calls.
//
// With sharp scaling the scene is drawn at GciGetRenderScale() times the logical size,
// while the game keeps passing logical pixel values. glScissor and glLineWidth take
// window pixels, so the game build force-includes this header (see CMakeLists.txt) and
// they are routed through gucci, which multiplies by the render scale. At render scale 1
// (sharp scaling off, safe mode, no enlargement) the calls are unchanged.
//
// The header pulls in the platform GL header first so the redirect never touches its
// declarations.

#ifndef GUCCI_PIXEL_H
#define GUCCI_PIXEL_H

#ifdef __cplusplus

// On Windows <GL/gl.h> needs APIENTRY and WINGDIAPI from <windows.h>. Pulling in
// <windows.h> here would hand every game file its macros (near, far, ...), so define
// just those two for gl.h and take them away again, as GLFW does.
#if defined(_WIN32) && !defined(APIENTRY)
#define APIENTRY __stdcall
#define GUCCI_PIXEL_DEFINED_APIENTRY
#endif
#if defined(_WIN32) && !defined(WINGDIAPI)
#define WINGDIAPI __declspec(dllimport)
#define GUCCI_PIXEL_DEFINED_WINGDIAPI
#endif
#if defined(_WIN32) && !defined(CALLBACK)          // ReImagined (render overhaul): <GL/glu.h> needs it too
#define CALLBACK __stdcall
#define GUCCI_PIXEL_DEFINED_CALLBACK
#endif
#include <GL/gl.h>
#include <GL/glu.h>     // ReImagined (render overhaul): declared before ri_gl.h renames gluBuild2DMipmaps
#ifdef GUCCI_PIXEL_DEFINED_APIENTRY
#undef APIENTRY
#undef GUCCI_PIXEL_DEFINED_APIENTRY
#endif
#ifdef GUCCI_PIXEL_DEFINED_WINGDIAPI
#undef WINGDIAPI
#undef GUCCI_PIXEL_DEFINED_WINGDIAPI
#endif
#ifdef GUCCI_PIXEL_DEFINED_CALLBACK
#undef CALLBACK
#undef GUCCI_PIXEL_DEFINED_CALLBACK
#endif

void GciScissor ( GLint x, GLint y, GLsizei width, GLsizei height );
void GciLineWidth ( GLfloat width );

#define glScissor   GciScissor
#define glLineWidth GciLineWidth

// ReImagined (render overhaul): route immediate-mode drawing through the ri_* shim
#include "ri_gl.h"

#endif // __cplusplus

#endif // GUCCI_PIXEL_H
