// ReImagined (HUBS): contract hubs. See hubs.h and docs/reimagined/HUBS.md.

#include <stdio.h>
#include <string.h>
#include <time.h>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "app/globals.h"
#include "app/miscutils.h"

#include "game/game.h"

#include "world/world.h"
#include "world/vlocation.h"
#include "world/player.h"
#include "world/rating.h"
#include "world/message.h"
#include "world/computer/computer.h"
#include "world/computer/computerscreen/computerscreen.h"
#include "world/computer/computerscreen/menuscreen.h"
#include "world/computer/computerscreen/bbsscreen.h"
#include "world/computer/computerscreen/genericscreen.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/generator/worldgenerator.h"

#include "interface/remoteinterface/remoteinterface.h"

#include "reimagined/core/hooks.h"
#include "reimagined/core/saveext.h"
#include "reimagined/localization/localization.h"
#include "reimagined/missions/hubs.h"

#include "mmgr.h"

static int  g_enabled  = 0;
static bool g_unlocked = false;

static std::map<std::string, int>   g_kinddefault;
static std::set<std::string>        g_black;            // fingerprints of black market contracts
static std::vector<RiBlackMarketExtension> g_extensions;

bool RiHubsEnabled () { return g_enabled != 0; }

// ---- tags ------------------------------------------------------------------------

static std::string Fingerprint ( const Mission *m )
{
    char type [16];
    snprintf ( type, sizeof ( type ), "%d|", m->TYPE );
    return std::string ( type ) + m->employer + "|" + m->description;
}

static void InitKindDefaults ()
{
    static bool done = false;
    if ( done ) return;
    done = true;
    // Vanilla and early kinds that are crimes, not jobs. Everything else is legal.
    static const char *black [] = {
        "changedata", "change_academic", "change_social", "change_criminal", "changeaccount", "frameuser",
        "removeuser", "removecomputer", "dns_redirect", "dns_blackout", "dns_destroy", NULL };
    for ( int i = 0; black [i]; ++i ) if ( !g_kinddefault.count ( black [i] ) ) g_kinddefault [black [i]] = RI_HUB_BLACK;
}

void RiMissionHubSetKindDefault ( const char *kindkey, int hub )
{
    if ( !kindkey || ( hub != RI_HUB_LEGAL && hub != RI_HUB_BLACK ) ) return;
    InitKindDefaults ();
    g_kinddefault [kindkey] = hub;
}

int RiMissionHubForKind ( const char *kindkey )
{
    InitKindDefaults ();
    if ( !kindkey ) return RI_HUB_LEGAL;
    std::map<std::string, int>::const_iterator it = g_kinddefault.find ( kindkey );
    return it == g_kinddefault.end () ? RI_HUB_LEGAL : it->second;
}

int RiHubFromName ( const char *name, int fallback )
{
    if ( !name ) return fallback;
    if ( strcmp ( name, "legal" ) == 0 ) return RI_HUB_LEGAL;
    if ( strcmp ( name, "black_market" ) == 0 || strcmp ( name, "black" ) == 0 ) return RI_HUB_BLACK;
    return fallback;
}

void RiMissionSetHub ( Mission *mission, int hub )
{
    if ( !mission ) return;
    if ( hub == RI_HUB_BLACK ) g_black.insert ( Fingerprint ( mission ) );
    else                       g_black.erase ( Fingerprint ( mission ) );
}

int RiMissionHub ( Mission *mission )
{
    if ( !mission ) return RI_HUB_LEGAL;
    return g_black.count ( Fingerprint ( mission ) ) ? RI_HUB_BLACK : RI_HUB_LEGAL;
}

// ---- views -------------------------------------------------------------------------

int RiHubCurrent ()
{
    if ( !RiHubsEnabled () ) return RI_HUB_ALL;
    if ( game && game->GetWorld () && game->GetWorld ()->GetPlayer () ) {
        VLocation *vl = game->GetWorld ()->GetPlayer ()->GetRemoteHost ();
        Computer *c = vl ? vl->GetComputer () : NULL;
        if ( c && strcmp ( c->name, RI_BLACKMARKET_NAME ) == 0 ) return RI_HUB_BLACK;
    }
    return RI_HUB_LEGAL;
}

static bool InHub ( Mission *m, int hub )
{
    return hub == RI_HUB_ALL || RiMissionHub ( m ) == hub;
}

