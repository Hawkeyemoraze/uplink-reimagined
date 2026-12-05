/*

  ReImagined (Batch 2, legibility): the rules behind the world digest, the
  consequence receipts and the threat radar. Pure code, no engine
  dependencies, unit tested (tests/reimagined/test_legibility.cpp).
  Design: docs/reimagined/LEGIBILITY.md

  Digest: a rolling 24 hour buffer of things the player could have seen,
  ranked and cut to eight lines. Some events are added as they happen (a hack's
  follow-up, an administration); the rest is found by comparing a snapshot of
  the player's relationships taken at the last digest with the state now
  (RiDigestDiff), so the digest never reports anything the screens would not.

  */

#ifndef _included_legrules_h
#define _included_legrules_h

#include <stdint.h>
#include <stdio.h>
#include <string>
#include <vector>

#define RI_DIGEST_WINDOW_HOURS  24
#define RI_DIGEST_MAX_EVENTS    64
#define RI_DIGEST_MAX_LINES     8
#define RI_DIGEST_MIN_LINES     3
#define RI_RECEIPT_MAX          8
#define RI_RECEIPT_LIFE_HOURS   24
#define RI_RECEIPT_MAX_RIVALS   3
#define RI_RECEIPT_MIN_FALL     50      // balance playtest: tenths of a percent; a smaller answer to the player's hack is a digest line, not its own mail

// Digest event kinds (saved: never renumber).
#define RI_DG_FALLOUT       1       // a = company, value = % change since the incident x10, yours = the player caused it
#define RI_DG_ADMIN         2       // a = company
#define RI_DG_LIQUIDATED    3       // a = company
#define RI_DG_RESCUED       4       // a = company, b = rescuer or ""
#define RI_DG_TAKEOVER      5       // a = target, b = bidder
#define RI_DG_PANIC         6
#define RI_DG_BIGMOVE       7       // a = company, value = % change x10, yours = the player holds shares
#define RI_DG_STANDING      8       // a = company, value = change in standing
#define RI_DG_SUSPICION     9       // a = company, value = its suspicion of you now
#define RI_DG_REGULATOR     10      // value: 0 a file was opened, 1 a finding, 2 account suspended
#define RI_DG_FEDS          11      // value = band 0..4 now, b = "up" / "down"
#define RI_DG_NOTORIETY     12      // value = band 0..5 now, b = "up" / "down"
#define RI_DG_THREAT        13      // value: 0 signs of an attack, 1 bounty posted, 2 planted record
#define RI_DG_RANSOM        14      // value: 0 a case drew the federal police, 1 marked money in the books
#define RI_DG_WRAP          15      // value = index % change x10 (the day's close; filler, never alone)
#define RI_DG_COUNT         16

struct RiDigestEvent
{
    int64_t     hour;
    int         kind;
    std::string a, b;
    int         value;
    bool        yours;

    RiDigestEvent () : hour ( 0 ), kind ( 0 ), value ( 0 ), yours ( false ) {}
};

// What the digest compares against: the player's relationships at the last digest.
struct RiDigestRel
{
    std::string company;
    int         standing, heat;
    RiDigestRel () : standing ( 0 ), heat ( 0 ) {}
};

struct RiDigestSnap
{
    bool                    valid;
    std::vector<RiDigestRel> rels;
    int     feds;               // heat 0..100
    int     notoriety;          // 0..100
    int     cases, priors;      // regulator
    bool    banned;
    int     threatsSeen;        // threats that showed signs
    bool    bounty, frame;
    int     ransomFeds;         // open ransom cases with the federal police involved
    bool    marked;

    RiDigestSnap () { Clear (); }
    void Clear ();
    const RiDigestRel *Find ( const std::string &company ) const;
};

// A hack by the player that the market has not answered yet.
struct RiRivalSnap
{
    std::string company;
    int         price100;           // price x 100 when the hack landed
    RiRivalSnap () : price100 ( 0 ) {}
};

struct RiReceipt
{
    std::string company;
    int         kind;               // RiShockKind
    int         sector;
    int         sentiment1000;      // sector sentiment x 1000 when the hack landed
    int64_t     hour;
    std::string beneficiary;        // who ordered it, "" if nobody
    std::vector<RiRivalSnap> rivals;    // the beneficiary first, then the victim's rivals

