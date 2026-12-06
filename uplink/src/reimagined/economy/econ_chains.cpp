// ReImagined (Batch 4): contract chains with a named employer. Built on the D2-c kinds and the
// B6 helpers (payment rewrite, notes, time limits): one person at one company hands the player
// 5 to 8 linked jobs. Each completed stage raises the pay (trust) and, from a data-defined
// stage, the brief comes with a link to the target and later its admin code. The data decides
// the ending: a loyal payoff, a possible betrayal, or a choice between the employer's last job
// and a rival's counter-offer against the employer. See docs/reimagined/ECONOMY.md.
//
// Stage 1 is posted on the Uplink BBS (taking it is the player's yes). Later stages go straight
// into the player's list, with the employer's time limit. Endings and the next stage run on the
// next update, outside the mail loop (as B6 does); RiChainRun::pendingStage says which.

#include <stdio.h>
#include <string.h>

#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/computer/computer.h"
#include "world/computer/recordbank.h"
#include "world/vlocation.h"
#include "world/company/companyuplink.h"
#include "world/company/company.h"
#include "world/company/mission.h"
#include "world/generator/numbergenerator.h"

#include "reimagined/c8/c8_game.h"
#include "reimagined/c8/c8rules.h"
#include "reimagined/c8/dirtymoney.h"
#include "reimagined/core/saveext.h"
#include "reimagined/data/rijson.h"
#include "reimagined/economy/econ_game.h"
#include "reimagined/heat/heat.h"
#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"
#include "reimagined/missions/missionhooks.h"
#include "reimagined/missions/missionregistry.h"
#include "reimagined/missions/missiontwists.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/world/worldstate.h"

#include "mmgr.h"

#define PENDING_NONE    0
#define PENDING_STAGE   1       // issue run.stage
#define PENDING_LOYAL   2       // the employer's last stage is done
#define PENDING_RIVAL   3       // the player sided with the rival
#define PENDING_FAILED  4       // a stage failed or vanished

static RiChainsState g_chains;
static int           g_retries = 0;

RiChainsState &RiChains () { return g_chains; }

static const RiEmployerChainDef *Def () { return RiEconGetTuning ().FindChain ( g_chains.run.chainId ); }

static std::vector< std::pair<std::string, std::string> > Vars ( const RiEmployerChainDef &d, int bonus = 0 )
{
    const RiChainRun &r = g_chains.run;
    std::vector< std::pair<std::string, std::string> > v;
    char n [16];
    v.push_back ( std::make_pair ( std::string ( "character" ), d.character ) );
    v.push_back ( std::make_pair ( std::string ( "role" ), d.role ) );
    v.push_back ( std::make_pair ( std::string ( "employer" ), r.employer ) );
    v.push_back ( std::make_pair ( std::string ( "rival" ), r.rival ) );
    snprintf ( n, sizeof ( n ), "%d", r.stage + 1 );
    v.push_back ( std::make_pair ( std::string ( "stage" ), std::string ( n ) ) );
    snprintf ( n, sizeof ( n ), "%d", (int) d.stages.size () );
    v.push_back ( std::make_pair ( std::string ( "stages" ), std::string ( n ) ) );
    v.push_back ( std::make_pair ( std::string ( "bonus" ), RiEconMoney ( bonus ) ) );
    v.push_back ( std::make_pair ( std::string ( "player" ), std::string ( RiEconGameUp () ? game->GetWorld ()->GetPlayer ()->handle : "" ) ) );
    return v;
}

static void SendMail ( const char *from, const std::string &subject, const std::string &body, const char *linkip = NULL, const char *code = NULL )
{
    if ( !RiEconGameUp () ) return;
    Message *msg = new Message ();
    msg->SetTo ( (char *) "PLAYER" );
    msg->SetFrom ( (char *) from );
    msg->SetSubject ( (char *) subject.c_str () );
    msg->SetBody ( (char *) body.c_str () );
    if ( linkip && *linkip ) {
        msg->GiveLink ( (char *) linkip );
        if ( code && *code ) msg->GiveCode ( (char *) linkip, (char *) code );
    }
    msg->Send ();
}

