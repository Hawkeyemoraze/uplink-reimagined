/*

  ReImagined: C5 Dump_Analyser software (helps with Memory Dump Search puzzles).

  Run it from the software menu like any program. While a core dump screen
  is open it scans the dump (a few seconds, faster with a better CPU share
  and version), then marks it in the hex view:

    V1  printable strings of 4 or more characters are highlighted
    V2  also boxes every "0xNNNN" that looks like a pointer

  It never reads the key or follows the chain: it helps, it never solves.
  Leaving the screen keeps the program running; it rescans the next dump.

  */

#include "stdafx.h"

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <GL/glu.h>

#include <stdio.h>
#include <string.h>

#include "eclipse.h"
#include "gucci.h"
#include "vanbakel.h"
#include "taskwrapper.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"

#include "game/game.h"

#include "interface/interface.h"
#include "interface/taskmanager/taskmanager.h"
#include "interface/taskmanager/uplinktask.h"

#include "reimagined/core/toolregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/puzzles/c5logic.h"
#include "reimagined/puzzles/c5screen.h"
#include "reimagined/puzzles/c5screen_interface.h"
#include "reimagined/stats/lifestats.h"

#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette
#include "mmgr.h"

#define BAR_WIDTH       120
#define SCAN_WORK       600         // ticks for a full scan at version 1

class DumpAnalyser : public UplinkTask
{
public:
	DumpAnalyser () : target ( NULL ), progress ( 0 ), done ( false ), shown ( -1 ) {}

	// Marking level for the open screen: 0 none, 1 strings, 2 strings and pointers.
	int LevelFor ( const void *screen ) const
	{
		if ( !done || screen != target ) return 0;
		return version >= 2.0f ? 2 : 1;
	}

	void Names ( char *title, char *border, char *bar, char *close, size_t size )
	{
		int pid = SvbLookupPID ( this );
		snprintf ( title,  size, "ri_c5_da_title %d", pid );
		snprintf ( border, size, "ri_c5_da_border %d", pid );
		snprintf ( bar,    size, "ri_c5_da_bar %d", pid );
		snprintf ( close,  size, "ri_c5_da_close %d", pid );
	}

	void SetCaption ( const char *text )
	{
		char t [64], b [64], p [64], c [64];
		Names ( t, b, p, c, sizeof ( t ) );
		if ( EclGetButton ( p ) ) EclGetButton ( p )->SetCaption ( (char *) text );
	}

	void SetBar ( float fraction )
	{
		char t [64], b [64], p [64], c [64];
		Names ( t, b, p, c, sizeof ( t ) );
		Button *bar = EclGetButton ( p );
		if ( !bar ) return;
		if ( fraction < 0.0f ) fraction = 0.0f;
		if ( fraction > 1.0f ) fraction = 1.0f;
		bar->width = (int) ( BAR_WIDTH * fraction );
		EclDirtyButton ( p );
	}

	void MoveTo ( int x, int y, int time_ms )
	{
		UplinkTask::MoveTo ( x, y, time_ms );
		char t [64], b [64], p [64], c [64];
		Names ( t, b, p, c, sizeof ( t ) );
		EclRegisterMovement ( t, x, y, time_ms );
		EclRegisterMovement ( b, x + 20, y, time_ms );
		EclRegisterMovement ( p, x + 20, y + 1, time_ms );
		EclRegisterMovement ( c, x + 20 + BAR_WIDTH, y + 1, time_ms );
	}

	void Initialise () {}

	void Tick ( int n )
	{
		if ( !IsInterfaceVisible () ) return;

		// Which dump is on screen (if any)?
		const void *screen = NULL;
		PuzzleHackScreenInterface *si = PuzzleHackScreenInterface::Current ();
		if ( si && si->GetDef () && si->GetDef ()->kind == "memdump" ) screen = si->GetComputerScreen ();

		if ( screen != target ) {               // a new dump (or none): start over
			target = screen;
			progress = 0;
			done = false;
			shown = -1;
		}
		if ( !target ) {
			if ( shown != 0 ) { SetCaption ( UT ( "reimagined.c5.da_idle", "No core dump open" ) ); SetBar ( 0.0f ); shown = 0; }
			return;
		}
		if ( !done ) {
			progress += (int) ( n * ( version < 1.0f ? 1.0f : version ) );
			SetBar ( (float) progress / SCAN_WORK );
			if ( shown != 1 ) { SetCaption ( UT ( "reimagined.c5.da_scanning", "Analysing dump..." ) ); shown = 1; }
			if ( progress >= SCAN_WORK ) {
				done = true;
				RiStatAdd ( "c5.dump_analysed", 1 );
				EclDirtyButton ( (char *) "ri_c5_md_view" );
			}
		}
		if ( done && shown != 2 ) {
			SetCaption ( version >= 2.0f ? UT ( "reimagined.c5.da_done2", "Strings + pointers marked" )
			                             : UT ( "reimagined.c5.da_done1", "Strings marked" ) );
			SetBar ( 1.0f );
			shown = 2;
		}
	}

