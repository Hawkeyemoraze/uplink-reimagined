// ReImagined (Batch 4): the fixer. A named contact (data/contacts/econ.json) who writes when
// the player's Uplink rating is high enough, mails curated offers, and takes calls: "I'll take
// it" turns the offer into a contract in the player's list, paid over the board rate after his
// cut. Some jobs pay dirty money (C8 ledger). He goes quiet while fed heat is near the top.

#include <stdio.h>
#include <string.h>

#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/company/company.h"
#include "world/company/mission.h"
#include "world/generator/numbergenerator.h"

#include "reimagined/c8/c8_game.h"
#include "reimagined/c8/c8rules.h"
#include "reimagined/c8/dirtymoney.h"
#include "reimagined/cond/cond.h"
#include "reimagined/core/saveext.h"
#include "reimagined/corresp/corresp.h"
#include "reimagined/economy/econ_game.h"
#include "reimagined/heat/heat.h"
#include "reimagined/localization/localization.h"
#include "reimagined/missions/missionhooks.h"
#include "reimagined/missions/missiontwists.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/story/actions.h"

#include "mmgr.h"

static RiFixerState g_fixer;

RiFixerState &RiFixer () { return g_fixer; }

static const char *Address ()
{
    const RiContactDef *c = RiContactFind ( RiEconGetTuning ().fixerContact );
    return c && !c->address.empty () ? c->address.c_str () : "hale@quietbroker.net";
}

int RiFixerTierNow ()
{
    return RiFixerTierFor ( RiEconGetTuning (), RiEconPlayerRating (), RiHeatGet ( "feds" ) );
}

static const RiFixerOfferDef *CurrentOffer ()
{
    return g_fixer.HasOffer () ? RiEconGetTuning ().FindOffer ( g_fixer.offerId ) : NULL;
}

static std::vector< std::pair<std::string, std::string> > Vars ( const RiFixerOfferDef &o, const char *employer )
{
    std::vector< std::pair<std::string, std::string> > v;
    char h [16];
    snprintf ( h, sizeof ( h ), "%d", o.hours );
    v.push_back ( std::make_pair ( std::string ( "employer" ), std::string ( employer ? employer : "" ) ) );
    v.push_back ( std::make_pair ( std::string ( "hours" ), std::string ( h ) ) );
    v.push_back ( std::make_pair ( std::string ( "tool" ), o.tool ) );
    v.push_back ( std::make_pair ( std::string ( "player" ), std::string ( RiEconGameUp () ? game->GetWorld ()->GetPlayer ()->handle : "" ) ) );
    return v;
}

static void Introduce ()
{
    const RiEconTuning &t = RiEconGetTuning ();
    g_fixer.introduced = true;
    RiCorrespSetKnown ( t.fixerContact, true );
    char b [900];
    UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.fixer_intro_body",
        "You don't know me. My name is {1}, and people who need things done come to me before they go to the Uplink board.\n\n"
        "Your rating says you're worth talking to. I'll write when I have something that pays better than the board. I take a cut; "
        "you still come out ahead.\n\n"
        "Your phone has my number now. I don't answer mail.\n\nH." ), t.fixerName.c_str () );
    RiEconMail ( Address (), UT ( "reimagined.econ.fixer_intro_subject", "A business proposition" ), b );
    RiStatAdd ( "econ.fixer_met" );
}

