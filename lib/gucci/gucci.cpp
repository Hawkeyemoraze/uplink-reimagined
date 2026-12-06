#ifdef WIN32
#include <windows.h>
#endif

#include <stdio.h>

#include <GL/gl.h>

//#define USE_FTGL
//#define USE_GLTT

#include <map>

#include "gucci.h"
#include "gucci_internal.h"
#include "gucci_utf8.h"                  // ReImagined: D1-core UTF-8 text path
#include "ri_render.h"                  // ReImagined (render overhaul): text for the batching renderer
#include <string>
#include "tosser.h"

#ifdef USE_FTGL
// ReImagined: modern FTGL (2.4, vcpkg / distro packages) ships a single public
// header and no longer exposes FTFace. Uplink only used FTFace to validate and
// cache the font file, so a tiny local stand-in keeps the original logic intact.
#include <stdio.h>
#include <FTGL/ftgl.h>
class FTFace {
public:
    explicit FTFace ( const char *filename ) : err(1)
    {
        FILE *fp = fopen ( filename, "rb" );
        if ( fp ) { err = 0; fclose ( fp ); }
    }
    int Error () const { return err; }
private:
    int err;
};

// ReImagined (GW-1): fonts are held by their FTGL base class so each slot can be either
// the original 1-bit bitmap font or an antialiased pixmap font (see GciSetSmoothText).
static std::map<int, FTFont *> fonts;
static bool gci_smoothtext = true;
#endif // USE_FTGL

#ifdef USE_GLTT
#  ifdef WIN32
#include <FTFace.h>
#include <FTEngine.h>
#include <GLTTBitmapFont.h>
#  else
#include <gltt/FTFace.h>
#include <gltt/FTEngine.h>
#include <gltt/GLTTBitmapFont.h>
#  endif

static std::map<int, GLTTBitmapFont *> fonts;
#endif // USE_GLTT

#include <math.h>

using namespace std;

#include "mmgr.h"

static BTree<FTFace *> faces;

// ReImagined (render overhaul): the batching renderer draws text itself (ri_text.cpp) with the
// same face and size as the FTGL font in the slot; FTGL still measures (GciTextWidth).
struct GciRiFontSlot { std::string file; int pointSize; bool smooth; void *font; };
static std::map<int, GciRiFontSlot> riFonts;

static void *_GciRiFont ( int index )
{
	std::map<int, GciRiFontSlot>::iterator i = riFonts.find ( index );
	if ( i == riFonts.end () ) return NULL;
	if ( !i->second.font ) i->second.font = RiTextCreateFont ( i->second.file.c_str (), i->second.pointSize, i->second.smooth );
	return i->second.font;
}

static void _GciRiForget ( int index )
{
	std::map<int, GciRiFontSlot>::iterator i = riFonts.find ( index );
	if ( i == riFonts.end () ) return;
	if ( i->second.font ) RiTextDeleteFont ( i->second.font );
	riFonts.erase ( i );
}

int  gci_defaultfont = HELVETICA_12;
bool gci_truetypeenabled = false;

// ReImagined (GW-1): antialiased text. Takes effect for fonts loaded after the call.
void GciSetSmoothText ( bool smooth )
{
#ifdef USE_FTGL
	gci_smoothtext = smooth;
#endif
}

// ReImagined (readable text): text size in percent of the design size, for fonts loaded after
// the call, and an optional soft shadow under every text run (contrast on see-through panels).
static int  gci_textscale  = 100;
static bool gci_textshadow = false;

void GciSetTextScale ( int percent )
{
	if ( percent <= 0 )  percent = 100;		// option not set
	if ( percent < 85 )  percent = 85;
	if ( percent > 150 ) percent = 150;
	gci_textscale = percent;
}

int GciGetTextScale ()
{
	return gci_textscale;
}

void GciSetTextShadow ( bool on )
{
	gci_textshadow = on;
}

bool GciGetTextShadow ()
{
	return gci_textshadow;
}

bool GciGetSmoothText ()
{
#ifdef USE_FTGL
	return gci_smoothtext;
#else
	return false;
#endif
}

