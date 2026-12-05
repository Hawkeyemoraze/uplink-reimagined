// ReImagined (C7): Update_Implant, engine side. Rules in c7rules.h, design in
// docs/reimagined/design/C7_CYBERCRIME.md section 4.
//
// A shipped implant gives the player a backdoor account (security level 1) on one system of each
// customer company: an ordinary record in the system's record bank, so it behaves like any other
// login, and closing it is just removing the record.

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "app/globals.h"
#include "app/miscutils.h"
#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/vlocation.h"
#include "world/company/company.h"
#include "world/computer/computer.h"
#include "world/computer/recordbank.h"
#include "world/generator/namegenerator.h"
#include "world/generator/numbergenerator.h"

#include "reimagined/core/saveext.h"
#include "reimagined/localization/localization.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/heat/heat.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/world/worldstate.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/c7/c7rules.h"
#include "reimagined/c7/c7game.h"

// Pentest feature: an attack on a company the player recently audited raises its suspicion.
#if defined(__has_include)
#if __has_include("reimagined/pentest/pentest.h")
#include "reimagined/pentest/pentest.h"
#define RI_C7_PENTEST(company) RiPentestOnPlayerAttack ( company )
#endif
#endif
#ifndef RI_C7_PENTEST
#define RI_C7_PENTEST(company) ((void) 0)
#endif

#include "mmgr.h"

#define RI_IMPLANT_LOG_TEXT "Build signed with unknown key"      // matched, not translated

static const char *From () { return UT ( "reimagined.c7.imp_from", "Update Implant" ); }

static bool IsVendor ( const char *company )
{
    const RiMktCompany *m = RiMarketGet ().Find ( company );
    return m && m->sector == RI_SECTOR_TECH && m->IsTrading ();
}

// ---- plant --------------------------------------------------------------------------

int RiImplantCheckTarget ( float version, std::string *name )
{
    RiC7LoadTuning ();
    Computer *comp;
    int r = RiC7ConnectedAdmin ( &comp );
    if ( name ) *name = comp ? comp->companyname : "";
    if ( r != RI_C7_OK ) return r;
    if ( comp->TYPE != COMPUTER_TYPE_INTERNALSERVICESMACHINE || RiC7ProtectedCompany ( comp->companyname ) || !IsVendor ( comp->companyname ) ) return RI_C7_BADTARGET;
    const std::vector<RiImplant> &all = RiC7Get ().implants;
    for ( size_t i = 0; i < all.size (); ++i )
        if ( !all [i].shipped && all [i].vendor == comp->companyname ) return RI_C7_EXISTS;
    if ( RiImplantCountActive () >= RiImplantMax ( RiC7Tier ( version, 2 ) ) ) return RI_C7_LIMIT;
    return RI_C7_OK;
}

int RiImplantPlant ( float version )
{
    int r = RiImplantCheckTarget ( version, NULL );
    if ( r != RI_C7_OK ) return r;
    Computer *comp = game->GetWorld ()->GetPlayer ()->GetRemoteHost ()->GetComputer ();
    RiImplant m;
    m.vendor = comp->companyname; m.ip = comp->ip; m.tier = RiC7Tier ( version, 2 ); m.days = 0;
    m.shipped = false; m.customers = 0; m.found = 0; m.sold = false; m.exposed = false;
    RiC7Get ().implants.push_back ( m );
    RiC7LeaveLog ( comp, RI_IMPLANT_LOG_TEXT );
    RiStatAdd ( "c7.implant_planted" );
    RI_C7_PENTEST ( comp->companyname );

    char subject [128], body [512];
    UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.imp_planted_subject", "Implant waiting in {1}'s build" ), m.vendor.c_str () );
    UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7.imp_planted_body",
               "Your code is in {1}'s next update, due in about {2} days. Until it ships it can be found.\n\n"
               "Delete the log on {3}, or a discovery leads straight to you." ),
               m.vendor.c_str (), UtArg ( RiImplantIncubation ( m.tier ) ), comp->name );
    RiC7Mail ( From (), subject, body );
    return RI_C7_OK;
}

// ---- shipping -----------------------------------------------------------------------