	static void BorderDraw ( Button *button, bool highlighted, bool clicked )
	{
		glBegin ( GL_QUADS );
			if ( highlighted ) RiPalColour ( RI_PAL_CORE, ALPHA, 0.2f, 0.2f, 0.5f ); else RiPalColour ( RI_PAL_DEEP, ALPHA, 0.2f, 0.2f, 0.4f );
			glVertex2i ( button->x, button->y );
			glVertex2i ( button->x + button->width, button->y );
			RiPalColour ( RI_PAL_EDGE, ALPHA, 0.3f, 0.3f, 0.5f );
			glVertex2i ( button->x + button->width, button->y + button->height );
			glVertex2i ( button->x, button->y + button->height );
		glEnd ();
	}

	static void BarDraw ( Button *button, bool highlighted, bool clicked )
	{
		glBegin ( GL_QUADS );
			glColor4f ( 0.1f, 0.6f, 0.4f, 0.6f );
			glVertex2i ( button->x, button->y );
			glVertex2i ( button->x + button->width, button->y );
			glVertex2i ( button->x + button->width, button->y + button->height );
			glVertex2i ( button->x, button->y + button->height );
		glEnd ();
		glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
		GciDrawText ( button->x + 5, button->y + button->height / 2 + 3, button->caption, HELVETICA_10 );
	}

	static void CloseClick ( Button *button )
	{
		int pid;
		char bname [64];
		sscanf ( button->name, "%63s %d", bname, &pid );
		SvbRemoveTask ( pid );
	}

	void CreateInterface ()
	{
		if ( IsInterfaceVisible () ) return;
		char t [64], b [64], p [64], c [64];
		Names ( t, b, p, c, sizeof ( t ) );
		EclRegisterButton ( 265, 450, 20, 15, (char *) "", UT ( "reimagined.c5.da_tip", "Dump Analyser" ), t );
		button_assignbitmap ( t, (char *) "software/dec.tif" );
		EclRegisterButton ( 285, 450, BAR_WIDTH, 15, (char *) "", (char *) "", b );
		EclRegisterButtonCallbacks ( b, BorderDraw, NULL, NULL, NULL );
		EclRegisterButton ( 285, 450, 0, 13, (char *) "", UT ( "reimagined.c5.da_bar_tip", "Shows the analysis of the open core dump" ), p );
		EclRegisterButtonCallbacks ( p, BarDraw, NULL, NULL, NULL );
		EclRegisterButton ( 285 + BAR_WIDTH, 450, 13, 13, (char *) "", UT ( "reimagined.c5.da_close_tip", "Close the program" ), c );
		button_assignbitmaps ( c, (char *) "close.tif", (char *) "close_h.tif", (char *) "close_c.tif" );
		EclRegisterButtonCallback ( c, CloseClick );
		shown = -1;
	}

	void RemoveInterface ()
	{
		if ( !IsInterfaceVisible () ) return;
		char t [64], b [64], p [64], c [64];
		Names ( t, b, p, c, sizeof ( t ) );
		EclRemoveButton ( t );
		EclRemoveButton ( b );
		EclRemoveButton ( p );
		EclRemoveButton ( c );
	}

	void ShowInterface ()
	{
		if ( !IsInterfaceVisible () ) CreateInterface ();
		char t [64], b [64], p [64], c [64];
		Names ( t, b, p, c, sizeof ( t ) );
		EclButtonBringToFront ( t );
		EclButtonBringToFront ( b );
		EclButtonBringToFront ( p );
		EclButtonBringToFront ( c );
	}

	bool IsInterfaceVisible ()
	{
		char t [64], b [64], p [64], c [64];
		Names ( t, b, p, c, sizeof ( t ) );
		return EclGetButton ( b ) != NULL;
	}

private:
	const void *target;
	int progress;
	bool done;
	int shown;
};

RI_REGISTER_TOOL ( "Dump_Analyser", DumpAnalyser, RI_TOOL_NONE );

int RiC5DumpAnalyserLevel ( const void *screen )
{
	int best = 0;
	for ( int i = 0; i < SvbNumTasks (); ++i ) {
		TaskWrapper *tw = SvbGetTaskWrapperAtIndex ( i );
		if ( !tw || !tw->name || strcmp ( tw->name, "Dump_Analyser" ) != 0 || !tw->task ) continue;
		int level = ( (DumpAnalyser *) tw->task )->LevelFor ( screen );
		if ( level > best ) best = level;
	}
	return best;
}