static bool AdminCode ( Computer *c, char *out, size_t size )
{
    Record *admin = c ? c->recordbank.GetRecordFromName ( (char *) RECORDBANK_ADMIN ) : NULL;
    char *name = admin ? admin->GetField ( (char *) RECORDBANK_NAME ) : NULL;
    char *pw = admin ? admin->GetField ( (char *) RECORDBANK_PASSWORD ) : NULL;
    if ( !name || !pw ) return false;
    Computer::GenerateAccessCode ( name, pw, out, size );
    return true;
}

static Computer *ComputerAtIp ( const char *ip )
{
    if ( !ip || !*ip || !game->GetWorld () ) return NULL;
    VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) ip );
    return vl ? vl->GetComputer () : NULL;
}

static void RemovePlayerMission ( const std::string &desc, const std::string &employer )
{
    Mission *m = RiEconFindPlayerMission ( desc, employer );
    if ( !m ) return;
    LList <Mission *> &l = game->GetWorld ()->GetPlayer ()->missions;
    for ( int i = 0; i < l.Size (); ++i ) if ( l.GetData ( i ) == m ) { l.RemoveData ( i ); break; }
    delete m;
}

static bool OnBBS ( const std::string &desc, const std::string &employer )
{
    LList <Mission *> *bbs = NULL;
    Company *cu = game->GetWorld ()->GetCompany ( "Uplink" );
    if ( cu ) bbs = &( (CompanyUplink *) cu )->missions;
    for ( int i = 0; bbs && i < bbs->Size (); ++i ) {
        Mission *m = bbs->GetData ( i );
        if ( m && desc == m->description && employer == m->employer ) return true;
    }
    return false;
}

// Generates one contract of 'kind' for 'employer', aimed at a computer of 'targetCompany' when
// the kind accepts a target. Payment: the board rate (difficulty, market, NG+ hooks) x 'scale'.
static Mission *Generate ( const std::string &kind, Company *employer, const char *targetCompany, int stage, int stages, double scale, const char *offerid )
{
    const RiMissionKind *k = RiFindMissionKind ( kind.c_str () );
    if ( !k || !employer ) return NULL;
    Computer *target = ( k->targetMask && targetCompany ) ? RiEconCompanyComputer ( targetCompany, k->targetMask ) : NULL;
    RiJson empty;
    empty.type = RiJson::OBJECT;
    RiMissionGenContext ctx = { employer, target, &empty, stage, stages };
    Mission *m = k->generate ( ctx );
    if ( !m ) return NULL;
    int rating = RiEconPlayerRating ();
    if ( rating >= RI_ECON_RATINGS ) rating = RI_ECON_RATINGS - 1;
    RiMissionOffer offer = { offerid, k->key, k->TYPE, rating, employer, k->flags };
    RiMissionScalePayment ( m, RiMissionOfferPayment ( offer, m ) * scale );
    return m;
}

static std::string TargetCompany ( const RiEmployerChainDef &d )
{
    if ( d.target == "shady" ) {
        std::vector<std::string> any;
        Company *c = RiEconPickCompany ( any, g_chains.run.employer.c_str (), true );
        return c ? c->name : g_chains.run.rival;
    }
    if ( d.target == "rival" ) return g_chains.run.rival;
    return "";
}

