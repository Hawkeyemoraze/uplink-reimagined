// ReImagined: data buy-back rules. See buybackrules.h.
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <algorithm>

#include "reimagined/buyback/buybackrules.h"
#include "reimagined/core/saveio.h"

RiBbTuning::RiBbTuning ()
    : reserveMult ( 1.6 ), sizeFactorPerGq ( 0.02 ), sizeFactorMax ( 1.5 ),
      openShare ( 0.45 ), acceptShare ( 0.6 ), refuseShare ( 1.8 ), refuseChance ( 0.5 ),
      concede ( 0.5 ), meetShare ( 0.85 ), maxRounds ( 3 ),
      stingBase ( 0.06 ), stingPerCorpTier ( 0.05 ), stingPerFedsTier ( 0.03 ), stingPerRound ( 0.04 ),
      stingGreed ( 0.25 ), stingMax ( 0.7 ), stingHandover ( 0.6 ),
      replyHoursMin ( 3 ), replyHoursMax ( 14 ), payHoursMin ( 6 ), payHoursMax ( 30 ),
      expireDays ( 14 ), dealHours ( 48 ), employerFindsOut ( 0.3 ), heatEmployer ( 30 ), maxLots ( 12 )
{
    heatSting [0] = 25; heatSting [1] = 20; heatSting [2] = 15;
    heatSale  [0] = 2;  heatSale  [1] = 6;  heatSale  [2] = 0;
}

RiBbTuning &RiBbTune () { static RiBbTuning t; return t; }

RiBbLot::RiBbLot ()
    : payment ( 0 ), sizeGq ( 1 ), valuation ( 1.0 ), state ( RI_BB_HELD ), rounds ( 0 ), ask ( 0 ), offer ( 0 ), price ( 0 ),
      dueHour ( 0 ), expiresHour ( 0 ), corpTier ( 0 ), fedsTier ( 0 ), seed ( 1 ) {}

static uint32_t Next ( RiBbLot &lot )
{
    lot.seed = lot.seed * 1664525u + 1013904223u;
    return lot.seed >> 8;
}
static double Roll ( RiBbLot &lot ) { return ( Next ( lot ) & 0xFFFF ) / 65536.0; }

int RiBbReserve ( const RiBbLot &lot )
{
    const RiBbTuning &t = RiBbTune ();
    double sizeF = 1.0 + std::min ( t.sizeFactorMax, t.sizeFactorPerGq * lot.sizeGq );
    double v = lot.payment * t.reserveMult * lot.valuation * sizeF;
    if ( v < 100 ) v = 100;
    return (int) v;
}

double RiBbStingChance ( const RiBbLot &lot, int ask, int corpTier, int fedsTier, bool handover )
{
    const RiBbTuning &t = RiBbTune ();
    double greed = 0;
    int reserve = RiBbReserve ( lot );
    if ( ask > 0 && reserve > 0 ) greed = std::max ( 0.0, (double) ask / reserve - 1.0 );
    double p = t.stingBase + t.stingPerCorpTier * corpTier + t.stingPerFedsTier * fedsTier
             + t.stingPerRound * lot.rounds + t.stingGreed * greed;
    if ( handover ) p *= t.stingHandover;
    return std::max ( 0.0, std::min ( t.stingMax, p ) );
}

RiBbReply RiBbRespond ( RiBbLot &lot, int ask, int corpTier, int fedsTier )
{
    const RiBbTuning &t = RiBbTune ();
    RiBbReply r; r.outcome = RI_BB_OUT_REFUSE; r.price = 0;
    int reserve = RiBbReserve ( lot );
    lot.corpTier = corpTier; lot.fedsTier = fedsTier;

    if ( Roll ( lot ) < RiBbStingChance ( lot, ask, corpTier, fedsTier, false ) ) {
        lot.state = RI_BB_STUNG;
        r.outcome = RI_BB_OUT_STING;
        return r;
    }
    ++lot.rounds;
    if ( ask > 0 ) lot.ask = ask;

    if ( ask > 0 && ask <= (int) ( reserve * t.acceptShare ) ) {
        lot.price = ask; lot.offer = ask; lot.state = RI_BB_DEAL;
        r.outcome = RI_BB_OUT_ACCEPT; r.price = ask;
        return r;
    }
    if ( ask > (int) ( reserve * t.refuseShare ) && Roll ( lot ) < t.refuseChance ) {
        lot.state = RI_BB_REFUSED;
        return r;
    }
    int open = (int) ( reserve * t.openShare );
    int offer = lot.offer > 0 ? lot.offer : open;
    if ( lot.offer > 0 ) {
        // the company moves toward the ask, never past its reserve
        double target = ask > 0 ? std::min ( (double) ask, (double) reserve ) : (double) reserve;
        offer = lot.offer + (int) ( ( target - lot.offer ) * t.concede );
    }
    lot.offer = offer;
    if ( ask > 0 && offer >= (int) ( ask * t.meetShare ) ) {
        lot.price = std::min ( ask, offer > ask ? ask : std::max ( offer, (int) ( ask * t.meetShare ) ) );
        lot.state = RI_BB_DEAL;
        r.outcome = RI_BB_OUT_ACCEPT; r.price = lot.price;
        return r;
    }
    if ( lot.rounds >= t.maxRounds ) {
        // out of patience: take the offer or leave it
        lot.price = offer; lot.state = RI_BB_DEAL;
        r.outcome = RI_BB_OUT_ACCEPT; r.price = offer;
        if ( ask > 0 && offer < (int) ( ask * 0.5 ) ) { lot.state = RI_BB_REFUSED; lot.price = 0; r.outcome = RI_BB_OUT_REFUSE; r.price = 0; }
        return r;
    }
    lot.state = RI_BB_COUNTER;
    r.outcome = RI_BB_OUT_COUNTER; r.price = offer;
    return r;
}

