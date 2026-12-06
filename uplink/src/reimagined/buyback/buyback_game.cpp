// ReImagined: data buy-back, game side. See buyback_game.h and buybackrules.h.
#include <ctype.h>
#include <string.h>
#include <stdio.h>
#include <string>

#include "stdafx.h"
#include "app/globals.h"
#include "app/serialise.h"
#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/company/mission.h"
#include "world/generator/missiongenerator.h"
#include "reimagined/core/saveext.h"
#include "reimagined/core/notifyregistry.h"
#include "reimagined/missions/missionhooks.h"
#include "reimagined/c8/c8_game.h"
#include "reimagined/heat/heat.h"
#include "reimagined/localization/localization.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/buyback/buybackrules.h"
#include "reimagined/worldecon/worldecon_game.h"   // ReImagined: living economy
#include "reimagined/buyback/buyback_game.h"
#include "mmgr.h"

static bool Ready () { return game && game->GetWorld () && game->GetWorld ()->GetPlayer (); }

typedef const char *CS;
static std::string Fmt ( const char *tmpl, CS a = NULL, CS b = NULL, CS c = NULL, CS d = NULL, CS e = NULL )
{
    char buf [3072];
    UtFormat ( buf, sizeof ( buf ), tmpl, a, b, c, d, e );
    return buf;
}
static std::string Num ( int v ) { char b [32]; snprintf ( b, sizeof ( b ), "%d", v ); return b; }

std::string RiBuybackAddress ( const char *company )
{
    std::string s = "recovery@";
    for ( const char *p = company; p && *p; ++p ) if ( isalnum ( (unsigned char) *p ) ) s += (char) tolower ( (unsigned char) *p );
    return s + ".net";
}

static void Mail ( const std::string &from, const std::string &subject, const std::string &body )
{
    RiC8SendMail ( from.c_str (), subject, body );
}
static std::string DeskName ( const RiBbLot &l ) { return l.company + " Recovery Desk"; }
static int CorpTier ( const std::string &company ) { return RiHeatTier ( RiHeatKey ( RI_HEAT_KIND_CORP, company.c_str () ).c_str () ); }
static int FedsTier () { return RiHeatTier ( "feds" ); }
static int HourNow () { return (int) RiC8HourNow (); }

// ---- a contract finished -----------------------------------------------------------------

static void OnMission ( const RiMissionEventInfo &e, void * )
{
    if ( e.event != RI_MISSION_COMPLETED || e.TYPE != MISSION_DESTROYFILE || !e.mission || !Ready () ) return;
    Mission *m = e.mission;
    if ( !m->completionB [0] || strcmp ( m->completionB, "ALL" ) == 0 ) return;     // one named file only

    Data *copy = game->GetWorld ()->GetPlayer ()->gateway.databank.GetData ( m->completionB );
    if ( !copy ) return;                                                           // nothing kept: nothing to sell

    VLocation *vl = game->GetWorld ()->GetVLocation ( m->completionA );
    Computer *comp = vl ? game->GetWorld ()->GetComputer ( vl->computer ) : NULL;
    if ( !comp || !comp->companyname [0] ) return;

    RiBbState &st = RiBbStateGet ();
    if ( st.Find ( comp->companyname, m->completionB ) ) return;

    RiBbLot lot;
    lot.company = comp->companyname;
    lot.employer = m->employer;
    lot.file = m->completionB;
    lot.payment = m->payment;
    lot.sizeGq = copy->size;
    lot.valuation = RiUndergroundValuationFactor ( comp->companyname );
    lot.state = RI_BB_HELD;
    lot.expiresHour = HourNow () + RiBbTune ().expireDays * 24;
    lot.seed = (uint32_t) ( HourNow () * 2654435761u + m->payment * 31u + (unsigned) strlen ( m->completionB ) );
    st.lots.push_back ( lot );
    st.Trim ();

    std::string addr = RiBuybackAddress ( lot.company.c_str () );
    if ( !st.introMailed ) {
        st.introMailed = true;
        Mail ( UT ( "reimagined.buyback.from_broker", "An old acquaintance" ),
               UT ( "reimagined.buyback.intro_subject", "You kept a copy, didn't you" ),
               Fmt ( UT ( "reimagined.buyback.intro_body", "I noticed you did not wipe your own copy of {1} after the job for {2}. Careful people do not keep what they are paid to destroy. Smart people sell it twice.\n\n{3} believes that data is gone. Some in their position pay well to learn it is not. Mail {4}, say what you want for it (put a number in the mail, or ask them to make an offer) and see what they say. When you agree a price, mail the file back to them as an attachment and the money follows.\n\nTwo warnings. The more you ask, the likelier somebody is waiting for you on the other end, and {2} will not be pleased to hear their data was sold on. The company will rebuild it from backups in about {5} days." ),
                     lot.file.c_str (), lot.employer.c_str (), lot.company.c_str (), addr.c_str (), Num ( RiBbTune ().expireDays ).c_str () ) );
    }
}
static RiMissionObserverRegistrar s_buybackMission ( "buyback.lots", OnMission, NULL );