// Issues run.stage. On the BBS for the first stage, otherwise into the player's list.
static bool IssueStage ( bool onBBS )
{
    const RiEmployerChainDef *d = Def ();
    RiChainRun &r = g_chains.run;
    Company *employer = game->GetWorld ()->GetCompany ( (char *) r.employer.c_str () );
    if ( !d || !employer || r.stage >= (int) d->stages.size () ) return false;
    const RiChainStageDef &sd = d->stages [r.stage];
    std::string target = TargetCompany ( *d );
    std::string offerid = "employer:" + d->id;
    Mission *m = Generate ( sd.kind, employer, target.empty () ? NULL : target.c_str (), r.stage, (int) d->stages.size (),
                            RiChainStagePay ( *d, r.stage ), offerid.c_str () );
    if ( !m ) return false;

    char prefix [128], note [700];
    UtFormat ( prefix, sizeof ( prefix ), UT ( "reimagined.econ.chain_prefix", "{1}, part {2} of {3}: " ),
               d->character.c_str (), UtArg ( r.stage + 1 ), UtArg ( (int) d->stages.size () ) );
    RiMissionPrefixDescription ( m, prefix );
    std::string brief = RiEconFill ( RiEconTr ( "chain." + d->id + ".stage" + std::to_string ( r.stage + 1 ) + ".brief", sd.brief ), Vars ( *d ) );
    UtFormat ( note, sizeof ( note ), UT ( "reimagined.econ.chain_note", "FROM {1}, {2}: \"{3}\" Complete it and {1} will send the next part." ),
               d->character.c_str (), d->role.c_str (), brief.c_str () );
    RiMissionAddNote ( m, note, note );

    if ( onBBS ) {
        r.missionDesc = m->description;
        r.missionEmployer = m->employer;
        r.state = RI_CHAIN_POSTED;
        return true;
    }

    RiEconRemoveFromBBS ( m );
    if ( d->hours > 0 ) RiMissionMakeTimed ( m, offerid.c_str (), d->hours, 1.0 );     // last: it fingerprints the text

    // Inside information, as trust grows: a link to the target, then its admin code.
    const char *ip = m->links.Size () > 0 ? m->links.GetData ( 0 ) : NULL;
    char code [256] = "";
    bool intel = ip && d->intelFrom > 0 && r.stage + 1 >= d->intelFrom;
    if ( intel && d->codeFrom > 0 && r.stage + 1 >= d->codeFrom ) AdminCode ( ComputerAtIp ( ip ), code, sizeof ( code ) );

    game->GetWorld ()->GetPlayer ()->GiveMission ( m );
    r.missionDesc = m->description;
    r.missionEmployer = m->employer;
    r.state = RI_CHAIN_RUNNING;

    std::string body = brief + "\n\n";
    char b [600];
    UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.chain_next_body", "It is in your list of missions as \"{1}\"." ), m->description );
    body += b;
    if ( intel ) body += code [0] ? UT ( "reimagined.econ.chain_intel_code", "\n\nI've attached the address and a working admin login. Don't waste it." )
                                  : UT ( "reimagined.econ.chain_intel_link", "\n\nI've attached the address." );
    body += "\n\n";
    body += m->GetFullDetails () ? m->GetFullDetails () : "";
    UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.chain_next_subject", "Part {1} of {2}" ), UtArg ( r.stage + 1 ), UtArg ( (int) d->stages.size () ) );
    SendMail ( d->character.c_str (), b, body, intel ? ip : NULL, code );
    RiStatAdd ( "econ.chain_stages_issued" );

    // The last stage of a choice chain: the rival's counter-offer arrives with it.
    if ( d->endType == RI_CHAIN_END_CHOICE && r.stage + 1 == (int) d->stages.size () ) {
        Company *rival = game->GetWorld ()->GetCompany ( (char *) r.rival.c_str () );
        int lastPay = m->payment;
        Mission *x = rival ? Generate ( d->rivalKind, rival, r.employer.c_str (), 0, 1, 1.0, ( "employer:" + d->id + ":rival" ).c_str () ) : NULL;
        if ( x ) {
            RiEconRemoveFromBBS ( x );
            if ( x->payment > 0 ) RiMissionScalePayment ( x, lastPay * d->rivalPay / x->payment );
            RiMissionPrefixDescription ( x, UT ( "reimagined.econ.chain_counter_prefix", "Counter-offer: " ) );
            UtFormat ( note, sizeof ( note ), UT ( "reimagined.econ.chain_counter_note",
                "COUNTER-OFFER from {1}. Do this or {2}'s last job, not both: completing one withdraws the other." ),
                r.rival.c_str (), d->character.c_str () );
            RiMissionAddNote ( x, note, note );
            game->GetWorld ()->GetPlayer ()->GiveMission ( x );
            r.rivalDesc = x->description;
            r.rivalEmployer = x->employer;
            r.state = RI_CHAIN_CHOICE;
            std::string pitch = RiEconFill ( RiEconTr ( "chain." + d->id + ".rival_pitch", d->rivalPitch ), Vars ( *d ) );
            pitch += "\n\n";
            pitch += x->GetFullDetails () ? x->GetFullDetails () : "";
            SendMail ( r.rival.c_str (), UT ( "reimagined.econ.chain_counter_subject", "A better offer" ), pitch );
        }
    }
    return true;
}

