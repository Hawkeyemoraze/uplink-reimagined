/*

  ReImagined: data buy-back, the rules (docs/reimagined/BUYBACK.md)

  A contract tells the player to destroy a file at a company. If the player copied the file to
  the gateway first, the company thinks its data is gone for good. The player may mail the
  company's "recovery desk" and sell the lost data back, a quiet second payday:

    - the company's reserve comes from what the contract paid, the company's valuation and
      how sensitive the file is (size);
    - the player asks a price (the first number in the mail; none = "make me an offer");
      the company counters up to three rounds;
    - once a deal is struck the player mails the file as an attachment; the money lands later;
    - every contact and the hand-over can be a sting: the more the player asks, the hotter the
      company already runs, the more rounds, the likelier. A sting costs the file's
      "recovery" (nothing paid) and heat with the feds, the victim and the original employer;
    - a sale can reach the original employer, who did not pay to have the data sold on.

  Rules only, no engine dependencies. Unit tested in tests/reimagined/test_buyback.cpp.

  */

#ifndef _included_reimagined_buybackrules_h
#define _included_reimagined_buybackrules_h

#include <stdint.h>
#include <stdio.h>
#include <string>
#include <vector>

// Lot states (saved: never renumber).
#define RI_BB_HELD      0       // the player holds the copy, nobody was contacted
#define RI_BB_WAITING   1       // the company's reply is pending
#define RI_BB_COUNTER   2       // the company made an offer, the player's turn
#define RI_BB_DEAL      3       // price agreed, the player must hand the file over
#define RI_BB_PAYING    4       // file handed over, the money is on its way
#define RI_BB_PAID      5
#define RI_BB_STUNG     6       // it was a trap
#define RI_BB_REFUSED   7       // the company walked away
#define RI_BB_EXPIRED   8       // the company reconstructed the data or the deal went stale
#define RI_BB_VOID      9       // the player deleted the copy

// What a reply turned into.
#define RI_BB_OUT_ACCEPT    0   // deal at 'price'
#define RI_BB_OUT_COUNTER   1   // company offers 'price'
#define RI_BB_OUT_REFUSE    2
#define RI_BB_OUT_STING     3

struct RiBbTuning
{
    double reserveMult;         // reserve = payment x this x valuation x sizeFactor
    double sizeFactorPerGq;     // + this per Gq of file, up to sizeFactorMax
    double sizeFactorMax;
    double openShare;           // first offer, share of reserve
    double acceptShare;         // an ask at or under this x reserve is accepted at once
    double refuseShare;         // an ask over this x reserve is turned down (see refuseChance)
    double refuseChance;
    double concede;             // share of the gap closed per round
    double meetShare;           // offer reaches this share of the ask: deal
    int    maxRounds;
    double stingBase, stingPerCorpTier, stingPerFedsTier, stingPerRound, stingGreed, stingMax;
    double stingHandover;       // sting chance at hand-over, x the contact chance
    int    replyHoursMin, replyHoursMax;
    int    payHoursMin, payHoursMax;
    int    expireDays;          // from the contract's completion
    int    dealHours;           // the player has this long to hand the file over
    double employerFindsOut;    // chance a sale reaches the original employer
    double heatSting [3];       // feds, victim, employer
    double heatSale  [3];       // feds, victim, employer (when found out: heatEmployer)
    double heatEmployer;
    int    maxLots;

    RiBbTuning ();
};

RiBbTuning &RiBbTune ();

struct RiBbLot
{
    std::string company;        // the victim
    std::string employer;       // who paid for the destruction
    std::string file;           // title of the file the player kept
    int     payment;            // what the contract paid
    int     sizeGq;
    double  valuation;          // 0.6 .. 2.0
    int     state;
    int     rounds;
    int     ask;                // the player's latest ask
    int     offer;              // the company's latest offer
    int     price;              // agreed
    int     dueHour;            // game hour the next reply or payment lands
    int     expiresHour;
    int     corpTier, fedsTier; // snapshot when contacted (for the sting roll and the text)
    uint32_t seed;
    RiBbLot ();
};

int    RiBbReserve ( const RiBbLot &lot );
double RiBbStingChance ( const RiBbLot &lot, int ask, int corpTier, int fedsTier, bool handover );

struct RiBbReply
{
    int outcome;
    int price;                  // deal price or counter offer; 0 for refuse / sting
};

// The company's answer to the player's ask (ask <= 0: "make me an offer"). Advances lot.rounds / offer / ask / state
// and draws from lot.seed. Valid for lots in HELD or COUNTER.
RiBbReply RiBbRespond ( RiBbLot &lot, int ask, int corpTier, int fedsTier );

// The player hands the file over. Returns RI_BB_OUT_ACCEPT (paying) or RI_BB_OUT_STING.
int RiBbHandOver ( RiBbLot &lot, int corpTier, int fedsTier );

// First number in a mail body, 0 when there is none. "k" / "K" suffix means thousands. Capped.
int RiBbParseAsk ( const std::string &text );

// ---- the saved lots -----------------------------------------------------------------------

struct RiBbState
{
    std::vector<RiBbLot> lots;
    int  sold, stung;           // lifetime
    int  earned;                // lifetime credits
    bool introMailed;
    RiBbState () { Clear (); }
    void Clear ();
    RiBbLot *Find ( const std::string &company, const std::string &file );
    RiBbLot *FindByCompany ( const std::string &company );
    // Open lots first; drops the oldest finished lots over maxLots.
    void Trim ();
};

RiBbState &RiBbStateGet ();
void RiBbSave ( FILE *f );
bool RiBbLoad ( FILE *f );

#endif