    RiReceipt () : kind ( 0 ), sector ( -1 ), sentiment1000 ( 0 ), hour ( 0 ) {}
};


// --- digest ---------------------------------------------------------------------

// How much a kind matters, 0..100. Events that involve the player count more.
int  RiDigestWeight ( const RiDigestEvent &e );
bool RiDigestNewsworthy ( const RiDigestEvent &e );     // balance playtest: worth a mail on its own (about the player, or a market-wide failure)

// Finds what changed between two snapshots and adds it to 'out' (hour = now).
void RiDigestDiff ( const RiDigestSnap &prev, const RiDigestSnap &cur, int64_t hour, std::vector<RiDigestEvent> &out );

// Bands used above (exposed for the screens and the tests).
int  RiDigestFedsBand ( int heat );             // 0 .. 4
int  RiDigestNotorietyBand ( int level );       // 0 .. 5

// The events to print: the window, merged by (kind, company), most important
// first, at most 'max'. Indexes into 'events'. A day with nothing but the
// closing wrap returns no lines (no mail); otherwise the wrap fills up to
// RI_DIGEST_MIN_LINES when there is one.
void RiDigestPick ( const std::vector<RiDigestEvent> &events, int64_t nowHour, int max, std::vector<int> &picked );


// --- saved state ---------------------------------------------------------------------

struct RiLegState
{
    std::vector<RiDigestEvent> events;
    RiDigestSnap               snap;
    std::vector<RiReceipt>     receipts;
    int64_t                    lastDigestHour;      // < 0: never
    int                        digestSetting;       // -1 follows the game option, 0 off, 1 on (per agent, set from the radar)
    int                        digestsSent;

    RiLegState () { Reset (); }
    void Reset ();

    void AddEvent ( const RiDigestEvent &e );       // drops the oldest beyond the cap
    void Prune ( int64_t nowHour );                 // drops events and receipts past their time
    void AddReceipt ( const RiReceipt &r );         // replaces one for the same company and kind
    int  FindReceipt ( const std::string &company, int kind ) const;   // index or -1

    void Save ( FILE *f ) const;
    bool Load ( FILE *f, int version );
};

RiLegState &RiLegGet ();

#define RI_LEG_VERSION  1


// --- radar -------------------------------------------------------------------------------

#define RI_SEV_INFO         0
#define RI_SEV_LOW          1
#define RI_SEV_MEDIUM       2
#define RI_SEV_HIGH         3
#define RI_SEV_CRITICAL     4

#define RI_RADAR_TRACE      1       // active trace on the connection
#define RI_RADAR_SUSPICION  2       // a company suspects you
#define RI_RADAR_ATTACK     3       // C1: signs of an attack, an attack under way
#define RI_RADAR_RAID       4       // C1: federal agents
#define RI_RADAR_BOUNTY     5
#define RI_RADAR_FRAME      6
#define RI_RADAR_FEDS       7       // fed heat
#define RI_RADAR_REGULATOR  8       // the trading regulator: cases, findings, suspension
#define RI_RADAR_RANSOM     9       // a ransom case with the federal police, marked money
#define RI_RADAR_FLOOD      10
#define RI_RADAR_NOTORIETY  11

struct RiRadarRow
{
    std::string key;                // stable id: "trace", "corp:Acme" ... (new keys make the daemon speak)
    int         kind;               // RI_RADAR_*
    int         severity;           // RI_SEV_*
    std::string reason;             // shown text, already translated
    std::string eta;                // "" when the system does not know
    int         etaMinutes;         // < 0 unknown
    int         screen;             // local screen to open when clicked, 0 none
    std::string where;              // shown on the right: "Gateway", "Stock" ...

    RiRadarRow () : kind ( 0 ), severity ( 0 ), etaMinutes ( -1 ), screen ( 0 ) {}
};

// Severity of a 0..100 suspicion / heat value.
int  RiRadarSeverityForHeat ( int heat );

// Most severe first; known ETA before unknown, sooner first; then by key so the order is stable.
void RiRadarSort ( std::vector<RiRadarRow> &rows );

// Minutes as a short phrase: "45 min", "3 h", "2 days" ( unit words come from the caller ).
struct RiDuration { int amount; int unit; };    // unit 0 minutes, 1 hours, 2 days
RiDuration RiRadarDuration ( long long minutes );

#endif
