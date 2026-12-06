/*

  ReImagined: B2 Security v2 puzzle kind "lightsout" (the bank VDPIN lattice).

  Params (number, or one value per difficulty):
    size          grid width/height, 3..8                     default 5
    scramble      random presses used to build the puzzle      default 6
    move_factor   moves allowed = shortest solution * factor   default 3
    move_bonus    + this many extra moves                      default 4

  Running out of moves is a lockout: trace penalty and a new pattern.
  The cracker presses one cell of the shortest solution per step.

  */

#include "stdafx.h"

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <GL/glu.h>

#include <stdio.h>
#include <string.h>

#include <vector>

#include "eclipse.h"
#include "gucci.h"
#include "soundgarden.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"

#include "reimagined/localization/localization.h"
#include "reimagined/security/puzzlescreen_interface.h"
#include "reimagined/security/securityv2.h"

#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette
#include "mmgr.h"

class LightsOutPuzzle : public RiPuzzle
{
public:
	LightsOutPuzzle () : host ( NULL ), scramble ( 6 ), movefactor ( 3 ), movebonus ( 4 ),
	                     moves ( 0 ), movelimit ( 0 ), rng ( 1 ) {}

	void Generate ( const RiSecSystemDef &def, int difficulty, RiRng &r )
	{
		rng = r;
		int size   = def.Param ( "size", difficulty, 5 );
		scramble   = def.Param ( "scramble", difficulty, 6 );
		movefactor = def.Param ( "move_factor", difficulty, 3 );
		movebonus  = def.Param ( "move_bonus", difficulty, 4 );
		grid.Init ( size );
		NewPattern ();
	}

	void NewPattern ()
	{
		grid.Scramble ( scramble, rng );
		std::vector<int> sol;
		grid.Solve ( sol );
		moves = 0;
		movelimit = (int) sol.size () * ( movefactor < 1 ? 1 : movefactor ) + movebonus;
		if ( movelimit < (int) sol.size () ) movelimit = (int) sol.size ();
	}

	static void CellName ( char *buf, size_t size, int x, int y )
	{
		snprintf ( buf, size, "ri_b2_lo %d %d", x, y );
	}

	void CreateWidgets ( RiPuzzleHost *newhost, int ax, int ay, int aw, int ah )
	{
		host = newhost;
		int n = grid.Size ();
		int cell = ( ah < aw ? ah : aw ) / n;
		if ( cell > 44 ) cell = 44;
		int gw = cell * n;
		int ox = ax + ( aw - gw ) / 2;
		int oy = ay + ( ah - gw ) / 2;

		EclRegisterButton ( ox - 4, oy - 4, gw + 8, gw + 8, "", "", "ri_b2_lo_frame" );
		EclRegisterButtonCallbacks ( "ri_b2_lo_frame", FrameDraw, NULL, NULL, NULL );

		for ( int y = 0; y < n; ++y )
			for ( int x = 0; x < n; ++x ) {
				char name [64];
				CellName ( name, sizeof ( name ), x, y );
				EclRegisterButton ( ox + x * cell + 2, oy + y * cell + 2, cell - 4, cell - 4, "",
				                    UT ( "security.lightsout.cell_tip", "Toggle this node and its neighbours" ), name );
				EclRegisterButtonCallbacks ( name, CellDraw, CellClick, button_click, button_highlight );
			}
	}

	void RemoveWidgets ()
	{
		int n = grid.Size ();
		for ( int y = 0; y < n; ++y )
			for ( int x = 0; x < n; ++x ) {
				char name [64];
				CellName ( name, sizeof ( name ), x, y );
				EclRemoveButton ( name );
			}
		EclRemoveButton ( "ri_b2_lo_frame" );
	}

	void DirtyAll ()
	{
		int n = grid.Size ();
		for ( int y = 0; y < n; ++y )
			for ( int x = 0; x < n; ++x ) {
				char name [64];
				CellName ( name, sizeof ( name ), x, y );
				EclDirtyButton ( name );
			}
	}

	bool Solved () const { return grid.Solved (); }

