
/*
	G U C C I
	Graphics library
	By Christopher Delay

  */

#ifndef _included_gucci_h
#define _included_gucci_h

#include "tosser.h"

/*
#ifdef _DEBUG
#include "slasher.h"
#endif
*/

// Image library -----------------------------------

#include "image.h"

// Screen resolution functions ---------------------


void GciStoreScreenSize ();
bool GciSetScreenSize ( int width, int height, 
                        int bpp = -1, int refresh = -1 );			// Returns true (success) or false (failure)
void GciRestoreScreenSize ();

void GciResizeGlut ( int width, int height );
void GciRestoreGlut();

// Font functions ----------------------------------

#define BITMAP_13		1
#define BITMAP_15		2
#define TIMESROMAN_10		3
#define TIMESROMAN_24		4
#define HELVETICA_10		5
#define HELVETICA_12		6
#define HELVETICA_18		7
#define GCI_FONT_MONO		20		// ReImagined (GW-2): monospace slot (a theme font, else Dungeon)
#define GCI_FONT_DISPLAY	21		// ReImagined (GW-2): large display slot (a theme font, else Dungeon)

void GciSetDefaultFont ( int STYLE );

void GciDrawText ( int x, int y, char *text );								// Uses default
void GciDrawText ( int x, int y, char *text, int STYLE );					// STYLE can be a ttf index if ttf is enabled

int GciTextWidth ( char *text );                           
int GciTextWidth ( char *text, int STYLE );

bool GciRegisterTrueTypeFont( const char *filename );
bool GciUnregisterTrueTypeFont( const char *filename );

// Font functions for dealing with true types -------

void GciEnableTrueTypeSupport ();
void GciDisableTrueTypeSupport ();

bool GciLoadTrueTypeFont ( int index, char *fontname, char *filename, int size );
void GciDeleteTrueTypeFont ( int index );
void GciDeleteAllTrueTypeFonts ();

// ReImagined (GW-1): antialiased (true, default) or original 1-bit glyphs.
// Applies to fonts loaded afterwards, so reload the fonts after changing it.
void GciSetSmoothText ( bool smooth );
bool GciGetSmoothText ();
void GciSetTextScale ( int percent );		// ReImagined: 85..150, fonts loaded after the call
int  GciGetTextScale ();
void GciSetTextShadow ( bool on );			// ReImagined: soft shadow under text
bool GciGetTextShadow ();


/* Graphics flags */
#define GCI_DOUBLE     0x1
#define GCI_RGB        0x2
#define GCI_FULLSCREEN 0x4
#define GCI_DEBUGSTART 0x8
#define GCI_BORDERLESS 0x10   // ReImagined: with GCI_FULLSCREEN, a borderless desktop-sized window instead of a mode switch
#define GCI_D3D11      0x20   // ReImagined: show frames through the Direct3D 11 presenter (Windows; falls back to GL)

// ReImagined: size of the desktop on the primary display. Needs GciInitGraphicsLibrary first.
bool GciGetDesktopSize ( int *width, int *height );

// ReImagined (A1): resolution-independent UI scaling. The size given to GciInitGraphics
// is the *logical* screen the game draws on; the real window can be larger and the
// picture is scaled into it when it is presented. Mouse callbacks always receive
// logical coordinates. Call the setters before GciInitGraphics.
void  GciSetWindowSize ( int width, int height );       // real window size in pixels (0, 0 = same as the logical size)
void  GciSetIntegerScaling ( bool integerOnly );        // only enlarge by whole multiples (pixel-crisp); default on
void  GciSetScalingEnabled ( bool enabled );            // off = draw straight to the window like the original game
bool  GciIsScalingActive ();                            // false if disabled or the driver has no framebuffer objects
void  GciGetRenderSize ( int *width, int *height );     // size the game must lay out for (after GciInitGraphics)
float GciGetPresentationScale ();                       // current enlargement, 1.0 = unscaled

// ReImagined (GW-5): sharp scaling. With it on (default), the scene is drawn at a whole
// multiple of the logical size (GciGetRenderScale, 1 when off or unscaled) and shrunk or
// shown 1:1 in the window, so text and lines are crisp at any enlargement. The projection
// stays logical; pixel-based GL calls go through GciScissor / GciLineWidth (the game build
// maps glScissor / glLineWidth to them, see gucci_pixel.h). Set before GciInitGraphics.
void  GciSetSharpScaling ( bool sharp );
int   GciGetRenderScale ();

// ReImagined (GW-8): frosted glass. Blurs what has been drawn so far this frame inside
// the rectangle (logical pixels, origin top left), in place. Needs off-screen rendering
// (GciIsScalingActive); returns false and leaves the picture alone when it is not
// available, so callers can fall back to a more opaque panel.
bool  GciBlurRegion ( int x, int y, int w, int h );
float GciGetLastSwapMs ();                              // ReImagined (render overhaul): time the last GciSwapBuffers took (submit + present)
const char *GciRendererName ();                         // ReImagined: "OpenGL", "Direct3D 11", ...
bool  GciHasGLContext ();                               // ReImagined (render overhaul): false with the native Direct3D 11 renderer

