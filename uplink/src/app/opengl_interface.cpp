
#include "stdafx.h"

#include <time.h>

#include <GL/gl.h>

#include <GL/glu.h> /* glu extention library */

#include <stdio.h>

#include "eclipse.h"
#include "opengl_interface.h"
#include "soundgarden.h"
#include "gucci.h"
#include "gucci_utf8.h"                  // ReImagined: D1-core
#include "redshirt.h"

#include "options/options.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/serialise.h"
#include "app/miscutils.h"

#include "interface/scrollbox.h"

#include "reimagined/ui/themedraw.h"     // ReImagined (GW-3): glass theme style
#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11)
#include "reimagined/ui/themestyle.h"
#include "reimagined/ui/themeimage.h"   // ReImagined (GW-9)
#include "reimagined/localization/localization.h"	// ReImagined (D1-bulk)
#include "mmgr.h"

local int tooltipanimindex = -1;                // Index of animation running on tooltip button
local char currentbuttonname [512] = {0};       // Button mouse is currently over

local int superhighlight_flash = 0;			    // Used to flash superhighlighted buttons
local time_t curserflash = 0;					// Used to flash curser

local float windowScaleX = 1.0;                 // Used to convert pixel space onto screen size
local float windowScaleY = 1.0;                 


// ================================================
// Backdrop stuff

//#define USE_DESKTOPBACKDROP
//#define USE_BUTTONBACKDROP

local Image *backdrop = NULL;					// Used for semi-transparent effects


void initialise_transparency ()
{

	if ( !backdrop ) {

		backdrop = new Image ();
        char *filename = app->GetOptions()->ThemeFilename("backdrops/loading.tif");
		backdrop->LoadTIF ( RsArchiveFileOpen ( filename ) );
		backdrop->ScaleToOpenGL ();
		backdrop->FlipAroundH ();
        delete [] filename;
				
	}

}

void clear_draw ( int x, int y, int w, int h ) 
{

#ifdef USEDESKTOPBACKDROP

	if ( !backdrop ) initialise_transparency ();

	glPushAttrib ( GL_ALL_ATTRIB_BITS );

	glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
	glEnable ( GL_TEXTURE_2D );

	glBindTexture ( GL_TEXTURE_2D, 1 );
	glTexImage2D ( GL_TEXTURE_2D, 0, GL_RGB, backdrop->PixelWidth(), backdrop->PixelHeight(), 0, GL_RGBA, GL_UNSIGNED_BYTE, backdrop->pixels );   // ReImagined (GW-9)

	float scaleX = (float) x / 640.0;
	float scaleY = (float) y / 480.0;
	float scaleW = (float) w / 640.0;
	float scaleH = (float) h / 480.0;

	glBegin(GL_QUADS);
		glTexCoord2f(scaleX, scaleY);						glVertex2f(x, y);
		glTexCoord2f(scaleX + scaleW, scaleY);				glVertex2f(x + w, y);
		glTexCoord2f(scaleX + scaleW, scaleY + scaleH);		glVertex2f(x + w, y + h);
		glTexCoord2f(scaleX, scaleY + scaleH );				glVertex2f(x, y + h);
	glEnd ();

	glPopAttrib ();

#else

    if ( RiDrawThemeBackdrop ( x, y, w, h ) ) return;   // ReImagined (GW-11): glows and dot map behind everything

    SetColour ( "Background" );

	glBegin ( GL_QUADS );

		glVertex2i ( x,		y	  );
		glVertex2i ( x + w, y	  );
		glVertex2i ( x + w, y + h );
		glVertex2i ( x,		y + h );

	glEnd ();

#endif

}