int RiHubCount ( CompanyUplink *cu, int hub )
{
    if ( !cu ) return 0;
    int n = 0;
    for ( int i = 0; i < cu->missions.Size (); ++i )
        if ( InHub ( cu->missions.GetData ( i ), hub ) ) ++n;
    return n;
}

int RiHubRealIndex ( CompanyUplink *cu, int hub, int viewindex )
{
    if ( !cu || viewindex < 0 ) return -1;
    if ( hub == RI_HUB_ALL ) return viewindex < cu->missions.Size () ? viewindex : -1;
    int n = 0;
    for ( int i = 0; i < cu->missions.Size (); ++i ) {
        if ( !InHub ( cu->missions.GetData ( i ), hub ) ) continue;
        if ( n == viewindex ) return i;
        ++n;
    }
    return -1;
}

Mission *RiHubMission ( CompanyUplink *cu, int hub, int viewindex )
{
    int real = RiHubRealIndex ( cu, hub, viewindex );
    return real >= 0 ? cu->missions.GetData ( real ) : NULL;
}

const char *RiHubTitle ( int hub )
{
    if ( hub == RI_HUB_BLACK ) return UT ( "hubs.black.subject", "Subject (Black market)" );
    if ( hub == RI_HUB_LEGAL ) return UT ( "hubs.legal.subject", "Subject (Legal contracts)" );
    return UT ( "hubs.all.subject", "Subject" );
}

// ---- the black market server ----------------------------------------------------------

Computer *RiBlackMarket ()
{
    if ( !RiHubsEnabled () || !game || !game->GetWorld () ) return NULL;
    return game->GetWorld ()->GetComputer ( (char *) RI_BLACKMARKET_NAME );
}

bool RiBlackMarketUnlocked () { return g_unlocked; }

void RiBlackMarketRegisterExtension ( RiBlackMarketExtension fn )
{
    if ( fn ) g_extensions.push_back ( fn );
}

void RiBlackMarketAddService ( const char *caption, const char *tooltip, int screen )
{
    Computer *c = RiBlackMarket ();
    if ( !c ) return;
    MenuScreen *menu = (MenuScreen *) c->GetComputerScreen ( RI_HUB_SCREEN_MENU );
    if ( !menu ) return;
    for ( int i = 0; i < menu->NumOptions (); ++i )
        if ( menu->GetNextPage ( i ) == screen ) return;
    menu->AddOption ( (char *) caption, (char *) tooltip, screen );
}

static void RunExtensions ( Computer *c )
{
    for ( size_t i = 0; i < g_extensions.size (); ++i ) g_extensions [i] ( c );
}

static void CreateBlackMarket ()
{
    int x, y;
    WorldGenerator::GenerateValidMapPos ( x, y );
    game->GetWorld ()->CreateVLocation ( (char *) RI_BLACKMARKET_IP, x, y );
    game->GetWorld ()->CreateComputer ( (char *) RI_BLACKMARKET_NAME, (char *) "Uplink", (char *) RI_BLACKMARKET_IP );

    Computer *comp = game->GetWorld ()->GetComputer ( (char *) RI_BLACKMARKET_NAME );
    if ( !comp ) return;
    comp->SetIsTargetable ( false );

    MenuScreen *menu = new MenuScreen ();
    menu->SetMainTitle ( UT ( "hubs.black.title", "Underground Exchange" ) );
    menu->SetSubTitle ( UT ( "hubs.black.menu", "No names. No receipts." ) );
    menu->AddOption ( UT ( "hubs.black.contracts", "Contract board" ),
                      UT ( "hubs.black.contracts_tip", "Dirty jobs for agents who ask no questions" ), RI_HUB_SCREEN_BBS );
    comp->AddComputerScreen ( menu, RI_HUB_SCREEN_MENU );

    BBSScreen *bbs = new BBSScreen ();
    bbs->SetNextPage ( RI_HUB_SCREEN_MENU );
    bbs->SetContactPage ( RI_HUB_SCREEN_CONTACT );
    comp->AddComputerScreen ( bbs, RI_HUB_SCREEN_BBS );

    GenericScreen *gs = new GenericScreen ();
    gs->SetScreenType ( SCREEN_CONTACTSCREEN );
    gs->SetNextPage ( RI_HUB_SCREEN_BBS );
    comp->AddComputerScreen ( gs, RI_HUB_SCREEN_CONTACT );

    RunExtensions ( comp );
}