static std::string OpenBackdoor ( Computer *comp )
{
    char username [16];
    UplinkSnprintf ( username, sizeof ( username ), "upd_%c%c%c%c", 'a' + NumberGenerator::RandomNumber ( 26 ), 'a' + NumberGenerator::RandomNumber ( 26 ),
                     'a' + NumberGenerator::RandomNumber ( 26 ), 'a' + NumberGenerator::RandomNumber ( 26 ) );
    char *password = NameGenerator::GeneratePassword ();
    Record *record = new Record ();
    record->AddField ( (char *) RECORDBANK_NAME, username );
    record->AddField ( (char *) RECORDBANK_PASSWORD, password );
    record->AddField ( (char *) RECORDBANK_SECURITY, (char *) "1" );
    comp->recordbank.AddRecord ( record );

    char code [128];
    Computer::GenerateAccessCode ( username, password, code, sizeof ( code ) );
    Player *p = game->GetWorld ()->GetPlayer ();
    p->GiveLink ( comp->ip );
    p->GiveCode ( comp->ip, code );
    return std::string ( comp->ip ) + "|" + username;
}

static void CloseBackdoor ( const std::string &door )
{
    size_t bar = door.find ( '|' );
    if ( bar == std::string::npos ) return;
    Computer *comp = RiC7ComputerAt ( door.substr ( 0, bar ).c_str () );
    if ( !comp ) return;
    std::string user = door.substr ( bar + 1 );
    for ( int i = comp->recordbank.records.Size () - 1; i >= 0; --i ) {
        if ( !comp->recordbank.records.ValidIndex ( i ) ) continue;
        Record *r = comp->recordbank.records.GetData ( i );
        char *name = r ? r->GetField ( (char *) RECORDBANK_NAME ) : NULL;
        if ( name && user == name ) { delete r; comp->recordbank.records.RemoveData ( i ); }
    }
}

static void Ship ( RiImplant &m )
{
    // one target system per customer company: listed, trading, not the vendor, not protected
    DArray <Computer *> *all = game->GetWorld ()->computers.ConvertToDArray ();
    std::vector<std::string> companies;
    std::vector<Computer *> pick;
    for ( int i = 0; i < all->Size (); ++i ) {
        if ( !all->ValidIndex ( i ) ) continue;
        Computer *c = all->GetData ( i );
        if ( !c || !c->isrunning || !c->istargetable ) continue;
        if ( !( c->TYPE & ( COMPUTER_TYPE_INTERNALSERVICESMACHINE | COMPUTER_TYPE_CENTRALMAINFRAME ) ) ) continue;
        if ( m.vendor == c->companyname || RiC7ProtectedCompany ( c->companyname ) || !RiWorldCompanyIsTrading ( c->companyname ) ) continue;
        bool seen = false;
        for ( size_t k = 0; k < companies.size (); ++k ) if ( companies [k] == c->companyname ) { seen = true; break; }
        if ( seen ) continue;
        companies.push_back ( c->companyname );
        pick.push_back ( c );
    }
    delete all;

    int want = RiImplantCustomers ( m.tier, NumberGenerator::RandomNumber ( 1000 ) );
    std::string list;
    m.doors.clear ();
    while ( (int) m.doors.size () < want && !pick.empty () ) {
        int at = NumberGenerator::RandomNumber ( (int) pick.size () );
        Computer *c = pick [at];
        pick.erase ( pick.begin () + at );
        m.doors.push_back ( OpenBackdoor ( c ) );
        list += std::string ( "  " ) + c->companyname + ": " + c->name + " (" + c->ip + ")\n";
    }
    m.shipped = true;
    m.customers = (int) m.doors.size ();
    m.days = 0;
    RiStatAdd ( "c7.implant_shipped" );
    RiStatMax ( "c7.implant_most_customers", m.customers );

    char subject [128], body [2048];
    UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.imp_shipped_subject", "{1} shipped its update: {2} backdoors open" ), m.vendor.c_str (), UtArg ( m.customers ) );
    UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7.imp_shipped_body",
               "Customers that installed {1}'s update now have an account for you with administrator access. "
               "The systems are in your links and the logins are saved.\n\n{2}\n"
               "Each backdoor can be found and closed. You can sell the list once: run Update_Implant while not connected and click the bar." ),
               m.vendor.c_str (), list.c_str () );
    RiC7Mail ( From (), subject, body );
}

