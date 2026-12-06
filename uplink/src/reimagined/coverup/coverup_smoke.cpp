// ReImagined (COVERUP): smoke mode "coverup" (tools/ci/smoke-linux.sh ... coverup).
//
// Case file: the feds reach tier 2, the police records server appears with the player's file, a
// link and a mail; deleting the file halves the floor clock once; at tier 5 all three copies must
// go; being traced on a holder costs a tier. Fall guy: a conviction on another agent names them
// and reveals their gateway, logs rewritten to that address on two company systems count at the
// review, heat moves off the player (through the floor), discovery brings half back and the
// agent's anger, a second fall guy is refused during the cooldown, and being traced on a forged
// system brings everything back and jumps the feds to tier 4. A planted fall guy and an open
// case then go through the real save / log out / load round trip.

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "app/globals.h"
#include "game/game.h"
#include "world/world.h"
#include "world/player.h"
#include "world/agent.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/computer/logbank.h"
#include "world/computer/recordbank.h"
#include "world/generator/worldgenerator.h"

#include "reimagined/coverup/coverrules.h"
#include "reimagined/coverup/coverup_game.h"
#include "reimagined/defense/defense_game.h"
#include "reimagined/defense/defenserules.h"
#include "reimagined/heat/heat.h"
#include "reimagined/rivals/rivalrules.h"
#include "reimagined/smoketest/smoketest.h"

#include "mmgr.h"