void GciSetDefaultFont ( int STYLE )
{

	gci_defaultfont = STYLE;

}

void GciDrawText ( int x, int y, char *text )
{

	GciDrawText ( x, y, text, gci_defaultfont );

}

int GciTextWidth ( char *text )
{
	
	return GciTextWidth ( text, gci_defaultfont );

}

void GciEnableTrueTypeSupport ()
{

	gci_truetypeenabled = true;

}

void GciDisableTrueTypeSupport ()
{

	gci_truetypeenabled = false;

}

bool GciRegisterTrueTypeFont( const char *filename )
{
    return true;
}

bool GciUnregisterTrueTypeFont( const char *filename )
{
    return true;
}

static FTFace * RegisterFace( const char *familyname, const char *filename )
{
    if (faces.GetData(familyname))
        return faces.GetData(familyname);
    
    FTFace *face;
#ifdef USE_GLTT
	face = new FTFace();
    if (!face->open(filename)) {
        delete face;
        return NULL;
    }
#endif // USE_GLTT
#ifdef USE_FTGL
	face = new FTFace(filename);
    if (face->Error() != 0) {
        delete face;
        return NULL;
    }
#endif // USE_GLTT
    faces.PutData(familyname, face);
    return face;
}

static void UnregisterFace( const char *familyname )
{
    FTFace *face = faces.GetData(familyname);
    if (face) {
        faces.RemoveData(familyname);
        delete face;
    }
}


void GciDrawText ( int x, int y, char *text, int STYLE )
{

    if ( gci_truetypeenabled && fonts[STYLE] ) {
            
        // Use true type fonts
#ifdef USE_GLTT        
        GLTTBitmapFont *font = fonts[STYLE];
        font->output( x, y, text );
#endif // USE_GLTT
#ifdef USE_FTGL
		if ( ri_recording ) {                           // ReImagined (render overhaul): no glBitmap/glDrawPixels there
			static std::string utf8r;
			void *rf = _GciRiFont ( STYLE );
			if ( rf ) RiTextDraw ( rf, x, y, GciNormaliseText ( text, utf8r ), gci_textshadow );
			return;
		}
		FTFont *font = fonts[STYLE];                    // ReImagined (GW-1): bitmap or pixmap
        glRasterPos2i(x, y);
		// ReImagined (GW-5): glyphs are already rasterised at the render scale, so they
		// must not be enlarged again by the image zoom.
		int renderScale = GciGetRenderScale ();
		if ( renderScale > 1 ) glPixelZoom ( 1.0f, 1.0f );
		// ReImagined: FTGL reads char* as UTF-8; normalise 8-bit Dev CD text first.
		static std::string utf8;
		const char *normalised = GciNormaliseText(text, utf8);
		if ( gci_textshadow ) {
			// ReImagined (readable text): a soft dark copy one pixel down and right first
			GLfloat colour [4];
			glGetFloatv ( GL_CURRENT_COLOR, colour );
			glColor4f ( 0.0f, 0.0f, 0.0f, colour [3] * 0.65f );
			glRasterPos2i ( x + 1, y + 1 );
			font->Render ( normalised );
			glColor4fv ( colour );
			glRasterPos2i ( x, y );
		}
		font->Render ( normalised );
		if ( renderScale > 1 ) glPixelZoom ( (GLfloat) renderScale, (GLfloat) renderScale );   // ReImagined (GW-5)

		// ReImagined (A6): Mesa drivers (Linux, and the software renderer CI uses) batch
		// glBitmap glyphs and draw the batch with whatever scissor box is current when it
		// is finally flushed. Text drawn inside one scissor box followed directly by text
		// in another (a panel title, then the first line under it) lost the first text.
		// Flushing after clipped text keeps each run with its own box. Other drivers
		// draw glBitmap immediately and skip this.
		static int mesaDriver = -1;
		if ( mesaDriver == -1 ) {
			const char *version = (const char *) glGetString ( GL_VERSION );
			mesaDriver = ( version && strstr ( version, "Mesa" ) ) ? 1 : 0;
		}
		if ( mesaDriver == 1 && glIsEnabled ( GL_SCISSOR_TEST ) ) glFlush ();
#endif // USE_FTGL

        }
    else {
      GciFallbackDrawText( x, y, text, STYLE );
    }
}

