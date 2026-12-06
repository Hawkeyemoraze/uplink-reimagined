// ReImagined: B2 Security v2 systems, game side. See securityv2.h.

#include "stdafx.h"

#include <stdio.h>
#include <string.h>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/globals.h"
#include "app/serialise.h"

#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "world/computer/computer.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/computer/computerscreen/highsecurityscreen.h"
#include "world/computer/computerscreen/menuscreen.h"
#include "world/computer/computerscreen/passwordscreen.h"
#include "world/computer/computerscreen/useridscreen.h"
#include "world/generator/numbergenerator.h"

#include "reimagined/core/saveext.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/localization/localization.h"
#include "reimagined/security/puzzlescreen.h"
#include "reimagined/security/securityv2.h"
#include "reimagined/security/securityv2_ids.h"
#include "reimagined/stats/lifestats.h"

#include "mmgr.h"

// securitydefs.cpp keeps its own copy of these numbers (it has no game headers).
static_assert ( COMPUTER_TYPE_PUBLICACCESSSERVER == 1 && COMPUTER_TYPE_INTERNALSERVICESMACHINE == 2 &&
                COMPUTER_TYPE_CENTRALMAINFRAME == 4 && COMPUTER_TYPE_PUBLICBANKSERVER == 8 &&
                COMPUTER_TYPE_PERSONALCOMPUTER == 16 && COMPUTER_TYPE_VOICEPHONESYSTEM == 32 &&
                COMPUTER_TYPE_LAN == 64, "securitydefs.cpp computer type values are out of date" );

#define HIGHSECURITY_MAX_SYSTEMS   5        // what fits on the vanilla high-security screen layout


// ---- Puzzle kind registry ----------------------------------------------------

static std::map<std::string, RiPuzzleFactory> &Kinds ()
{
	static std::map<std::string, RiPuzzleFactory> kinds;
	return kinds;
}

bool RiRegisterPuzzleKind ( const char *kind, RiPuzzleFactory factory )
{
	if ( !kind || !*kind || !factory ) return false;
	if ( Kinds ().count ( kind ) ) {
		printf ( "ReImagined registry warning: puzzle kind '%s' registered twice\n", kind );
		return false;
	}
	Kinds () [kind] = factory;
	return true;
}

bool RiHasPuzzleKind ( const char *kind )
{
	return kind && Kinds ().count ( kind ) > 0;
}

RiPuzzle *RiCreatePuzzle ( const char *kind )
{
	if ( !RiHasPuzzleKind ( kind ) ) return NULL;
	return Kinds () [kind] ();
}


// ---- Data --------------------------------------------------------------------

static bool g_loaded = false;

static void SecurityFileFn ( const RiJson &root, const std::string &source, int, void * )
{
	std::vector<std::string> warnings;
	RiSecDefsApplyFile ( root, source, warnings );
}

void RiSecurityV2EnsureLoaded ()
{
	if ( g_loaded ) return;
	g_loaded = true;
	RiSecDefsClear ();
	int files = RiForEachDataFile ( "data/security/", SecurityFileFn, NULL );
	for ( int i = 0; i < RiSecDefCount (); ++i ) {
		const RiSecSystemDef *def = RiSecDefAt ( i );
		if ( !RiHasPuzzleKind ( def->kind.c_str () ) )
			printf ( "DATA : security system \"%s\" uses unknown kind \"%s\"; it will not be placed\n",
			         def->id.c_str (), def->kind.c_str () );
	}
	printf ( "DATA : loaded %d security system(s) from %d file(s)\n", RiSecDefCount (), files );
}

const RiSecSystemDef *RiSecurityV2Def ( const SecurityPuzzleScreen *screen )
{
	if ( !screen ) return NULL;
	RiSecurityV2EnsureLoaded ();
	return RiSecDefFind ( screen->systemid );
}


// ---- Saved state: is placement on for this game? -------------------------------

static int          g_enabled = 0;          // 1 for games started with Security v2
static unsigned int g_salt    = 0;          // per game, so placement differs between games

static void SecV2_Save ( FILE *file )
{
	fwrite ( &g_enabled, sizeof ( g_enabled ), 1, file );
	fwrite ( &g_salt,    sizeof ( g_salt ),    1, file );
}

static bool SecV2_Load ( FILE *file, int )
{
	if ( !FileReadData ( &g_enabled, sizeof ( g_enabled ), 1, file ) ) return false;
	if ( !FileReadData ( &g_salt,    sizeof ( g_salt ),    1, file ) ) return false;
	return true;
}