void button_draw ( Button *button, bool highlighted, bool clicked )
{

	UplinkAssert (  button );

#ifdef USE_BUTTONBACKDROP

	// ============================================================
	// Transparency effects

	if ( !backdrop ) initialise_transparency ();

	glPushAttrib ( GL_ALL_ATTRIB_BITS );

	glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
	glEnable ( GL_TEXTURE_2D );

	glBindTexture ( GL_TEXTURE_2D, 1 );
	glTexImage2D ( GL_TEXTURE_2D, 0, GL_RGB, backdrop->PixelWidth(), backdrop->PixelHeight(), 0, GL_RGBA, GL_UNSIGNED_BYTE, backdrop->pixels );   // ReImagined (GW-9)

	float scaleX = (float) button->x / 640.0;
	float scaleY = (float) button->y / 480.0;
	float scaleW = (float) button->width / 640.0;
	float scaleH = (float) button->height / 480.0;

	glBegin(GL_QUADS);
		glTexCoord2f(scaleX, scaleY);						glVertex2f(button->x, button->y);
		glTexCoord2f(scaleX + scaleW, scaleY);				glVertex2f(button->x + button->width, button->y);
		glTexCoord2f(scaleX + scaleW, scaleY + scaleH);		glVertex2f(button->x + button->width, button->y + button->height);
		glTexCoord2f(scaleX, scaleY + scaleH );				glVertex2f(button->x, button->y + button->height);
	glEnd ();

	glPopAttrib ();

	// ============================================================

#else
	
	// ReImagined (GW-3): glass themes draw their glow outside the button, before the scissor box
	bool glassButton = RiThemeGlassButtons ();
	if ( glassButton ) RiDrawGlassButtonGlow ( button->x, button->y, button->width, button->height, highlighted, clicked );

	int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
 	glScissor ( button->x, screenheight - (button->y + button->height), button->width, button->height );	
 	glEnable ( GL_SCISSOR_TEST );

	// Draw the button
	
	if ( glassButton ) RiDrawGlassButton ( button->x, button->y, button->width, button->height, highlighted, clicked );   // ReImagined (GW-3)
	else {
	glBegin ( GL_QUADS );

		if		( clicked )		SetColour ( "ButtonClickedA" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedA" );
		else					SetColour ( "ButtonNormalA" );
		glVertex2i ( button->x, button->y + button->height );

		if      ( clicked )		SetColour ( "ButtonClickedB" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedB" );
		else					SetColour ( "ButtonNormalB" );
		glVertex2i ( button->x, button->y );

		if		( clicked )		SetColour ( "ButtonClickedA" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedA" );
		else					SetColour ( "ButtonNormalA" );
		glVertex2i ( button->x + button->width, button->y );

		if		( clicked )		SetColour ( "ButtonClickedB" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedB" );
		else					SetColour ( "ButtonNormalB" );
		glVertex2i ( button->x + button->width, button->y + button->height );

	glEnd ();
	}                                                   // ReImagined (GW-3)
	
#endif

	// Draw the text
	int xpos = (button->x + button->width  / 2) - ( GciTextWidth ( button->caption ) / 2 );
	int ypos = (button->y + button->height / 2) + 2;

    SetColour ( "DefaultText" );
    GciDrawText ( xpos, ypos, button->caption );

 	glDisable ( GL_SCISSOR_TEST );
}

void imagebutton_draw ( Button *button, bool highlighted, bool clicked )
{

	int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	glScissor ( button->x, screenheight - (button->y + button->height), button->width, button->height );	
	glEnable ( GL_SCISSOR_TEST );

	UplinkAssert (button);
	
	if ( clicked && button->image_clicked ) {
		button->image_clicked->Draw ( button->x, button->y );
	}
	else if ( highlighted && button->image_highlighted ) {
		button->image_highlighted->Draw ( button->x, button->y );
	}
	else {
		UplinkAssert ( button->image_standard );
		button->image_standard->Draw ( button->x, button->y );
	}

	glDisable ( GL_SCISSOR_TEST );

}

void imagebutton_draw ( Button *button, bool highlighted, bool clicked, Image *standard_i_ref, Image *highlighted_i_ref, Image *clicked_i_ref )
{

	int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	glScissor ( button->x, screenheight - (button->y + button->height), button->width, button->height );	
	glEnable ( GL_SCISSOR_TEST );

	UplinkAssert (button);
	
	if ( clicked && clicked_i_ref ) {
		clicked_i_ref->Draw ( button->x, button->y );
	}
	else if ( highlighted && highlighted_i_ref ) {
		highlighted_i_ref->Draw ( button->x, button->y );
	}
	else if ( standard_i_ref ) {
		standard_i_ref->Draw ( button->x, button->y );
	}

	glDisable ( GL_SCISSOR_TEST );

}

void imagebutton_draw_blend ( Button *button, bool highlighted, bool clicked )
{

	int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	glScissor ( button->x, screenheight - (button->y + button->height), button->width, button->height );	
	glEnable ( GL_SCISSOR_TEST );

	UplinkAssert (button);
	
	if ( clicked && button->image_clicked ) {
		UplinkAssert (button->image_clicked);
		button->image_clicked->DrawBlend ( button->x, button->y );
	}
	else if ( highlighted && button->image_highlighted ) {
		UplinkAssert (button->image_highlighted);
		button->image_highlighted->DrawBlend ( button->x, button->y );
	}
	else {
		UplinkAssert ( button->image_standard );
		button->image_standard->DrawBlend ( button->x, button->y );
	}

	glDisable ( GL_SCISSOR_TEST );

}

static float currentX = 0.1f;
static float currentY = 0.1f;

void imagebutton_drawtextured ( Button *button, bool highlighted, bool clicked )
{

#ifdef USE_BUTTONBACKDROP

	// ============================================================
	// Transparency effects

	if ( !backdrop ) initialise_transparency ();

	glPushAttrib ( GL_ALL_ATTRIB_BITS );

	glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
	glEnable ( GL_TEXTURE_2D );
	glEnable ( GL_BLEND );
	glBlendFunc ( GL_ONE, GL_ZERO );

	glBindTexture ( GL_TEXTURE_2D, 1 );
	glTexImage2D ( GL_TEXTURE_2D, 0, GL_RGB, backdrop->PixelWidth(), backdrop->PixelHeight(), 0, GL_RGBA, GL_UNSIGNED_BYTE, backdrop->pixels );   // ReImagined (GW-9)

	currentY += 0.003;
	float scaleX = currentX;
	float scaleY = currentY;
	float scaleW = 0.8;
	float scaleH = 0.5;

	glBegin(GL_QUADS);
		glTexCoord2f(scaleX, scaleY);						glVertex2f(button->x, button->y);
		glTexCoord2f(scaleX + scaleW, scaleY);				glVertex2f(button->x + button->width, button->y);
		glTexCoord2f(scaleX + scaleW, scaleY + scaleH);		glVertex2f(button->x + button->width, button->y + button->height);
		glTexCoord2f(scaleX, scaleY + scaleH );				glVertex2f(button->x, button->y + button->height);
	glEnd ();

	// ============================================================

	int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	glScissor ( button->x, screenheight - (button->y + button->height), button->width, button->height );	
	glEnable ( GL_SCISSOR_TEST );
	glBlendFunc ( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
	UplinkAssert (button);
	
	Image *image = NULL;
	if ( clicked && button->image_clicked ) {
		UplinkAssert (button->image_clicked);
		image = button->image_clicked;
	}
	else if ( highlighted && button->image_highlighted ) {
		UplinkAssert (button->image_highlighted);
		image = button->image_highlighted;
	}
	else {
		UplinkAssert ( button->image_standard );
		image = button->image_standard;
	}

	UplinkAssert ( image );
	
	glBindTexture ( GL_TEXTURE_2D, 1 );
	glTexImage2D ( GL_TEXTURE_2D, 0, GL_RGBA, image->PixelWidth(), image->PixelHeight(), 0, GL_RGBA, GL_UNSIGNED_BYTE, image->pixels );   // ReImagined (GW-9)

	// Scale the image to fit the button size

	glBegin(GL_QUADS);
		glTexCoord2f(0.0, 1.0);		glVertex2f(button->x, button->y);
		glTexCoord2f(1.0, 1.0);		glVertex2f(button->x + button->width, button->y);
		glTexCoord2f(1.0, 0.0);		glVertex2f(button->x + button->width, button->y + button->height);
		glTexCoord2f(0.0, 0.0);		glVertex2f(button->x, button->y + button->height);
	glEnd ();

	glDisable ( GL_SCISSOR_TEST );

	glPopAttrib ();

#else


	glPushAttrib ( GL_ALL_ATTRIB_BITS );

	int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	glScissor ( button->x, screenheight - (button->y + button->height), button->width, button->height );	
	glEnable ( GL_SCISSOR_TEST );

	glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );

	glEnable ( GL_TEXTURE_2D );
	
	UplinkAssert (button);
	
	Image *image = NULL;
	if ( clicked && button->image_clicked ) {
		UplinkAssert (button->image_clicked);
		image = button->image_clicked;
	}
	else if ( highlighted && button->image_highlighted ) {
		UplinkAssert (button->image_highlighted);
		image = button->image_highlighted;
	}
	else {
		UplinkAssert ( button->image_standard );
		image = button->image_standard;
	}

	UplinkAssert ( image );
	
	glBindTexture ( GL_TEXTURE_2D, 1 );
	glTexImage2D ( GL_TEXTURE_2D, 0, GL_RGB, image->PixelWidth(), image->PixelHeight(), 0, GL_RGBA, GL_UNSIGNED_BYTE, image->pixels );   // ReImagined (GW-9)

	// Scale the image to fit the button size

	glBegin(GL_QUADS);
		glTexCoord2f(0.0f, 1.0f);		glVertex2i(button->x, button->y);
		glTexCoord2f(1.0f, 1.0f);		glVertex2i(button->x + button->width, button->y);
		glTexCoord2f(1.0f, 0.0f);		glVertex2i(button->x + button->width, button->y + button->height);
		glTexCoord2f(0.0f, 0.0f);		glVertex2i(button->x, button->y + button->height);
	glEnd ();

	glDisable ( GL_SCISSOR_TEST );

	glPopAttrib ();

#endif

}

void border_draw ( Button *button )
{

	glBegin ( GL_LINE_LOOP );

		glVertex2i ( button->x,						button->y );
		glVertex2i ( button->x + button->width - 1, button->y );
		glVertex2i ( button->x + button->width - 1, button->y + button->height - 1 );
		glVertex2i ( button->x,						button->y + button->height - 1 );

	glEnd ();

}

// ReImagined (D1-core): word wrap counts characters, not bytes, so UTF-8 text
// wraps at the same visual width and is never cut inside a character.
static char *wordwrap_advance ( char *pos, int numchars )
{
	unsigned int cp;
	while ( numchars-- > 0 && *pos )
		pos += GciUtf8Decode ( pos, &cp );
	return pos;
}

// ReImagined: wraps at a fixed number of characters (the original algorithm)
static LList <char *> *wordwrap_chars ( const char *string, int linewidth )
{

	LList <char *> *llist = new LList <char *> ();

	// Create a copy of the string which we will use as our output strings
	// (All connected together but seperated by 0)
	// And add a newline on at the end (to make sure a newline will be found)

	size_t newstringsize = strlen(string) + 2;
	char *newstring = new char [ newstringsize + 1 ];
	UplinkSnprintf ( newstring, newstringsize, "%s\n", string );

	// Build a linked list of pointers into this new string
	// Each pointer representing another line

	char *currentpos = newstring;
	llist->PutData ( currentpos );

	while ( true ) {

		char *nextnewline = strchr ( currentpos, '\n' );
		if ( !nextnewline ) break;

		char *linestart = currentpos;                                   // ReImagined: UTF-8 aware, see wordwrap_advance
		char *lineend = wordwrap_advance ( currentpos, linewidth );

		if ( nextnewline > lineend ) {

			// This line is too long and needs trimming down
			// Ignore the newline char we found - it will be dealt with
			// as part of the next line
			// Place a terminater in the space between the last 2 words
			currentpos = lineend;
			char *lastchar = linestart + GciUtf8CharStart ( linestart, (currentpos - 1) - linestart );
			char oldchar = *lastchar;
			*lastchar = 0;
			char *space = strrchr ( linestart, ' ' );
			
			if ( space ) {
				*lastchar = oldchar;
				currentpos = space + 1;
				*space = 0;
				llist->PutData ( currentpos );
			}
			else {
				// We cannot wrap this line - the word is longer than the max line width
				llist->PutData ( currentpos );
			}

		}
		else {

			// Found a newline char - replace with a terminator
			// then add this position in as the next line	
			// then continue from this position
			currentpos =  nextnewline + 1;
			*nextnewline = 0;
			llist->PutData ( currentpos );

		}

	}

	return llist;

}

LList <char *> *wordwraptext ( const char *string, int linesize ) 
{

	/*

		Goes through the string and divides it up into several 
		smaller strings, taking into account newline characters,
		and the width of the text area.
		
		*/

	if ( !string ) return NULL;

	if ( strlen ( string ) == 0 ) {

		LList <char *> *llist = new LList <char *> ();
		char *emptystring = new char [ 2 ];
		*emptystring = '\0';
		llist->PutData ( emptystring );
		return llist;

	}

	// Calculate the maximum width in characters for 1 line
	float averagecharsize = ((float) GciTextWidth ( "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ" )) / 52.0f;	
	int linewidth = int (linesize / averagecharsize);
	if ( linewidth == 0 )
		linewidth = 1;
	

	// ReImagined: the character count above is only an estimate. Proportional (smooth) fonts, wide words and
	// longer translations made lines overflow their box, so measure the result and narrow the wrap until it fits.
	LList <char *> *llist = wordwrap_chars ( string, linewidth );
	for ( int attempt = 0; attempt < 40 && linewidth > 2; ++attempt ) {
		bool toowide = false;
		for ( int i = 0; i < llist->Size () && !toowide; ++i ) {
			char *line = llist->GetData ( i );
			if ( line && strchr ( line, ' ' ) && GciTextWidth ( line ) > linesize ) toowide = true;     // only lines that can still break
		}
		if ( !toowide ) break;
		if ( llist->ValidIndex (0) && llist->GetData (0) ) delete [] llist->GetData (0);
		delete llist;
		--linewidth;
		llist = wordwrap_chars ( string, linewidth );
	}

	return llist;

}

void text_draw	( int x, int y, const char *string, int linesize )
{

	LList <char *> *wrappedtext = wordwraptext ( string, linesize );

	if ( wrappedtext ) {

		for ( int i = 0; i < wrappedtext->Size (); ++i ) {

			int xpos = x;
			int	ypos = y + i * 15;

			GciDrawText ( xpos, ypos, wrappedtext->GetData (i) );		

		}

		if ( wrappedtext->ValidIndex (0) && wrappedtext->GetData (0) )
			delete [] wrappedtext->GetData (0);				// Only delete first entry - since there is only one string really
		delete wrappedtext;

	}

}

// ============================================================================
// ReImagined (A2): text editing in every editable button.
//
// The Dev CD could only append to and delete from the end of a text field. The
// field under the mouse now has a caret and a selection (byte offsets into the
// caption, always on UTF-8 character boundaries), so text can be edited in the
// middle, selected, copied, cut and pasted. Focus still follows the mouse, as
// in the original.

local char textedit_name [256] = "";			// Button the caret belongs to
local int textedit_caret = 0;					// Caret position
local int textedit_anchor = 0;					// Other end of the selection ( == caret when nothing is selected )
local bool textedit_dragging = false;			// Selecting with the mouse
local char textedit_drawnname [256] = "";		// Last field whose caret was drawn by text_draw

#define TEXTEDIT_MAXPASTE 4096

local int textedit_clamp ( const char *text, int offset )
{

	int len = (int) strlen ( text );
	if ( offset < 0 ) offset = 0;
	if ( offset >= len ) return len;
	return (int) GciUtf8CharStart ( text, offset );

}

// Points the edit state at this button. Moving to another field puts the
// caret at the end, which is where the original always typed.
local void textedit_sync ( Button *button )
{

	if ( strcmp ( textedit_name, button->name ) != 0 ) {
		UplinkStrncpy ( textedit_name, button->name, sizeof ( textedit_name ) );
		textedit_caret = textedit_anchor = (int) strlen ( button->caption );
		textedit_dragging = false;
	}

	textedit_caret = textedit_clamp ( button->caption, textedit_caret );
	textedit_anchor = textedit_clamp ( button->caption, textedit_anchor );

}

// A few fields draw themselves (masked passwords, the big login name) and show
// no caret. They keep the original behaviour of typing at the end; moving an
// invisible caret around would only confuse.
local bool textedit_caretvisible ( Button *button )
{

	return strcmp ( textedit_drawnname, button->name ) == 0;

}

local int textedit_next ( const char *text, int offset )
{

	if ( !text [offset] ) return offset;
	unsigned int cp;
	return offset + GciUtf8Decode ( text + offset, &cp );

}

local int textedit_prev ( const char *text, int offset )
{

	if ( offset <= 0 ) return 0;
	return (int) GciUtf8CharStart ( text, offset - 1 );

}

local bool textedit_isspace ( char c )
{

	return c == ' ' || c == '\n' || c == '\t';

}

local int textedit_wordleft ( const char *text, int offset )
{

	while ( offset > 0 && textedit_isspace ( text [offset - 1] ) ) --offset;
	while ( offset > 0 && !textedit_isspace ( text [offset - 1] ) ) --offset;
	return offset;

}

local int textedit_wordright ( const char *text, int offset )
{

	while ( text [offset] && !textedit_isspace ( text [offset] ) ) ++offset;
	while ( text [offset] && textedit_isspace ( text [offset] ) ) ++offset;
	return offset;

}

local int textedit_linestart ( const char *text, int offset )
{

	while ( offset > 0 && text [offset - 1] != '\n' ) --offset;
	return offset;

}

local int textedit_lineend ( const char *text, int offset )
{

	while ( text [offset] && text [offset] != '\n' ) ++offset;
	return offset;

}

// Replaces the selection (or nothing) with newtext and leaves the caret after it
local void textedit_replace ( Button *button, int from, int to, const char *newtext )
{

	std::string caption ( button->caption );
	if ( from > to ) { int t = from; from = to; to = t; }
	if ( to > (int) caption.size () ) to = (int) caption.size ();
	if ( from > to ) from = to;

	caption.replace ( from, to - from, newtext );
	button->SetCaption ( (char *) caption.c_str () );

	textedit_caret = textedit_anchor = from + (int) strlen ( newtext );

}

local int textedit_textwidth ( const char *text, int numbytes )
{

	if ( numbytes <= 0 ) return 0;
	std::string part ( text, numbytes );
	return GciTextWidth ( (char *) part.c_str () );

}

// The lines of a wrapped caption as ( start offset, length ) pairs, the way
// text_draw lays them out. Returns the number of lines.
struct TextEditLine { int start; int length; };

local int textedit_layout ( Button *button, LList <char *> *wrappedtext, TextEditLine *lines, int maxlines )
{

	int captionlen = (int) strlen ( button->caption );
	int numlines = 0;

	if ( !wrappedtext || !wrappedtext->ValidIndex (0) ) return 0;
	char *base = wrappedtext->GetData (0);

	for ( int i = 0; i < wrappedtext->Size () && numlines < maxlines; ++i ) {

		int start = (int) ( wrappedtext->GetData (i) - base );
		if ( start > captionlen ) break;				// wordwraptext adds an entry after its own final newline
		int length = (int) strlen ( wrappedtext->GetData (i) );
		if ( start + length > captionlen ) length = captionlen - start;

		lines [numlines].start = start;
		lines [numlines].length = length;
		++numlines;

	}

	return numlines;

}

#define TEXTEDIT_MAXLINES 256

local int textedit_lineof ( TextEditLine *lines, int numlines, int offset )
{

	int line = 0;
	for ( int i = 0; i < numlines; ++i )
		if ( lines [i].start <= offset )
			line = i;
	return line;

}

// Selection highlight and caret for the field being edited. Called by
// text_draw between the background and the text.
local void textedit_draw ( Button *button, LList <char *> *wrappedtext, bool showcaret )
{

	TextEditLine lines [TEXTEDIT_MAXLINES];
	int numlines = textedit_layout ( button, wrappedtext, lines, TEXTEDIT_MAXLINES );
	UplinkStrncpy ( textedit_drawnname, button->name, sizeof ( textedit_drawnname ) );
	if ( numlines == 0 ) return;

	int selstart = textedit_caret < textedit_anchor ? textedit_caret : textedit_anchor;
	int selend   = textedit_caret < textedit_anchor ? textedit_anchor : textedit_caret;

	if ( selstart < selend ) {

		SetColour ( "ButtonHighlightedB" );

		for ( int i = 0; i < numlines; ++i ) {

			int from = selstart > lines [i].start ? selstart : lines [i].start;
			int to = selend < lines [i].start + lines [i].length ? selend : lines [i].start + lines [i].length;
			if ( from >= to ) continue;

			const char *linetext = button->caption + lines [i].start;
			int x1 = button->x + 10 + textedit_textwidth ( linetext, from - lines [i].start );
			int x2 = button->x + 10 + textedit_textwidth ( linetext, to - lines [i].start ) + 1;
			int y1 = button->y + i * 15;
			int y2 = y1 + 14;

			glBegin ( GL_QUADS );
				glVertex2i ( x1, y1 );
				glVertex2i ( x2, y1 );
				glVertex2i ( x2, y2 );
				glVertex2i ( x1, y2 );
			glEnd ();

		}

	}

	SetColour ( "DefaultText" );

	if ( showcaret ) {

		int line = textedit_lineof ( lines, numlines, textedit_caret );
		int offset = textedit_caret - lines [line].start;
		if ( offset > lines [line].length ) offset = lines [line].length;

		int xpos = button->x + 10 + textedit_textwidth ( button->caption + lines [line].start, offset );
		int ypos = button->y + 10 + line * 15;

		GciDrawText ( xpos, ypos, "_" );

	}

}

// Caret position for a point inside the button
local int textedit_offsetat ( Button *button, int x, int y )
{

	LList <char *> *wrappedtext = wordwraptext ( button->caption, button->width - 12 );      // ReImagined: text starts 10px in, keep it inside the box
	if ( !wrappedtext ) return 0;

	TextEditLine lines [TEXTEDIT_MAXLINES];
	int numlines = textedit_layout ( button, wrappedtext, lines, TEXTEDIT_MAXLINES );

	int result = (int) strlen ( button->caption );

	if ( numlines > 0 ) {

		int line = ( y - button->y ) / 15;
		if ( line < 0 ) line = 0;
		if ( line > numlines - 1 ) line = numlines - 1;

		const char *linetext = button->caption + lines [line].start;
		int target = x - ( button->x + 10 );
		int offset = 0;
		int widthbefore = 0;

		while ( offset < lines [line].length ) {

			int next = textedit_next ( linetext, offset );
			if ( next > lines [line].length ) break;
			int widthafter = textedit_textwidth ( linetext, next );
			if ( target < ( widthbefore + widthafter ) / 2 ) break;
			widthbefore = widthafter;
			offset = next;

		}

		result = lines [line].start + offset;

	}

	if ( wrappedtext->ValidIndex (0) && wrappedtext->GetData (0) )
		delete [] wrappedtext->GetData (0);
	delete wrappedtext;

	return result;

}

local void textedit_copy ( Button *button )
{

	int selstart = textedit_caret < textedit_anchor ? textedit_caret : textedit_anchor;
	int selend   = textedit_caret < textedit_anchor ? textedit_anchor : textedit_caret;
	if ( selstart >= selend ) return;

	std::string selection ( button->caption + selstart, selend - selstart );
	std::string utf8;
	GciSetClipboardText ( GciNormaliseText ( selection.c_str (), utf8 ) );

}

local void textedit_paste ( Button *button )
{

	char *clipboard = GciGetClipboardText ();
	if ( !clipboard ) return;

	// One-line fields get the text on one line; bigger boxes keep the line breaks
	bool multiline = ( button->height >= 30 );

	std::string text;
	for ( const char *c = clipboard; *c && text.size () < TEXTEDIT_MAXPASTE; ++c ) {

		if ( *c == '\r' ) continue;
		else if ( *c == '\n' ) text += ( multiline ? '\n' : ' ' );
		else if ( *c == '\t' ) text += ' ';
		else if ( (unsigned char) *c < 32 ) continue;
		else text += *c;

	}

	delete [] clipboard;

	// Never keep half of a multi-byte character from a cut-off paste
	text.resize ( textedit_clamp ( text.c_str (), (int) text.size () ) );
	if ( !multiline )
		while ( !text.empty () && text [text.size () - 1] == ' ' ) text.resize ( text.size () - 1 );

	if ( !text.empty () )
		textedit_replace ( button, textedit_caret, textedit_anchor, text.c_str () );

}

void textbutton_keypress ( Button *button, char key )
{

	UplinkAssert (button);

	textedit_sync ( button );

	bool selection = ( textedit_caret != textedit_anchor );
	bool ctrl = ( GciGetKeyModifiers () & GCI_MOD_CTRL ) != 0;

	if ( key == 8 ) {

		// Backspace key: the selection, the word (with Ctrl) or the character before the caret

		if ( selection )
			textedit_replace ( button, textedit_caret, textedit_anchor, "" );
		else if ( ctrl )
			textedit_replace ( button, textedit_wordleft ( button->caption, textedit_caret ), textedit_caret, "" );
		else
			textedit_replace ( button, textedit_prev ( button->caption, textedit_caret ), textedit_caret, "" );

	}
	else if ( key == 127 ) {

		// Delete key: the selection, the word (with Ctrl) or the character after the caret

		if ( selection )
			textedit_replace ( button, textedit_caret, textedit_anchor, "" );
		else if ( ctrl )
			textedit_replace ( button, textedit_caret, textedit_wordright ( button->caption, textedit_caret ), "" );
		else
			textedit_replace ( button, textedit_caret, textedit_next ( button->caption, textedit_caret ), "" );

	}
	else if ( key == 27 ) {

		// Escape key
		button->SetCaption ( "" );
		textedit_caret = textedit_anchor = 0;

	}
	else if ( key == 13 ) {

		// Enter key
		textedit_replace ( button, textedit_caret, textedit_anchor, "\n" );

	}
	else {

		// Bytes of one multi-byte character arrive one call at a time, in order
		char text [2] = { key, 0 };
		textedit_replace ( button, textedit_caret, textedit_anchor, text );

	}

	EclDirtyButton ( button->name );

}

bool textbutton_specialkey ( Button *button, int key )
{

	UplinkAssert (button);

	textedit_sync ( button );

	int modifiers = GciGetKeyModifiers ();
	bool shift = ( modifiers & GCI_MOD_SHIFT ) != 0;
	bool ctrl  = ( modifiers & GCI_MOD_CTRL ) != 0;
	const char *text = button->caption;

	bool moved = false;
	int newcaret = textedit_caret;

	switch ( key ) {

		case GCI_KEY_LEFT:
			if ( ctrl )											newcaret = textedit_wordleft ( text, textedit_caret );
			else if ( !shift && textedit_caret != textedit_anchor )	newcaret = textedit_caret < textedit_anchor ? textedit_caret : textedit_anchor;
			else												newcaret = textedit_prev ( text, textedit_caret );
			moved = true;
			break;

		case GCI_KEY_RIGHT:
			if ( ctrl )											newcaret = textedit_wordright ( text, textedit_caret );
			else if ( !shift && textedit_caret != textedit_anchor )	newcaret = textedit_caret > textedit_anchor ? textedit_caret : textedit_anchor;
			else												newcaret = textedit_next ( text, textedit_caret );
			moved = true;
			break;

		case GCI_KEY_HOME:
			newcaret = ctrl ? 0 : textedit_linestart ( text, textedit_caret );
			moved = true;
			break;

		case GCI_KEY_END:
			newcaret = ctrl ? (int) strlen ( text ) : textedit_lineend ( text, textedit_caret );
			moved = true;
			break;

		case GCI_KEY_SELECTALL:
			textedit_anchor = 0;
			textedit_caret = (int) strlen ( text );
			break;

		case GCI_KEY_COPY:
			textedit_copy ( button );
			break;

		case GCI_KEY_CUT:
			if ( textedit_caret != textedit_anchor ) {
				textedit_copy ( button );
				textedit_replace ( button, textedit_caret, textedit_anchor, "" );
			}
			break;

		case GCI_KEY_PASTE:
			textedit_paste ( button );
			break;

		default:
			return false;

	}

	if ( moved && textedit_caretvisible ( button ) ) {
		textedit_caret = newcaret;
		if ( !shift ) textedit_anchor = newcaret;
	}

	curserflash = time(NULL) + 1;				// Show the caret straight away
	EclDirtyButton ( button->name );
	return true;

}

void textbutton_mousedown ( Button *button, int x, int y )
{

	UplinkAssert (button);

	textedit_sync ( button );

	if ( !textedit_caretvisible ( button ) ) return;

	textedit_caret = textedit_offsetat ( button, x, y );
	if ( !( GciGetKeyModifiers () & GCI_MOD_SHIFT ) )
		textedit_anchor = textedit_caret;
	textedit_dragging = true;

	curserflash = time(NULL) + 1;
	EclDirtyButton ( button->name );

}

void textbutton_mousedrag ( int x, int y )
{

	if ( !textedit_dragging ) return;

	Button *button = EclGetButton ( textedit_name );
	if ( !button || !EclIsButtonEditable ( textedit_name ) ) {
		textedit_dragging = false;
		return;
	}

	textedit_caret = textedit_clamp ( button->caption, textedit_offsetat ( button, x, y ) );
	textedit_anchor = textedit_clamp ( button->caption, textedit_anchor );
	EclDirtyButton ( button->name );

}

void textbutton_mouseup ()
{

	textedit_dragging = false;

}

// ============================================================================

void text_draw ( Button *button, bool highlighted, bool clicked ) 
{

	UplinkAssert (button);

	int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	glScissor ( button->x, screenheight - (button->y + button->height), button->width, button->height );	
	glEnable ( GL_SCISSOR_TEST );

	SetColour ( "DefaultText" );    

	// Print the text

	LList <char *> *wrappedtext = NULL;
	
	if ( !highlighted || !EclIsButtonEditable (button->name) ) {
		
		wrappedtext = wordwraptext ( button->caption, button->width - 12 );      // ReImagined: text starts 10px in, keep it inside the box
		
	}
	else {

		// Highlighted - put a symbol at the caret every other second
		// ReImagined (A2): the caret can be anywhere in the text, and part of it can be selected

		textedit_sync ( button );

		wrappedtext = wordwraptext ( button->caption, button->width - 12 );      // ReImagined: text starts 10px in, keep it inside the box

		bool showcaret = false;

		if ( time(NULL) >= (curserflash - 1) ) {

			showcaret = true;

			if ( time(NULL) >= curserflash ) 
				curserflash = time(NULL) + 2;

		}

		textedit_draw ( button, wrappedtext, showcaret );

		// Must dirty this button so the curser is redrawn

		EclDirtyButton ( button->name );

	}

	if ( wrappedtext ) {

		for ( int i = 0; i < wrappedtext->Size (); ++i ) {

			int xpos = button->x + 10;
			int	ypos = button->y + 10 + i * 15;

			GciDrawText ( xpos, ypos, wrappedtext->GetData (i) );		

		}

		if ( wrappedtext->ValidIndex (0) && wrappedtext->GetData (0) )
			delete [] wrappedtext->GetData (0);				// Only delete first entry - since there is only one string really
		delete wrappedtext;

	}

	glDisable ( GL_SCISSOR_TEST );

}

void textbutton_draw  ( Button *button, bool highlighted, bool clicked )
{

	UplinkAssert (button);

	int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	glScissor ( button->x, screenheight - (button->y + button->height), button->width, button->height );	
	glEnable ( GL_SCISSOR_TEST );

	// Black out the background
	clear_draw ( button->x, button->y, button->width, button->height );

	// Draw the text
	text_draw ( button, highlighted, clicked );

	// Draw a box around the text if highlighted
	if ( highlighted || clicked ) {

		SetColour ( "TextBorder" );
		border_draw ( button );	

	}

	glDisable ( GL_SCISSOR_TEST );

}

void textbox_draw ( Button *button, bool highlighted, bool clicked )
{

	// A text button with a background

	UplinkAssert (  button );

	bool glassButton = RiThemeGlassButtons ();          // ReImagined (GW-3)
	if ( glassButton ) RiDrawGlassButtonGlow ( button->x, button->y, button->width, button->height, highlighted, clicked );

	int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	glScissor ( button->x, screenheight - (button->y + button->height), button->width, button->height );	
	glEnable ( GL_SCISSOR_TEST );

	// Draw the background

	if ( glassButton ) RiDrawGlassButton ( button->x, button->y, button->width, button->height, highlighted, clicked );   // ReImagined (GW-3)
	else {
	glBegin ( GL_QUADS );

		if		( clicked )		SetColour ( "ButtonClickedA" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedA" );
		else					SetColour ( "ButtonNormalA" );
		glVertex2i ( button->x, button->y + button->height );

		if      ( clicked )		SetColour ( "ButtonClickedB" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedB" );
		else					SetColour ( "ButtonNormalB" );
		glVertex2i ( button->x, button->y );

		if		( clicked )		SetColour ( "ButtonClickedA" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedA" );
		else					SetColour ( "ButtonNormalA" );
		glVertex2i ( button->x + button->width, button->y );

		if		( clicked )		SetColour ( "ButtonClickedB" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedB" );
		else					SetColour ( "ButtonNormalB" );
		glVertex2i ( button->x + button->width, button->y + button->height );

	glEnd ();
	}                                                   // ReImagined (GW-3)

	// Draw the text
			
	text_draw ( button, highlighted, clicked );

	// Draw a box around the text if highlighted
	if ( highlighted || clicked ) 
		border_draw ( button );

	glDisable ( GL_SCISSOR_TEST );

}

void buttonborder_draw ( Button *button, bool highlighted, bool clicked )
{

	if ( RiThemeGlassButtons () ) {                         // ReImagined (GW-6): glass panel
		RiDrawGlassPanel ( button->x, button->y, button->width, button->height, false );
		return;
	}

	glBegin ( GL_QUADS );

		glColor4f ( 0.2f, 0.2f, 0.4f, ALPHA );			glVertex2i ( button->x, button->y );
		glColor4f ( 0.3f, 0.3f, 0.5f, ALPHA );			glVertex2i ( button->x + button->width, button->y );
		glColor4f ( 0.2f, 0.2f, 0.4f, ALPHA );			glVertex2i ( button->x + button->width, button->y + button->height );
		glColor4f ( 0.3f, 0.3f, 0.5f, ALPHA );			glVertex2i ( button->x, button->y + button->height );

	glEnd ();

}
/*
void superhighlight_draw ( Button *button, bool highlighted, bool clicked )
{

	UplinkAssert (  button );

	if ( time(NULL) >= (superhighlight_flash-1) ) {

		glBegin ( GL_QUADS );

			// Top
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x, button->y - 5 );
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x + button->width, button->y - 5 );
			glColor4f ( 1.0f, 1.0f, 0.5f, ALPHA );		glVertex2i ( button->x + button->width, button->y );
			glColor4f ( 1.0f, 1.0f, 0.5f, ALPHA );		glVertex2i ( button->x, button->y );

			// Right
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x + button->width + 5, button->y );
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x + button->width + 5, button->y + button->height );
			glColor4f ( 1.0f, 1.0f, 0.5f, ALPHA );		glVertex2i ( button->x + button->width, button->y + button->height );
			glColor4f ( 1.0f, 1.0f, 0.5f, ALPHA );		glVertex2i ( button->x + button->width, button->y );
	
			// Bottom
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x, button->y + button->height + 5 );
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x + button->width, button->y + button->height + 5 );
			glColor4f ( 1.0f, 1.0f, 0.5f, ALPHA );		glVertex2i ( button->x + button->width, button->y + button->height );
			glColor4f ( 1.0f, 1.0f, 0.5f, ALPHA );		glVertex2i ( button->x, button->y + button->height );

			// Left
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x - 5, button->y );
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x - 5, button->y + button->height );
			glColor4f ( 1.0f, 1.0f, 0.5f, ALPHA );		glVertex2i ( button->x, button->y + button->height );
			glColor4f ( 1.0f, 1.0f, 0.5f, ALPHA );		glVertex2i ( button->x, button->y );
	
			// Top left			
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x - 5, button->y - 5 );
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x - 5, button->y );
			glColor4f ( 1.0f, 1.0f, 0.5f, ALPHA );		glVertex2i ( button->x, button->y );
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x, button->y - 5 );

			// Top right			
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x + button->width + 5, button->y - 5 );			
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x + button->width + 5, button->y );
			glColor4f ( 1.0f, 1.0f, 0.5f, ALPHA );		glVertex2i ( button->x + button->width, button->y );
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x + button->width, button->y - 5 );

			// Bottom right					
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x + button->width + 5, button->y + button->height + 5 );
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x + button->width, button->y + button->height + 5 );
			glColor4f ( 1.0f, 1.0f, 0.5f, ALPHA );		glVertex2i ( button->x + button->width, button->y + button->height );
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x + button->width + 5, button->y + button->height );

			// Bottom left								
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x - 5, button->y + button->height + 5 );			
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x, button->y + button->height + 5 );
			glColor4f ( 1.0f, 1.0f, 0.5f, ALPHA );		glVertex2i ( button->x, button->y + button->height );
			glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		glVertex2i ( button->x - 5, button->y + button->height );

		glEnd ();

		if ( time (NULL) >= superhighlight_flash )
			superhighlight_flash = time(NULL) + 2;

	}

}
*/
void superhighlight_draw ( Button *button, bool highlighted, bool clicked )
{

	UplinkAssert (  button );

	// ReImagined (GW-10): Glasswire draws a bright pulsing ring; the dark-to-yellow ramp vanished on the dark theme
	{
		float t = (float) ( (int) EclGetAccurateTime () % 1200 ) / 600.0f;
		if ( RiGlassSuperHighlight ( button->x, button->y, button->width, button->height, t <= 1.0f ? t : 2.0f - t ) ) return;
	}

	glBegin ( GL_QUADS );

		int border = 3;

        float timediff = (float) (superhighlight_flash - EclGetAccurateTime ()) / 1000.0f;
        float fraction;
        if ( timediff <= 1.0f ) 
            fraction = timediff;
        else if ( timediff <= 2.0f )
            fraction = 2.0f - timediff;
        else
            fraction = 0.0f;

		// Top
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + border, button->y );
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + button->width - border, button->y );
		glColor4f ( fraction, fraction, fraction/2.0f, ALPHA );		glVertex2i ( button->x + button->width - border, button->y + border );
		glColor4f ( fraction, fraction, fraction/2.0f, ALPHA );		glVertex2i ( button->x + border, button->y + border );

		// Right
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + button->width, button->y + border );
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + button->width, button->y + button->height - border );
		glColor4f ( fraction, fraction, fraction/2.0f, ALPHA );		glVertex2i ( button->x + button->width - border, button->y + button->height - border );
		glColor4f ( fraction, fraction, fraction/2.0f, ALPHA );		glVertex2i ( button->x + button->width - border, button->y + border );			

		// Bottom
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + border, button->y + button->height );
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + button->width - border, button->y + button->height );
		glColor4f ( fraction, fraction, fraction/2.0f, ALPHA );		glVertex2i ( button->x + button->width - border, button->y + button->height - border );
		glColor4f ( fraction, fraction, fraction/2.0f, ALPHA );		glVertex2i ( button->x + border, button->y + button->height - border );

		// Left
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x, button->y + border );
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x, button->y + button->height - border );
		glColor4f ( fraction, fraction, fraction/2.0f, ALPHA );		glVertex2i ( button->x + border, button->y + button->height - border );
		glColor4f ( fraction, fraction, fraction/2.0f, ALPHA );		glVertex2i ( button->x + border, button->y + border );

		// Top left			
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + border/2, button->y + border/2 );
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + border, button->y );
		glColor4f ( fraction, fraction, fraction/2.0f, ALPHA );		glVertex2i ( button->x + border, button->y + border );
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x, button->y + border );

		// Top right			
		glColor4f ( fraction, fraction, fraction/2.0f, ALPHA );		glVertex2i ( button->x + button->width - border, button->y + border );			
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + button->width - border, button->y );
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + button->width - border/2, button->y + border/2 );
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + button->width, button->y + border );

		// Bottom right					
		glColor4f ( fraction, fraction, fraction/2.0f, ALPHA );		glVertex2i ( button->x + button->width - border, button->y + button->height - border );
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + button->width, button->y + button->height - border );
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + button->width - border/2, button->y + button->height - border/2 );
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + button->width - border, button->y + button->height );

		// Bottom left								
		glColor4f ( fraction, fraction, fraction/2.0f, ALPHA );		glVertex2i ( button->x + border, button->y + button->height - border );			
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + border, button->y + button->height );
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x + border/2, button->y + button->height - border/2 );
		glColor4f ( 0.0f, 0.0f, 0.0f, ALPHA );		                    glVertex2i ( button->x, button->y + button->height - border );

	glEnd ();

	if ( EclGetAccurateTime () >= superhighlight_flash )
		superhighlight_flash = (int) ( EclGetAccurateTime () + 2000 );

}


