// ReImagined (D2-c): mission tables read from data/missions/*.json.
//
// This part is pure data (no game objects), so it can be unit tested on its
// own (tests/reimagined/test_missions.cpp). The game side, which turns these
// rows into missions, lives in missionregistry.cpp and missiontwists.cpp.
//
// A file holds up to three lists, all merged by "id" in layer order (base game
// first, then mods), the same rules as D2-a/D2-b: a new id is added, an
// existing id only changes the fields given, "remove": true drops it.
//
//   "missions": contracts posted on the Uplink BBS. Each names a "kind" (a
//               generator registered in code, see missionregistry.h) and a
//               weight per Uplink rating.
//   "twists":   modifiers rolled on top of a posted contract ("timed").
//   "chains":   multi-stage contracts: an ordered list of kinds for one
//               employer against one target.
//
// Format and examples: docs/reimagined/MODDING.md ("Missions (D2-c)") and
// docs/reimagined/MISSIONS.md.

#ifndef _included_reimagined_missiondata_h
#define _included_reimagined_missiondata_h

#include <string>
#include <vector>

#include "reimagined/data/rijson.h"

#define RI_MISSION_RATINGS      17          // == NUM_UPLINKRATINGS (checked in missionregistry.cpp)

// ---- world-state conditions (living economy) -------------------------------------
//
// "when" on a mission, twist or chain says which employers may use it; "react" on a
// mission or chain multiplies its weight for employers in a given state:
//
//   "when":  { "stress": ["crunch"], "life": ["ruthless", "expanding"], "sector": "slump",
//              "state": ["breach"], "budget_min": 5000, "runway_max": 6 }
//   "react": [ { "when": { "life": ["ruthless"] }, "weight": 2.0 } ]
//
// Every given key must hold (lists mean "any of"). Keys: stress (flush, tight, crunch),
// life (stable, expanding, defensive, ruthless, distressed, investigated), sector (boom,
// slump, steady), state (breach, scandal, takeover), budget_min / budget_max (credits of
// weekly contract budget left), runway_min / runway_max (months of cash).
// The pure matcher below has no game dependency; missionreact.cpp builds the view.

enum { RI_WSTRESS_FLUSH = 1, RI_WSTRESS_TIGHT = 2, RI_WSTRESS_CRUNCH = 4 };
enum { RI_WMOOD_SLUMP = 1, RI_WMOOD_STEADY = 2, RI_WMOOD_BOOM = 4 };
enum { RI_WSTATE_BREACH = 1, RI_WSTATE_SCANDAL = 2, RI_WSTATE_TAKEOVER = 4 };

struct RiMissionWhen
{
    unsigned stress;            // mask of RI_WSTRESS_*, 0 = any
    unsigned life;              // mask of 1 << RiLifestyle, 0 = any
    unsigned mood;              // mask of RI_WMOOD_*, 0 = any
    unsigned state;             // mask of RI_WSTATE_* (any of them), 0 = any
    double   budgetMin, budgetMax;
    double   runwayMin, runwayMax;
    RiMissionWhen () : stress ( 0 ), life ( 0 ), mood ( 0 ), state ( 0 ), budgetMin ( -1 ), budgetMax ( -1 ), runwayMin ( -1 ), runwayMax ( -1 ) {}
    bool IsEmpty () const { return !stress && !life && !mood && !state && budgetMin < 0 && budgetMax < 0 && runwayMin < 0 && runwayMax < 0; }
};

struct RiMissionWorldView       // one employer as the economy and the market see it
{
    int      stress;            // RI_WSTRESS_*
    int      life;              // RiLifestyle
    int      mood;              // RI_WMOOD_*
    unsigned state;             // RI_WSTATE_* flags
    double   budget;
    double   runway;
    RiMissionWorldView () : stress ( RI_WSTRESS_FLUSH ), life ( 0 ), mood ( RI_WMOOD_STEADY ), state ( 0 ), budget ( 0 ), runway ( 12 ) {}
};

