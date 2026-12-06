// ReImagined (render overhaul): optional Direct3D 11 presenter, see gucci_d3d11.cpp.
#ifndef GUCCI_D3D11_H
#define GUCCI_D3D11_H

#ifdef _WIN32
bool GciD3D11Init ( void *hwnd, int w, int h );
bool GciD3D11Present ( const unsigned char *pixels, int w, int h );   // BGRA, bottom row first
void GciD3D11Shutdown ();
#endif

#endif