namespace {

#define FAILS(msg) do { error = msg; return -1; } while (0)

static std::string s_target, s_targetIp;

Player *P () { return game->GetWorld ()->GetPlayer (); }

Computer *Comp ( const char *name ) { return game->GetWorld ()->GetComputer ( (char *) name ); }

bool HasFile ( const char *computer )
{
    Computer *c = Comp ( computer );
    return c && c->databank.ContainsData ( (char *) RiCoverCaseFileTitle ().c_str () );
}

// What File_Deleter does when it finishes.
bool DeleteFile ( const char *computer )
{
    Computer *c = Comp ( computer );
    if ( !c ) return false;
    std::string title = RiCoverCaseFileTitle ();
    for ( int i = 0; i < c->databank.GetDataSize (); ++i ) {
        Data *d = c->databank.GetDataFile ( i );
        if ( d && strcmp ( d->title, title.c_str () ) == 0 ) { c->databank.RemoveDataFile ( i ); return true; }
    }
    return false;
}

void EnableTiers ()
{
    RiHeatTierConfigSet ( RiDefenseConfig ().heatTiers );
}

// What Log_Modifier leaves behind: the player's own entry, now from another address.
void ForgeLog ( Computer *c, const char *ip )
{
    AccessLog *al = new AccessLog ();
    al->SetProperties ( &game->GetWorld ()->date, (char *) ip, (char *) "PLAYER" );
    c->logbank.AddLog ( al );
}

// Two company systems of different companies to forge.
int Victims ( Computer **out, int want )
{
    int n = 0;
    DArray <Computer *> *comps = game->GetWorld ()->computers.ConvertToDArray ();
    for ( int i = 0; comps && i < comps->Size () && n < want; ++i ) {
        if ( !comps->ValidIndex ( i ) ) continue;
        Computer *c = comps->GetData ( i );
        if ( !c || c->TYPE != COMPUTER_TYPE_INTERNALSERVICESMACHINE ) continue;
        if ( !strcmp ( c->companyname, "Uplink" ) || !strcmp ( c->companyname, "Government" ) ) continue;
        bool dup = false;
        for ( int k = 0; k < n; ++k ) if ( !strcmp ( out [k]->companyname, c->companyname ) ) dup = true;
        if ( !dup ) out [n++] = c;
    }
    delete comps;
    return n;
}

Agent *SomeAgent ()
{
    for ( int tries = 0; tries < 200; ++tries ) {
        Agent *a = WorldGenerator::GetRandomAgent ();
        if ( a && (Person *) a != (Person *) P () && a->GetStatus () == PERSON_STATUS_NONE ) return a;
    }
    return NULL;
}

bool Convict ( const char *name )
{
    Computer *gcd = Comp ( "Global Criminal Database" );
    Record *rec = gcd ? gcd->recordbank.GetRecordFromName ( (char *) name ) : NULL;
    if ( !rec ) return false;
    rec->ChangeField ( (char *) "Convictions", (char *) "Unauthorised systems access" );
    RiCoverOnConvictionAdded ( name );              // the Add button's hook
    return true;
}

int Stage ( int stage, std::string &shot, std::string &error )
{
    (void) shot;
    RiCoverState &st = RiCoverStateGet ();
    const RiCoverConfig &cfg = RiCoverConfigGet ();

    switch ( stage ) {

    case 0: {
        // ---- case file at tier 2 ----
        EnableTiers ();
        RiHeatClear ();
        RiCoverTick ();
        if ( st.caseTier != 0 ) FAILS ( "a case was open with no heat" );
        int mails = P ()->messages.Size ();
        RiHeatRaiseToTier ( "feds", 2, "smoke" );
        RiCoverTick ();
        const char *police = "Metropolitan Police Records";
        if ( st.caseTier != 2 || st.pending.size () != 1 ) FAILS ( "tier 2 did not open a case" );
        if ( !Comp ( police ) || !HasFile ( police ) ) FAILS ( "the police records server does not hold the case file" );
        if ( !P ()->HasLink ( Comp ( police )->ip ) ) FAILS ( "no link to the police records server" );
        if ( P ()->messages.Size () != mails + 1 ) FAILS ( "the informant did not mail where the file is" );
        if ( RiHeatFloorDaysLeft ( "feds" ) != 10.0 ) FAILS ( "tier 2's floor is not 10 days" );

        if ( !DeleteFile ( police ) ) FAILS ( "could not delete the case file" );
        RiCoverTick ();
        if ( !st.scrubbed || RiHeatFloorDaysLeft ( "feds" ) != 5.0 ) FAILS ( "deleting the case file did not halve the floor clock" );
        if ( RiHeatGet ( "feds" ) != 20 ) FAILS ( "a scrub changed the heat itself" );
        RiCoverTick ();
        if ( HasFile ( police ) || RiHeatFloorDaysLeft ( "feds" ) != 5.0 ) FAILS ( "a scrubbed tier can be scrubbed again" );
        RiSmokeLog ( "coverup: tier 2 case file scrubbed, floor 10 -> 5 days, heat unchanged" );

        // ---- tier 5: several databases ----
        RiHeatRaiseToTier ( "feds", 5, "smoke" );
        RiCoverTick ();
        if ( st.caseTier != 5 || st.pending.size () != 3 ) FAILS ( "tier 5 did not mirror the case on three systems" );
        for ( size_t i = 0; i < cfg.holders [5].size (); ++i )
            if ( !HasFile ( cfg.holders [5][i].c_str () ) ) FAILS ( "a tier 5 holder has no copy" );
        DeleteFile ( "National Crime Directorate" );
        DeleteFile ( "Metropolitan Police Records" );
        RiCoverTick ();
        if ( st.scrubbed || RiHeatFloorDaysLeft ( "feds" ) != 90.0 ) FAILS ( "two of three copies were enough" );
        DeleteFile ( "International Warrant Registry" );
        RiCoverTick ();
        if ( !st.scrubbed || RiHeatFloorDaysLeft ( "feds" ) != 45.0 ) FAILS ( "the third copy did not cut tier 5's floor to 45 days" );
        RiSmokeLog ( "coverup: tier 5 needs all three copies, floor 90 -> 45 days" );

        // ---- traced on a holder: a tier up ----
        RiHeatClear ();
        RiCoverTick ();
        if ( st.caseTier != 0 ) FAILS ( "the case did not close with the heat" );
        RiHeatRaiseToTier ( "feds", 2, "smoke" );
        RiCoverTick ();
        RiCoverOnCaughtHacking ( Comp ( police ) );
        if ( RiHeatTier ( "feds" ) != 3 || st.caseTier != 3 || !HasFile ( police ) ) FAILS ( "being traced at the case file did not cost a tier" );
        RiCoverOnCaughtHacking ( Comp ( "Global Criminal Database" ) );
        if ( RiHeatTier ( "feds" ) != 3 ) FAILS ( "a trace somewhere else moved the case" );
        RiSmokeLog ( "coverup: traced at the police records, tier 2 -> 3" );
        return 200;
    }

    case 1: {
        // ---- fall guy ----
        Agent *a = SomeAgent ();
        if ( !a ) FAILS ( "no agent to frame" );
        s_target = a->name;
        Computer *victims [2];
        if ( Victims ( victims, 2 ) != 2 ) FAILS ( "no company systems to forge" );
        RiHeatClear ();
        RiHeatRaiseToTier ( "feds", 4, "smoke" );
        std::string k0 = RiHeatKey ( RI_HEAT_KIND_CORP, victims [0]->companyname ), k1 = RiHeatKey ( RI_HEAT_KIND_CORP, victims [1]->companyname );
        RiHeatSet ( k0.c_str (), 30 );
        RiHeatSet ( k1.c_str (), 8 );
        RiCoverTick ();

        int mails = P ()->messages.Size ();
        RiCoverOnConvictionAdded ( "Nobody By This Name" );
        if ( st.stage != RI_FALLGUY_NONE ) FAILS ( "a conviction on a stranger started a fall guy" );
        if ( !Convict ( s_target.c_str () ) ) FAILS ( "the agent has no criminal record to edit" );
        if ( st.stage != RI_FALLGUY_PLANTED || st.target != s_target || st.targetIp.empty () ) FAILS ( "the conviction did not name a fall guy" );
        s_targetIp = st.targetIp;
        VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) s_targetIp.c_str () );
        if ( !vl || !P ()->HasLink ( (char *) s_targetIp.c_str () ) ) FAILS ( "the fall guy's gateway is not in the links" );
        if ( P ()->messages.Size () != mails + 1 ) FAILS ( "no mail with the fall guy's address" );
        RiCoverTick ();
        if ( st.stage != RI_FALLGUY_PLANTED ) FAILS ( "the review ran early" );

        ForgeLog ( victims [0], s_targetIp.c_str () );
        ForgeLog ( victims [1], s_targetIp.c_str () );
        ForgeLog ( victims [1], "1.2.3.4" );                // some other address: counts for nothing
        if ( !RiCoverForceReview () ) FAILS ( "the review did not run" );
        if ( st.stage != RI_FALLGUY_STANDING || st.systems != 2 ) FAILS ( "the review did not count two forged systems" );
        if ( st.movedFeds != 22.0 || RiHeatGet ( "feds" ) != 38 ) FAILS ( "the review moved the wrong amount of feds heat (want 10 + 2 x 6)" );
        if ( RiHeatTier ( "feds" ) != 2 ) FAILS ( "the tier did not follow the heat down" );
        if ( RiHeatGet ( k0.c_str () ) != 18 || RiHeatGet ( k1.c_str () ) != 0 ) FAILS ( "the forged systems' companies did not cool" );
        RiSmokeLog ( "coverup: fall guy %s, 2 forged systems, feds 60 -> 38 (tier 4 -> 2)", s_target.c_str () );

        // ---- discovered ----
        std::string agentKey = RiHeatKey ( RI_HEAT_KIND_AGENT, s_target.c_str () );
        mails = P ()->messages.Size ();
        if ( !RiCoverForceDiscovery () ) FAILS ( "discovery did not run" );
        if ( st.stage != RI_FALLGUY_NONE ) FAILS ( "the frame did not end on discovery" );
        if ( RiHeatGet ( "feds" ) != 49 ) FAILS ( "half of the moved heat did not come back" );
        if ( RiHeatGet ( agentKey.c_str () ) < 60 ) FAILS ( "the framed agent is not out for revenge" );
        if ( P ()->messages.Size () < mails + 1 ) FAILS ( "the framed agent did not write" );
        RiSmokeLog ( "coverup: discovered, feds back to 49, %s heat %d", agentKey.c_str (), RiHeatGet ( agentKey.c_str () ) );

        // ---- cooldown ----
        Agent *b = NULL;
        for ( int tries = 0; tries < 200 && !b; ++tries ) { Agent *x = SomeAgent (); if ( x && s_target != x->name ) b = x; }
        if ( b ) {
            Convict ( b->name );
            if ( st.stage != RI_FALLGUY_NONE ) FAILS ( "a second fall guy was accepted during the cooldown" );
        }

        // ---- caught forging ----
        st.cooldownUntil = -1;
        RiHeatClear ();
        RiHeatRaiseToTier ( "feds", 3, "smoke" );
        RiCoverTick ();
        if ( !Convict ( s_target.c_str () ) || st.stage != RI_FALLGUY_PLANTED ) FAILS ( "could not set up the second fall guy" );
        if ( !RiCoverForceReview () || st.movedFeds != 22.0 ) FAILS ( "the second review did not run" );
        RiCoverOnCaughtHacking ( victims [0] );
        if ( st.stage != RI_FALLGUY_NONE ) FAILS ( "being traced on a forged system did not end the frame" );
        if ( RiHeatTier ( "feds" ) != 4 || RiHeatGet ( "feds" ) < 60 ) FAILS ( "caught forging did not jump the feds to tier 4" );
        RiSmokeLog ( "coverup: caught forging, feds tier %d, heat %d", RiHeatTier ( "feds" ), RiHeatGet ( "feds" ) );

        // ---- leave a planted fall guy and an open case for the save ----
        st.cooldownUntil = -1;
        RiCoverTick ();
        // A roster rival this time: the tick made them a citizen with a criminal record.
        if ( !RiRivals ().defs.empty () ) {
            s_target = RiRivals ().defs [0].name;
            if ( !game->GetWorld ()->GetPerson ( (char *) s_target.c_str () ) ) FAILS ( "a roster rival is not a citizen" );
        }
        if ( !Convict ( s_target.c_str () ) || st.stage != RI_FALLGUY_PLANTED || st.target != s_target ) FAILS ( "could not leave a fall guy for the save" );
        s_targetIp = st.targetIp;
        RiSmokeLog ( "coverup: left %s framed (gateway %s) and a tier 4 case for the save", s_target.c_str (), s_targetIp.c_str () );
        if ( st.caseTier != 4 || !HasFile ( "National Crime Directorate" ) ) FAILS ( "no tier 4 case to save" );
        return 0;
    }

    }
    return 0;
}

bool AfterLoad ( std::string &error )
{
    RiCoverState &st = RiCoverStateGet ();
    if ( st.stage != RI_FALLGUY_PLANTED || st.target != s_target || st.targetIp != s_targetIp ) { error = "the fall guy did not survive save/load"; return false; }
    if ( st.caseTier != 4 || st.pending.size () != 1 || !HasFile ( "National Crime Directorate" ) ) { error = "the open case did not survive save/load"; return false; }
    double before = RiHeatFloorDaysLeft ( "feds" );
    if ( !DeleteFile ( "National Crime Directorate" ) ) { error = "the saved case file cannot be deleted"; return false; }
    RiCoverTick ();
    if ( !st.scrubbed || RiHeatFloorDaysLeft ( "feds" ) >= before ) { error = "scrubbing after a load did not cut the floor"; return false; }
    RiSmokeLog ( "coverup: fall guy and case survived save/load; floor %.1f -> %.1f days", before, RiHeatFloorDaysLeft ( "feds" ) );
    return true;
}

const RiSmokeMode kMode = { "coverup", Stage, AfterLoad, NULL, 0 };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