// ---- daily --------------------------------------------------------------------------

static void Found ( const RiImplant &m )
{
    Computer *comp = RiC7ComputerAt ( m.ip.c_str () );
    bool traced = comp && RiC7HasLog ( comp, RI_IMPLANT_LOG_TEXT );
    const RiC7Tuning &t = RiC7Tune ();
    char subject [128], body [512];
    if ( traced ) {
        RiC7CorpHeat ( m.vendor.c_str (), t.implantHeatTraced, "implant traced" );
        RiHeatAdd ( "feds", t.implantHeatTracedFeds, "implant traced" );
        char reason [160];
        UtFormat ( reason, sizeof ( reason ), UT ( "reimagined.c7.imp_fine_reason", "You tampered with the software build on our system {1}." ), comp->name );
        RiC7Fine ( m.vendor.c_str (), t.implantFinePerTier * m.tier, reason );
        UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.imp_traced_subject", "Implant at {1} traced to you" ), m.vendor.c_str () );
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7.imp_traced_body", "{1}'s engineers found your code before the update shipped, and the log you left on {2}. A fine has been issued." ),
                   m.vendor.c_str (), comp->name );
        RiStatAdd ( "c7.implant_traced" );
    }
    else {
        RiC7CorpHeat ( m.vendor.c_str (), t.implantHeatLost, "implant found" );
        UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.imp_lost_subject", "Implant at {1} found" ), m.vendor.c_str () );
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7.imp_lost_body", "{1}'s engineers found your code before the update shipped and removed it. Nothing leads back to you." ), m.vendor.c_str () );
    }
    RiStatAdd ( "c7.implant_found" );
    RiC7Mail ( From (), subject, body );
}

static void Expose ( RiImplant &m )
{
    m.exposed = true;
    RiC7CorpHeat ( m.vendor.c_str (), RiC7Tune ().implantHeatExposed, "implant exposed" );
    RiMarketGet ().ApplyShock ( m.vendor.c_str (), RI_SHOCK_BAD_NEWS, 0.7, true, false );
    char headline [128], story [512];
    UtFormat ( headline, sizeof ( headline ), UT ( "reimagined.c7.news_implant_head", "Update from {1} was compromised" ), m.vendor.c_str () );
    UtFormat ( story, sizeof ( story ), UT ( "reimagined.c7.news_implant_body", "{1} has admitted that a recent software update carried hidden code that opened its customers' systems to an outsider. Customers are checking their systems." ), m.vendor.c_str () );
    RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, m.vendor.c_str (), headline, story );
}

static void ImplantDaily ()
{
    std::vector<RiImplant> &all = RiC7Get ().implants;
    float knob = RiDiff ( "c7_discovery" );
    int doorChance = (int) ( RiC7Tune ().implantBackdoorFound * 10.0f * knob + 0.5f );
    for ( int i = (int) all.size () - 1; i >= 0; --i ) {
        RiImplant &m = all [i];
        m.days += 1;
        if ( !m.shipped ) {
            if ( NumberGenerator::RandomNumber ( 1000 ) < RiImplantDiscovery ( m.tier, knob ) ) {
                RiImplant copy = m;
                all.erase ( all.begin () + i );
                Found ( copy );
                continue;
            }
            if ( m.days >= RiImplantIncubation ( m.tier ) ) Ship ( m );
            continue;
        }
        int closed = 0;
        for ( int d = (int) m.doors.size () - 1; d >= 0; --d ) {
            if ( NumberGenerator::RandomNumber ( 1000 ) >= doorChance ) continue;
            CloseBackdoor ( m.doors [d] );
            m.doors.erase ( m.doors.begin () + d );
            ++m.found; ++closed;
        }
        if ( RiImplantShouldExpose ( m ) ) Expose ( m );
        if ( closed > 0 && !m.exposed ) {
            char subject [128], body [256];
            UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.c7.imp_closed_subject", "{1} backdoor(s) from {2} closed" ), UtArg ( closed ), m.vendor.c_str () );
            UtFormat ( body, sizeof ( body ), UT ( "reimagined.c7.imp_closed_body", "Customers found and removed {1} of the backdoors from {2}'s update. {3} remain open." ),
                       UtArg ( closed ), m.vendor.c_str (), UtArg ( (int) m.doors.size () ) );
            RiC7Mail ( From (), subject, body );
        }
        if ( RiImplantFinished ( m ) ) all.erase ( all.begin () + i );
    }
}

