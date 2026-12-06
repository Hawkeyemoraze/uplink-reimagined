// ReImagined: contracts follow the market (task B5). See contracts.h.

#include <stdio.h>
#include <string.h>

#include <string>

#include "app/app.h"
#include "app/globals.h"

#include "game/game.h"
#include "game/data/data.h"

#include "world/world.h"
#include "world/player.h"
#include "world/company/company.h"
#include "world/company/mission.h"
#include "world/computer/computer.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/numbergenerator.h"
#include "world/generator/plotgenerator.h"

#include "reimagined/localization/localization.h"
#include "reimagined/market/market.h"
#include "reimagined/market/contracts.h"
#include "reimagined/worldecon/worldecon_game.h"   // ReImagined: living economy
#include "reimagined/missions/missionhooks.h"


static bool CanEmploy ( Company *company )
{
    // Same exclusions as WorldGenerator::GetRandomCompany.
    if ( !company ) return false;
    if ( strcmp ( company->name, "Player" ) == 0 || strcmp ( company->name, "Government" ) == 0 ||
         strcmp ( company->name, "Uplink" ) == 0 || strcmp ( company->name, "Sample Company" ) == 0 ) return false;
    if ( PlotGenerator::IsPlotCompany ( company->name ) ) return false;
    return company->TYPE != COMPANYTYPE_UNKNOWN;
}

static int PlayerRating ()
{
    if ( !game->GetWorld ()->GetPerson ( "PLAYER" ) ) return 0;
    int rating = game->GetWorld ()->GetPlayer ()->rating.uplinkrating;
    if ( rating < 0 ) rating = 0;
    if ( rating >= NUM_UPLINKRATINGS ) rating = NUM_UPLINKRATINGS - 1;
    return rating;
}

void RiContractShapeOffer ( int *missionType, Company **employer )
{
    if ( !missionType || !employer ) return;
    RiMarket &market = RiMarketGet ();
    if ( !market.IsSeeded () ) return;

    Company *chosen = NULL;
    const RiMktCompany *listed = NULL;
    for ( int attempt = 0; attempt < 8 && !chosen; ++attempt ) {
        listed = market.PickEmployer ();
        if ( !listed ) break;
        Company *company = game->GetWorld ()->GetCompany ( (char *) listed->name.c_str () );
        if ( CanEmploy ( company ) ) chosen = company;
    }

    if ( !chosen ) {
        // Nobody suitable drawn: keep the random employer unless it cannot hire.
        listed = *employer ? market.Find ( (*employer)->name ) : NULL;
        if ( listed && !listed->IsTrading () ) return;
    }
    else
        *employer = chosen;

    if ( !listed ) return;

    int r = PlayerRating ();
    int allowed [11] = { 0 };
    allowed [MISSION_STEALFILE]      = PROB_MISSION_STEALFILE [r];
    allowed [MISSION_DESTROYFILE]    = PROB_MISSION_DESTROYFILE [r];
    allowed [MISSION_FINDDATA]       = PROB_MISSION_FINDDATA [r];
    allowed [MISSION_CHANGEDATA]     = PROB_MISSION_CHANGEDATA [r];
    allowed [MISSION_FRAMEUSER]      = PROB_MISSION_FRAMEUSER [r];
    allowed [MISSION_TRACEUSER]      = PROB_MISSION_TRACEUSER [r];
    allowed [MISSION_CHANGEACCOUNT]  = PROB_MISSION_CHANGEACCOUNT [r];
    allowed [MISSION_REMOVECOMPUTER] = PROB_MISSION_REMOVECOMPUTER [r];
    allowed [MISSION_REMOVECOMPANY]  = PROB_MISSION_REMOVECOMPANY [r];
    allowed [MISSION_REMOVEUSER]     = PROB_MISSION_REMOVEUSER [r];

    *missionType = market.ShapeMissionKind ( listed, *missionType, allowed, 11 );
}