void button_highlight ( Button *button )
{
	UplinkAssert ( button );
	
	EclHighlightButton ( button->name );
	tooltip_update ( button->tooltip );
	
	if ( strcmp ( button->name, currentbuttonname ) != 0 ) {

//		char filename [256];
//		UplinkSnprintf ( filename, sizeof ( filename ), "%ssounds/mouseover.wav", app->path );
//		SgPlaySound ( RsArchiveFileOpen ( filename ) );

		UplinkStrncpy ( currentbuttonname, button->name, sizeof ( currentbuttonname ) );

	}

	//GciPostRedisplay ();

}

void button_click ( Button *button )
{

	UplinkAssert ( button );

	EclClickButton ( button->name );

	SgPlaySound ( RsArchiveFileOpen ( "sounds/mouseclick.wav" ), "sounds/mouseclick.wav" );
	
	//GciPostRedisplay ();

}

void button_assignbitmap ( char *name, char *standard_f )
{

	Button *button = EclGetButton ( name );
	UplinkAssert ( button );

    char *fullfilename = app->GetOptions()->ThemeFilename( standard_f );
	Image *image = new Image ();
	RiLoadThemeTIF ( image, fullfilename );            // ReImagined (GW-9): hi-res theme art
	image->SetAlpha ( ALPHA );	
    delete [] fullfilename;
    
	button->SetStandardImage ( image );
	button->RegisterDrawFunction ( imagebutton_draw );

	EclDirtyButton ( name );

}