static std::string PickRival ( const char *employer )
{
    const RiMktCompany *c = RiMarketGet ().Find ( employer );
    for ( int i = 0; c && i < RI_MKT_MAX_RIVALS; ++i ) {
        const RiMktCompany *r = RiMarketGet ().Find ( c->rivals [i].c_str () );
        if ( r && r->IsTrading () && !r->isProtected && game->GetWorld ()->GetCompany ( (char *) r->name.c_str () ) ) return r->name;
    }
    std::vector<std::string> any;
    Company *x = RiEconPickCompany ( any, employer );
    return x ? x->name : "";
}

bool RiChainStart ( const char *chainid, std::string *why )
{
    const RiEconTuning &t = RiEconGetTuning ();
    const RiEmployerChainDef *d = chainid ? t.FindChain ( chainid ) : NULL;
    if ( !RiEconGameUp () || !d ) { if ( why ) *why = "unknown chain"; return false; }
    if ( g_chains.run.state != RI_CHAIN_IDLE ) { if ( why ) *why = "a chain is already running"; return false; }
    // The first job may need a target the employer's world lacks (a suitable server, a rival):
    // try several employers, so a chain (and the economy smoke mode) does not depend on the
    // random world.
    bool issued = false, anyEmployer = false;
    for ( int attempt = 0; attempt < 20 && !issued; ++attempt ) {
        Company *employer = RiEconPickCompany ( d->sectors, NULL );
        if ( !employer ) break;
        anyEmployer = true;
        g_chains.run.Clear ();
        g_chains.run.chainId = d->id;
        g_chains.run.employer = employer->name;
        g_chains.run.rival = PickRival ( employer->name );
        g_chains.run.startedHour = RiEconHourNow ();
        issued = !g_chains.run.rival.empty () && IssueStage ( true );
    }
    if ( !anyEmployer ) { if ( why ) *why = "no employer"; return false; }
    if ( !issued ) {
        g_chains.run.Clear ();
        if ( why ) *why = "could not make the first job";
        return false;
    }
    char subject [128];
    UtFormat ( subject, sizeof ( subject ), UT ( "reimagined.econ.chain_intro_subject", "A proposal from {1}" ), d->character.c_str () );
    SendMail ( d->character.c_str (), subject, RiEconFill ( RiEconTr ( "chain." + d->id + ".intro", d->intro ), Vars ( *d ) ) );
    RiStatAdd ( "econ.chains_started" );
    return true;
}

static void Finish ( const char *outcome )
{
    const RiEconTuning &t = RiEconGetTuning ();
    RiChainRun &r = g_chains.run;
    if ( !r.chainId.empty () ) {
        if ( strcmp ( outcome, "abandoned" ) != 0 ) g_chains.done.push_back ( r.chainId );
        g_chains.outcomes.push_back ( r.chainId + ":" + outcome );
    }
    g_chains.cooldownUntilHour = RiEconHourNow () + (int64_t) t.chainCooldownDays * 24;
    r.Clear ();
    g_retries = 0;
}

static void EndLoyal ( const RiEmployerChainDef &d )
{
    RiChainRun &r = g_chains.run;
    if ( d.endType == RI_CHAIN_END_BETRAYAL && NumberGenerator::RandomUniformNumber () < d.betrayChance ) {
        if ( d.betrayHeat > 0 ) RiHeatAdd ( "feds", d.betrayHeat, "betrayed by an employer" );
        RiWorldAdjustHeat ( r.employer.c_str (), 20 );
        std::string text = d.betrayText.empty () ? std::string ( UT ( "reimagined.econ.chain_betrayed_default",
            "We've decided we no longer require your services. Don't contact us again. Someone else may contact you." ) ) : RiEconTr ( "chain." + d.id + ".betray", d.betrayText );
        SendMail ( d.character.c_str (), UT ( "reimagined.econ.chain_end_subject", "The end of our arrangement" ), RiEconFill ( text, Vars ( d ) ) );
        RiStatAdd ( "econ.chains_betrayed" );
        Finish ( "betrayed" );
        return;
    }
    int bonus = RiChainBonus ( d, r.paid );
    if ( bonus > 0 ) game->GetWorld ()->GetPlayer ()->ChangeBalance ( bonus, (char *) r.employer.c_str () );
    RiWorldAdjustStanding ( r.employer.c_str (), 20 );
    std::string text = d.loyalText.empty () ? std::string ( UT ( "reimagined.econ.chain_loyal_default", "All done. {bonus} on top, as promised." ) ) : RiEconTr ( "chain." + d.id + ".loyal", d.loyalText );
    SendMail ( d.character.c_str (), UT ( "reimagined.econ.chain_end_subject", "The end of our arrangement" ), RiEconFill ( text, Vars ( d, bonus ) ) );
    RiStatAdd ( "econ.chains_loyal" );
    Finish ( "loyal" );
}