	void StatusLine ( char *buf, size_t size ) const
	{
		char n [16], m [16], l [16], lit [16];
		snprintf ( n, sizeof ( n ), "%d", grid.Size () );
		snprintf ( m, sizeof ( m ), "%d", moves );
		snprintf ( l, sizeof ( l ), "%d", movelimit );
		snprintf ( lit, sizeof ( lit ), "%d", grid.LitCount () );
		UtFormat ( buf, size, UT ( "security.lightsout.status", "LATTICE {1}x{1}   ACTIVE NODES {2}   MOVES {3} / {4}" ), n, lit, m, l );
	}

	int ToolStepsLeft () const
	{
		std::vector<int> sol;
		grid.Solve ( sol );
		return (int) sol.size ();
	}

	void ToolStep ()
	{
		std::vector<int> sol;
		if ( !grid.Solve ( sol ) || sol.empty () ) return;
		int c = sol[0];
		grid.Press ( c % grid.Size (), c / grid.Size () );
		DirtyAll ();
		if ( host ) host->CheckSolved ();
	}

	// ---- manual play ----

	void PlayerPress ( int x, int y )
	{
		grid.Press ( x, y );
		++moves;
		SgPlaySound ( RsArchiveFileOpen ( "sounds/mouseclick.wav" ), "sounds/mouseclick.wav", false );
		if ( !grid.Solved () && moves >= movelimit ) {
			NewPattern ();
			if ( host ) host->Lockout ();
		}
		DirtyAll ();
		if ( host ) host->CheckSolved ();
	}

	static LightsOutPuzzle *Current ()
	{
		SecurityPuzzleScreenInterface *si = SecurityPuzzleScreenInterface::Current ();
		if ( !si || !si->GetDef () || si->GetDef ()->kind != "lightsout" ) return NULL;
		return (LightsOutPuzzle *) si->GetPuzzle ();
	}

	static void FrameDraw ( Button *button, bool highlighted, bool clicked )
	{
		clear_draw ( button->x, button->y, button->width, button->height );
		RiPalColour ( RI_PAL_CORE, 1.0f, 0.2f, 0.2f, 0.5f );
		border_draw ( button );
	}

	static void CellDraw ( Button *button, bool highlighted, bool clicked )
	{
		LightsOutPuzzle *p = Current ();
		if ( !p ) return;
		int x = 0, y = 0;
		char unused [32];
		sscanf ( button->name, "%31s %d %d", unused, &x, &y );
		bool on = p->grid.Lit ( x, y );

		glBegin ( GL_QUADS );
			if ( on ) RiPalColour ( RI_PAL_ACCENT, 1.0f, 0.45f, 0.75f, 1.0f ); else RiPalColour ( RI_PAL_TRACK, 1.0f, 0.04f, 0.06f, 0.22f );
			glVertex2i ( button->x, button->y );
			glVertex2i ( button->x + button->width, button->y );
			if ( on ) RiPalColour ( RI_PAL_CORE, 1.0f, 0.15f, 0.35f, 0.85f ); else RiPalColour ( RI_PAL_TRACK, 1.0f, 0.02f, 0.03f, 0.12f );
			glVertex2i ( button->x + button->width, button->y + button->height );
			glVertex2i ( button->x, button->y + button->height );
		glEnd ();

		if ( highlighted || clicked ) glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
		else if ( on )                RiPalColour ( RI_PAL_ACCENT, 1.0f, 0.6f, 0.85f, 1.0f );
		else                          RiPalColour ( RI_PAL_CORE, 1.0f, 0.2f, 0.2f, 0.5f );
		border_draw ( button );
	}

	static void CellClick ( Button *button )
	{
		LightsOutPuzzle *p = Current ();
		SecurityPuzzleScreenInterface *si = SecurityPuzzleScreenInterface::Current ();
		if ( !p || !si || !si->IsPlaying () ) return;
		if ( p->host && p->host->OfferToTool ( button->name ) ) return;
		int x = 0, y = 0;
		char unused [32];
		sscanf ( button->name, "%31s %d %d", unused, &x, &y );
		p->PlayerPress ( x, y );
	}

private:
	RiPuzzleHost *host;
	RiLightsOut grid;
	int scramble, movefactor, movebonus;
	int moves, movelimit;
	RiRng rng;
};

RI_REGISTER_PUZZLE_KIND ( "lightsout", LightsOutPuzzle );