void button_assignbitmap  ( char *name,	Image *standard_i_ref )
{

	Button *button = EclGetButton ( name );
	UplinkAssert ( button );

	Image *image = NULL;
	if ( standard_i_ref )
		image = new Image ( *standard_i_ref );
    
	button->SetStandardImage ( image );
	button->RegisterDrawFunction ( imagebutton_draw );

	EclDirtyButton ( name );

}

void button_assignbitmaps ( char *name, char *standard_f, char *highlighted_f, char *clicked_f )
{

	Button *button = EclGetButton ( name );
	UplinkAssert ( button );

    char *fullfilename = app->GetOptions()->ThemeFilename( standard_f );
	Image *standard_i = new Image ();
	RiLoadThemeTIF ( standard_i, fullfilename );            // ReImagined (GW-9): hi-res theme art
	standard_i->SetAlpha ( ALPHA );	
    delete [] fullfilename;

    fullfilename = app->GetOptions()->ThemeFilename( highlighted_f );
	Image *highlighted_i = new Image ();
	RiLoadThemeTIF ( highlighted_i, fullfilename );            // ReImagined (GW-9): hi-res theme art
	highlighted_i->SetAlpha ( ALPHA );
    delete [] fullfilename;
    
    fullfilename = app->GetOptions()->ThemeFilename( clicked_f );
	Image *clicked_i = new Image ();
	RiLoadThemeTIF ( clicked_i, fullfilename );            // ReImagined (GW-9): hi-res theme art
	clicked_i->SetAlpha ( ALPHA );
    delete [] fullfilename;

	button->SetImages ( standard_i, highlighted_i, clicked_i );
	button->RegisterDrawFunction ( imagebutton_draw );
	
	EclDirtyButton ( name );

}