static const char *ReasonText ( int reason )
{
    switch ( reason ) {
        case RI_PAY_EXPANDING:
            return UT ( "market.pay.expanding", "Business is good and we intend to stay ahead of our competitors. We pay for results." );
        case RI_PAY_DEFENSIVE:
            return UT ( "market.pay.defensive", "We have had security problems recently. We want this dealt with quickly and quietly." );
        case RI_PAY_RUTHLESS:
            return UT ( "market.pay.ruthless", "We are paying for your discretion as much as for your skills." );
        case RI_PAY_DISTRESSED_CHEAP:
            return UT ( "market.pay.cheap", "Times are hard for us. This is what we can afford." );
        case RI_PAY_DISTRESSED_DESPERATE:
            return UT ( "market.pay.desperate", "Frankly, the future of this company may depend on this job. Money is no object." );
        case RI_PAY_INVESTIGATED:
            return UT ( "market.pay.investigated", "This has to be done before certain people start asking questions." );
        case RI_PAY_GOOD_STANDING:
            return UT ( "market.pay.goodstanding", "You have done good work for us before. We look after people we can rely on." );
        case RI_PAY_POOR_STANDING:
            return UT ( "market.pay.poorstanding", "Given your history with this company, you are lucky to be offered anything." );
    }
    return NULL;
}

void RiContractOfferPosted ( Mission *mission )
{
    if ( !mission || mission->TYPE == MISSION_SPECIAL || mission->TYPE == MISSION_PAYFINE ) return;
    RiMarket &market = RiMarketGet ();
    const RiMktCompany *c = market.Find ( mission->employer );
    if ( !c || mission->payment <= 0 ) return;

    RiPayOffer offer = market.PriceOffer ( c, mission->TYPE );
    offer.multiplier *= RiWorldEconPayFactor ( mission->employer );        // ReImagined: living economy, treasury state

    int oldPay = mission->payment;
    int newPay = (int) ( oldPay * offer.multiplier / 100.0 + 0.5 ) * 100;
    if ( newPay < 100 ) newPay = 100;
    RiWorldEconEscrow ( mission->employer, newPay );                       // ReImagined: living economy, weekly contract budget
    if ( newPay == oldPay ) return;

    int newMax = mission->maxpayment > oldPay ? (int) ( mission->maxpayment * offer.multiplier / 100.0 + 0.5 ) * 100 : newPay;
    if ( newMax < newPay ) newMax = newPay;
    mission->SetPayment ( newPay, newMax );

    // The board text quotes the payment: keep it true.
    char *details = mission->GetDetails ();
    if ( details ) {
        char oldText [32], newText [32];
        snprintf ( oldText, sizeof ( oldText ), " %d ", oldPay );
        snprintf ( newText, sizeof ( newText ), " %d ", newPay );
        std::string text = details;
        size_t at = text.find ( oldText );
        if ( at != std::string::npos ) {
            text.replace ( at, strlen ( oldText ), newText );
            mission->SetDetails ( (char *) text.c_str () );
        }
    }

    const char *reason = ReasonText ( offer.reason );
    if ( reason ) mission->SetWhySoMuchMoney ( (char *) reason );
}

double RiContractHiringWeight ( const char *company )
{
    RiMarket &market = RiMarketGet ();
    const RiMktCompany *c = market.Find ( company );
    return c ? market.HiringWeight ( c ) : 1.0;
}

double RiContractNeed ( const char *company, int missionType )
{
    RiMarket &market = RiMarketGet ();
    const RiMktCompany *c = market.Find ( company );
    return c ? market.NeedWeight ( c, missionType ) : 1.0;
}

double RiContractPayMultiplier ( const char *company, int missionType )
{
    RiMarket &market = RiMarketGet ();
    const RiMktCompany *c = market.Find ( company );
    return c ? market.PriceOffer ( c, missionType ).multiplier : 1.0;
}


// === Jobs posted because of market events ===================================

static Computer *ComputerOf ( const char *company, int typeMask )
{
    DArray <Computer *> *all = game->GetWorld ()->computers.ConvertToDArray ();
    Computer *found = NULL;
    for ( int i = 0; i < all->Size () && !found; ++i ) {
        if ( !all->ValidIndex ( i ) ) continue;
        Computer *comp = all->GetData ( i );
        if ( comp && ( comp->TYPE & typeMask ) && comp->istargetable && strcmp ( comp->companyname, company ) == 0 ) found = comp;
    }
    delete all;
    return found;
}

static Company *Employer ( const char *name )
{
    Company *company = name ? game->GetWorld ()->GetCompany ( (char *) name ) : NULL;
    if ( !CanEmploy ( company ) ) return NULL;
    const RiMktCompany *c = RiMarketGet ().Find ( name );
    return ( c && c->IsTrading () ) ? company : NULL;
}

