// ReImagined (B3 rivals): persistent named hacker rules, data and save payload.
// No game or renderer dependencies; the engine adapter is rivals_game.cpp.
#ifndef _included_reimagined_rivalrules_h
#define _included_reimagined_rivalrules_h

#include <stdio.h>
#include <stdint.h>
#include <string>
#include <vector>

class RiJson;

struct RiRivalDef
{
    std::string id, name, handle, specialty, personality, homeServer, sector;
    std::vector<std::string> turf;
    std::string taunt, offer, warning, tip;
    int skill, aggression, greed, grudgeHolding;
    bool exposable;
    RiRivalDef ();
};

struct RiRivalState
{
    long long money, score;
    int notoriety, grudge, contracts, shocks, jobs;
    bool exposed, allied;
    long long nextJobDay, lastContactDay, lastAttackDay;
    RiRivalState ();
    bool Active () const { return !exposed && !allied; }
};

struct RiRivalTuning
{
    int claimWindowMin, claimWindowMax, minContractsLeft;
    int incomeCapPerJob, contactCooldownDays, attackCooldownDays;
    double maxClaimShare, grudgeSnoopThreshold, grudgeAttackThreshold;
    int claimMailHours;
    int contactMinRating;           // balance playtest: unprovoked "I have seen your work" mails wait until the player has this Uplink rating             // balance playtest: at most one "Contract taken" mail this often, and only for work the player could take
    RiRivalTuning ();
};

struct RiRivalJob
{
    int rival, payment, score, shockKind;
    RiRivalJob () : rival ( -1 ), payment ( 0 ), score ( 0 ), shockKind ( -1 ) {}
};

class RiRivalWorld
{
public:
    std::vector<RiRivalDef> defs;
    std::vector<RiRivalState> states;
    RiRivalTuning tuning;
    uint64_t rng;
    long long day;
    long long offersSeen, claimsMade;
    std::vector<int> claimBias;     // ReImagined (rival goals): per rival, added to the claim weight (set by rivalgoals)

    RiRivalWorld ();
    void Reset ();
    void ClearData ();
    bool AddFromJson ( const RiJson &root, const std::string &source, std::string &error );
    void ReadTuning ( const RiJson &root );
    void SeedMissing ();
    int Find ( const char *handleOrName ) const;
    uint32_t RandInt ( uint32_t n );
    double RandUnit ();

    // One deterministic simulated work day. Jobs that hurt a company are returned
    // for the adapter to feed through RiMarket::ApplyShock (never directly here).
    void AdvanceDay ( float npcSkill, float aggression, std::vector<RiRivalJob> &jobs );

    // Eligible BBS contracts only. Returns -1 when no claim should happen. The
    // caller enforces protected/story exclusions and removes the real mission.
    int ChooseClaim ( int missionType, int payment, int minRating, int eligibleContracts, int pendingClaims = 0 ) const;     // pending: chosen, not yet taken (count toward the cap)
    int ClaimWindowHours ( int rival, int payment, int playerRating ) const;
    void RecordClaim ( int rival, int payment );
    void RecordOffer ();

    void AddGrudge ( int rival, int amount );
    bool Snooping ( int rival ) const;
    double TraceRiskMultiplier () const; // strongest active snooper: 1.00 .. 1.12
    int ChooseCounterAttack () const;
    bool Expose ( int rival );
    bool Ally ( int rival );

    void Save ( FILE *file ) const;
    bool Load ( FILE *file, int version );
};

RiRivalWorld &RiRivals ();

#endif