// ReImagined: the system mouse pointer's shape (the OS's own cursors). Set it on every mouse move;
// nothing happens while it already has that shape.
enum { GCI_CURSOR_ARROW = 0, GCI_CURSOR_MOVE, GCI_CURSOR_RESIZE_EW, GCI_CURSOR_RESIZE_NS,
       GCI_CURSOR_RESIZE_NWSE, GCI_CURSOR_RESIZE_NESW, GCI_CURSOR_HAND, GCI_CURSOR_IBEAM, GCI_CURSOR_COUNT };
void  GciSetCursorShape ( int shape );
int   GciGetCursorShape ();
float GciGetDisplayScale ();                            // OS display scale of the game's display (1.0 = 96 dpi)
bool  GciGetUsableDesktopSize ( int *width, int *height ); // desktop minus taskbar/docks

char *GciInitGraphicsLibrary ( int graphics_flags );
char *GciInitGraphics( const char *caption,
		      int graphics_flags, 
		      int screenWidth, int screenHeight, 
		      int screenDepth, int screenRefreshRate,
		      int argc, char *argv[] );

void GciMainLoop();

typedef void GciDisplayFuncT(void);
typedef void GciIdleFuncT(void);
typedef void GciKeyboardFuncT(unsigned char key, int x, int y);
typedef void GciMouseFuncT(int button, int state, int x, int y);
typedef void GciMotionFuncT(int x, int y);
typedef void GciPassiveMotionFuncT(int x, int y);
typedef void GciReshapeFuncT(int newWidth, int oldWidth);
typedef void GciSpecialFuncT(int key, int x, int y);
typedef void GciCallbackT(int value);

bool GciLayerDamaged();
void GciSwapBuffers();
void GciPostRedisplay();


#define GCI_GLUT_FUNC(Function) void Gci##Function##Func( Gci##Function##FuncT * );

GCI_GLUT_FUNC(Display); /* void GciDisplayFunction( GciDisplayFunc * ); */
GCI_GLUT_FUNC(Mouse);
GCI_GLUT_FUNC(Motion);
GCI_GLUT_FUNC(PassiveMotion);
GCI_GLUT_FUNC(Keyboard);
GCI_GLUT_FUNC(Special);
GCI_GLUT_FUNC(Idle);
GCI_GLUT_FUNC(Reshape);

void GciTimerFunc(unsigned int millis, GciCallbackT *callback, int value);

/* Special Keys */

#define GCI_KEY_F1  1
#define GCI_KEY_F2  2
#define GCI_KEY_F3  3
#define GCI_KEY_F4  4
#define GCI_KEY_F5  5
#define GCI_KEY_F6  6
#define GCI_KEY_F7  7
#define GCI_KEY_F8  8
#define GCI_KEY_F9  9
#define GCI_KEY_F10 10
#define GCI_KEY_F11 11
#define GCI_KEY_F12 12

// ReImagined (A2): editing keys, sent to the special-key handler
#define GCI_KEY_LEFT      20
#define GCI_KEY_RIGHT     21
#define GCI_KEY_UP        22
#define GCI_KEY_DOWN      23
#define GCI_KEY_HOME      24
#define GCI_KEY_END       25
#define GCI_KEY_SELECTALL 30     // Ctrl+A
#define GCI_KEY_COPY      31     // Ctrl+C, Ctrl+Insert
#define GCI_KEY_CUT       32     // Ctrl+X, Shift+Delete
#define GCI_KEY_PASTE     33     // Ctrl+V, Shift+Insert

#define GCI_MOD_SHIFT 0x1
#define GCI_MOD_CTRL  0x2
#define GCI_MOD_ALT   0x4

int   GciGetKeyModifiers ();                        // GCI_MOD_* held right now
int   GciTakeMouseWheel ();                         // ReImagined (A12): wheel notches since last call (+ = away from user)
bool  GciMouseButtonHeld ( int button );            // ReImagined (A12): GCI_*_BUTTON currently down
char *GciGetClipboardText ();                       // UTF-8, NULL if empty; caller delete[]s
void  GciSetClipboardText ( const char *text );     // UTF-8

/* Mouse states */

#define GCI_UP    0
#define GCI_DOWN  1

/* Mouse buttons */

#define GCI_LEFT_BUTTON 1
#define GCI_RIGHT_BUTTON 2
#define GCI_MIDDLE_BUTTON 3

/* Define for unknown buttons */
#define GCI_UNKNOWN -1


struct GciScreenMode {
	unsigned w;    // Width
	unsigned h;    // Height
//	unsigned bpp;  // Bits per pixel
};

typedef DArray<GciScreenMode *> GciScreenModeList;

GciScreenModeList *GciListScreenModes();
void GciDeleteScreenModeArrayData(GciScreenModeList *);

GciScreenMode *GciGetClosestScreenMode ( int width, int height );

void GciSaveScreenshot( const char * file );

bool GciAppVisible ();

#endif