int RiBbHandOver ( RiBbLot &lot, int corpTier, int fedsTier )
{
    if ( Roll ( lot ) < RiBbStingChance ( lot, lot.price, corpTier, fedsTier, true ) ) {
        lot.state = RI_BB_STUNG;
        return RI_BB_OUT_STING;
    }
    lot.state = RI_BB_PAYING;
    return RI_BB_OUT_ACCEPT;
}

int RiBbParseAsk ( const std::string &text )
{
    for ( size_t i = 0; i < text.size (); ++i ) {
        if ( !isdigit ( (unsigned char) text [i] ) ) continue;
        long long v = 0;
        size_t j = i;
        for ( ; j < text.size (); ++j ) {
            unsigned char c = (unsigned char) text [j];
            if ( isdigit ( c ) ) { v = v * 10 + ( c - '0' ); if ( v > 100000000 ) v = 100000000; }
            else if ( c == ',' && j + 1 < text.size () && isdigit ( (unsigned char) text [j + 1] ) ) continue;
            else break;
        }
        if ( j < text.size () && ( text [j] == 'k' || text [j] == 'K' ) ) v *= 1000;
        if ( v > 10000000 ) v = 10000000;
        return (int) v;
    }
    return 0;
}

void RiBbState::Clear () { lots.clear (); sold = stung = earned = 0; introMailed = false; }

RiBbLot *RiBbState::Find ( const std::string &company, const std::string &file )
{
    for ( size_t i = 0; i < lots.size (); ++i ) if ( lots [i].company == company && lots [i].file == file ) return &lots [i];
    return NULL;
}

static bool Open ( const RiBbLot &l ) { return l.state >= RI_BB_HELD && l.state <= RI_BB_PAYING; }

RiBbLot *RiBbState::FindByCompany ( const std::string &company )
{
    RiBbLot *best = NULL;
    for ( size_t i = 0; i < lots.size (); ++i )
        if ( lots [i].company == company && Open ( lots [i] ) && ( !best || lots [i].state > best->state ) ) best = &lots [i];
    return best;
}

void RiBbState::Trim ()
{
    int cap = RiBbTune ().maxLots;
    while ( (int) lots.size () > cap ) {
        size_t victim = lots.size ();
        for ( size_t i = 0; i < lots.size (); ++i ) if ( !Open ( lots [i] ) ) { victim = i; break; }
        if ( victim == lots.size () ) victim = 0;
        lots.erase ( lots.begin () + victim );
    }
}

RiBbState &RiBbStateGet () { static RiBbState s; return s; }

void RiBbSave ( FILE *f )
{
    const RiBbState &s = RiBbStateGet ();
    RiWriteInt ( f, s.sold ); RiWriteInt ( f, s.stung ); RiWriteInt ( f, s.earned ); RiWriteInt ( f, s.introMailed ? 1 : 0 );
    RiWriteInt ( f, (int) s.lots.size () );
    for ( size_t i = 0; i < s.lots.size (); ++i ) {
        const RiBbLot &l = s.lots [i];
        RiWriteStr ( f, l.company ); RiWriteStr ( f, l.employer ); RiWriteStr ( f, l.file );
        RiWriteInt ( f, l.payment ); RiWriteInt ( f, l.sizeGq ); RiWriteInt ( f, (int) ( l.valuation * 1000 ) );
        RiWriteInt ( f, l.state ); RiWriteInt ( f, l.rounds ); RiWriteInt ( f, l.ask ); RiWriteInt ( f, l.offer ); RiWriteInt ( f, l.price );
        RiWriteInt ( f, l.dueHour ); RiWriteInt ( f, l.expiresHour ); RiWriteInt ( f, l.corpTier ); RiWriteInt ( f, l.fedsTier );
        RiWriteInt ( f, (int32_t) l.seed );
    }
}

bool RiBbLoad ( FILE *f )
{
    RiBbState &s = RiBbStateGet ();
    s.Clear ();
    int32_t intro = 0, n = 0;
    if ( !RiReadInt ( f, s.sold ) || !RiReadInt ( f, s.stung ) || !RiReadInt ( f, s.earned ) || !RiReadInt ( f, intro ) || !RiReadCount ( f, n, 1000 ) ) { s.Clear (); return false; }
    s.introMailed = intro != 0;
    for ( int i = 0; i < n; ++i ) {
        RiBbLot l;
        int32_t val = 0, seed = 0;
        if ( !RiReadStr ( f, l.company ) || !RiReadStr ( f, l.employer ) || !RiReadStr ( f, l.file ) ||
             !RiReadInt ( f, l.payment ) || !RiReadInt ( f, l.sizeGq ) || !RiReadInt ( f, val ) ||
             !RiReadInt ( f, l.state ) || !RiReadInt ( f, l.rounds ) || !RiReadInt ( f, l.ask ) || !RiReadInt ( f, l.offer ) || !RiReadInt ( f, l.price ) ||
             !RiReadInt ( f, l.dueHour ) || !RiReadInt ( f, l.expiresHour ) || !RiReadInt ( f, l.corpTier ) || !RiReadInt ( f, l.fedsTier ) ||
             !RiReadInt ( f, seed ) ) { s.Clear (); return false; }
        if ( l.state < RI_BB_HELD || l.state > RI_BB_VOID ) { s.Clear (); return false; }
        l.valuation = val / 1000.0;
        l.seed = (uint32_t) seed;
        s.lots.push_back ( l );
    }
    return true;
}