static void EndRival ( const RiEmployerChainDef &d )
{
    RiChainRun &r = g_chains.run;
    RemovePlayerMission ( r.missionDesc, r.missionEmployer );       // the employer's last job is withdrawn
    RiWorldAdjustStanding ( r.employer.c_str (), (int) d.rivalStanding );
    RiWorldAdjustHeat ( r.employer.c_str (), 30 );
    RiWorldAdjustStanding ( r.rival.c_str (), 10 );
    SendMail ( d.character.c_str (), UT ( "reimagined.econ.chain_end_subject", "The end of our arrangement" ), RiEconFill ( RiEconTr ( "chain." + d.id + ".rival", d.rivalText ), Vars ( d ) ) );
    RiStatAdd ( "econ.chains_sold_out" );
    Finish ( "rival" );
}

static void EndFailed ( const RiEmployerChainDef *d )
{
    RiChainRun &r = g_chains.run;
    if ( !r.rivalDesc.empty () ) RemovePlayerMission ( r.rivalDesc, r.rivalEmployer );
    if ( d ) SendMail ( d->character.c_str (), UT ( "reimagined.econ.chain_end_subject", "The end of our arrangement" ),
                        UT ( "reimagined.econ.chain_failed_body", "That didn't go as agreed, so this is where we stop. You keep what you've been paid. Don't write." ) );
    RiStatAdd ( "econ.chains_failed" );
    Finish ( "failed" );
}

void RiChainsUpdate ()
{
    RiChainRun &r = g_chains.run;
    if ( r.state == RI_CHAIN_IDLE ) return;
    const RiEmployerChainDef *d = Def ();
    if ( !d ) { Finish ( "abandoned" ); return; }

    switch ( r.pendingStage ) {
        case PENDING_STAGE:
            if ( IssueStage ( false ) ) { r.pendingStage = PENDING_NONE; g_retries = 0; }
            else if ( ++g_retries >= 20 ) EndFailed ( d );
            return;
        case PENDING_LOYAL:  if ( !r.rivalDesc.empty () ) RemovePlayerMission ( r.rivalDesc, r.rivalEmployer ); EndLoyal ( *d ); return;
        case PENDING_RIVAL:  EndRival ( *d ); return;
        case PENDING_FAILED: EndFailed ( d ); return;
        default: break;
    }

    if ( r.state == RI_CHAIN_POSTED ) {
        if ( RiEconFindPlayerMission ( r.missionDesc, r.missionEmployer ) ) { r.state = RI_CHAIN_RUNNING; return; }
        if ( !OnBBS ( r.missionDesc, r.missionEmployer ) ) Finish ( "abandoned" );      // taken by someone else, or expired
        return;
    }
    // A stage that left the list without an event we saw (removed by something else).
    if ( !RiEconFindPlayerMission ( r.missionDesc, r.missionEmployer ) ) {
        if ( r.state == RI_CHAIN_CHOICE && !r.rivalDesc.empty () && RiEconFindPlayerMission ( r.rivalDesc, r.rivalEmployer ) ) return;
        r.pendingStage = PENDING_FAILED;
    }
}

