/*

  ReImagined: B2 Security v2 cracking software.

  One task class serves every puzzle kind: it asks the puzzle for its
  remaining steps and performs them one by one (RiPuzzle::ToolStep). A
  system accepts the programs listed in its data ("software": [...]), so
  a mod can make a new system crackable by an existing program.

    VDPIN_Breaker       lights-out lattices (bank VDPIN)
    Sequence_Analyser   progression / pattern locks

  Speed: each step costs tool_ticks * difficulty CPU ticks, divided by the
  program version. Starting a crack on a computer with an active monitor
  starts a trace when the system says "on_tool": true (the default),
  so the software is fast but loud; solving by hand is quiet but slow,
  and a manual lockout costs trace time.

  Usage like Decypher: click the program, then click the puzzle.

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

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"

#include "game/game.h"

#include "interface/interface.h"
#include "interface/taskmanager/taskmanager.h"
#include "interface/taskmanager/uplinktask.h"

#include "world/computer/computer.h"

#include "reimagined/core/toolregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/security/puzzlescreen.h"
#include "reimagined/security/puzzlescreen_interface.h"
#include "reimagined/security/securityv2.h"
#include "reimagined/security/securityv2_ids.h"
#include "reimagined/stats/lifestats.h"

#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette
#include "mmgr.h"

#define CRACKER_OFF         0
#define CRACKER_RUNNING     1
#define CRACKER_FINISHED    2

#define BAR_WIDTH           120

class SecurityV2Cracker : public UplinkTask
{
public:
	SecurityV2Cracker ( const char *newsoftware, const char *newtooltip )
		: software ( newsoftware ), tooltip ( newtooltip ), status ( CRACKER_OFF ), target ( NULL ),
		  stepcost ( 1 ), progress ( 0 ), stepsdone ( 0 ), stepstotal ( 1 ) {}

	void Names ( char *title, char *border, char *bar, char *close, size_t size )
	{
		int pid = SvbLookupPID ( this );
		snprintf ( title,  size, "ri_b2_tool_title %d", pid );
		snprintf ( border, size, "ri_b2_tool_border %d", pid );
		snprintf ( bar,    size, "ri_b2_tool_bar %d", pid );
		snprintf ( close,  size, "ri_b2_tool_close %d", pid );
	}

	void SetCaption ( const char *text )
	{
		char t [64], b [64], p [64], c [64];
		Names ( t, b, p, c, sizeof ( t ) );
		if ( EclGetButton ( p ) ) EclRegisterCaptionChange ( p, (char *) text );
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
		EclButtonBringToFront ( t );
		EclButtonBringToFront ( b );
		EclButtonBringToFront ( p );
		EclButtonBringToFront ( c );
	}

	void SetTarget ( UplinkObject *uo, char *uos, int uoi )
	{
		if ( status != CRACKER_OFF || !uo || uo->GetOBJECTID () != OID_RI_SECURITYPUZZLESCREEN ) return;

		SecurityPuzzleScreenInterface *si = SecurityPuzzleScreenInterface::Current ();
		if ( !si || si->GetComputerScreen () != uo || !si->IsPlaying () ) return;

		const RiSecSystemDef *def = si->GetDef ();
		if ( !def || !def->AcceptsSoftware ( software ) ) {
			SetCaption ( UT ( "security.tool.incompatible", "Incompatible system" ) );
			return;
		}

		Button *button = uos ? EclGetButton ( uos ) : NULL;
		if ( button ) MoveTo ( button->x, button->y + button->height + 2, 1000 );

		target = (SecurityPuzzleScreen *) uo;
		stepcost = def->toolticks * target->difficulty;
		if ( stepcost < 1 ) stepcost = 1;
		progress = 0;
		stepsdone = 0;
		stepstotal = si->GetPuzzle ()->ToolStepsLeft ();
		if ( stepstotal < 1 ) stepstotal = 1;

		if ( def->traceontool ) RiSecurityV2TraceIfMonitored ( target->GetComputer () );

		SetCaption ( UT ( "security.tool.running", "Cracking..." ) );
		RiStatAdd ( "b2.cracks_started", 1 );
		status = CRACKER_RUNNING;
	}

	void Initialise () {}

	void Tick ( int n )
	{
		if ( !IsInterfaceVisible () ) return;

		if ( status == CRACKER_FINISHED ) { SvbRemoveTask ( this ); return; }
		if ( status != CRACKER_RUNNING ) return;

		SecurityPuzzleScreenInterface *si = SecurityPuzzleScreenInterface::Current ();
		if ( !si || si->GetComputerScreen () != target ) {
			SvbRemoveTask ( this );		// the player left the screen
			return;						// WARNING: this has been deleted
		}
		if ( !si->IsPlaying () ) { status = CRACKER_FINISHED; return; }

		RiPuzzle *puzzle = si->GetPuzzle ();
		progress += (int) ( n * version );
		while ( progress >= stepcost && si->IsPlaying () && !puzzle->Solved () ) {
			progress -= stepcost;
			puzzle->ToolStep ();
			++stepsdone;
		}

		int left = puzzle->ToolStepsLeft ();
		if ( stepsdone + left > stepstotal ) stepstotal = stepsdone + left;
		float done = (float) ( stepsdone * stepcost + progress ) / (float) ( stepstotal * stepcost );
		if ( done > 1.0f ) done = 1.0f;

		char t [64], b [64], p [64], c [64];
		Names ( t, b, p, c, sizeof ( t ) );
		Button *bar = EclGetButton ( p );
		if ( bar ) { bar->width = (int) ( BAR_WIDTH * done ); EclDirtyButton ( p ); }

		if ( puzzle->Solved () || !si->IsPlaying () ) {
			SetCaption ( UT ( "security.tool.done", "Bypassed" ) );
			status = CRACKER_FINISHED;
		}
	}

	static void BorderDraw ( Button *button, bool highlighted, bool clicked )
	{
		glBegin ( GL_QUADS );
			if      ( clicked )     RiPalColour ( RI_PAL_LIGHT, ALPHA, 0.5f, 0.5f, 0.6f );
			else if ( highlighted ) RiPalColour ( RI_PAL_CORE, ALPHA, 0.2f, 0.2f, 0.5f );
			else                    RiPalColour ( RI_PAL_DEEP, ALPHA, 0.2f, 0.2f, 0.4f );
			glVertex2i ( button->x, button->y );
			glVertex2i ( button->x + button->width, button->y );
			if      ( clicked )     glColor4f ( 0.7f, 0.7f, 0.6f, ALPHA );
			else if ( highlighted ) RiPalColour ( RI_PAL_LIGHT, ALPHA, 0.5f, 0.5f, 0.6f );
			else                    RiPalColour ( RI_PAL_EDGE, ALPHA, 0.3f, 0.3f, 0.5f );
			glVertex2i ( button->x + button->width, button->y + button->height );
			glVertex2i ( button->x, button->y + button->height );
		glEnd ();
		if ( highlighted || clicked ) {
			RiPalColour ( RI_PAL_EDGE, 1.0f, 0.3f, 0.3f, 0.7f );
			border_draw ( button );
		}
	}

	static void BarDraw ( Button *button, bool highlighted, bool clicked )
	{
		float scale = (float) button->width / 100.0f;
		if ( highlighted ) scale *= 2;
		glBegin ( GL_QUADS );
			glColor4f ( 0.0f, 1.5f - scale, scale, 0.6f );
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

	static void BorderClick ( Button *button )
	{
		int pid;
		char bname [64];
		sscanf ( button->name, "%63s %d", bname, &pid );
		game->GetInterface ()->GetTaskManager ()->SetTargetProgram ( pid );
	}

	void CreateInterface ()
	{
		if ( IsInterfaceVisible () ) return;
		char t [64], b [64], p [64], c [64];
		Names ( t, b, p, c, sizeof ( t ) );

		EclRegisterButton ( 265, 450, 20, 15, "", (char *) tooltip, t );
		button_assignbitmap ( t, "software/dec.tif" );
		EclRegisterButton ( 285, 450, BAR_WIDTH, 15, "", "", b );
		EclRegisterButtonCallbacks ( b, BorderDraw, BorderClick, button_click, button_highlight );
		EclRegisterButton ( 285, 450, BAR_WIDTH, 13, UT ( "security.tool.select", "Select target" ),
		                    UT ( "security.tool.progress_tip", "Shows the progress of the crack" ), p );
		EclRegisterButtonCallbacks ( p, BarDraw, BorderClick, button_click, button_highlight );
		EclRegisterButton ( 285 + BAR_WIDTH, 450, 13, 13, "", UT ( "security.tool.close_tip", "Close the program (and stop)" ), c );
		button_assignbitmaps ( c, "close.tif", "close_h.tif", "close_c.tif" );
		EclRegisterButtonCallback ( c, CloseClick );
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
	const char *software;
	const char *tooltip;
	int status;
	SecurityPuzzleScreen *target;
	int stepcost;
	int progress;
	int stepsdone, stepstotal;
};

RI_REGISTER_TOOL_EXPR ( "VDPIN_Breaker",
                        new SecurityV2Cracker ( "VDPIN_Breaker", UT ( "security.tool.vdpin_tip", "VDPIN Breaker" ) ), RI_TOOL_NONE );
RI_REGISTER_TOOL_EXPR ( "Sequence_Analyser",
                        new SecurityV2Cracker ( "Sequence_Analyser", UT ( "security.tool.sequence_tip", "Sequence Analyser" ) ), RI_TOOL_NONE );
