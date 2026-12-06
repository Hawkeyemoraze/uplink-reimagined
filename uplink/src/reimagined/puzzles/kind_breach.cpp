/*

  ReImagined: C5 puzzle kind "breach" (Coordinated Breach). Rules: RiC5Breach.

  Each node is a separate placed screen (same puzzle id, node 0..n-1) on its
  own computer. On each node: arm it (a lights-out lattice or a maintenance
  code), read its notes (timing rules, codes for other nodes), and edit the
  shared schedule in the sequencer. With every node armed, Run schedule
  fires them all at their offsets; or fire nodes by hand, which opens the
  window. Breaking a timing rule or letting the window run out is a failed
  attempt: every node disarms.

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
#include <vector>

#include "eclipse.h"
#include "gucci.h"
#include "soundgarden.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"

#include "reimagined/localization/localization.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/puzzles/c5game.h"
#include "reimagined/puzzles/c5logic.h"
#include "reimagined/puzzles/c5screen_interface.h"

#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette
#include "mmgr.h"

#define STEP_SECONDS    5

class BreachKind : public RiC5Kind
{
public:
	BreachKind () : host ( NULL ), def ( NULL ), node ( 0 ), cell ( 20 ), gx ( 0 ), gy ( 0 ), lastcheck ( 0 ), rng ( 1 ) {}

	bool Init ( const RiC5PuzzleDef &d, unsigned int seed, int n, const std::string &progress, std::string &error )
	{
		def = &d;
		node = n;
		if ( !breach.Load ( *d.layout, seed, error ) ) return false;
		{	// C6: the window follows the difficulty, but stays long enough for the timing rules to hold
			int vanilla = breach.Window (), w = RiDiffI ( "c5_window", vanilla );
			if ( w != vanilla ) {
				breach.SetWindow ( w );
				while ( breach.Window () < vanilla && breach.FindSchedule ().empty () ) breach.SetWindow ( breach.Window () + 1 );
			}
		}
		if ( node < 0 || node >= breach.NodeCount () ) { error = "node index out of range"; return false; }
		if ( !progress.empty () ) breach.LoadProgress ( progress );
		rng = RiRng ( seed ^ ( 0x9E37u * (unsigned int) ( node + 1 ) ) ^ (unsigned int) EclGetAccurateTime () );
		const RiC5BreachNode &me = breach.NodeAt ( node );
		if ( me.arm == "lightsout" ) {
			grid.Init ( me.size );
			grid.Scramble ( me.size + 2, rng );
		}
		return true;
	}

	static BreachKind *Current ()
	{
		PuzzleHackScreenInterface *si = PuzzleHackScreenInterface::Current ();
		if ( !si || !si->GetDef () || si->GetDef ()->kind != "breach" || !si->IsPlaying () ) return NULL;
		return (BreachKind *) si->GetKind ();
	}

	const RiC5BreachNode &Me () const { return breach.NodeAt ( node ); }

	void CreateWidgets ( RiC5Host *newhost, int x, int y, int w, int h )
	{
		host = newhost;
		EclRegisterButton ( x, y, 200, 15, (char *) "", (char *) "", (char *) "ri_c5_br_name" );
		EclRegisterButtonCallbacks ( (char *) "ri_c5_br_name", NameDraw, NULL, NULL, NULL );

		// Arming
		if ( Me ().arm == "lightsout" ) {
			int n = grid.Size ();
			cell = 110 / n;
			gx = x + ( 200 - cell * n ) / 2;
			gy = y + 20;
			for ( int cy = 0; cy < n; ++cy )
				for ( int cx = 0; cx < n; ++cx ) {
					char name [40];
					snprintf ( name, sizeof ( name ), "ri_c5_br_cell %d %d", cx, cy );
					EclRegisterButton ( gx + cx * cell + 1, gy + cy * cell + 1, cell - 2, cell - 2, (char *) "",
					                    UT ( "reimagined.c5.breach_cell_tip", "Toggle this relay and its neighbours; clear them all to arm the node" ), name );
					EclRegisterButtonCallbacks ( name, CellDraw, CellClick, button_click, button_highlight );
				}
		}
		else {
			RiC5Ui::EditBox ( "ri_c5_br_code", x, y + 40, 120, UT ( "reimagined.c5.breach_code_tip", "This node's maintenance code" ) );
			RiC5Ui::Command ( "ri_c5_br_arm", x + 125, y + 40, 70, UT ( "reimagined.c5.breach_arm", "Arm" ), UT ( "reimagined.c5.breach_arm_tip", "Arm this node with the code" ), ArmClick );
		}
		EclRegisterButton ( x, y + 136, 200, h - 160, (char *) "", (char *) "", (char *) "ri_c5_br_notes" );
		EclRegisterButtonCallbacks ( (char *) "ri_c5_br_notes", NotesDraw, NULL, NULL, NULL );

		// Sequencer
		int sx = x + 210;
		EclRegisterButton ( sx, y, w - 210, 15, (char *) "", (char *) "", (char *) "ri_c5_br_seqtitle" );
		EclRegisterButtonCallbacks ( (char *) "ri_c5_br_seqtitle", SeqTitleDraw, NULL, NULL, NULL );
		for ( int i = 0; i < breach.NodeCount (); ++i ) {
			char name [40];
			int ry = y + 22 + i * 40;
			snprintf ( name, sizeof ( name ), "ri_c5_br_row %d", i );
			EclRegisterButton ( sx, ry, w - 210, 36, (char *) "", (char *) "", name );
			EclRegisterButtonCallbacks ( name, RowDraw, NULL, NULL, NULL );
			snprintf ( name, sizeof ( name ), "ri_c5_br_minus %d", i );
			RiC5Ui::Command ( name, sx + w - 210 - 44, ry + 19, 20, "-", UT ( "reimagined.c5.breach_earlier", "Fire this node 5 seconds earlier" ), OffsetClick );
			snprintf ( name, sizeof ( name ), "ri_c5_br_plus %d", i );
			RiC5Ui::Command ( name, sx + w - 210 - 22, ry + 19, 20, "+", UT ( "reimagined.c5.breach_later", "Fire this node 5 seconds later" ), OffsetClick );
		}
		int by = y + h - 18;
		RiC5Ui::Command ( "ri_c5_br_fire", sx, by, 100, UT ( "reimagined.c5.breach_fire", "Fire this node" ),
		                  UT ( "reimagined.c5.breach_fire_tip", "Fire this node now (the first fire opens the window)" ), FireClick );
		RiC5Ui::Command ( "ri_c5_br_run", sx + 105, by, w - 210 - 105, UT ( "reimagined.c5.breach_schedule", "Run schedule" ),
		                  UT ( "reimagined.c5.breach_schedule_tip", "Fire every armed node at its scheduled time" ), RunClick );
	}

	void RemoveWidgets ()
	{
		int n = grid.Size ();
		for ( int cy = 0; cy < n; ++cy )
			for ( int cx = 0; cx < n; ++cx ) {
				char name [40];
				snprintf ( name, sizeof ( name ), "ri_c5_br_cell %d %d", cx, cy );
				EclRemoveButton ( name );
			}
		for ( int i = 0; i < breach.NodeCount (); ++i ) {
			char name [40];
			snprintf ( name, sizeof ( name ), "ri_c5_br_row %d", i );   EclRemoveButton ( name );
			snprintf ( name, sizeof ( name ), "ri_c5_br_minus %d", i ); EclRemoveButton ( name );
			snprintf ( name, sizeof ( name ), "ri_c5_br_plus %d", i );  EclRemoveButton ( name );
		}
		const char *names [] = { "ri_c5_br_name", "ri_c5_br_code", "ri_c5_br_arm", "ri_c5_br_notes", "ri_c5_br_seqtitle", "ri_c5_br_fire", "ri_c5_br_run" };
		for ( size_t i = 0; i < sizeof ( names ) / sizeof ( names[0] ); ++i ) EclRemoveButton ( (char *) names[i] );
	}

	void DirtyAll ()
	{
		EclDirtyButton ( (char *) "ri_c5_br_name" );
		EclDirtyButton ( (char *) "ri_c5_br_seqtitle" );
		for ( int i = 0; i < breach.NodeCount (); ++i ) {
			char name [40];
			snprintf ( name, sizeof ( name ), "ri_c5_br_row %d", i );
			EclDirtyButton ( name );
		}
		int n = grid.Size ();
		for ( int cy = 0; cy < n; ++cy )
			for ( int cx = 0; cx < n; ++cx ) {
				char name [40];
				snprintf ( name, sizeof ( name ), "ri_c5_br_cell %d %d", cx, cy );
				EclDirtyButton ( name );
			}
	}

	bool Solved () const { return breach.Solved (); }
	bool Perfect () const { return breach.Perfect (); }

	void StatusLine ( char *buf, size_t size ) const
	{
		int armed = 0;
		for ( int i = 0; i < breach.NodeCount (); ++i ) if ( breach.Armed ( i ) ) ++armed;
		if ( breach.WindowStart () >= 0 ) {
			int left = breach.Window () - ( RiC5Now () - breach.WindowStart () );
			UtFormat ( buf, size, UT ( "reimagined.c5.breach_window", "WINDOW OPEN - {1} s LEFT" ), UtArg ( left < 0 ? 0 : left ) );
			return;
		}
		UtFormat ( buf, size, UT ( "reimagined.c5.breach_status", "NODES ARMED {1} / {2}   WINDOW {3} s" ),
		           UtArg ( armed ), UtArg ( breach.NodeCount () ), UtArg ( breach.Window () ) );
	}

	std::string SaveProgress () const { return breach.SaveProgress (); }

	void AutoSolve ()
	{
		for ( int i = 0; i < breach.NodeCount (); ++i ) breach.Arm ( i );
		std::vector<int> s = breach.FindSchedule ();
		for ( size_t i = 0; i < s.size (); ++i ) breach.SetOffset ( (int) i, s[i] );
		Run ();
	}

	void Update ()
	{
		// The window runs on game time; check it once a second.
		int now = (int) EclGetAccurateTime ();
		if ( now - lastcheck < 1000 ) return;
		lastcheck = now;
		if ( breach.WindowStart () >= 0 ) EclDirtyButton ( (char *) "ri_c5_status" );
		if ( breach.Expired ( RiC5Now () ) )
			Fail ( UT ( "reimagined.c5.breach_expired", "Window closed before every node fired: all nodes disarmed" ) );
	}

	// ---- actions ----

	void Fail ( const char *message )
	{
		breach.Reset ();
		if ( Me ().arm == "lightsout" ) grid.Scramble ( Me ().size + 2, rng );
		DirtyAll ();
		host->Failure ( message );
	}

	void Armed ()
	{
		breach.Arm ( node );
		DirtyAll ();
		host->Changed ();
		host->Flash ( UT ( "reimagined.c5.breach_armed", "Node armed" ), true );
	}

	void Fire ()
	{
		switch ( breach.FireNode ( node, RiC5Now () ) ) {
			case RiC5Breach::FIRE_NOTARMED: host->Flash ( UT ( "reimagined.c5.breach_notarmed", "Arm this node first" ), false ); break;
			case RiC5Breach::FIRE_DONE:     host->Flash ( UT ( "reimagined.c5.breach_done", "This node has already fired" ), false ); break;
			case RiC5Breach::FIRE_OK:
				DirtyAll ();
				host->Changed ();
				host->Flash ( UT ( "reimagined.c5.breach_fired", "Node fired: the window is open" ), true );
				break;
			case RiC5Breach::FIRE_COMPLETE: DirtyAll (); host->CheckSolved (); break;
			case RiC5Breach::FIRE_FAILED:   Fail ( UT ( "reimagined.c5.breach_rule", "Timing rule broken: all nodes disarmed" ) ); break;
		}
	}

	void Run ()
	{
		if ( breach.WindowStart () >= 0 ) { host->Flash ( UT ( "reimagined.c5.breach_running", "The window is already open: fire the rest by hand" ), false ); return; }
		switch ( breach.RunSchedule ( RiC5Now () ) ) {
			case RiC5Breach::FIRE_NOTARMED: host->Flash ( UT ( "reimagined.c5.breach_allarmed", "Every node must be armed first" ), false ); break;
			case RiC5Breach::FIRE_COMPLETE: DirtyAll (); host->CheckSolved (); break;
			default:                        Fail ( UT ( "reimagined.c5.breach_rule", "Timing rule broken: all nodes disarmed" ) ); break;
		}
	}

	// ---- callbacks ----

	static void NameDraw ( Button *button, bool highlighted, bool clicked )
	{
		BreachKind *k = Current ();
		if ( !k ) return;
		clear_draw ( button->x, button->y, button->width, button->height );
		bool armed = k->breach.Armed ( k->node );
		RiC5Ui::TextLine ( button->x, button->y + 11, k->Me ().name.c_str (), 0.75f, 0.85f, 1.0f );
		const char *state = armed ? UT ( "reimagined.c5.breach_isarmed", "ARMED" ) : UT ( "reimagined.c5.breach_isnotarmed", "NOT ARMED" );
		RiC5Ui::TextLine ( button->x + 130, button->y + 11, state, armed ? 0.3f : 1.0f, armed ? 1.0f : 0.6f, armed ? 0.3f : 0.2f );
	}

	static void NotesDraw ( Button *button, bool highlighted, bool clicked )
	{
		BreachKind *k = Current ();
		RiC5Ui::Panel ( button, highlighted, clicked );
		if ( !k ) return;
		RiC5Ui::TextWrap ( button->x + 4, button->y + 12, button->width - 8, k->Me ().notes.c_str (), 0.75f, 0.95f, 0.75f );
	}

	static void SeqTitleDraw ( Button *button, bool highlighted, bool clicked )
	{
		clear_draw ( button->x, button->y, button->width, button->height );
		RiC5Ui::TextLine ( button->x, button->y + 11, UT ( "reimagined.c5.breach_sequencer", "SEQUENCER (shared by every node)" ), 0.6f, 0.6f, 0.8f );
	}

	static void RowDraw ( Button *button, bool highlighted, bool clicked )
	{
		BreachKind *k = Current ();
		RiC5Ui::Panel ( button, highlighted, clicked );
		if ( !k ) return;
		int i = 0;
		sscanf ( button->name, "ri_c5_br_row %d", &i );
		const RiC5BreachNode &n = k->breach.NodeAt ( i );
		bool here = i == k->node;
		RiC5Ui::TextLine ( button->x + 4, button->y + 12, n.name.c_str (), here ? 1.0f : 0.7f, here ? 1.0f : 0.75f, 1.0f );
		bool armed = k->breach.Armed ( i );
		RiC5Ui::TextLine ( button->x + 4, button->y + 28, armed ? UT ( "reimagined.c5.breach_isarmed", "ARMED" ) : UT ( "reimagined.c5.breach_isnotarmed", "NOT ARMED" ),
		                   armed ? 0.3f : 0.6f, armed ? 1.0f : 0.6f, armed ? 0.3f : 0.6f );
		char t [64];
		if ( k->breach.FiredAt ( i ) >= 0 )
			UtFormat ( t, sizeof ( t ), UT ( "reimagined.c5.breach_firedat", "FIRED T+{1}s" ), UtArg ( k->breach.FiredAt ( i ) ) );
		else
			UtFormat ( t, sizeof ( t ), UT ( "reimagined.c5.breach_at", "T+{1}s" ), UtArg ( k->breach.Offset ( i ) ) );
		RiC5Ui::TextLine ( button->x + 80, button->y + 28, t, 0.9f, 0.85f, 0.5f );
	}

	static void CellDraw ( Button *button, bool highlighted, bool clicked )
	{
		BreachKind *k = Current ();
		if ( !k ) return;
		int x = 0, y = 0;
		sscanf ( button->name, "ri_c5_br_cell %d %d", &x, &y );
		bool on = k->grid.Lit ( x, y ) && !k->breach.Armed ( k->node );
		if ( on ) RiC5Ui::Box ( button->x, button->y, button->width, button->height, 0.85f, 0.45f, 0.15f, 1.0f );
		else      RiC5Ui::Box ( button->x, button->y, button->width, button->height, 0.06f, 0.08f, 0.2f, 1.0f );
		if ( highlighted || clicked ) glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f ); else RiPalColour ( RI_PAL_CORE, 1.0f, 0.2f, 0.2f, 0.5f );
		border_draw ( button );
	}

	static void CellClick ( Button *button )
	{
		BreachKind *k = Current ();
		if ( !k || k->breach.Armed ( k->node ) ) return;
		int x = 0, y = 0;
		sscanf ( button->name, "ri_c5_br_cell %d %d", &x, &y );
		k->grid.Press ( x, y );
		SgPlaySound ( RsArchiveFileOpen ( (char *) "sounds/mouseclick.wav" ), (char *) "sounds/mouseclick.wav", false );
		if ( k->grid.Solved () ) k->Armed ();
		else k->DirtyAll ();
	}

	static void ArmClick ( Button * )
	{
		BreachKind *k = Current ();
		if ( !k || k->breach.Armed ( k->node ) ) return;
		if ( k->breach.CheckCode ( k->node, RiC5Ui::Caption ( "ri_c5_br_code" ) ) ) k->Armed ();
		else {
			RiC5Ui::SetCaption ( "ri_c5_br_code", "" );
			k->host->Failure ( UT ( "reimagined.c5.breach_badcode", "Wrong maintenance code: the attempt was logged" ) );
		}
	}

	bool ReturnKey ()
	{
		const char *focus = EclGetHighlightedButton ();
		if ( focus && strcmp ( focus, "ri_c5_br_code" ) == 0 ) { ArmClick ( NULL ); return true; }
		return false;
	}

	static void OffsetClick ( Button *button )
	{
		BreachKind *k = Current ();
		if ( !k || k->breach.WindowStart () >= 0 ) return;
		int i = 0;
		bool plus = strncmp ( button->name, "ri_c5_br_plus", 13 ) == 0;
		sscanf ( button->name + ( plus ? 14 : 15 ), "%d", &i );
		k->breach.SetOffset ( i, k->breach.Offset ( i ) + ( plus ? STEP_SECONDS : -STEP_SECONDS ) );
		k->DirtyAll ();
		k->host->Changed ();
	}

	static void FireClick ( Button * ) { BreachKind *k = Current (); if ( k ) k->Fire (); }
	static void RunClick ( Button * )  { BreachKind *k = Current (); if ( k ) k->Run (); }

private:
	RiC5Host *host;
	const RiC5PuzzleDef *def;
	RiC5Breach breach;
	RiLightsOut grid;
	int node, cell, gx, gy, lastcheck;
	RiRng rng;
};

RI_REGISTER_C5_KIND ( "breach", BreachKind );
