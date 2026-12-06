// ReImagined (C8): dirty-money ledger, game side. See dirtymoney.h.

#include <stdio.h>
#include <string.h>

#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/company/mission.h"
#include "world/generator/numbergenerator.h"

#include "reimagined/location/locbonus.h"
#include "reimagined/c8/c8_game.h"
#include "reimagined/c8/c8_ids.h"
#include "reimagined/c8/dirtymoney.h"
#include "reimagined/core/notifyregistry.h"
#include "reimagined/core/saveext.h"
#include "reimagined/core/saveio.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/heat/heat.h"
#include "reimagined/localization/localization.h"
#include "reimagined/missions/missionhooks.h"
#include "reimagined/stats/lifestats.h"

#include "mmgr.h"

#define TUMBLER_PROGRAM "Crypto_Tumbler"

static RiDirtyLedger g_ledger;

RiDirtyLedger &RiDirtyGetLedger () { return g_ledger; }

int RiDirtyBalance ()
{
    return (int) g_ledger.dirty;
}

static double HeatKnob () { return RiDiff ( "c8_dirty_heat" ); }

// Auto mode: an installed V2+ tumbler takes what its daily cap allows. Returns the
// amount it laundered (the fee is already charged).
static long long AutoTumble ( long long credits )
{
    if ( !g_ledger.autoTumble ) return 0;
    int version = (int) RiC8InstalledVersion ( TUMBLER_PROGRAM );
    const RiC8Tuning &t = RiC8GetTuning ();
    if ( version < 1 || !t.tumbler [( version > RI_TUMBLER_VERSIONS ? RI_TUMBLER_VERSIONS : version ) - 1].autoMode ) return 0;

    long long today = RiC8DayNow ();
    long long amount = RiTumblerAllowance ( t, g_ledger, version, credits, today );
    if ( amount <= 0 ) return 0;
    long long fee = RiTumblerFee ( t, version, amount ); fee = (long long) ( fee * RiLocMult ( "launder_fee" ) + 0.5 );   // ReImagined: starting location
    if ( fee > RiC8PlayerBalance () ) return 0;

    g_ledger.dirty += amount;           // through the ledger, so the cap and batch bookkeeping are shared
    RiTumblerLaunder ( t, g_ledger, version, amount, RiC8HourNow (), today );
    game->GetWorld ()->GetPlayer ()->ChangeBalance ( (int) -fee, (char *) UT ( "reimagined.c8.tumbler_fee", "Crypto tumbler fee" ) );
    RiStatAdd ( "c8.tumbler_fees", fee );
    return amount;
}

void RiDirtyIncome ( int credits, const char *source )
{
    if ( credits <= 0 || !RiC8GameUp () ) return;
    const RiC8Tuning &t = RiC8GetTuning ();

    g_ledger.receivedTotal += credits;
    RiStatAdd ( "c8.dirty_received", credits );

    long long rest = credits - AutoTumble ( credits );
    if ( rest > 0 ) {
        g_ledger.dirty += rest;
        double heat = RiDirtyReceiptHeat ( t, rest, HeatKnob () );
        if ( heat > 0 ) RiHeatAdd ( "feds", heat, source && source [0] ? source : "dirty money" );
    }
    RiDirtyClampToBalance ( g_ledger, RiC8PlayerBalance () );
}

void RiDirtyDaily ()
{
    if ( !RiC8GameUp () ) return;
    RiDirtyClampToBalance ( g_ledger, RiC8PlayerBalance () );
    double heat = RiDirtyDailyHeat ( RiC8GetTuning (), g_ledger.Exposure (), HeatKnob () );
    if ( heat > 0 ) RiHeatAdd ( "feds", heat, "unlaundered money" );
}

static RiDirtyLeadBoostFn g_leadBoost = NULL;
void RiDirtySetLeadBoost ( RiDirtyLeadBoostFn fn ) { g_leadBoost = fn; }