static void SecV2_Reset ()
{
	g_enabled = 0;      // saves from before B2 have no block: leave their computers alone
	g_salt = 0;
}

RI_REGISTER_SAVE_EXTENSION ( "B2.security", 1, SecV2_Save, SecV2_Load, SecV2_Reset );

void RiSecurityV2OnNewGame ()
{
	g_enabled = 1;
	g_salt = 0;
	for ( int i = 0; i < 4; ++i )
		g_salt = ( g_salt << 8 ) | (unsigned int) NumberGenerator::RandomNumber ( 256 );
	if ( !g_salt ) g_salt = 0x5EC2u;
}


// ---- Placement -----------------------------------------------------------------

static unsigned int Hash ( unsigned int salt, const char *a, const char *b, unsigned int extra )
{
	unsigned int h = 2166136261u ^ salt;
	for ( const char *p = a; p && *p; ++p ) { h ^= (unsigned char) *p; h *= 16777619u; }
	h ^= '|'; h *= 16777619u;
	for ( const char *p = b; p && *p; ++p ) { h ^= (unsigned char) *p; h *= 16777619u; }
	h ^= extra; h *= 16777619u;
	h ^= h >> 15;
	return h;
}

static void CopyTruncated ( char *dst, size_t size, const char *src )
{
	snprintf ( dst, size, "%s", src ? src : "" );
}

static bool HasSystem ( Computer *comp, const char *id )
{
	for ( int i = 0; i < comp->screens.Size (); ++i ) {
		if ( !comp->screens.ValidIndex ( i ) ) continue;
		ComputerScreen *cs = comp->screens.GetData ( i );
		if ( cs && cs->GetOBJECTID () == OID_RI_SECURITYPUZZLESCREEN &&
		     strcmp ( ((SecurityPuzzleScreen *) cs)->systemid, id ) == 0 )
			return true;
	}
	return false;
}

static bool CompanyListed ( const std::vector<std::string> &list, const char *company )
{
	for ( size_t i = 0; i < list.size (); ++i )
		if ( list[i] == company ) return true;
	return false;
}

static SecurityPuzzleScreen *NewPuzzleScreen ( const RiSecSystemDef &def, const ComputerScreen *like, int mode, int difficulty )
{
	SecurityPuzzleScreen *ps = new SecurityPuzzleScreen ();
	char key [128];
	char text [SIZE_COMPUTERSCREEN_SUBTITLE];
	CopyTruncated ( text, sizeof ( text ), like->maintitle );
	ps->SetMainTitle ( text );
	snprintf ( key, sizeof ( key ), "security.%s.title", def.id.c_str () );
	CopyTruncated ( text, sizeof ( text ), UT ( key, def.title.c_str () ) );
	ps->SetSubTitle ( text );
	ps->SetSystem ( def.id.c_str () );
	ps->SetMode ( mode );
	ps->SetDifficulty ( difficulty );
	return ps;
}

static int InstallHighSecurity ( Computer *comp, const RiSecSystemDef &def, int difficulty )
{
	int added = 0;
	int count = comp->screens.Size ();          // only the screens that were there before
	for ( int i = 0; i < count; ++i ) {
		if ( !comp->screens.ValidIndex ( i ) ) continue;
		ComputerScreen *cs = comp->screens.GetData ( i );
		if ( !cs || cs->GetOBJECTID () != OID_HIGHSECURITYSCREEN ) continue;
		HighSecurityScreen *hs = (HighSecurityScreen *) cs;
		if ( hs->systems.Size () >= HIGHSECURITY_MAX_SYSTEMS ) continue;

		SecurityPuzzleScreen *ps = NewPuzzleScreen ( def, hs, RI_SECV2_MODE_HIGHSECURITY, difficulty );
		ps->SetNextPage ( i );
		ps->SetReturnPage ( i );
		int index = comp->AddComputerScreen ( ps );

		char key [128];
		char caption [SIZE_MENUSCREENOPTION_CAPTION];
		snprintf ( key, sizeof ( key ), "security.%s.name", def.id.c_str () );
		CopyTruncated ( caption, sizeof ( caption ), UT ( key, def.name.c_str () ) );
		hs->AddSystem ( caption, index );
		++added;
	}
	return added;
}

