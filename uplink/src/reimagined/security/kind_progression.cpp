/*

  ReImagined: B2 Security v2 puzzle kind "progression" (pattern lock).

  Several registers each show the start of a number sequence. The player
  picks the next number for every register from four candidates.

  Params (number, or one value per difficulty):
    registers     registers to unlock, 1..5                         default 3
    strikes       wrong answers allowed before a lockout            default 3
    rules         which sequence rules to draw from (array of names, see
                  RiSequenceRuleNames in puzzlelogic.h)             default all

  A wrong answer reseeds that register with a new sequence. Running out of
  strikes is a lockout: trace penalty and every open register reseeds.
  The cracker unlocks one register per step.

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
#include "reimagined/security/puzzlescreen_interface.h"
#include "reimagined/security/securityv2.h"

#include "reimagined/ui/themepalette.h"   // ReImagined (GW-11): one blue palette
#include "mmgr.h"

#define PG_MAX_REGISTERS    5

class ProgressionPuzzle : public RiPuzzle
{
public:
	ProgressionPuzzle () : host ( NULL ), difficulty ( 1 ), count ( 3 ), strikes ( 0 ), maxstrikes ( 3 ),
	                       active ( 0 ), rng ( 1 )
	{
		for ( int i = 0; i < PG_MAX_REGISTERS; ++i ) solved[i] = false;
	}

	void Generate ( const RiSecSystemDef &def, int newdifficulty, RiRng &r )
	{
		rng = r;
		difficulty = newdifficulty;
		count      = def.Param ( "registers", difficulty, 3 );
		maxstrikes = def.Param ( "strikes", difficulty, 3 );
		if ( count < 1 ) count = 1;
		if ( count > PG_MAX_REGISTERS ) count = PG_MAX_REGISTERS;
		if ( maxstrikes < 1 ) maxstrikes = 1;

		rules.clear ();
		if ( const std::vector<std::string> *l = def.List ( "rules" ) )
			for ( size_t i = 0; i < l->size (); ++i )
				if ( RiIsSequenceRule ( (*l)[i] ) ) rules.push_back ( (*l)[i] );
		if ( rules.empty () ) rules = RiSequenceRuleNames ();

		for ( int i = 0; i < count; ++i ) { solved[i] = false; Reseed ( i ); }
		strikes = 0;
		active = 0;
	}

	void Reseed ( int i )
	{
		// Avoid repeating the rule the register just had.
		std::string old = seq[i].rule;
		for ( int tries = 0; tries < 4; ++tries ) {
			const std::string &rule = rules[rng.Range ( (int) rules.size () )];
			RiMakeSequence ( rule, difficulty, rng, seq[i] );
			if ( rules.size () < 2 || seq[i].rule != old ) break;
		}
	}

	int FirstOpen () const
	{
		for ( int i = 0; i < count; ++i ) if ( !solved[i] ) return i;
		return -1;
	}

	// ---- widgets ----

	void CreateWidgets ( RiPuzzleHost *newhost, int ax, int ay, int aw, int ah )
	{
		host = newhost;
		int rowh = ( ah - 40 ) / count;
		if ( rowh > 34 ) rowh = 34;
		int top = ay + ( ah - 40 - rowh * count ) / 2;

		for ( int i = 0; i < count; ++i ) {
			char name [64];
			snprintf ( name, sizeof ( name ), "ri_b2_pg_row %d", i );
			EclRegisterButton ( ax, top + i * rowh, aw, rowh - 4, "",
			                    UT ( "security.progression.row_tip", "Select this register" ), name );
			EclRegisterButtonCallbacks ( name, RowDraw, RowClick, button_click, button_highlight );
		}

		int cw = ( aw - 3 * 8 ) / 4;
		for ( int c = 0; c < RI_SEQUENCE_CHOICES; ++c ) {
			char name [64];
			snprintf ( name, sizeof ( name ), "ri_b2_pg_choice %d", c );
			EclRegisterButton ( ax + c * ( cw + 8 ), ay + ah - 28, cw, 24, "",
			                    UT ( "security.progression.choice_tip", "Enter this value into the selected register" ), name );
			EclRegisterButtonCallbacks ( name, ChoiceDraw, ChoiceClick, button_click, button_highlight );
		}
	}

	void RemoveWidgets ()
	{
		for ( int i = 0; i < count; ++i ) {
			char name [64];
			snprintf ( name, sizeof ( name ), "ri_b2_pg_row %d", i );
			EclRemoveButton ( name );
		}
		for ( int c = 0; c < RI_SEQUENCE_CHOICES; ++c ) {
			char name [64];
			snprintf ( name, sizeof ( name ), "ri_b2_pg_choice %d", c );
			EclRemoveButton ( name );
		}
	}

	void DirtyAll ()
	{
		char name [64];
		for ( int i = 0; i < count; ++i ) { snprintf ( name, sizeof ( name ), "ri_b2_pg_row %d", i ); EclDirtyButton ( name ); }
		for ( int c = 0; c < RI_SEQUENCE_CHOICES; ++c ) { snprintf ( name, sizeof ( name ), "ri_b2_pg_choice %d", c ); EclDirtyButton ( name ); }
	}

	bool Solved () const { return FirstOpen () == -1; }

	void StatusLine ( char *buf, size_t size ) const
	{
		int open = 0;
		for ( int i = 0; i < count; ++i ) if ( !solved[i] ) ++open;
		char o [16], c [16], s [16], m [16];
		snprintf ( o, sizeof ( o ), "%d", count - open );
		snprintf ( c, sizeof ( c ), "%d", count );
		snprintf ( s, sizeof ( s ), "%d", strikes );
		snprintf ( m, sizeof ( m ), "%d", maxstrikes );
		UtFormat ( buf, size, UT ( "security.progression.status", "REGISTERS UNLOCKED {1} / {2}   ERRORS {3} / {4}" ), o, c, s, m );
	}

	int ToolStepsLeft () const
	{
		int open = 0;
		for ( int i = 0; i < count; ++i ) if ( !solved[i] ) ++open;
		return open;
	}

	void ToolStep ()
	{
		int i = ( active >= 0 && active < count && !solved[active] ) ? active : FirstOpen ();
		if ( i < 0 ) return;
		Unlock ( i );
		if ( host ) host->CheckSolved ();
	}

	void Unlock ( int i )
	{
		solved[i] = true;
		int next = FirstOpen ();
		if ( next >= 0 ) active = next;
		DirtyAll ();
	}

	// ---- manual play ----

	void PlayerChoose ( int c )
	{
		if ( active < 0 || active >= count || solved[active] ) active = FirstOpen ();
		if ( active < 0 ) return;
		if ( c == seq[active].correct ) {
			SgPlaySound ( RsArchiveFileOpen ( "sounds/mouseclick.wav" ), "sounds/mouseclick.wav", false );
			Unlock ( active );
		}
		else {
			++strikes;
			if ( strikes >= maxstrikes ) {
				strikes = 0;
				for ( int i = 0; i < count; ++i ) if ( !solved[i] ) Reseed ( i );
				if ( host ) host->Lockout ();
			}
			else {
				Reseed ( active );
				SgPlaySound ( RsArchiveFileOpen ( "sounds/close.wav" ), "sounds/close.wav", false );
			}
			DirtyAll ();
		}
		if ( host ) host->CheckSolved ();
	}

	static ProgressionPuzzle *Current ()
	{
		SecurityPuzzleScreenInterface *si = SecurityPuzzleScreenInterface::Current ();
		if ( !si || !si->GetDef () || si->GetDef ()->kind != "progression" ) return NULL;
		return (ProgressionPuzzle *) si->GetPuzzle ();
	}

	static int Index ( Button *button )
	{
		int i = 0;
		char unused [32];
		sscanf ( button->name, "%31s %d", unused, &i );
		return i;
	}

	static void Box ( int x, int y, int w, int h, float r, float g, float b )
	{
		glColor4f ( r, g, b, 1.0f );
		glBegin ( GL_LINE_LOOP );
			glVertex2i ( x, y );
			glVertex2i ( x + w, y );
			glVertex2i ( x + w, y + h );
			glVertex2i ( x, y + h );
		glEnd ();
	}

	static void RowDraw ( Button *button, bool highlighted, bool clicked )
	{
		ProgressionPuzzle *p = Current ();
		if ( !p ) return;
		int i = Index ( button );
		if ( i < 0 || i >= p->count ) return;
		const RiSequence &s = p->seq[i];
		bool isactive = ( i == p->active && !p->solved[i] );

		clear_draw ( button->x, button->y, button->width, button->height );
		if ( isactive ) {
			glBegin ( GL_QUADS );
				RiPalColour ( RI_PAL_GLASSBOTTOM, 1.0f, 0.08f, 0.10f, 0.35f );
				glVertex2i ( button->x, button->y );
				glVertex2i ( button->x + button->width, button->y );
				RiPalColour ( RI_PAL_TRACK, 1.0f, 0.03f, 0.04f, 0.18f );
				glVertex2i ( button->x + button->width, button->y + button->height );
				glVertex2i ( button->x, button->y + button->height );
			glEnd ();
		}

		int ty = button->y + button->height / 2 + 4;
		char label [64];
		char num [16];
		snprintf ( num, sizeof ( num ), "%d", i + 1 );
		UtFormat ( label, sizeof ( label ), UT ( "security.progression.register", "REG {1}" ), num );
		if ( p->solved[i] ) glColor4f ( 0.3f, 1.0f, 0.3f, 1.0f ); else RiPalColour ( RI_PAL_LIGHT, 1.0f, 0.75f, 0.75f, 1.0f );
		GciDrawText ( button->x + 4, ty, label, HELVETICA_10 );

		int bx = button->x + 56;
		int bw = ( button->width - 60 ) / ( RI_SEQUENCE_SHOWN + 1 );
		for ( int k = 0; k <= RI_SEQUENCE_SHOWN; ++k ) {
			int x = bx + k * bw;
			char text [24];
			if ( k < RI_SEQUENCE_SHOWN ) {
				snprintf ( text, sizeof ( text ), "%ld", s.shown[k] );
				Box ( x + 2, button->y + 3, bw - 4, button->height - 6, 0.2f, 0.2f, 0.5f );
				glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
			}
			else if ( p->solved[i] ) {
				snprintf ( text, sizeof ( text ), "%ld", s.answer );
				Box ( x + 2, button->y + 3, bw - 4, button->height - 6, 0.3f, 1.0f, 0.3f );
				glColor4f ( 0.3f, 1.0f, 0.3f, 1.0f );
			}
			else {
				snprintf ( text, sizeof ( text ), "?" );
				if ( isactive ) Box ( x + 2, button->y + 3, bw - 4, button->height - 6, 0.6f, 0.85f, 1.0f );
				else            Box ( x + 2, button->y + 3, bw - 4, button->height - 6, 0.4f, 0.4f, 0.6f );
				RiPalColour ( RI_PAL_ACCENT, 1.0f, 0.6f, 0.85f, 1.0f );
			}
			GciDrawText ( x + 8, ty, text, HELVETICA_12 );
		}

		if ( highlighted && !p->solved[i] ) {
			RiPalColour ( RI_PAL_EDGE, 1.0f, 0.5f, 0.5f, 0.8f );
			border_draw ( button );
		}
	}

	static void RowClick ( Button *button )
	{
		ProgressionPuzzle *p = Current ();
		SecurityPuzzleScreenInterface *si = SecurityPuzzleScreenInterface::Current ();
		if ( !p || !si || !si->IsPlaying () ) return;
		if ( p->host && p->host->OfferToTool ( button->name ) ) return;
		int i = Index ( button );
		if ( i >= 0 && i < p->count && !p->solved[i] ) { p->active = i; p->DirtyAll (); }
	}

	static void ChoiceDraw ( Button *button, bool highlighted, bool clicked )
	{
		ProgressionPuzzle *p = Current ();
		if ( !p ) return;
		int c = Index ( button );
		int a = p->active;
		bool usable = a >= 0 && a < p->count && !p->solved[a];

		glBegin ( GL_QUADS );
			if ( clicked )          RiPalColour ( RI_PAL_LIGHT, 1.0f, 0.5f, 0.5f, 0.6f );
			else if ( highlighted ) RiPalColour ( RI_PAL_CORE, 1.0f, 0.2f, 0.2f, 0.5f );
			else                    RiPalColour ( RI_PAL_GLASSBOTTOM, 1.0f, 0.1f, 0.1f, 0.3f );
			glVertex2i ( button->x, button->y );
			glVertex2i ( button->x + button->width, button->y );
			RiPalColour ( RI_PAL_TRACK, 1.0f, 0.05f, 0.05f, 0.2f );
			glVertex2i ( button->x + button->width, button->y + button->height );
			glVertex2i ( button->x, button->y + button->height );
		glEnd ();
		RiPalColour ( RI_PAL_EDGE, 1.0f, 0.3f, 0.3f, 0.7f );
		border_draw ( button );

		if ( !usable ) return;
		char text [24];
		snprintf ( text, sizeof ( text ), "%ld", p->seq[a].choices[c] );
		glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
		GciDrawText ( button->x + button->width / 2 - 4 * (int) strlen ( text ), button->y + 16, text, HELVETICA_12 );
	}

	static void ChoiceClick ( Button *button )
	{
		ProgressionPuzzle *p = Current ();
		SecurityPuzzleScreenInterface *si = SecurityPuzzleScreenInterface::Current ();
		if ( !p || !si || !si->IsPlaying () ) return;
		if ( p->host && p->host->OfferToTool ( button->name ) ) return;
		int c = Index ( button );
		if ( c >= 0 && c < RI_SEQUENCE_CHOICES ) p->PlayerChoose ( c );
	}

private:
	RiPuzzleHost *host;
	int difficulty;
	int count;
	int strikes, maxstrikes;
	int active;
	bool solved [PG_MAX_REGISTERS];
	RiSequence seq [PG_MAX_REGISTERS];
	std::vector<std::string> rules;
	RiRng rng;
};

RI_REGISTER_PUZZLE_KIND ( "progression", ProgressionPuzzle );