void button_assignbitmaps ( char *name, Image *standard_i_ref, Image *highlighted_i_ref, Image *clicked_i_ref )
{

	Button *button = EclGetButton ( name );
	UplinkAssert ( button );

	Image *standard_i = NULL;
	if ( standard_i_ref )
		standard_i = new Image ( *standard_i_ref );

	Image *highlighted_i = NULL;
	if ( highlighted_i_ref )
		highlighted_i = new Image ( *highlighted_i_ref );
    
	Image *clicked_i = NULL;
	if ( clicked_i_ref )
		clicked_i = new Image ( *clicked_i_ref );

	button->SetImages ( standard_i, highlighted_i, clicked_i );
	button->RegisterDrawFunction ( imagebutton_draw );
	
	EclDirtyButton ( name );

}

void button_assignbitmaps_blend ( char *name, char *standard_f, char *highlighted_f, char *clicked_f )
{

	Button *button = EclGetButton ( name );
	UplinkAssert ( button );

	float br = 0.0f, bg = 0.0f, bb = 0.0f;
	ColourOption *col;
	if ( app && 
	     app->GetOptions () && 
	     ( col = app->GetOptions ()->GetColour( "Background" ) ) ) {

		br = col->r;
		bg = col->g;
		bb = col->b;
	}

    char *fullfilename = app->GetOptions()->ThemeFilename( standard_f );
	Image *standard_i = new Image ();
	RiLoadThemeTIF ( standard_i, fullfilename );            // ReImagined (GW-9): hi-res theme art
	standard_i->SetAlpha ( 1.0f );
	standard_i->SetAlphaBorder ( 0.0f, br, bg, bb );
    delete [] fullfilename;

    fullfilename = app->GetOptions()->ThemeFilename( highlighted_f );
	Image *highlighted_i = new Image ();
	RiLoadThemeTIF ( highlighted_i, fullfilename );            // ReImagined (GW-9): hi-res theme art
	highlighted_i->SetAlpha ( 1.0f );
	highlighted_i->SetAlphaBorder ( 0.0f, br, bg, bb );
    delete [] fullfilename;
    
    fullfilename = app->GetOptions()->ThemeFilename( clicked_f );
	Image *clicked_i = new Image ();
	RiLoadThemeTIF ( clicked_i, fullfilename );            // ReImagined (GW-9): hi-res theme art
	clicked_i->SetAlpha ( 1.0f );
	clicked_i->SetAlphaBorder ( 0.0f, br, bg, bb );
    delete [] fullfilename;

	button->SetImages ( standard_i, highlighted_i, clicked_i );
	button->RegisterDrawFunction ( imagebutton_draw_blend );
	
	EclDirtyButton ( name );

}