int GciTextWidth ( char *text, int STYLE )
{
  if (fonts[STYLE]) {
#ifdef USE_GLTT
        return fonts[STYLE]->getWidth(text);
#endif
#ifdef USE_FTGL
    float llx, lly, llz, urx, ury, urz;
    static std::string utf8;                        // ReImagined: same UTF-8 path as GciDrawText
    fonts[STYLE]->BBox( GciNormaliseText(text, utf8), llx, lly, llz, urx, ury, urz );
    return (int)(fabs(llx - urx) / GciGetRenderScale () + 0.5);    // ReImagined (GW-5): logical pixels
#endif
  }
    else 
    return GciFallbackTextWidth( text, STYLE );
}

bool GciLoadTrueTypeFont ( int index, char *fontname, char *filename, int size )
{

    if (gci_truetypeenabled) {
        FTFace *face = RegisterFace( fontname, filename );
        
        if (!face)
            return false;
        
#ifdef USE_GLTT
        int pointSize = int (size * 72.0 / 96.0 + 0.5);
        
        GLTTBitmapFont *font = new GLTTBitmapFont(face);

        if (!font->create(pointSize)) {
            delete font;
            return false;
        }
#endif // USE_GLTT
#ifdef USE_FTGL
        size = ( size * gci_textscale + 50 ) / 100;                              // ReImagined (readable text)
        int pointSize = int (size * 72.0 / 96.0 + 0.5) * GciGetRenderScale ();   // ReImagined (GW-5): rasterise at the render scale
        
        // ReImagined (GW-1): pixmap fonts draw antialiased glyphs (alpha-blended in the
        // current raster colour); bitmap fonts are the original 1-bit glyphs.
        FTFont *font;
        if (gci_smoothtext) font = new FTGLPixmapFont(filename);
        else                font = new FTGLBitmapFont(filename);
        if (font->Error() != 0 || !font->FaceSize(pointSize, 96)) {
            delete font;
            return false;
        }
#endif // USE_FTGL
            
        GciDeleteTrueTypeFont(index);
        fonts[index] = font;
        GciRiFontSlot slot = { filename, pointSize, gci_smoothtext, RiTextCreateFont ( filename, pointSize, gci_smoothtext ) };   // ReImagined (render overhaul): now, the archive reuses temp files
        riFonts[index] = slot;

        return true;
    }
    else {
        printf ( "GciLoadTrueTypeFont called, but truetypes are not enabled\n" );
        return false;
    }
}

void GciDeleteTrueTypeFont ( int index )
{
    _GciRiForget ( index );                      // ReImagined (render overhaul)
#ifdef USE_FTGL
    if (fonts[index]) 
        delete fonts[index];
#endif

#ifdef USE_GLTT
  // FTGL's destructor hangs, for some reason!
    delete fonts[index];
#endif
    fonts[index] = NULL;
}

void GciDeleteAllTrueTypeFonts ()
{
    // Delete all the frickin' fonts
#ifdef USE_GLTT    
    for (map<int, GLTTBitmapFont *>::iterator x = fonts.begin(); x != fonts.end(); x++)
        GciDeleteTrueTypeFont(x->first);
#else
    for (map<int, FTFont *>::iterator x = fonts.begin(); x != fonts.end(); x++)    // ReImagined (GW-1)
        GciDeleteTrueTypeFont(x->first);
#endif
    // Delete all the frickin' faces

    DArray <FTFace *> *thefaces = faces.ConvertToDArray ();
    
    for ( int id = 0; id < thefaces->Size (); ++id ) {
        if ( thefaces->ValidIndex (id) ) {

            FTFace *theface = thefaces->GetData (id);
            delete theface;

        }
    }

    // Delete the structures

    delete thefaces;
    faces.Empty ();
    fonts.clear ();

#ifdef USE_GLTT
	// Added to kill the remaining memory leaks, not needed, could be removed if a updated library come and this function is not in.
	//FTEngine::destroyStaticEngine();
#endif

}