struct RiMissionReact
{
    RiMissionWhen when;
    double        weight;       // multiplies the offer weight
    RiMissionReact () : weight ( 1.0 ) {}
};

bool   RiMissionWhenMatch ( const RiMissionWhen &when, const RiMissionWorldView &view );
// Product of the weights of every matching reaction (1 if none).
double RiMissionReactFactor ( const std::vector<RiMissionReact> &react, const RiMissionWorldView &view );

struct RiMissionEntryDef
{
    std::string id;
    std::string kind;
    double      weight [RI_MISSION_RATINGS];
    double      paymentScale;               // multiplies the generated payment, default 1
    std::string hub;                        // HUBS: "legal" or "black_market"; empty = the kind's default (hubs.h)
    bool        enabled;
    RiJson      params;                     // kind-specific settings ("params": { ... }), merged member by member
    std::string source;                     // file of the last change, for messages
    RiMissionWhen when;                     // employers allowed to post it
    std::vector<RiMissionReact> react;      // weight reactions to the employer's state

    RiMissionEntryDef ();
};

struct RiMissionTwistDef
{
    std::string id;
    std::string kind;                       // "timed" (time limit) or "premium" (bonus pay, no clock)
    std::string group;                      // twists of one group exclude each other; default: the kind
    RiMissionWhen when;                     // employers it can happen to
    double      chance [RI_MISSION_RATINGS];   // percent, per Uplink rating
    std::vector<std::string> appliesTo;     // mission entry ids; empty = every entry
    int         hoursMin, hoursMax;         // time allowed from acceptance
    double      paymentScale;
    bool        enabled;
    std::string source;

    RiMissionTwistDef ();
};

struct RiMissionChainDef
{
    std::string id;
    double      weight [RI_MISSION_RATINGS];
    std::vector<std::string> stages;        // kind keys, in order (2 to RI_MISSION_CHAIN_MAX)
    std::string target;                     // "internal", "mainframe", "bank", "any"
    double      bonus;                      // final bonus as a fraction of the stage payments
    int         hoursPerStage;              // 0 = no time limit
    double      paymentScale;
    bool        enabled;
    std::string source;
    RiMissionWhen when;
    std::vector<RiMissionReact> react;

    RiMissionChainDef ();
};

#define RI_MISSION_CHAIN_MAX    5

struct RiMissionTables
{
    std::vector<RiMissionEntryDef> entries;
    std::vector<RiMissionTwistDef> twists;
    std::vector<RiMissionChainDef> chains;
    std::vector<std::string>       warnings;

    void Clear () { entries.clear (); twists.clear (); chains.clear (); warnings.clear (); }

    const RiMissionEntryDef *FindEntry ( const std::string &id ) const;
    const RiMissionChainDef *FindChain ( const std::string &id ) const;
};

// Merges one parsed data file into the tables. Problems become warnings
// ("DATA : <source> line N: ...") and skip the bad row; nothing throws.
void RiMissionTablesApplyFile ( RiMissionTables &tables, const RiJson &root, const std::string &source );

// Reads a per-rating table: a number (same for every rating) or an array
// (a short array repeats its last value). Returns false if the value has the
// wrong type; 'out' is left unchanged then.
bool RiMissionReadRatingTable ( const RiJson &value, double out [RI_MISSION_RATINGS] );

// Weighted choice. r is a uniform random number in [0, 1). Returns the index,
// or -1 if no weight is positive. Negative weights count as 0.
int RiWeightedPick ( const std::vector<double> &weights, double r );

// Replaces the first "<oldpayment> credits" in text with "<newpayment> credits"
// (the payment line the generators write into a contract's details).
std::string RiMissionRewritePayment ( const std::string &text, int oldpayment, int newpayment );

// Rounds a payment the way the generators do (down to whole hundreds, at least 100).
int RiMissionRoundPayment ( double payment );

#endif