void RiDirtyHourly ()
{
    if ( !RiC8GameUp () || g_ledger.pending.empty () ) return;
    const RiC8Tuning &t = RiC8GetTuning ();

    // The lead chance belongs to the tumbler version that is installed when the batch settles.
    int version = (int) RiC8InstalledVersion ( TUMBLER_PROGRAM );
    if ( version < 1 ) version = 1;
    if ( version > RI_TUMBLER_VERSIONS ) version = RI_TUMBLER_VERSIONS;

    double boost = g_leadBoost ? g_leadBoost () : 1.0;      // read before the batches leave the books
    long long settled = 0;
    int n = RiTumblerSettle ( g_ledger, RiC8HourNow (), &settled );
    if ( n <= 0 ) return;
    RiStatAdd ( "c8.laundered", settled );

    bool lead = false;
    for ( int i = 0; i < n; ++i )
        if ( NumberGenerator::RandomUniformNumber () < t.tumbler [version - 1].leadChance * boost ) lead = true;
    if ( lead && t.leadHeat > 0 ) {
        RiHeatAdd ( "feds", t.leadHeat, "tumbler traced" );
        RiStatAdd ( "c8.tumbler_leads" );
        RiC8SendMail ( UT ( "reimagined.c8.tumbler_from", "Tumbler operator" ),
                       UT ( "reimagined.c8.lead_subject", "Heads up" ),
                       UT ( "reimagined.c8.lead_body", "One of the wallets in your last mix was flagged by a chain analysis firm. "
                                                       "The money is clean, but somebody at the federal end now has a thread to pull. "
                                                       "Keep your head down for a few days." ) );
    }
}

// ---- contract payments ------------------------------------------------------------------

static void OnMission ( const RiMissionEventInfo &e, void * )
{
    if ( e.event != RI_MISSION_COMPLETED || e.amount <= 0 ) return;
    double share = RiDirtyMissionShare ( RiC8GetTuning (), RiMissionTypeName ( e.TYPE ) );
    int dirty = (int) ( e.amount * share + 0.5 );
    if ( dirty > 0 ) RiDirtyIncome ( dirty, "contract" );
}

static RiMissionObserverRegistrar s_watch ( "C8.dirty", OnMission, NULL );

// ---- scheduler ---------------------------------------------------------------------------

RI_REGISTER_NOTIFICATION ( RI_NOTIFY_C8_DAILY,  "Underground daily",  RiDirtyDaily,  24 * 60 );
RI_REGISTER_NOTIFICATION ( RI_NOTIFY_C8_HOURLY, "Tumbler settlement", RiDirtyHourly, 60 );

// ---- save block "C8.dirty" v1 -------------------------------------------------------------

static void Dirty_Save ( FILE *f )
{
    RiWriteI64 ( f, g_ledger.dirty );
    RiWriteI64 ( f, g_ledger.receivedTotal );
    RiWriteI64 ( f, g_ledger.launderedTotal );
    RiWriteI64 ( f, g_ledger.launderedToday );
    RiWriteI64 ( f, g_ledger.day );
    RiWriteInt ( f, g_ledger.autoTumble ? 1 : 0 );
    RiWriteInt ( f, (int) g_ledger.pending.size () );
    for ( size_t i = 0; i < g_ledger.pending.size (); ++i ) {
        RiWriteI64 ( f, g_ledger.pending [i].amount );
        RiWriteI64 ( f, g_ledger.pending [i].settleHour );
    }
}

static bool Dirty_Load ( FILE *f, int )
{
    RiDirtyLedger l;
    int64_t dirty, received, laundered, today, day;
    int32_t autoTumble, n;
    if ( !RiReadI64 ( f, dirty ) || !RiReadI64 ( f, received ) || !RiReadI64 ( f, laundered ) ||
         !RiReadI64 ( f, today ) || !RiReadI64 ( f, day ) || !RiReadInt ( f, autoTumble ) || !RiReadCount ( f, n, 10000 ) ) return false;
    l.dirty = dirty; l.receivedTotal = received; l.launderedTotal = laundered;
    l.launderedToday = today; l.day = day; l.autoTumble = autoTumble != 0;
    for ( int i = 0; i < n; ++i ) {
        RiDirtyBatch b;
        int64_t amount, hour;
        if ( !RiReadI64 ( f, amount ) || !RiReadI64 ( f, hour ) ) return false;
        b.amount = amount; b.settleHour = hour;
        l.pending.push_back ( b );
    }
    g_ledger = l;
    return true;
}

static void Dirty_Reset ()
{
    g_ledger = RiDirtyLedger ();
    RiNotifyRequestEnsure ();
}

static bool Dirty_ShouldSave ()
{
    return g_ledger.dirty > 0 || !g_ledger.pending.empty () || g_ledger.receivedTotal > 0 || g_ledger.autoTumble;
}

static RiSaveExtRegistrar g_dirtyReg ( "C8.dirty", 1, Dirty_Save, Dirty_Load, Dirty_Reset, Dirty_ShouldSave );