RI_C7_DAILY ( ImplantDaily );

int RiImplantSweep ( const char *company )
{
    std::vector<RiImplant> &all = RiC7Get ().implants;
    int found = 0;
    for ( int i = (int) all.size () - 1; i >= 0; --i ) {
        RiImplant &m = all [i];
        if ( !company || m.vendor != company ) continue;
        if ( !m.shipped ) {
            RiImplant copy = m;
            all.erase ( all.begin () + i );
            Found ( copy );
            ++found;
            continue;
        }
        for ( int d = (int) m.doors.size () - 1; d >= 0; --d ) {
            CloseBackdoor ( m.doors [d] );
            m.doors.erase ( m.doors.begin () + d );
            ++m.found; ++found;
        }
        if ( RiImplantFinished ( m ) ) all.erase ( all.begin () + i );
    }
    return found;
}

// ---- selling ------------------------------------------------------------------------

int RiImplantSellable ()
{
    const std::vector<RiImplant> &all = RiC7Get ().implants;
    for ( size_t i = 0; i < all.size (); ++i )
        if ( all [i].shipped && !all [i].sold && !all [i].exposed && !all [i].doors.empty () )
            return RiImplantSaleValue ( (int) all [i].doors.size (), RiC7PayKnob () );
    return 0;
}

int RiImplantSell ()
{
    std::vector<RiImplant> &all = RiC7Get ().implants;
    for ( size_t i = 0; i < all.size (); ++i ) {
        RiImplant &m = all [i];
        if ( !m.shipped || m.sold || m.exposed || m.doors.empty () ) continue;
        int credits = RiImplantSaleValue ( (int) m.doors.size (), RiC7PayKnob () );
        m.sold = true;
        char reason [96];
        UtFormat ( reason, sizeof ( reason ), UT ( "reimagined.c7.imp_sale_reason", "Access list: {1} customers" ), m.vendor.c_str () );
        RiC7Pay ( credits, reason, "supplychain" );
        RiStatAdd ( "c7.implant_sale_credits", credits );
        // buyers use the doors: they are found twice as fast from now on, modelled as one closing at once
        if ( !m.doors.empty () ) { CloseBackdoor ( m.doors.back () ); m.doors.pop_back (); ++m.found; }
        if ( RiImplantShouldExpose ( m ) ) Expose ( m );
        if ( RiImplantFinished ( m ) ) all.erase ( all.begin () + i );
        return credits;
    }
    return 0;
}

std::string RiImplantSummary ()
{
    const std::vector<RiImplant> &all = RiC7Get ().implants;
    int waiting = 0, open = 0;
    for ( size_t i = 0; i < all.size (); ++i ) { if ( all [i].shipped ) open += (int) all [i].doors.size (); else ++waiting; }
    char text [128];
    UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.imp_summary", "{1} waiting, {2} backdoor(s) open" ), UtArg ( waiting ), UtArg ( open ) );
    return text;
}

// ---- save ---------------------------------------------------------------------------

static void Imp_Save ( FILE *f )              { RiC7SaveSupply ( f ); }
static bool Imp_Load ( FILE *f, int version ) { return RiC7LoadSupply ( f, version ); }
static void Imp_Reset ()                      { RiC7Get ().implants.clear (); }
static bool Imp_ShouldSave ()                 { return !RiC7Get ().implants.empty (); }

static RiSaveExtRegistrar g_impReg ( "C7.supply", 1, Imp_Save, Imp_Load, Imp_Reset, Imp_ShouldSave );