void button_assignbitmap_blend ( char *name, char *standard_f )
{

	Button *button = EclGetButton ( name );
	UplinkAssert ( button );

	float br = 0.0f, bg = 0.0f, bb = 0.0f;
	ColourOption *col;
	if ( app && 
	     app->GetOptions () && 
	     ( col = app->GetOptions ()->GetColour( "Background" ) ) ) {

		br = col->r;
		bg = col->g;
		bb = col->b;
	}

    char *fullfilename = app->GetOptions()->ThemeFilename( standard_f );
	Image *image = new Image ();
	RiLoadThemeTIF ( image, fullfilename );            // ReImagined (GW-9): hi-res theme art
	image->SetAlpha ( 1.0f );
	image->SetAlphaBorder ( 0.0f, br, bg, bb );
    delete [] fullfilename;
    
	button->SetStandardImage ( image );
	button->RegisterDrawFunction ( imagebutton_draw_blend );

	EclDirtyButton ( name );

}

Image *get_assignbitmap ( char *filename )
{

    char *fullfilename = app->GetOptions()->ThemeFilename( filename );
	Image *standard_i = new Image ();
	RiLoadThemeTIF ( standard_i, fullfilename );            // ReImagined (GW-9): hi-res theme art
	standard_i->SetAlpha ( ALPHA );	
    delete [] fullfilename;

	return standard_i;

}