bool RiFixerMakeOffer ( std::string *why )
{
    const RiEconTuning &t = RiEconGetTuning ();
    int tier = RiFixerTierNow ();
    if ( tier <= 0 ) { if ( why ) *why = tier < 0 ? "too much fed heat" : "rating too low"; return false; }
    if ( g_fixer.HasJob () ) { if ( why ) *why = "a job is already open"; return false; }
    int pick = RiFixerPickOffer ( t, tier, NumberGenerator::RandomUniformNumber () * 0.999999 );
    if ( pick < 0 ) { if ( why ) *why = "no offers in the data"; return false; }
    const RiFixerOfferDef &o = t.offers [pick];
    std::vector<std::string> any;
    Company *emp = RiEconPickCompany ( any, NULL );
    if ( !emp ) { if ( why ) *why = "no company is hiring"; return false; }
    if ( !g_fixer.introduced ) Introduce ();

    int64_t now = RiEconHourNow ();
    g_fixer.offerId = o.id;
    g_fixer.offerEmployer = emp->name;
    g_fixer.offerTier = tier;
    g_fixer.offerExpires = now + t.offerLifeHours;

    double net = RiFixerNetPay ( t, tier, o, g_fixer.jobsDone );
    int cutPct = (int) ( RiFixerCut ( t, tier, g_fixer.jobsDone ) * 100.0 + 0.5 );
    std::string body = RiEconFill ( o.pitch, Vars ( o, emp->name ) ) + "\n\n";
    char b [700];
    UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.fixer_offer_terms",
        "It pays about {1}% of the board rate for the same job, after my cut of {2}%." ), UtArg ( (int) ( net * 100.0 + 0.5 ) ), UtArg ( cutPct ) );
    body += b;
    if ( o.hours > 0 ) { UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.fixer_offer_hours", " You get {1} hours from the moment you say yes." ), UtArg ( o.hours ) ); body += b; }
    if ( !o.tool.empty () ) { UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.fixer_offer_tool", " I don't send anyone without a {1}." ), o.tool.c_str () ); body += b; }
    if ( o.dirty > 0 ) { UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.fixer_offer_dirty", " {1}% of it is dirty money." ), UtArg ( (int) ( o.dirty * 100.0 + 0.5 ) ) ); body += b; }
    UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.fixer_offer_tail", "\n\nRing me before {1} if you want it. After that it goes to someone else.\n\nH." ),
               RiEconDateIn ( t.offerLifeHours ).c_str () );
    body += b;
    RiEconMail ( Address (), UT ( "reimagined.econ.fixer_offer_subject", "Got something for you" ), body );
    RiStatAdd ( "econ.fixer_offers" );
    return true;
}

static void ClearOffer () { g_fixer.offerId.clear (); g_fixer.offerEmployer.clear (); g_fixer.offerExpires = 0; g_fixer.offerTier = 0; }

bool RiFixerAccept ( std::string *why )
{
    const RiEconTuning &t = RiEconGetTuning ();
    const RiFixerOfferDef *o = CurrentOffer ();
    if ( !RiEconGameUp () || !o ) { if ( why ) *why = "no offer"; return false; }
    if ( g_fixer.HasJob () ) { if ( why ) *why = "a job is already open"; return false; }
    if ( !RiEconPlayerHasProgram ( o->tool ) ) { if ( why ) *why = "missing " + o->tool; return false; }
    Company *emp = game->GetWorld ()->GetCompany ( (char *) g_fixer.offerEmployer.c_str () );
    Mission *m = emp ? RiMissionGenerateEntry ( o->entry.c_str (), emp ) : NULL;     // board rate incl. difficulty and market
    if ( !m ) {
        ClearOffer ();
        g_fixer.nextOfferHour = RiEconHourNow () + 6;
        RiEconMail ( Address (), UT ( "reimagined.econ.fixer_fell_subject", "Change of plan" ),
                     UT ( "reimagined.econ.fixer_fell_body", "The client got cold feet. Forget that one; I'll have something else soon.\n\nH." ) );
        if ( why ) *why = "the job fell through";
        return false;
    }
    RiEconRemoveFromBBS ( m );
    int tier = g_fixer.offerTier > 0 ? g_fixer.offerTier : 1;
    int board = m->payment;
    RiMissionScalePayment ( m, RiFixerNetPay ( t, tier, *o, g_fixer.jobsDone ) );

    char prefix [64], note [400];
    UtFormat ( prefix, sizeof ( prefix ), UT ( "reimagined.econ.fixer_prefix", "Via {1}: " ), t.fixerName.c_str () );
    RiMissionPrefixDescription ( m, prefix );
    UtFormat ( note, sizeof ( note ), UT ( "reimagined.econ.fixer_note",
        "ARRANGED BY {1}. The board rate for this job is {2}; the payment shown is what reaches you after his cut." ),
        t.fixerName.c_str (), RiEconMoney ( board ).c_str () );
    RiMissionAddNote ( m, note, note );
    if ( o->hours > 0 ) RiMissionMakeTimed ( m, ( "fixer:" + o->id ).c_str (), o->hours, 1.0 );   // last: it fingerprints the text

    game->GetWorld ()->GetPlayer ()->GiveMission ( m );
    g_fixer.jobDesc = m->description;
    g_fixer.jobEmployer = m->employer;
    g_fixer.jobTier = tier;
    g_fixer.declined = 0;                                       // took one: back to the normal rhythm
    double c8share = RiDirtyMissionShare ( RiC8GetTuning (), RiMissionTypeName ( m->TYPE ) );
    double extra = o->dirty - c8share;
    g_fixer.jobDirtyPermille = extra > 0 ? (int) ( extra * 1000.0 + 0.5 ) : 0;
    ClearOffer ();
    RiStatAdd ( "econ.fixer_jobs_taken" );
    return true;
}

// Balance playtest: a player who never takes his work got an offer mail every three days. 'declined'
// counts the offers passed over (declined or left to expire) since the last job taken; each one
// stretches the wait, up to ignored_backoff_max times offer_every_hours.
static int64_t PassedOverWait ()
{
    const RiEconTuning &t = RiEconGetTuning ();
    int k = 1 + g_fixer.declined;
    if ( k > t.ignoredBackoffMax ) k = t.ignoredBackoffMax;
    return (int64_t) t.offerEveryHours * k;
}

void RiFixerDecline ()
{
    if ( !g_fixer.HasOffer () ) return;
    ClearOffer ();
    ++g_fixer.declined;
    g_fixer.nextOfferHour = RiEconHourNow () + PassedOverWait ();
}

void RiFixerStep ( int64_t hour )
{
    if ( !RiEconGameUp () ) return;
    const RiEconTuning &t = RiEconGetTuning ();
    int tier = RiFixerTierNow ();

    if ( !g_fixer.introduced ) {
        if ( tier <= 0 ) return;
        Introduce ();
        g_fixer.nextOfferHour = hour + 12;
        return;
    }
    if ( g_fixer.HasOffer () && ( hour >= g_fixer.offerExpires || tier < 0 ) ) {
        ClearOffer ();
        ++g_fixer.declined;                                     // ReImagined (balance): an ignored offer counts as passed over
        g_fixer.nextOfferHour = hour + ( t.ignoredBackoffMax > 1 ? PassedOverWait () : t.offerEveryHours / 2 );
    }
    if ( g_fixer.HasJob () && !RiEconFindPlayerMission ( g_fixer.jobDesc, g_fixer.jobEmployer ) ) {
        // gone without a completion or failure we saw (removed by something else)
        g_fixer.jobDesc.clear (); g_fixer.jobEmployer.clear ();
    }
    if ( tier <= 0 || g_fixer.HasOffer () || g_fixer.HasJob () ) return;
    if ( g_fixer.nextOfferHour == 0 ) g_fixer.nextOfferHour = hour + t.offerEveryHours;
    if ( hour < g_fixer.nextOfferHour ) return;
    g_fixer.nextOfferHour = hour + t.offerEveryHours;
    RiFixerMakeOffer ( NULL );
}

std::string RiFixerStatusLine ()
{
    const RiEconTuning &t = RiEconGetTuning ();
    int tier = RiFixerTierNow ();
    char b [200];
    if ( !g_fixer.introduced && tier <= 0 ) return UT ( "reimagined.econ.fixer_unknown", "Nobody has offered you private work yet." );
    if ( tier < 0 ) return UT ( "reimagined.econ.fixer_quiet", "The fixer has gone quiet: fed heat is too high." );
    if ( g_fixer.HasJob () ) return UT ( "reimagined.econ.fixer_busy", "A job of his is in your list." );
    if ( g_fixer.HasOffer () ) {
        UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.fixer_offer_open", "Offer open for {1} (see his mail). Phone him." ), g_fixer.offerEmployer.c_str () );
        return b;
    }
    const char *tierName = tier >= 1 && tier <= (int) t.tiers.size () ? t.tiers [tier - 1].name.c_str () : "";
    UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.fixer_idle", "Tier: {1}, {2} job(s) done. He writes when he has work." ), tierName, UtArg ( g_fixer.jobsDone ) );
    return b;
}

// ---- jobs finishing -------------------------------------------------------------------------------

static void OnMission ( const RiMissionEventInfo &e, void * )
{
    if ( !e.mission || !g_fixer.HasJob () ) return;
    if ( g_fixer.jobDesc != e.mission->description || g_fixer.jobEmployer != e.mission->employer ) return;
    if ( e.event == RI_MISSION_COMPLETED ) {
        ++g_fixer.jobsDone;
        g_fixer.earned += e.amount;
        double cut = RiFixerCut ( RiEconGetTuning (), g_fixer.jobTier, g_fixer.jobsDone - 1 );
        if ( cut < 0.9 ) g_fixer.cutsPaid += (int64_t) ( e.amount * cut / ( 1.0 - cut ) + 0.5 );
        int dirty = (int) ( (int64_t) e.amount * g_fixer.jobDirtyPermille / 1000 );
        if ( dirty > 0 ) RiDirtyIncome ( dirty, "fixer job" );
        RiStatAdd ( "econ.fixer_jobs_done" );
    }
    else if ( e.event == RI_MISSION_FAILED ) {
        ++g_fixer.jobsFailed;
        RiStatAdd ( "econ.fixer_jobs_failed" );
    }
    else return;
    g_fixer.jobDesc.clear ();
    g_fixer.jobEmployer.clear ();
    g_fixer.nextOfferHour = RiEconHourNow () + RiEconGetTuning ().offerEveryHours;
}
static RiMissionObserverRegistrar s_watch ( "ECON.fixer", OnMission, NULL );

// ---- phone: condition and actions -------------------------------------------------------------------

static bool CondFixer ( const RiJson &args, const RiCondContext *ctx )
{
    std::string want = RiCondArg ( args, "state", ctx );
    int tier = RiFixerTierNow ();
    std::string state = tier < 0 ? "quiet" : ( g_fixer.HasJob () ? "busy" : ( g_fixer.HasOffer () ? "offer" : "idle" ) );
    if ( want == "missing_tool" ) {
        const RiFixerOfferDef *o = CurrentOffer ();
        return o && !RiEconPlayerHasProgram ( o->tool );
    }
    return want == state;
}
RI_REGISTER_COND ( "econ_fixer", CondFixer );

static void ActAccept ( const RiJson &, RiActionContext & ) { RiFixerAccept ( NULL ); }
static void ActDecline ( const RiJson &, RiActionContext & ) { RiFixerDecline (); }
RI_REGISTER_ACTION ( "econ_fixer_accept", ActAccept );
RI_REGISTER_ACTION ( "econ_fixer_decline", ActDecline );

// ---- save block "ECON.fixer" ------------------------------------------------------------------------

static void Fixer_Save ( FILE *f ) { g_fixer.Save ( f ); }
static bool Fixer_Load ( FILE *f, int version ) { return g_fixer.Load ( f, version ); }
static void Fixer_Reset () { g_fixer.Clear (); }
static bool Fixer_ShouldSave () { return g_fixer.introduced || g_fixer.nextOfferHour != 0; }
static RiSaveExtRegistrar g_fixerReg ( "ECON.fixer", RI_ECON_STATE_VERSION, Fixer_Save, Fixer_Load, Fixer_Reset, Fixer_ShouldSave );