// ---- the player's mail -------------------------------------------------------------------

static RiBbLot *LotForAddress ( const char *to )
{
    RiBbState &st = RiBbStateGet ();
    RiBbLot *best = NULL;
    for ( size_t i = 0; i < st.lots.size (); ++i )
        if ( RiBuybackAddress ( st.lots [i].company.c_str () ) == to && st.lots [i].state >= RI_BB_HELD && st.lots [i].state <= RI_BB_PAYING )
            if ( !best || st.lots [i].state > best->state ) best = &st.lots [i];
    return best;
}

static bool HaveCopy ( const RiBbLot &l )
{
    return game->GetWorld ()->GetPlayer ()->gateway.databank.GetData ( (char *) l.file.c_str () ) != NULL;
}

static int RandomHours ( RiBbLot &l, int lo, int hi )
{
    int span = hi - lo + 1;
    l.seed = l.seed * 1664525u + 1013904223u;
    return lo + (int) ( ( l.seed >> 8 ) % ( span > 0 ? span : 1 ) );
}

bool RiBuybackOnSend ( Message *msg )
{
    if ( !msg || !Ready () || strcmp ( msg->from, "PLAYER" ) != 0 || strncmp ( msg->to, "recovery@", 9 ) != 0 ) return false;
    RiBbLot *lot = LotForAddress ( msg->to );
    if ( !lot ) return false;                       // unknown desk: the normal "unknown recipient" bounce
    const RiBbTuning &t = RiBbTune ();

    if ( lot->dueHour > 0 && lot->state != RI_BB_HELD ) {
        // still waiting for their last answer
        Mail ( DeskName ( *lot ), UT ( "reimagined.buyback.wait_subject", "Re: your message" ),
               UT ( "reimagined.buyback.wait_body", "We have your previous message and it is being reviewed. Please do not write again until you hear from us." ) );
        delete msg;
        return true;
    }
    if ( !HaveCopy ( *lot ) ) {
        lot->state = RI_BB_VOID;
        Mail ( DeskName ( *lot ), UT ( "reimagined.buyback.nofile_subject", "Re: recovered data" ),
               Fmt ( UT ( "reimagined.buyback.nofile_body", "You wrote about {1}, but we have no way to see that you hold anything. If you have a file for us, we are not interested in rumours." ), lot->file.c_str () ) );
        delete msg;
        return true;
    }

    Data *att = msg->GetData ();
    if ( lot->state == RI_BB_DEAL ) {
        if ( att && lot->file == att->title ) {
            int out = RiBbHandOver ( *lot, CorpTier ( lot->company ), FedsTier () );
            lot->dueHour = HourNow () + ( out == RI_BB_OUT_STING ? RandomHours ( *lot, 1, 3 ) : RandomHours ( *lot, t.payHoursMin, t.payHoursMax ) );
            Mail ( DeskName ( *lot ), UT ( "reimagined.buyback.received_subject", "Re: recovered data" ),
                   Fmt ( UT ( "reimagined.buyback.received_body", "File received. Our technicians are checking it against our records now. If it is what you say it is, {1} credits will be released to you." ), Num ( lot->price ).c_str () ) );
        }
        else {
            Mail ( DeskName ( *lot ), UT ( "reimagined.buyback.badfile_subject", "Re: recovered data" ),
                   Fmt ( UT ( "reimagined.buyback.badfile_body", "We agreed {1} credits for {2}. Send that file as an attachment. We will not pay for anything else." ), Num ( lot->price ).c_str (), lot->file.c_str () ) );
        }
        delete msg;
        return true;
    }

    // first contact or a counter-offer
    int ask = RiBbParseAsk ( msg->GetBody () ? msg->GetBody () : "" );
    RiBbReply r = RiBbRespond ( *lot, ask, CorpTier ( lot->company ), FedsTier () );
    lot->dueHour = HourNow () + RandomHours ( *lot, t.replyHoursMin, t.replyHoursMax );
    (void) r;
    delete msg;
    return true;
}

// ---- hourly: replies, payments, expiry --------------------------------------------------

static void Apply3 ( const RiBbLot &l, const double *h, bool employerToo )
{
    if ( h [0] > 0 ) RiHeatAdd ( "feds", h [0], "data buy-back" );
    if ( h [1] > 0 ) RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_CORP, l.company.c_str () ).c_str (), h [1], "data buy-back" );
    if ( employerToo && h [2] > 0 ) RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_CORP, l.employer.c_str () ).c_str (), h [2], "data buy-back" );
}

