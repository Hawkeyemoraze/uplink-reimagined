/*

  ReImagined: C5 puzzle kind "switchboard" (telecom patch panel). Rules: RiC5Switch.

  Trunks on the left, junctions in the middle, ports on the right. Each patch
  cord has a plug at its middle: click it to plug or unplug the cord. Commit
  checks the routing. Touching a live emergency route is refused and counts as
  a failed attempt (the panel reports you), and so does a wrong Commit.

  */

#include "stdafx.h"

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <GL/glu.h>

#include <stdio.h>
#include <string.h>

#include <string>
#include <set>
#include <vector>

#include "eclipse.h"
#include "gucci.h"
#include "soundgarden.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"

#include "reimagined/localization/localization.h"
#include "reimagined/puzzles/c5game.h"
#include "reimagined/puzzles/c5logic.h"
#include "reimagined/puzzles/c5screen_interface.h"

#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette
#include "mmgr.h"

class SwitchboardKind : public RiC5Kind
{
public:
	SwitchboardKind () : host ( NULL ), def ( NULL ), ax ( 0 ), ay ( 0 ), aw ( 0 ), ah ( 0 ) {}

	bool Init ( const RiC5PuzzleDef &d, unsigned int, int, const std::string &progress, std::string &error )
	{
		def = &d;
		if ( !sw.Load ( *d.layout, error ) ) return false;
		if ( !progress.empty () ) sw.LoadProgress ( progress );
		return true;
	}

	static SwitchboardKind *Current ()
	{
		PuzzleHackScreenInterface *si = PuzzleHackScreenInterface::Current ();
		if ( !si || !si->GetDef () || si->GetDef ()->kind != "switchboard" || !si->IsPlaying () ) return NULL;
		return (SwitchboardKind *) si->GetKind ();
	}

	// Where a node sits on the board.
	void NodePos ( int n, int &x, int &y ) const
	{
		const RiC5SwitchNode &node = sw.NodeAt ( n );
		int index = 0, count = 0, rows = 1;
		int counts [3] = { 0, 0, 0 };
		for ( int i = 0; i < sw.NodeCount (); ++i ) {
			char t = sw.NodeAt ( i ).type;
			++counts[t == 'T' ? 0 : t == 'J' ? 1 : 2];
			if ( t != node.type ) continue;
			if ( i == n ) index = count;
			++count;
		}
		rows = counts[0] > counts[2] ? counts[0] : counts[2];
		int top = ay + 12, height = ah - 50;
		int left = ax + 100, right = ax + aw - 110;
		if ( node.type == 'J' && node.row >= 0.0 ) {
			// Hand-placed junction (layout "row" / "col").
			y = top + ( rows <= 1 ? height / 2 : (int) ( node.row * height / ( rows - 1 ) ) );
			x = left + 25 + (int) ( node.col * ( right - left - 50 ) );
			return;
		}
		y = top + ( count <= 1 ? height / 2 : index * height / ( count - 1 ) );
		if ( node.type == 'T' )      x = left;
		else if ( node.type == 'P' ) x = right;
		else                         x = ax + 175 + ( index % 2 ) * 70;      // two staggered junction columns
	}

	void PlugPos ( int p, int &x, int &y ) const
	{
		int x1, y1, x2, y2;
		NodePos ( sw.PatchA ( p ), x1, y1 );
		NodePos ( sw.PatchB ( p ), x2, y2 );
		x = ( x1 + x2 ) / 2;
		y = ( y1 + y2 ) / 2;
	}

	void CreateWidgets ( RiC5Host *newhost, int x, int y, int w, int h )
	{
		host = newhost;
		ax = x; ay = y; aw = w; ah = h;
		EclRegisterButton ( x, y, w, h - 24, (char *) "", (char *) "", (char *) "ri_c5_sw_board" );
		EclRegisterButtonCallbacks ( (char *) "ri_c5_sw_board", BoardDraw, NULL, NULL, NULL );
		for ( int p = 0; p < sw.PatchCount (); ++p ) {
			int px, py;
			PlugPos ( p, px, py );
			char name [32];
			snprintf ( name, sizeof ( name ), "ri_c5_sw_plug %d", p );
			EclRegisterButton ( px - 5, py - 5, 11, 11, (char *) "", UT ( "reimagined.c5.switch_patch", "Plug or unplug this patch cord" ), name );
			EclRegisterButtonCallbacks ( name, PlugDraw, PlugClick, button_click, button_highlight );
		}
		RiC5Ui::Command ( "ri_c5_sw_commit", x + w - 100, y + h - 18, 100, UT ( "reimagined.c5.switch_commit", "Commit" ),
		                  UT ( "reimagined.c5.switch_commit_tip", "Put the routing live" ), CommitClick );
	}

	void RemoveWidgets ()
	{
		EclRemoveButton ( (char *) "ri_c5_sw_board" );
		EclRemoveButton ( (char *) "ri_c5_sw_commit" );
		for ( int p = 0; p < sw.PatchCount (); ++p ) {
			char name [32];
			snprintf ( name, sizeof ( name ), "ri_c5_sw_plug %d", p );
			EclRemoveButton ( name );
		}
	}

	void DirtyAll ()
	{
		EclDirtyButton ( (char *) "ri_c5_sw_board" );
		for ( int p = 0; p < sw.PatchCount (); ++p ) {
			char name [32];
			snprintf ( name, sizeof ( name ), "ri_c5_sw_plug %d", p );
			EclDirtyButton ( name );
		}
	}

	bool Solved () const { return sw.Solved (); }