local void tooltip_callback ()
{

	// Tooltip has finished updating
	tooltipanimindex = -1;

}

void tooltip_update ( char *newtooltip )
{

	Button *tooltip = EclGetButton ( "tooltip" );

	if ( !tooltip ) {

		// The tooltip button has been removed / never created
		// So create it now
		int screenwidth = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
		int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
		EclRegisterButton ( 0, screenheight - 15, 500, 15, "", "tooltip" );
		EclRegisterButtonCallbacks ( "tooltip", textbutton_draw, NULL, NULL, NULL );
		EclButtonSendToBack ( "tooltip" );
		tooltip = EclGetButton ( "tooltip" );
		
	}

	if ( strcmp ( tooltip->tooltip, newtooltip ) != 0 ) {

		// Moved mouse over a different button
		tooltip->SetTooltip ( newtooltip );		// Store target here
		
		// Remove any currently running animation
		if ( tooltipanimindex != -1 ) {
			EclRemoveAnimation ( tooltipanimindex );
			tooltipanimindex = -1;
		}

		if ( strcmp ( newtooltip, " " ) == 0 ) {
			// No button under mouse
			tooltip->SetCaption ( " " );
			currentbuttonname[0] = '\0';
		}		
		else {
			// ReImagined: tooltips appear at once (the original typed them out at 50 ms a letter, restarting on every hover)
			tooltip->SetCaption ( newtooltip );
		}

	}

}

Button *getcurrentbutton ()
{

	if ( currentbuttonname[0] != '\0' ) 
		return EclGetButton ( currentbuttonname );

	else
		return NULL;

}

void create_stextbox ( int x, int y, int width, int height, char *caption, char *name )
{

	char name_box  [128];
	//char name_up   [128];
	//char name_down [128];
	//char name_bar  [128];

	UplinkSnprintf ( name_box, sizeof ( name_box ),  "%s box",    name );
	EclRegisterButton ( x, y, width - 16, height, caption, "", name_box );
	EclRegisterButtonCallbacks ( name_box, draw_stextbox, NULL, NULL, NULL );

    int numItems = 0;
    if ( strlen(caption) < 5 ) {
        numItems = 15;
    }
    else {
        LList <char *> *wrappedText = wordwraptext( caption, width );
		if ( wrappedText ) {
			numItems = wrappedText->Size() + 2;
			if ( wrappedText->ValidIndex (0) && wrappedText->GetData (0) )
				delete [] wrappedText->GetData(0);
			delete wrappedText;
		}
		if ( numItems < 4 ) numItems = 15;
    }

	int scrollLeft = x + width - 15;
	int windowSize = height / 15;
	ScrollBox::CreateScrollBox( name, scrollLeft, y, 15, height, numItems, windowSize, 0, stextbox_scroll );

}

void remove_stextbox ( char *name )
{

	char name_box  [128];
	UplinkSnprintf ( name_box, sizeof ( name_box ),  "%s box",    name );
	EclRemoveButton ( name_box );

	ScrollBox::RemoveScrollBox( name );

}