static void Deliver ( RiBbLot &l )
{
    const RiBbTuning &t = RiBbTune ();
    RiBbState &st = RiBbStateGet ();
    std::string desk = DeskName ( l );
    int hour = HourNow ();
    l.dueHour = 0;

    switch ( l.state ) {
    case RI_BB_DEAL:
        Mail ( desk, UT ( "reimagined.buyback.deal_subject", "Re: recovered data" ),
               Fmt ( UT ( "reimagined.buyback.deal_body", "We did not think we would ever see {1} again. {2} credits is acceptable. Attach the file to a message to this address within {3} hours and we will release payment as soon as it checks out." ),
                     l.file.c_str (), Num ( l.price ).c_str (), Num ( t.dealHours ).c_str () ) );
        l.expiresHour = hour + t.dealHours;                 // a struck deal gets its own window
        break;
    case RI_BB_COUNTER:
        Mail ( desk, UT ( "reimagined.buyback.counter_subject", "Re: your offer" ),
               Fmt ( UT ( "reimagined.buyback.counter_body", "Frankly, we do not know what you are talking about, but if the material you describe were real, {1} would be our limit. Write back with the number you can live with." ),
                     Num ( l.offer ).c_str () ) );
        break;
    case RI_BB_REFUSED:
        Mail ( desk, UT ( "reimagined.buyback.refuse_subject", "Re: your offer" ),
               UT ( "reimagined.buyback.refuse_body", "Our legal department has reviewed your message. We will not be doing business with you. This conversation is closed." ) );
        break;
    case RI_BB_STUNG:
        Apply3 ( l, t.heatSting, true );
        ++st.stung;
        RiStatAdd ( "buyback.stung" );
        Mail ( desk, UT ( "reimagined.buyback.sting_subject", "Re: recovered data" ),
               Fmt ( UT ( "reimagined.buyback.sting_body", "Thank you. Everything you sent has been passed to the authorities, and to {1}, who will be interested to learn that their contract left a copy behind. Do not contact us again." ),
                     l.employer.c_str () ) );
        break;
    case RI_BB_PAYING: {
        game->GetWorld ()->GetPlayer ()->ChangeBalance ( RiWorldEconAuthorise ( l.company.c_str (), l.price, RI_ECO_PAY_BUYBACK ), (char *) "Data recovery fee" );     // ReImagined: living economy
        l.state = RI_BB_PAID;
        ++st.sold; st.earned += l.price;
        RiStatAdd ( "buyback.sold" );
        Apply3 ( l, t.heatSale, false );
        Mail ( desk, UT ( "reimagined.buyback.paid_subject", "Payment released" ),
               Fmt ( UT ( "reimagined.buyback.paid_body", "Your {1} credits have been released. We appreciate your discretion, and expect you will keep no further copies." ), Num ( l.price ).c_str () ) );
        l.seed = l.seed * 1664525u + 1013904223u;
        if ( ( ( l.seed >> 8 ) & 0xFFFF ) / 65536.0 < t.employerFindsOut ) {
            RiHeatAdd ( RiHeatKey ( RI_HEAT_KIND_CORP, l.employer.c_str () ).c_str (), t.heatEmployer, "data sold back to the victim" );
            RiStatAdd ( "buyback.employer_angry" );
            Mail ( l.employer, UT ( "reimagined.buyback.employer_subject", "We hear you sold our data back" ),
                   Fmt ( UT ( "reimagined.buyback.employer_body", "{1} has gone quiet about a leak that was supposed to be dead, and someone there is paying a recovery specialist. Word is it came from your gateway. We paid you to destroy that file, not to shop it. Consider our relationship cooled." ),
                         l.company.c_str () ) );
        }
        break; }
    default: break;
    }
}

void RiBuybackTick ()
{
    if ( !Ready () ) return;
    RiBbState &st = RiBbStateGet ();
    int hour = HourNow ();
    for ( size_t i = 0; i < st.lots.size (); ++i ) {
        RiBbLot &l = st.lots [i];
        if ( l.state > RI_BB_PAYING ) continue;
        if ( l.dueHour > 0 && hour >= l.dueHour ) { Deliver ( l ); continue; }
        if ( l.dueHour == 0 && hour >= l.expiresHour && l.state != RI_BB_PAYING ) {
            l.state = RI_BB_EXPIRED;
            if ( l.rounds > 0 )
                Mail ( DeskName ( l ), UT ( "reimagined.buyback.expired_subject", "Recovery complete" ),
                       UT ( "reimagined.buyback.expired_body", "We have rebuilt the material from backups and no longer need your help. This conversation is closed." ) );
        }
    }
}

// ---- save block ------------------------------------------------------------------------

static void Bb_Save  ( FILE *f )        { RiBbSave ( f ); }
static bool Bb_Load  ( FILE *f, int )   { return RiBbLoad ( f ); }
static void Bb_Reset ()                 { RiBbStateGet ().Clear (); RiNotifyRequestEnsure (); }
static bool Bb_ShouldSave ()            { const RiBbState &s = RiBbStateGet (); return !s.lots.empty () || s.introMailed || s.sold || s.stung; }

static RiSaveExtRegistrar g_bbReg ( "BUYBACK.lots", 1, Bb_Save, Bb_Load, Bb_Reset, Bb_ShouldSave );
RI_REGISTER_NOTIFICATION ( RI_NOTIFY_BUYBACK_TICK, "Data buy-back replies", RiBuybackTick, 60 );
