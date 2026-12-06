// ReImagined (D2-c): mission-kind registry.
//
// A "kind" is a mission generator written in code. Data files
// (data/missions/*.json, see missiondata.h) decide which kinds are posted on
// the Uplink BBS, how often per Uplink rating, how much they pay, and which
// twists and multi-stage chains use them. Adding a new kind of contract is:
//
//   1. write the generator (and, for a new mission TYPE, its completion check),
//   2. register it in your own .cpp:
//
//        static Mission *GenDnsRedirect ( const RiMissionGenContext &ctx ) { ... }
//        static bool     DoneDnsRedirect ( Mission *m, Person *p, Message *msg ) { ... }
//        static const RiMissionKind kDns = { "dns_redirect", MISSION_RI_DNSREDIRECT,
//                                            GenDnsRedirect, DoneDnsRedirect, 0, 0, 25, false };
//        RI_REGISTER_MISSION_KIND ( kDns );
//
//   3. give it a row in data/missions/<yours>.json:
//        { "id": "dns_redirect", "kind": "dns_redirect", "weight": [0,0,0,0,5,10] }
//
// A generator returns a Mission it has posted with CompanyUplink::CreateMission
// (like every MissionGenerator::Generate_* does), or NULL to skip this round.
//
// New mission TYPE values come from your slot's range,
// RI_MISSIONTYPE_FIRST(RI_SLOT_B8) .. +9, so they never collide with vanilla
// (0..20) or another feature. MissionGenerator::IsMissionComplete hands those
// TYPEs to the kind's 'complete' function. Full guide: docs/reimagined/MISSIONS.md.

#ifndef _included_reimagined_missionregistry_h
#define _included_reimagined_missionregistry_h

#include "reimagined/core/ids.h"
#include "reimagined/core/registrar.h"

class Company;
class Computer;
class Mission;
class Person;
class Message;
class RiJson;

#define RI_MISSIONTYPE_BASE             100
#define RI_MISSIONTYPE_PER_SLOT         10
#define RI_MISSIONTYPE_FIRST(slot)      ( RI_MISSIONTYPE_BASE + (slot) * RI_MISSIONTYPE_PER_SLOT )
#define RI_MISSIONTYPE_LAST(slot)       ( RI_MISSIONTYPE_FIRST(slot) + RI_MISSIONTYPE_PER_SLOT - 1 )

// Flags describing an offer (also passed to the market hooks, missionhooks.h).
#define RI_OFFER_TIMED              0x01    // has a time limit
#define RI_OFFER_MULTISTAGE         0x02    // part of a multi-stage chain
#define RI_OFFER_INVESTIGATION      0x04    // investigation-style (trace a person across systems)
#define RI_OFFER_PREMIUM            0x08    // bonus rate (the "premium" twist)

struct RiMissionGenContext
{
    Company      *employer;     // never NULL
    Computer     *target;       // chain stages: the shared target; NULL lets the kind choose
    const RiJson *params;       // the data row's "params" object (never NULL, may be empty)
    int           stage;        // 0-based stage of a chain, 0 for a single contract
    int           stages;       // 1 for a single contract
};

typedef Mission *(*RiMissionGenerateFn) ( const RiMissionGenContext &ctx );
typedef bool     (*RiMissionCompleteFn) ( Mission *mission, Person *person, Message *message );

struct RiMissionKind
{
    const char          *key;           // lower case, used by the data files
    int                  TYPE;          // the MISSION_* TYPE the generator produces
    RiMissionGenerateFn  generate;      // required
    RiMissionCompleteFn  complete;      // required for TYPEs >= RI_MISSIONTYPE_BASE; NULL for vanilla TYPEs
    int                  targetMask;    // COMPUTER_TYPE_* bits accepted as ctx.target; 0 = ignores ctx.target
    unsigned             flags;         // RI_OFFER_* this kind always has
    int                  neuromancer;   // Neuromancer change on completion, for TYPEs >= RI_MISSIONTYPE_BASE
    bool                 vanilla;       // also offered in profiles created before B6 (see MISSIONS.md)
};

bool                 RiRegisterMissionKind    ( const RiMissionKind &kind );
const RiMissionKind *RiFindMissionKind        ( const char *key );
const RiMissionKind *RiFindMissionKindByType  ( int TYPE );     // only kinds with their own TYPE (>= RI_MISSIONTYPE_BASE)
int                  RiMissionKindCount       ();
const RiMissionKind *RiGetMissionKind         ( int index );

struct RiMissionKindRegistrar
{
    RiMissionKindRegistrar ( const RiMissionKind &kind ) { RiRegisterMissionKind ( kind ); }
};

#define RI_REGISTER_MISSION_KIND(kind) \
    static RiMissionKindRegistrar RI_UNIQUE_NAME(ri_missionkind_) ( kind )

// ---- used by the game ------------------------------------------------------

// Loads data/missions/*.json once (later calls do nothing). Called from
// MissionGenerator::Initialise. Returns the number of usable BBS entries.
int RiMissionDataLoad ();

// Picks and generates one random BBS contract for the player's rating, using
// the data weights, the market hooks and (in B6 profiles) twists and chains.
// Returns the mission, or NULL if this round produced none. 'handled' is set
// to false if there is no mission data at all, so the caller can fall back to
// the vanilla tables.
Mission *RiMissionGenerateRandom ( bool &handled );

// The merged data tables (after RiMissionDataLoad).
const struct RiMissionTables &RiMissionGetTables ();

// Generates a contract from one data entry (by id) for an employer.
// Twists are not rolled. For tests, cheats and other features.
Mission *RiMissionGenerateEntry ( const char *entryid, Company *employer );

#endif
