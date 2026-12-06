// ReImagined (render overhaul): backends for the batching recorder (ri_render.h).
#ifndef RI_BACKEND_GL_H
#define RI_BACKEND_GL_H

class RiBackend;

// OpenGL vertex arrays into an existing scene framebuffer (needs a current GL context).
RiBackend *RiCreateBackendGL ( void *(*getProc) ( const char * ), unsigned sceneFbo, int w, int h );
void RiBackendGLSetScene ( RiBackend *b, unsigned sceneFbo, int w, int h );

#ifdef _WIN32
// Direct3D 11 on the window: owns the device, swap chain and scene render target.
// sceneW/H = logical size * render scale. Returns NULL if no D3D11 device can be made.
RiBackend *RiCreateBackendD3D11 ( void *hwnd, int windowW, int windowH, int sceneW, int sceneH );
// Shows the scene in the window: (x, y, w, h) is where it goes (pixels, origin top left);
// sharpMultiple > 1 pre-scales by that whole multiple with nearest filtering first.
void RiD3D11Present ( RiBackend *b, int windowW, int windowH, int x, int y, int w, int h, bool nearest, int sharpMultiple );
int  RiD3D11MaxTextureSize ( RiBackend *b );
#endif

#endif