static int InstallAfterLogin ( Computer *comp, const RiSecSystemDef &def, int difficulty )
{
	// The first password or user-id screen that leads somewhere.
	for ( int i = 0; i < comp->screens.Size (); ++i ) {
		if ( !comp->screens.ValidIndex ( i ) ) continue;
		ComputerScreen *cs = comp->screens.GetData ( i );
		if ( !cs ) continue;
		int *target = NULL;
		if ( cs->GetOBJECTID () == OID_PASSWORDSCREEN ) target = &((PasswordScreen *) cs)->nextpage;
		else if ( cs->GetOBJECTID () == OID_USERIDSCREEN ) target = &((UserIDScreen *) cs)->nextpage;
		if ( !target || *target < 0 ) continue;

		SecurityPuzzleScreen *ps = NewPuzzleScreen ( def, cs, RI_SECV2_MODE_AFTERLOGIN, difficulty );
		ps->SetNextPage ( *target );
		ps->SetReturnPage ( -1 );
		*target = comp->AddComputerScreen ( ps );
		return 1;
	}
	return 0;
}

// ReImagined: the target of a starter job (minimum rating 2 or less, on the Uplink board or already
// taken) never gets a puzzle: the starting tools cannot pass one, and the original game picked
// these targets for being easy (GetRandomLowSecurityComputer).
static bool IsStarterTarget ( Computer *comp )
{
	if ( !game || !game->GetWorld () ) return false;
	CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
	if ( cu ) for ( int i = 0; i < cu->missions.Size (); ++i ) {
		Mission *m = cu->missions.GetData ( i );
		if ( m && m->minuplinkrating <= 2 && strcmp ( m->completionA, comp->ip ) == 0 ) return true;
	}
	Player *pl = game->GetWorld ()->GetPlayer ();
	if ( pl ) for ( int i = 0; i < pl->missions.Size (); ++i ) {
		Mission *m = pl->missions.GetData ( i );
		if ( m && m->minuplinkrating <= 2 && strcmp ( m->completionA, comp->ip ) == 0 ) return true;
	}
	return false;
}

int RiSecurityV2Install ( Computer *comp, bool force )
{
	if ( !comp ) return 0;
	if ( !force && !g_enabled ) return 0;
	if ( !force && IsStarterTarget ( comp ) ) return 0;		// ReImagined: starter jobs stay passable with the starting kit
	RiSecurityV2EnsureLoaded ();

	int added = 0;
	for ( int d = 0; d < RiSecDefCount (); ++d ) {
		const RiSecSystemDef &def = *RiSecDefAt ( d );
		if ( !RiHasPuzzleKind ( def.kind.c_str () ) ) continue;
		if ( HasSystem ( comp, def.id.c_str () ) ) continue;

		for ( size_t p = 0; p < def.placements.size (); ++p ) {
			const RiSecPlacement &pl = def.placements[p];
			if ( !( comp->TYPE & pl.computertypes ) ) continue;
			if ( !pl.companies.empty () && !CompanyListed ( pl.companies, comp->companyname ) ) continue;
			if ( CompanyListed ( pl.excludecompanies, comp->companyname ) ) continue;

			// First matching rule decides, deterministically for this game.
			unsigned int h = Hash ( g_salt, comp->ip, def.id.c_str (), (unsigned int) p );
			if ( (int) ( h % 100 ) < pl.chance ) {
				int span = pl.difficultymax - pl.difficultymin + 1;
				int difficulty = pl.difficultymin + (int) ( ( h / 100 ) % (unsigned int) span );
				int n = pl.mode == RI_SECV2_MODE_AFTERLOGIN ? InstallAfterLogin ( comp, def, difficulty )
				                                            : InstallHighSecurity ( comp, def, difficulty );
				if ( n > 0 )
					printf ( "Security v2: placed \"%s\" (difficulty %d) on %s (%s)\n",
					         def.id.c_str (), difficulty, comp->name, comp->ip );
				added += n;
			}
			break;
		}
	}
	return added;
}

void RiSecurityV2OnPlayerConnect ( Computer *comp )
{
	RiSecurityV2Install ( comp, false );
}


// ---- Trace ---------------------------------------------------------------------

void RiSecurityV2TraceIfMonitored ( Computer *comp )
{
	if ( !comp || !comp->security.IsRunning_Monitor () ) return;
	game->GetWorld ()->GetPlayer ()->GetConnection ()->BeginTrace ();
}

void RiSecurityV2TracePenalty ( Computer *comp, int seconds )
{
	if ( !comp || seconds <= 0 || comp->tracespeed < 0 ) return;
	Connection *connection = game->GetWorld ()->GetPlayer ()->GetConnection ();
	if ( !connection->TraceInProgress () ) {
		connection->BeginTrace ();
		return;
	}
	Date *now = &(game->GetWorld ()->date);
	connection->nexttrace.AdvanceSecond ( -seconds );
	if ( connection->nexttrace.Before ( now ) ) connection->nexttrace.SetDate ( now );
}