void RiBlackMarketUnlock ()
{
    if ( g_unlocked || !RiHubsEnabled () ) return;
    if ( !RiBlackMarket () ) return;
    g_unlocked = true;

    Message *msg = new Message ();
    msg->SetTo ( (char *) "PLAYER" );
    msg->SetFrom ( (char *) "ghost@darknet" );
    msg->SetSubject ( UT ( "hubs.black.mail_subject", "Work that doesn't go on the board" ) );
    msg->SetBody ( UT ( "hubs.black.mail_body",
        "You've been noticed, and not just by Uplink.\n\n"
        "The Uplink Mission list only carries what the corporations are happy to put their name to. "
        "Fraud, sabotage and worse is arranged somewhere else, and it pays accordingly.\n\n"
        "The address is attached. Don't share it, and don't expect Uplink to help you if it goes wrong.\n\n"
        "- A friend" ) );
    msg->GiveLink ( (char *) RI_BLACKMARKET_IP );
    msg->Send ();
}

void RiHubsOnNewWorld ()
{
    g_enabled = 1;
    g_unlocked = false;
    g_black.clear ();
    if ( !RiBlackMarket () ) CreateBlackMarket ();
}

// ---- upkeep -----------------------------------------------------------------------------

static void Hubs_Tick ()
{
    static int nextcheck = 0;
    if ( !RiHubsEnabled () || !game || !game->GetWorld () || !game->GetWorld ()->GetPlayer () ) return;
    int now = (int) time ( NULL );
    if ( now < nextcheck ) return;
    nextcheck = now + 2;

    if ( !g_unlocked && game->GetWorld ()->GetPlayer ()->rating.uplinkrating >= RI_HUB_UNLOCK_RATING )
        RiBlackMarketUnlock ();

    // Forget tags of contracts that are gone (accepted, taken, expired).
    if ( !g_black.empty () ) {
        CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
        if ( cu ) {
            std::set<std::string> alive;
            for ( int i = 0; i < cu->missions.Size (); ++i ) {
                Mission *m = cu->missions.GetData ( i );
                if ( !m ) continue;
                std::string f = Fingerprint ( m );
                if ( g_black.count ( f ) ) alive.insert ( f );
            }
            g_black.swap ( alive );
        }
    }
}
RI_REGISTER_TICK ( Hubs_Tick );

// ---- save extension -----------------------------------------------------------------------

static void WInt ( FILE *f, int v ) { fwrite ( &v, sizeof ( v ), 1, f ); }
static bool RInt ( FILE *f, int &v ) { return fread ( &v, sizeof ( v ), 1, f ) == 1; }

static void Hubs_Save ( FILE *f )
{
    WInt ( f, g_enabled ? 1 : 0 );
    WInt ( f, g_unlocked ? 1 : 0 );
    WInt ( f, (int) g_black.size () );
    for ( std::set<std::string>::const_iterator it = g_black.begin (); it != g_black.end (); ++it ) {
        WInt ( f, (int) it->size () );
        fwrite ( it->data (), 1, it->size (), f );
    }
}

static bool Hubs_Load ( FILE *f, int /*version*/ )
{
    int enabled, unlocked, n;
    if ( !RInt ( f, enabled ) || !RInt ( f, unlocked ) || !RInt ( f, n ) || n < 0 || n > 100000 ) return false;
    std::set<std::string> black;
    for ( int i = 0; i < n; ++i ) {
        int len;
        if ( !RInt ( f, len ) || len < 0 || len > 4096 ) return false;
        std::string s ( (size_t) len, '\0' );
        if ( len > 0 && fread ( &s [0], 1, (size_t) len, f ) != (size_t) len ) return false;
        black.insert ( s );
    }
    g_enabled = enabled ? 1 : 0;
    g_unlocked = unlocked != 0;
    g_black.swap ( black );
    return true;
}

static void Hubs_Reset ()
{
    g_enabled = 0;
    g_unlocked = false;
    g_black.clear ();
}

RI_REGISTER_SAVE_EXTENSION ( "HUBS.state", 1, Hubs_Save, Hubs_Load, Hubs_Reset );
