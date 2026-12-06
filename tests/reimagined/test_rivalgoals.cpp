// ReImagined: rival goals (rules, targeting, traces, save round trip).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "reimagined/rivals/rivalgoals.h"
#include "reimagined/rivals/rivalintel.h"
#include "reimagined/data/rijson.h"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { fprintf ( stderr, "FAIL line %d: %s\n", __LINE__, #x ); ++failures; } } while (0)

static bool LoadRoster ( RiRivalWorld &w )
{
    std::string text, error;
    if ( !RiReadWholeFile ( RI_CONTENT_DIR "/data/rivals/base.json", text ) ) return false;
    RiJson root;
    if ( !RiJsonParse ( text, root, error ) ) return false;
    w.ClearData ();
    return w.AddFromJson ( root, "base.json", error ) && error.empty ();
}

static std::vector<RiGoalCandidate> Cands ()
{
    std::vector<RiGoalCandidate> c;
    const char *names [] = { "Acme", "Borealis", "Cygnus", "Delta" };
    for ( int i = 0; i < 4; ++i ) { RiGoalCandidate g; g.name = names [i]; g.size = 2 + i * 2; g.turfMask = ~0u; g.stress = i == 3 ? 2 : 0; c.push_back ( g ); }
    return c;
}

int main ()
{
    RiRivalWorld w;
    CHECK ( LoadRoster ( w ) );
    RiGoalBook b;
    std::vector<RiGoalCandidate> cands = Cands ();

    // Goals start on their own, are persistent, and finish with payouts that stay inside the income cap.
    int started = 0, done = 0, abandoned = 0, traces = 0;
    long long pay = 0;
    for ( int d = 0; d < 120; ++d ) {
        std::vector<RiRivalJob> jobs;
        w.AdvanceDay ( 1.0f, 1.0f, jobs );
        std::vector<RiGoalEvent> ev;
        b.Step ( w, cands, 1.0f, ev );
        for ( size_t i = 0; i < ev.size (); ++i ) {
            if ( ev [i].type == RI_GOALEV_STARTED ) ++started;
            if ( ev [i].type == RI_GOALEV_ABANDONED ) ++abandoned;
            if ( ev [i].type == RI_GOALEV_DONE ) {
                ++done;
                CHECK ( ev [i].payout >= 0 && ev [i].payout <= w.tuning.incomeCapPerJob );
                pay += ev [i].payout;
                if ( b.Complete ( w, ev [i].rival, ev [i].payout, 1.0f ) >= 0 ) ++traces;
            }
        }
    }
    CHECK ( started >= 20 );
    CHECK ( done >= 10 );
    CHECK ( traces >= 3 );
    CHECK ( pay > 0 );
    CHECK ( b.completed == done );

    // With no player footprints nobody shadows or frames; once the player hits a company, rivals follow.
    for ( size_t i = 0; i < b.goals.size (); ++i ) CHECK ( b.goals [i].kind != RI_GOAL_SHADOW && b.goals [i].kind != RI_GOAL_FRAME );
    RiRivalWorld w2; RiGoalBook b2;
    CHECK ( LoadRoster ( w2 ) );
    b2.NoteHit ( "Borealis", 1 );
    int shadows = 0, frames = 0;
    for ( int d = 0; d < 90; ++d ) {
        std::vector<RiRivalJob> jobs; w2.AdvanceDay ( 1.0f, 1.0f, jobs );
        for ( size_t i = 0; i < w2.states.size (); ++i ) w2.states [i].grudge = 40;
        b2.NoteHit ( "Borealis", w2.day );
        std::vector<RiGoalEvent> ev; b2.Step ( w2, cands, 1.0f, ev );
        for ( size_t i = 0; i < ev.size (); ++i ) {
            if ( ev [i].type == RI_GOALEV_STARTED && ev [i].kind == RI_GOAL_SHADOW ) { ++shadows; CHECK ( ev [i].target == "Borealis" ); }
            if ( ev [i].type == RI_GOALEV_STARTED && ev [i].kind == RI_GOAL_FRAME ) { ++frames; CHECK ( ev [i].target == "Borealis" ); }
            if ( ev [i].type == RI_GOALEV_DONE ) b2.Complete ( w2, ev [i].rival, ev [i].payout, 1.0f );
        }
    }
    CHECK ( shadows + frames >= 5 );
    CHECK ( frames >= 1 );
    CHECK ( b2.framesPlanted == frames || b2.framesPlanted <= frames );

    // Allies never shadow or frame.
    RiRivalWorld w3; RiGoalBook b3;
    CHECK ( LoadRoster ( w3 ) );
    for ( size_t i = 0; i < w3.states.size (); ++i ) w3.states [i].allied = true;
    b3.NoteHit ( "Borealis", 1 );
    for ( int d = 0; d < 60; ++d ) {
        std::vector<RiRivalJob> jobs; w3.AdvanceDay ( 1.0f, 1.0f, jobs ); b3.NoteHit ( "Borealis", w3.day );
        std::vector<RiGoalEvent> ev; b3.Step ( w3, cands, 1.0f, ev );
        for ( size_t i = 0; i < ev.size (); ++i ) {
            CHECK ( ev [i].kind != RI_GOAL_SHADOW && ev [i].kind != RI_GOAL_FRAME );
            if ( ev [i].type == RI_GOALEV_DONE ) b3.Complete ( w3, ev [i].rival, ev [i].payout, 1.0f );
        }
    }

    // A vanished target ends the goal; a dry company leaves no trace; claim bias follows the goal.
    CHECK ( b.Force ( w, 0, RI_GOAL_HIT, "Cygnus" ) );
    std::vector<RiGoalCandidate> none;
    std::vector<RiGoalEvent> ev;
    b.Step ( w, none, 1.0f, ev );
    bool gone = false;
    for ( size_t i = 0; i < ev.size (); ++i ) if ( ev [i].rival == 0 && ev [i].type == RI_GOALEV_ABANDONED ) gone = true;
    CHECK ( gone );
    CHECK ( b.Force ( w, 1, RI_GOAL_HIT, "Acme" ) );
    CHECK ( b.Complete ( w, 1, 0, 1.0f ) == -1 );
    CHECK ( b.Force ( w, 2, RI_GOAL_EARN, "" ) );
    CHECK ( b.Force ( w, 3, RI_GOAL_HIT, "Delta" ) );
    std::vector<int> bias; b.ClaimBias ( w, bias );
    CHECK ( bias.size () == w.defs.size () && bias [2] > 0 && bias [3] < 0 );
    CHECK ( !b.Force ( w, 0, RI_GOAL_FRAME, "" ) );
    CHECK ( RiGoalKindFromName ( "frame" ) == RI_GOAL_FRAME && RiGoalKindFromName ( "x" ) == -1 );

    // Save round trip.
    b2.NoteHit ( "Cygnus", w2.day );
    FILE *f = tmpfile ();
    CHECK ( f != NULL );
    if ( f ) {
        b2.Save ( f, w2 );
        rewind ( f );
        RiGoalBook back;
        CHECK ( back.Load ( f, 1, w2 ) );
        CHECK ( back.traces.size () == b2.traces.size () && back.hunts.size () == b2.hunts.size () );
        CHECK ( back.completed == b2.completed && back.framesPlanted == b2.framesPlanted );
        for ( size_t i = 0; i < b2.goals.size (); ++i ) CHECK ( back.goals [i].kind == b2.goals [i].kind && back.goals [i].target == b2.goals [i].target );
        for ( size_t i = 0; i < back.traces.size (); ++i ) CHECK ( back.traces [i].rival == b2.traces [i].rival && back.traces [i].strength == b2.traces [i].strength );
        fclose ( f );
    }
    // What the Rivals screen shows: knowledge follows the evidence, nothing extra is saved.
    {
        RiRivalWorld iw; RiGoalBook ib;
        CHECK ( LoadRoster ( iw ) );
        ib.Resize ( iw.defs.size () );
        CHECK ( ib.Force ( iw, 0, RI_GOAL_HIT, "Acme" ) );
        CHECK ( ib.Force ( iw, 1, RI_GOAL_EARN, "" ) );
        iw.states [1].contracts = 0;
        RiRivalIntel in = RiRivalIntelFor ( iw, ib, 0, 100 );
        CHECK ( in.level == RI_INTEL_NONE && in.kind == RI_GOAL_NONE && in.target.empty () );
        CHECK ( RiRivalIntelFor ( iw, ib, 1, 100 ).level == RI_INTEL_NONE );
        iw.states [1].contracts = 2;                            // their claims are on the board
        in = RiRivalIntelFor ( iw, ib, 1, 100 );
        CHECK ( in.level == RI_INTEL_KIND && in.kind == RI_GOAL_EARN );
        CHECK ( RiRivalIntelFor ( iw, ib, 99, 100 ).level == RI_INTEL_NONE );

        RiTraceLead cold; cold.rival = 0; cold.company = "Borealis"; cold.day = 95; cold.strength = 25;
        ib.traces.push_back ( cold );
        CHECK ( RiRivalIntelFor ( iw, ib, 0, 100 ).level == RI_INTEL_NONE );     // a cold trail tells nothing
        CHECK ( !RiTrailNamesRival ( ib.traces [0], iw ) && !RiTrailFollowable ( ib.traces [0], iw ) );
        CHECK ( RiTrailGradeOf ( 25 ) == RI_TRAIL_COLD && RiTrailGradeOf ( 40 ) == RI_TRAIL_LEAD && RiTrailGradeOf ( 60 ) == RI_TRAIL_CLEAR );

        RiTraceLead lead = cold; lead.strength = 45; lead.day = 96;
        ib.traces.push_back ( lead );
        in = RiRivalIntelFor ( iw, ib, 0, 100 );
        CHECK ( in.level == RI_INTEL_KIND && in.kind == RI_GOAL_HIT && in.target.empty () && in.trails == 2 );
        CHECK ( RiTrailFollowable ( ib.traces [1], iw ) );

        RiTraceLead clear = cold; clear.strength = 70; clear.day = 20;      // clear but old: still only the kind
        ib.traces.push_back ( clear );
        CHECK ( RiRivalIntelFor ( iw, ib, 0, 100 ).level == RI_INTEL_KIND );
        ib.traces [2].day = 90;                                              // recent: the target too
        in = RiRivalIntelFor ( iw, ib, 0, 100 );
        CHECK ( in.level == RI_INTEL_TARGET && in.target == "Acme" && in.needed == 0 );

        ib.traces [2].day = 20; ib.traces [0].followed = true;              // a followed trail counts at any age and strength
        CHECK ( RiRivalIntelFor ( iw, ib, 0, 100 ).level == RI_INTEL_TARGET );
        CHECK ( RiTrailNamesRival ( ib.traces [0], iw ) && !RiTrailFollowable ( ib.traces [0], iw ) );

        iw.states [0].exposed = true;                                        // exposed: everything, and nothing left to follow
        in = RiRivalIntelFor ( iw, ib, 0, 100 );
        CHECK ( in.level == RI_INTEL_FULL && in.needed == ib.goals [0].needed && in.dueDay == ib.goals [0].dueDay );
        CHECK ( !RiTrailFollowable ( ib.traces [1], iw ) );
        iw.states [0].exposed = false;

        // A frame by someone the player cannot name stays anonymous; once the trail is a lead it names the framer.
        RiTraceLead frame; frame.rival = 2; frame.company = "Cygnus"; frame.day = 97; frame.strength = 30; frame.framed = true;
        ib.traces.push_back ( frame );
        CHECK ( !RiRivalIntelFor ( iw, ib, 2, 100 ).framedYou );
        ib.traces [3].strength = 50;
        CHECK ( RiRivalIntelFor ( iw, ib, 2, 100 ).framedYou );
        RiTraceLead scrubbed = frame; scrubbed.day = 99; scrubbed.scrubbed = true;
        ib.traces.push_back ( scrubbed );

        // Order: followable trails first (newest first), then followed, then the rest; frames: live before scrubbed.
        std::vector<int> order;
        RiTrailOrder ( iw, ib, order );
        CHECK ( order.size () == ib.traces.size () );
        CHECK ( order.size () == 5 && order [0] == 3 && order [1] == 1 && order [2] == 2 && order [3] == 0 && order [4] == 4 );   // the scrubbed copy is cold
        RiFrameOrder ( ib, order );
        CHECK ( order.size () == 2 && order [0] == 3 && order [1] == 4 );
    }

    printf ( "rival goals: %d started, %d done, %d abandoned, %d traces, shadows %d frames %d, %d failures\n", started, done, abandoned, traces, shadows, frames, failures );
    return failures ? 1 : 0;
}