	void StatusLine ( char *buf, size_t size ) const
	{
		int routed = 0;
		for ( size_t i = 0; i < sw.GoalTrunks ().size (); ++i ) {
			std::set<int> r = sw.Reach ( sw.GoalTrunks ()[i] );
			if ( r.size () == 1 && r.count ( sw.SinkPort () ) ) ++routed;
		}
		UtFormat ( buf, size, UT ( "reimagined.c5.switch_status", "TARGET TRUNKS ROUTED {1} / {2}   EMERGENCY LINES {3}" ),
		           UtArg ( routed ), UtArg ( (int) sw.GoalTrunks ().size () ),
		           sw.EmergencyIntact () ? UT ( "reimagined.c5.switch_ok", "OK" ) : UT ( "reimagined.c5.switch_down", "DOWN" ) );
	}

	std::string SaveProgress () const { return sw.SaveProgress (); }

	void AutoSolve ()
	{
		std::vector<int> t = sw.Solve ();
		for ( size_t i = 0; i < t.size (); ++i ) sw.TogglePatch ( t[i] );
		DirtyAll ();
		Commit ();
	}

	void Commit ()
	{
		if ( sw.Commit () ) { host->CheckSolved (); return; }
		host->Failure ( UT ( "reimagined.c5.switch_wrong", "Routing rejected: a trunk ends in the wrong place" ) );
	}

	// ---- callbacks ----

	static void BoardDraw ( Button *button, bool highlighted, bool clicked )
	{
		SwitchboardKind *k = Current ();
		RiC5Ui::Panel ( button, highlighted, clicked );
		if ( !k ) return;
		const RiC5Switch &sw = k->sw;

		// Cords
		glLineWidth ( 1.0f );
		for ( int p = 0; p < sw.PatchCount (); ++p ) {
			int x1, y1, x2, y2;
			k->NodePos ( sw.PatchA ( p ), x1, y1 );
			k->NodePos ( sw.PatchB ( p ), x2, y2 );
			bool on = sw.Active ( p );
			bool em = on && sw.PatchOnEmergency ( p );
			if ( em )      glColor4f ( 1.0f, 0.3f, 0.25f, 1.0f );
			else if ( on ) RiPalColour ( RI_PAL_ACCENT, 1.0f, 0.5f, 0.85f, 1.0f );
			else           RiPalColour ( RI_PAL_GLASSBOTTOM, 1.0f, 0.18f, 0.2f, 0.35f );
			glBegin ( GL_LINES );
				glVertex2i ( x1, y1 );
				glVertex2i ( x2, y2 );
			glEnd ();
		}

		// Points
		for ( int n = 0; n < sw.NodeCount (); ++n ) {
			const RiC5SwitchNode &node = sw.NodeAt ( n );
			int x, y;
			k->NodePos ( n, x, y );
			float r = 0.4f, g = 0.5f, b = 0.9f;
			if ( node.type == 'T' && sw.IsEmergencyTrunk ( n ) ) { r = 1.0f; g = 0.35f; b = 0.3f; }
			else if ( n == sw.SinkPort () ) { r = 0.3f; g = 1.0f; b = 0.4f; }
			else if ( node.type == 'J' ) { r = 0.5f; g = 0.5f; b = 0.6f; }
			RiC5Ui::Box ( x - 4, y - 4, 8, 8, r, g, b, 1.0f );
			std::string text = node.id;
			if ( !node.label.empty () ) text += " " + node.label;
			if ( node.type == 'T' )      RiC5Ui::TextLine ( button->x + 4, y + 4, text.c_str (), r, g, b );
			else if ( node.type == 'P' ) RiC5Ui::TextLine ( x + 8, y + 4, text.c_str (), r, g, b );
			else                         RiC5Ui::TextLine ( x - 6, y - 7, text.c_str (), r, g, b );
		}
	}

	static void PlugDraw ( Button *button, bool highlighted, bool clicked )
	{
		SwitchboardKind *k = Current ();
		if ( !k ) return;
		int p = 0;
		sscanf ( button->name, "ri_c5_sw_plug %d", &p );
		bool on = k->sw.Active ( p );
		if ( on ) RiC5Ui::Box ( button->x, button->y, button->width, button->height, 0.5f, 0.85f, 1.0f, 1.0f );
		else      RiC5Ui::Box ( button->x, button->y, button->width, button->height, 0.04f, 0.05f, 0.15f, 1.0f );
		if ( highlighted || clicked ) glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f ); else RiPalColour ( RI_PAL_EDGE, 1.0f, 0.35f, 0.4f, 0.7f );
		border_draw ( button );
	}

	static void PlugClick ( Button *button )
	{
		SwitchboardKind *k = Current ();
		if ( !k ) return;
		int p = 0;
		sscanf ( button->name, "ri_c5_sw_plug %d", &p );
		RiC5Switch::Toggle t = k->sw.TogglePatch ( p );
		if ( t == RiC5Switch::EMERGENCY ) {
			k->host->Failure ( UT ( "reimagined.c5.switch_emergency", "That cord carries an emergency line: refused and reported" ) );
			return;
		}
		SgPlaySound ( RsArchiveFileOpen ( (char *) "sounds/mouseclick.wav" ), (char *) "sounds/mouseclick.wav", false );
		k->DirtyAll ();
		k->host->Changed ();
	}

	static void CommitClick ( Button * ) { SwitchboardKind *k = Current (); if ( k ) k->Commit (); }

private:
	RiC5Host *host;
	const RiC5PuzzleDef *def;
	RiC5Switch sw;
	int ax, ay, aw, ah;
};

RI_REGISTER_C5_KIND ( "switchboard", SwitchboardKind );