static void OnMission ( const RiMissionEventInfo &e, void * )
{
    RiChainRun &r = g_chains.run;
    if ( !e.mission || r.state == RI_CHAIN_IDLE || r.pendingStage != PENDING_NONE ) return;
    if ( e.event != RI_MISSION_COMPLETED && e.event != RI_MISSION_FAILED ) return;
    const RiEmployerChainDef *d = Def ();
    if ( !d ) return;
    bool mine = r.missionDesc == e.mission->description && r.missionEmployer == e.mission->employer;
    bool rival = !mine && !r.rivalDesc.empty () && r.rivalDesc == e.mission->description && r.rivalEmployer == e.mission->employer;
    if ( !mine && !rival ) return;

    if ( e.event == RI_MISSION_FAILED ) {
        if ( rival ) { r.rivalDesc.clear (); r.rivalEmployer.clear (); r.state = RI_CHAIN_RUNNING; return; }
        r.pendingStage = PENDING_FAILED;
        return;
    }
    if ( rival ) {
        double extra = d->rivalDirty - RiDirtyMissionShare ( RiC8GetTuning (), RiMissionTypeName ( e.TYPE ) );
        if ( extra > 0 ) RiDirtyIncome ( (int) ( e.amount * extra + 0.5 ), "counter-offer" );
        r.rivalDesc.clear (); r.rivalEmployer.clear ();
        r.pendingStage = PENDING_RIVAL;
        return;
    }
    r.paid += e.amount;
    if ( r.stage + 1 >= (int) d->stages.size () ) { r.pendingStage = PENDING_LOYAL; return; }
    if ( !d->praise.empty () ) {
        const std::string &p = d->praise [NumberGenerator::RandomNumber ( (int) d->praise.size () )];
        SendMail ( d->character.c_str (), UT ( "reimagined.econ.chain_praise_subject", "Received" ), RiEconFill ( RiEconTr ( "chain." + d->id + ".praise" + std::to_string ( &p - &d->praise [0] + 1 ), p ), Vars ( *d ) ) );
    }
    r.missionDesc.clear (); r.missionEmployer.clear ();
    ++r.stage;
    r.state = RI_CHAIN_RUNNING;
    r.pendingStage = PENDING_STAGE;
}
static RiMissionObserverRegistrar s_watch ( "ECON.chains", OnMission, NULL );

void RiChainsStep ( int64_t hour )
{
    if ( !RiEconGameUp () || g_chains.run.state != RI_CHAIN_IDLE ) return;
    const RiEconTuning &t = RiEconGetTuning ();
    if ( hour < g_chains.cooldownUntilHour || hour < g_chains.nextRollHour ) return;
    g_chains.nextRollHour = hour + 24;
    if ( NumberGenerator::RandomUniformNumber () >= t.chainDailyChance ) return;
    int pick = RiChainPick ( t, RiEconPlayerRating (), g_chains.done, NumberGenerator::RandomUniformNumber () * 0.999999 );
    if ( pick >= 0 ) RiChainStart ( t.chains [pick].id.c_str (), NULL );
}

std::string RiChainStatusLine ()
{
    const RiChainRun &r = g_chains.run;
    const RiEmployerChainDef *d = Def ();
    char b [256];
    if ( r.state == RI_CHAIN_IDLE || !d ) {
        UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.chain_none", "No standing employer. Series finished: {1}." ), UtArg ( (int) g_chains.done.size () ) );
        return b;
    }
    if ( r.state == RI_CHAIN_POSTED ) {
        UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.chain_posted", "{1} has posted a job for you on the board." ), d->character.c_str () );
        return b;
    }
    UtFormat ( b, sizeof ( b ), UT ( "reimagined.econ.chain_running", "{1}: part {2} of {3}, {4} paid" ),
               d->character.c_str (), UtArg ( r.stage + 1 ), UtArg ( (int) d->stages.size () ), RiEconMoney ( r.paid ).c_str () );
    return b;
}

// ---- save block "ECON.chains" -----------------------------------------------------------------------

static void Chains_Save ( FILE *f ) { g_chains.Save ( f ); }
static bool Chains_Load ( FILE *f, int version ) { g_retries = 0; return g_chains.Load ( f, version ); }
static void Chains_Reset () { g_chains.Clear (); g_retries = 0; }
static bool Chains_ShouldSave () { return g_chains.run.state != RI_CHAIN_IDLE || !g_chains.done.empty () || g_chains.nextRollHour != 0; }
static RiSaveExtRegistrar g_chainsReg ( "ECON.chains", RI_ECON_STATE_VERSION, Chains_Save, Chains_Load, Chains_Reset, Chains_ShouldSave );
