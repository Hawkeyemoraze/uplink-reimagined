// Image.h: interface for the Image class.
//
//////////////////////////////////////////////////////////////////////

#ifndef _INCLUDED_IMAGE_H
#define _INCLUDED_IMAGE_H

/*
#ifdef _DEBUG
#include "slasher.h"
#endif
*/


class Image  
{

protected:

	int width, height;				// ReImagined (GW-9): size of the pixel buffer
	int density;					// ReImagined (GW-9): pixels per logical pixel (hi-res art), usually 1
	char alpha;
        unsigned char *rgb_pixels;

	void SetAlphaBorderRec ( int x, int y, unsigned char a, unsigned char r, unsigned char g, unsigned char b );

public:
	
	unsigned char *pixels;	

	Image();
	Image( const Image& img );

	virtual ~Image();

	void LoadRAW ( char *filename, int sizex, int sizey );
	void LoadTIF ( char *filename );
	
        unsigned char *GetRGBPixels();
	
	void  SetAlpha ( float newalpha );
	void  SetAlphaBorder ( float newalpha, float r, float g, float b );
	float GetAlpha ();

	int Width ();					// ReImagined (GW-9): logical size (pixel size / density)
	int Height ();

	// ReImagined (GW-9): hi-res images. A density of d means the pixel buffer holds d x d
	// pixels for every logical pixel. Draw shows it at its logical size, sharp when the
	// scene is rendered at d times the logical size (GciGetRenderScale). Scale keeps (or,
	// when the source has the detail, picks) a density matching the render scale.
	void SetDensity ( int newdensity );
	int  Density ();
	int  PixelWidth ();				// size of the pixel buffer, for glTexImage2D and friends
	int  PixelHeight ();

	void FlipAroundH ();
	void Scale ( int newwidth, int newheight );
	void ScaleToOpenGL ();							// Resizes to valid OGL sizes (powers of 2)

	void Draw ( int x, int y );
	void DrawBlend ( int x, int y );

	void CreateErrorBitmap ();						// Makes the image into an error cross

	char GetPixelR ( int x, int y );
	char GetPixelG ( int x, int y );
	char GetPixelB ( int x, int y );

};

#endif