void draw_stextbox ( Button *button, bool highlighted, bool clicked )
{

	UplinkAssert (button);

	int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	glScissor ( button->x, screenheight - (button->y + button->height), button->width, button->height );	
	glEnable ( GL_SCISSOR_TEST );

	// Get the offset

	char name_base [128];
	sscanf ( button->name, "%s", name_base );
    ScrollBox *scrollBox = ScrollBox::GetScrollBox( name_base );
    if ( !scrollBox ) return;
	int offset = scrollBox->currentIndex;


	// Draw the button

	bool glassBox = RiThemeGlassButtons ();                 // ReImagined (GW-6): glass text box
	if ( glassBox ) RiDrawGlassButton ( button->x, button->y, button->width, button->height, highlighted, clicked );
	else {

	glBegin ( GL_QUADS );

		if		( clicked )		SetColour ( "ButtonClickedA" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedA" );
		else					SetColour ( "ButtonNormalA" );
		glVertex2i ( button->x, button->y + button->height );

		if      ( clicked )		SetColour ( "ButtonClickedB" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedB" );
		else					SetColour ( "ButtonNormalB" );
		glVertex2i ( button->x, button->y );

		if		( clicked )		SetColour ( "ButtonClickedA" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedA" );
		else					SetColour ( "ButtonNormalA" );
		glVertex2i ( button->x + button->width, button->y );

		if		( clicked )		SetColour ( "ButtonClickedB" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedB" );
		else					SetColour ( "ButtonNormalB" );
		glVertex2i ( button->x + button->width, button->y + button->height );

	glEnd ();

	}                                                       // ReImagined (GW-6)

	// Draw a border if highlighted

	if ( ( highlighted || clicked ) && !glassBox )          // ReImagined (GW-6): glass draws its own edge
		border_draw ( button );

	// Draw the text

	int maxnumlines = (button->height - 10 ) / 15;

	SetColour ( "DefaultText" );    

	LList <char *> *wrappedtext = wordwraptext ( button->caption, button->width - 12 );      // ReImagined: text starts 10px in, keep it inside the box

	if ( wrappedtext ) {

		for ( int i = offset; i < wrappedtext->Size (); ++i ) {

			if ( i > maxnumlines + offset )
				break;

			int xpos = button->x + 10;
			int	ypos = button->y + 10 + (i-offset) * 15;

			GciDrawText ( xpos, ypos, wrappedtext->GetData (i), HELVETICA_10 );

		}

		//DeleteLListData ( wrappedtext );							// Only delete first entry - since there is only one string really
		if ( wrappedtext->ValidIndex (0) && wrappedtext->GetData (0) )
			delete [] wrappedtext->GetData (0);
		delete wrappedtext;

	}

	glDisable ( GL_SCISSOR_TEST );

}

void draw_scrollbox  ( Button *button, bool highlighted, bool clicked )
{

	if ( RiThemeGlassButtons () ) {                         // ReImagined (GW-6): glass scroll box
		RiDrawGlassButton ( button->x, button->y, button->width, button->height, highlighted, clicked );
		return;
	}

	glBegin ( GL_QUADS );

		if		( clicked )		SetColour ( "ButtonClickedA" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedA" );
		else					SetColour ( "ButtonNormalA" );
		glVertex2i ( button->x, button->y + button->height );

		if      ( clicked )		SetColour ( "ButtonClickedB" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedB" );
		else					SetColour ( "ButtonNormalB" );
		glVertex2i ( button->x, button->y );

		if		( clicked )		SetColour ( "ButtonClickedA" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedA" );
		else					SetColour ( "ButtonNormalA" );
		glVertex2i ( button->x + button->width, button->y );

		if		( clicked )		SetColour ( "ButtonClickedB" );
		else if ( highlighted ) SetColour ( "ButtonHighlightedB" );
		else					SetColour ( "ButtonNormalB" );
		glVertex2i ( button->x + button->width, button->y + button->height );

	glEnd ();

}

void stextbox_scroll ( char *name, int newValue )
{

    char name_box [256];
	UplinkSnprintf ( name_box, sizeof ( name_box ),  "%s box", name );
    EclDirtyButton ( name_box );
  
}

void draw_msgboxbackground ( Button *button, bool highlighted, bool clicked )
{
/*
	glBlendFunc ( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
	glEnable ( GL_BLEND );
	
	glColor4f ( 0.0f, 0.0f, 0.0f, 0.5f );

	glBegin ( GL_QUADS );
		glVertex2i ( button->x, button->y );
		glVertex2i ( button->x + button->width, button->y );
		glVertex2i ( button->x + button->width, button->y + button->height );
		glVertex2i ( button->x, button->y + button->height );
	glEnd ();
	
	glDisable ( GL_BLEND );
*/

}

void draw_msgboxbox ( Button *button, bool highlighted, bool clicked )
{

	if ( RiThemeGlassButtons () ) {                         // ReImagined (GW-6): glass message box
		RiDrawGlassPanel ( button->x, button->y, button->width, button->height, true );
		return;
	}

	glBegin ( GL_QUADS );
		SetColour ( "PanelBackgroundA" );		glVertex2i ( button->x, button->y + button->height );
		SetColour ( "PanelBackgroundB" );		glVertex2i ( button->x, button->y );
		SetColour ( "PanelBackgroundA" );		glVertex2i ( button->x + button->width, button->y );
		SetColour ( "PanelBackgroundB" );		glVertex2i ( button->x + button->width, button->y + button->height );
	glEnd ();

	SetColour ( "PanelBorder" );
	border_draw ( button );

}

void closeclick_msgbox ( Button *button )
{

	remove_msgbox ();

}

void create_msgbox ( char *title, char *message, void (*closeclick) (Button *) /* = NULL */ )
{

	if ( !isvisible_msgbox () ) {

		// Blank out the background

		int screenw = app->GetOptions ()->GetOptionValue ("graphics_screenwidth");
		int screenh = app->GetOptions ()->GetOptionValue ("graphics_screenheight");

		EclRegisterButton ( 0, 0, screenw, screenh, "", "", "msgbox_background" );
		EclRegisterButtonCallbacks ( "msgbox_background", draw_msgboxbackground, NULL, NULL, NULL );

		// Create the message box

		EclRegisterButton ( screenw / 2 - 100, screenh / 3, 200, 140, "", "", "msgbox_box" );
		EclRegisterButtonCallbacks ( "msgbox_box", draw_msgboxbox, NULL, NULL, NULL );

		// Title bar

		EclRegisterButton ( screenw / 2 - 100 + 2, screenh / 3 + 2, 195, 15, title, UT("app.opengl.close_the_message_box_tip", "Close the message box"), "msgbox_title" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "msgbox_title", closeclick_msgbox );

		// Message box

		EclRegisterButton ( screenw / 2 - 100 + 2, screenh / 3 + 20, 195, 80, "", "", "msgbox_text" );
		EclRegisterButtonCallbacks ( "msgbox_text", text_draw, NULL, NULL, NULL );
		EclRegisterCaptionChange ( "msgbox_text", message );

		// OK button

		EclRegisterButton ( screenw / 2 - 50, screenh / 3 + 110, 100, 15, UT("app.opengl.close", "Close"), UT("app.opengl.close_the_message_box_tip", "Close the message box"), "msgbox_close" );		// ReImagined (D1-bulk)
		if ( closeclick )
			EclRegisterButtonCallback ( "msgbox_close", closeclick );
		else
			EclRegisterButtonCallback ( "msgbox_close", closeclick_msgbox );

	}

}

void create_yesnomsgbox ( char *title, char *message, void (*yesclick) (Button *) /* = NULL */, void (*noclick) (Button *) /* = NULL */ )
{

	if ( !isvisible_msgbox () ) {

		// Blank out the background

		int screenw = app->GetOptions ()->GetOptionValue ("graphics_screenwidth");
		int screenh = app->GetOptions ()->GetOptionValue ("graphics_screenheight");

		EclRegisterButton ( 0, 0, screenw, screenh, "", "", "msgbox_background" );
		EclRegisterButtonCallbacks ( "msgbox_background", draw_msgboxbackground, NULL, NULL, NULL );

		// Create the message box

		EclRegisterButton ( screenw / 2 - 150, screenh / 3, 300, 140, "", "", "msgbox_box" );
		EclRegisterButtonCallbacks ( "msgbox_box", draw_msgboxbox, NULL, NULL, NULL );

		// Title bar

		EclRegisterButton ( screenw / 2 - 150 + 2, screenh / 3 + 2, 295, 15, title, UT("app.opengl.close_the_message_box_tip", "Close the message box"), "msgbox_title" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "msgbox_title", closeclick_msgbox );

		// Message box

		EclRegisterButton ( screenw / 2 - 150 + 2, screenh / 3 + 20, 295, 80, "", "", "msgbox_text" );
		EclRegisterButtonCallbacks ( "msgbox_text", text_draw, NULL, NULL, NULL );
		EclRegisterCaptionChange ( "msgbox_text", message );

		// Yes button

		EclRegisterButton ( screenw / 2 - 116, screenh / 3 + 110, 100, 15, UT("app.opengl.yes", "Yes"), UT("app.opengl.yes", "Yes"), "msgbox_yes" );		// ReImagined (D1-bulk)
		if ( yesclick )
			EclRegisterButtonCallback ( "msgbox_yes", yesclick );
		else
			EclRegisterButtonCallback ( "msgbox_yes", closeclick_msgbox );

		// No button

		EclRegisterButton ( screenw / 2 + 16, screenh / 3 + 110, 100, 15, UT("app.opengl.no", "No"), UT("app.opengl.no", "No"), "msgbox_no" );		// ReImagined (D1-bulk)
		if ( noclick )
			EclRegisterButtonCallback ( "msgbox_no", noclick );
		else
			EclRegisterButtonCallback ( "msgbox_no", closeclick_msgbox );

	}

}

void remove_msgbox ()
{

	if ( isvisible_msgbox () ) {

		EclRemoveButton ( "msgbox_background" );
		EclRemoveButton ( "msgbox_box" );
		EclRemoveButton ( "msgbox_title" );
		EclRemoveButton ( "msgbox_text" );
		if ( EclGetButton ( "msgbox_close" ) )
			EclRemoveButton ( "msgbox_close" );
		if ( EclGetButton ( "msgbox_yes" ) )
			EclRemoveButton ( "msgbox_yes" );
		if ( EclGetButton ( "msgbox_no" ) )
			EclRemoveButton ( "msgbox_no" );

	}

}

bool isvisible_msgbox ()
{

	return ( EclGetButton ( "msgbox_background" ) != NULL );

}

void SetWindowScaleFactor ( float scaleX, float scaleY )
{
    windowScaleX = scaleX;
    windowScaleY = scaleY;
}

int GetScaledXPosition ( int xPos )
{
    return (int) ( xPos * windowScaleX );
}

int GetScaledYPosition ( int yPos )
{
    return (int) ( yPos * windowScaleY );
}