static bool Targetable ( const char *name )
{
    Company *company = name ? game->GetWorld ()->GetCompany ( (char *) name ) : NULL;
    return CanEmploy ( company );           // never aim generated jobs at Uplink, the state or the story
}

void RiContractsOnTakeoverBattle ( const char *target, const char *bidder )
{
#ifndef DEMOGAME
    if ( !Targetable ( target ) || !Targetable ( bidder ) ) return;

    // The target's board wants ammunition against the bidder.
    Company *defender = Employer ( target );
    Computer *bidderFiles = ComputerOf ( bidder, COMPUTER_TYPE_INTERNALSERVICESMACHINE );
    if ( defender && bidderFiles )
        RiContractOfferPosted ( MissionGenerator::Generate_StealAllFiles ( defender, bidderFiles ) );

    // Another rival of the target would rather the deal fell through: a target
    // in visible trouble scares the buyer off.
    const RiMktCompany *t = RiMarketGet ().Find ( target );
    Computer *targetFiles = ComputerOf ( target, COMPUTER_TYPE_INTERNALSERVICESMACHINE );
    if ( t && targetFiles ) {
        for ( int r = 0; r < RI_MKT_MAX_RIVALS; ++r ) {
            if ( t->rivals [r].empty () || t->rivals [r] == bidder ) continue;
            Company *spoiler = Employer ( t->rivals [r].c_str () );
            if ( spoiler ) {
                RiContractOfferPosted ( MissionGenerator::Generate_DestroyAllFiles ( spoiler, targetFiles ) );
                break;
            }
        }
    }
#endif
}

void RiContractsOnRivalSuccess ( const char *winner )
{
#ifndef DEMOGAME
    if ( !Targetable ( winner ) ) return;
    const RiMktCompany *w = RiMarketGet ().Find ( winner );
    Computer *files = ComputerOf ( winner, COMPUTER_TYPE_CENTRALMAINFRAME | COMPUTER_TYPE_INTERNALSERVICESMACHINE );
    if ( !w || !files ) return;

    for ( int r = 0; r < RI_MKT_MAX_RIVALS; ++r ) {
        if ( w->rivals [r].empty () ) continue;
        Company *rival = Employer ( w->rivals [r].c_str () );
        if ( rival ) {
            RiContractOfferPosted ( MissionGenerator::Generate_StealAllFiles ( rival, files ) );
            return;
        }
    }
#endif
}

void RiContractsOnScandal ( const char *company )
{
    Company *employer = Employer ( company );
    if ( employer ) RiContractOfferPosted ( MissionGenerator::Generate_ChangeData ( employer ) );
}


// === Hooks into the mission registry (reimagined/missions/missionhooks.h) ===
//
// Random BBS contracts are drawn by the registry: several candidate employers
// compete, weighted by these hooks, so the board mirrors the market.

static std::string g_lastEmployer;
static int         g_lastReason = RI_PAY_NORMAL;

static double MarketWeight ( const RiMissionOffer &offer, void * )
{
    RiMarket &market = RiMarketGet ();
    const RiMktCompany *c = offer.employer ? market.Find ( offer.employer->name ) : NULL;
    if ( !c ) return 1.0;                                   // not listed: the market has no opinion
    return market.HiringWeight ( c ) * market.NeedWeight ( c, offer.TYPE );
}

static double MarketPay ( const RiMissionOffer &offer, Mission *, void * )
{
    RiMarket &market = RiMarketGet ();
    const RiMktCompany *c = offer.employer ? market.Find ( offer.employer->name ) : NULL;
    if ( !c ) return 1.0;
    RiPayOffer pay = market.PriceOffer ( c, offer.TYPE );
    g_lastEmployer = c->name;
    g_lastReason = pay.reason;
    return pay.multiplier;
}

static void MarketPosted ( const RiMissionEventInfo &info, void * )
{
    if ( info.event != RI_MISSION_POSTED || !info.mission || !info.employer ) return;
    if ( g_lastEmployer != info.employer ) return;
    const char *reason = ReasonText ( g_lastReason );
    if ( reason ) info.mission->SetWhySoMuchMoney ( (char *) reason );
    g_lastEmployer.clear ();
}

static RiMissionHookRegistrar     s_marketOffers ( "B5.market", MarketWeight, MarketPay, NULL );
static RiMissionObserverRegistrar s_marketPosted ( "B5.posted", MarketPosted, NULL );
