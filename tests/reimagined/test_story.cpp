// ReImagined (F-BEATS): tests for the story engine rules: data validation, beat ordering,
// missions completing from a condition or a mail, save/load of state.

#include <stdio.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "reimagined/corresp/corresp.h"
#include "reimagined/corresp/mailtemplate.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/story/story.h"

static int failures = 0;
#define CHECK(cond) do { if ( !(cond) ) { printf ( "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond ); ++failures; } } while (0)

struct World : RiCondWorld
{
    long long now;
    bool fileThere;
    World () : now ( 1000 ), fileThere ( true ) {}
    int       Flag ( const std::string &n ) { return RiStoryFlagValue ( n.c_str () ); }
    long long NowMinutes () { return now; }
    bool      FileOn ( const std::string &s, const std::string &, bool ) { return s == "Target" && fileThere; }
    int       MissionState ( const std::string &l, const std::string &id ) { return RiStoryMissionState ( l, id ); }
};

static World g_world;

struct Host : RiStoryHost
{
    std::vector<std::string> log;
    std::map<std::string, bool> has;
    bool puzzles;
    Host () : puzzles ( false ) {}
    long long Now () { return g_world.now; }
    void FillCast ( const RiStorylineDef &d ) { RiStorySetCast ( d.id, "chief", "Dana Okafor" ); log.push_back ( "cast " + d.id ); }
    void OfferMission ( const RiStorylineDef &, const RiStoryMissionDef &m ) { log.push_back ( "offer " + m.id ); }
    void GiveMission  ( const RiStorylineDef &, const RiStoryMissionDef &m ) { has [m.id] = true; log.push_back ( "give " + m.id ); }
    bool PlayerHasMission ( const RiStorylineDef &, const RiStoryMissionDef &m ) { return has [m.id]; }
    void RemoveMission ( const RiStorylineDef &, const RiStoryMissionDef &m ) { has [m.id] = false; }
    void MissionDone   ( const RiStorylineDef &, const RiStoryMissionDef &m ) { log.push_back ( "done " + m.id ); }
    void MissionFailed ( const RiStorylineDef &, const RiStoryMissionDef &m ) { log.push_back ( "failed " + m.id ); }
    bool PuzzlesAvailable () { return puzzles; }
    int Count ( const std::string &entry ) { int n = 0; for ( size_t i = 0; i < log.size (); ++i ) if ( log [i] == entry ) ++n; return n; }
};

static std::vector<std::string> g_said;
static void A_Say ( const RiJson &a, RiActionContext &ctx ) { g_said.push_back ( RiActionArg ( a, "text", ctx ) ); }
static void A_Mail ( const RiJson &, RiActionContext & ) {}
RI_REGISTER_ACTION ( "say", A_Say );
RI_REGISTER_ACTION ( "mail", A_Mail );
RI_REGISTER_ACTION ( "server", A_Mail );
RI_REGISTER_ACTION ( "file", A_Mail );
RI_REGISTER_ACTION ( "link", A_Mail );
RI_REGISTER_ACTION ( "pick_server", A_Mail );
RI_REGISTER_ACTION ( "stat", A_Mail );
static bool ServerExists ( const RiJson &, const RiCondContext * ) { return true; }
RI_REGISTER_COND ( "server_exists", ServerExists );

static int Said ( const std::string &text ) { int n = 0; for ( size_t i = 0; i < g_said.size (); ++i ) if ( g_said [i] == text ) ++n; return n; }

static RiJson J ( const char *text )
{
    RiJson j; std::string e;
    if ( !RiJsonParse ( text, j, e ) ) { printf ( "bad test json: %s\n", e.c_str () ); ++failures; }
    return j;
}

static bool Add ( const char *text, std::string *error = 0 )
{
    std::string e;
    bool ok = RiStoryAddFromJson ( J ( text ), "test.json", e );
    if ( error ) *error = e;
    return ok;
}

static const char *kStory =
"{ \"storyline\": { \"id\": \"t\", \"act\": 150, \"start\": { \"flag\": \"go\" },"
"   \"on_start\": [ { \"set_var\": { \"name\": \"target\", \"value\": \"Target\" } }, { \"say\": \"started for {cast:chief}\" } ],"
"   \"missions\": ["
"     { \"id\": \"m1\", \"title\": \"Delete the residue\", \"employer\": \"Arunmor\", \"contact\": \"internal@Arunmor.net\", \"payment\": 12000,"
"       \"complete\": { \"not\": { \"file_on\": { \"server\": \"{var:target}\", \"title\": \"Revelation\" } } },"
"       \"on_done\": [ { \"say\": \"m1 done\" } ] },"
"     { \"id\": \"m2\", \"title\": \"Send the ledger\", \"contact\": \"chief@x.net\", \"reply\": { \"to\": \"chief@x.net\", \"attachment_title\": \"Ledger of {cast:chief}\" },"
"       \"deadline\": \"+2d\", \"on_fail\": [ { \"say\": \"m2 failed\" } ], \"on_done\": [ { \"say\": \"m2 done\" } ] },"
"     { \"id\": \"m3\", \"title\": \"Solve the switchboard\", \"bbs\": true, \"complete\": { \"flag\": \"c5.solved.x\" }, \"fallback\": { \"flag\": \"fallback.x\" },"
"       \"fail_when\": { \"flag\": \"m3.blown\" } } ],"
"   \"beats\": ["
"     { \"id\": \"intro\", \"do\": [ { \"say\": \"intro\" }, { \"mission\": \"m1\" } ] },"
"     { \"id\": \"second\", \"after\": \"intro\", \"delay\": \"+1d\", \"do\": [ { \"say\": \"second\" } ] },"
"     { \"id\": \"after_m1\", \"after\": { \"mission\": \"m1\", \"delay\": \"+3h\" }, \"do\": [ { \"say\": \"after m1\" }, { \"mission\": \"m2\" }, { \"mission\": { \"id\": \"m3\" } } ] },"
"     { \"id\": \"cond_only\", \"when\": { \"flag\": \"side\" }, \"do\": [ { \"say\": \"side\" },"
"         { \"if\": { \"mission\": \"m1\" }, \"then\": [ { \"say\": \"if yes\" } ], \"else\": [ { \"say\": \"if no\" } ] } ] },"
"     { \"id\": \"timed\", \"after\": \"intro\", \"when\": { \"date_after\": \"+2d\" }, \"do\": [ { \"say\": \"timed\" } ] },"
"     { \"id\": \"again\", \"repeat\": true, \"when\": { \"flag\": \"pulse\" }, \"do\": [ { \"say\": \"pulse\" } ] },"
"     { \"id\": \"on_m2_fail\", \"after\": { \"mission\": \"m2\", \"state\": \"failed\" }, \"do\": [ { \"say\": \"sorry\" } ] } ] } }";

int main ()
{
    RiStatsSetFile ( "" );
    RiCondSetWorld ( &g_world );
    Host host;
    RiStorySetHost ( &host );

    // ---- data validation
    std::string err;
    CHECK ( !Add ( "{ }", &err ) && !err.empty () );
    CHECK ( !Add ( "{ \"storyline\": { \"id\": \"has.dot\" } }", &err ) );
    CHECK ( Add ( "{ \"storyline\": { \"id\": \"bad\", \"act\": 5, \"start\": \"new_game\","
                  "  \"missions\": [ { \"id\": \"a\", \"title\": \"No completion\" }, { \"title\": \"no id\" }, { \"id\": \"b\", \"title\": \"No completion\", \"complete\": { \"bogus_key\": 1 } } ],"
                  "  \"beats\": [ { \"id\": \"x\", \"after\": \"y\" }, { \"id\": \"y\", \"after\": \"x\" }, { \"id\": \"z\", \"after\": \"nowhere\", \"do\": [ { \"no_such_action\": 1 } ] },"
                  "             { \"id\": \"w\", \"after\": { \"mission\": \"nope\" } }, { \"id\": \"x\" }, { \"do\": [] } ] } }" ) );
    const RiStorylineDef *bad = RiStoryFind ( "bad" );
    CHECK ( bad && bad->missions.size () == 2 && bad->beats.size () == 4 );
    std::vector<std::string> problems;
    int n = bad ? RiStoryValidate ( *bad, &problems ) : 0;
    // act < 100, a: no completion, b: always false + duplicate title, x and y: cycle (2), z: unknown beat + unknown action, w: unknown mission
    CHECK ( n == 9 );
    CHECK ( Add ( "{ \"storyline\": { \"id\": \"bad\", \"remove\": true } }" ) && !RiStoryFind ( "bad" ) && RiStoryCount () == 0 );

    CHECK ( Add ( kStory ) );
    const RiStorylineDef *def = RiStoryFind ( "t" );
    CHECK ( def && def->missions.size () == 3 && def->beats.size () == 7 && def->startMode == RI_STORY_START_WHEN );
    CHECK ( def && RiStoryValidate ( *def ) == 0 );
    CHECK ( def && def->beats [1].delay == 24 * 60 && def->beats [2].afterMission == "m1" && def->beats [2].delay == 180 && def->missions [1].deadline == 2 * 24 * 60 );

    // ---- not started until its condition holds
    RiStoryTick ();
    CHECK ( !RiStoryStarted ( "t" ) && g_said.empty () );
    RiStorySetFlag ( "go", 1 );
    RiStoryTick ();
    CHECK ( RiStoryStarted ( "t" ) && host.Count ( "cast t" ) == 1 );
    CHECK ( Said ( "started for Dana Okafor" ) == 1 && RiStoryVar ( "t", "target" ) == "Target" );

    // ---- first beat: no conditions, runs at once and gives the mission
    CHECK ( Said ( "intro" ) == 1 && RiStoryBeatDone ( "t", "intro" ) && host.Count ( "give m1" ) == 1 );
    CHECK ( RiStoryMissionState ( "t", "m1" ) == RI_STORY_MISSION_ACCEPTED );
    CHECK ( !RiStoryBeatDone ( "t", "second" ) && !RiStoryBeatDone ( "t", "after_m1" ) && !RiStoryBeatDone ( "t", "timed" ) );
    RiStoryTick (); RiStoryTick ();
    CHECK ( Said ( "intro" ) == 1 && host.Count ( "give m1" ) == 1 );              // once

    // ---- a story mission cannot be abandoned
    host.has ["m1"] = false;
    RiStoryTick ();
    CHECK ( host.Count ( "give m1" ) == 2 && RiStoryMissionState ( "t", "m1" ) == RI_STORY_MISSION_ACCEPTED );

    // ---- delay after a beat
    g_world.now += 24 * 60 - 1; RiStoryTick ();
    CHECK ( Said ( "second" ) == 0 );
    g_world.now += 1; RiStoryTick ();
    CHECK ( Said ( "second" ) == 1 );

    // ---- condition-only beat, with if / then / else
    RiStorySetFlag ( "side", 1 );
    RiStoryTick ();
    CHECK ( Said ( "side" ) == 1 && Said ( "if no" ) == 1 && Said ( "if yes" ) == 0 );

    // ---- mission completes from a condition (token-expanded server), then its follow-up beat after 3 hours
    CHECK ( host.Count ( "done m1" ) == 0 );
    g_world.fileThere = false;
    RiStoryTick ();
    CHECK ( host.Count ( "done m1" ) == 1 && Said ( "m1 done" ) == 1 && RiStoryMissionState ( "t", "m1" ) == RI_STORY_MISSION_DONE && !host.has ["m1"] );
    CHECK ( Said ( "after m1" ) == 0 );
    g_world.now += 180; RiStoryTick ();
    CHECK ( Said ( "after m1" ) == 1 && RiStoryMissionState ( "t", "m2" ) == RI_STORY_MISSION_ACCEPTED );
    CHECK ( RiStoryMissionState ( "t", "m3" ) == RI_STORY_MISSION_OFFERED && host.Count ( "offer m3" ) == 1 );

    // ---- date_after relative to the 'after' beat (2 days after intro)
    CHECK ( Said ( "timed" ) == 0 );
    g_world.now += 24 * 60; RiStoryTick ();
    CHECK ( Said ( "timed" ) == 1 );

    // ---- BBS mission: accepted when it turns up in the player's list; fallback while no puzzle provider
    RiStorySetFlag ( "fallback.x", 1 );
    RiStoryTick ();
    CHECK ( RiStoryMissionState ( "t", "m3" ) == RI_STORY_MISSION_OFFERED );       // not accepted yet
    host.has ["m3"] = true;
    RiStorySetFlag ( "fallback.x", 0 );
    RiStoryTick ();
    CHECK ( RiStoryMissionState ( "t", "m3" ) == RI_STORY_MISSION_ACCEPTED );
    host.puzzles = true; RiStorySetFlag ( "fallback.x", 1 ); RiStoryTick ();
    CHECK ( RiStoryMissionState ( "t", "m3" ) == RI_STORY_MISSION_ACCEPTED );      // with puzzles the real condition counts
    host.puzzles = false; RiStoryTick ();
    CHECK ( RiStoryMissionState ( "t", "m3" ) == RI_STORY_MISSION_DONE && host.Count ( "done m3" ) == 1 );
    RiStorySetFlag ( "m3.blown", 1 ); RiStoryTick ();
    CHECK ( RiStoryMissionState ( "t", "m3" ) == RI_STORY_MISSION_DONE );          // a finished mission stays finished

    // ---- repeat beat fires on each false -> true edge
    RiStorySetFlag ( "pulse", 1 ); RiStoryTick (); RiStoryTick ();
    CHECK ( Said ( "pulse" ) == 1 );
    RiStorySetFlag ( "pulse", 0 ); RiStoryTick ();
    RiStorySetFlag ( "pulse", 1 ); RiStoryTick ();
    CHECK ( Said ( "pulse" ) == 2 );

    // ---- save and load in the middle
    FILE *f = tmpfile ();
    CHECK ( f != 0 );
    if ( f ) {
        RiStoryStateSave ( f );
        long size = ftell ( f );
        RiStoryStateReset ();
        CHECK ( !RiStoryStarted ( "t" ) && !RiStoryFlag ( "go" ) && RiStoryMissionState ( "t", "m2" ) == RI_STORY_MISSION_NONE );
        rewind ( f );
        CHECK ( RiStoryStateLoad ( f, RI_STORY_SAVE_VERSION ) && ftell ( f ) == size );
        CHECK ( RiStoryStarted ( "t" ) && RiStoryFlag ( "go" ) && RiStoryCast ( "t", "chief" ) == "Dana Okafor" && RiStoryVar ( "t", "target" ) == "Target" );
        CHECK ( RiStoryBeatDone ( "t", "intro" ) && RiStoryBeatDone ( "t", "timed" ) && !RiStoryBeatDone ( "t", "on_m2_fail" ) );
        CHECK ( RiStoryMissionState ( "t", "m1" ) == RI_STORY_MISSION_DONE && RiStoryMissionState ( "t", "m2" ) == RI_STORY_MISSION_ACCEPTED );
        size_t said = g_said.size ();
        RiStoryTick ();
        CHECK ( g_said.size () == said );                                           // nothing runs twice after a load
        rewind ( f );
        CHECK ( !RiStoryStateLoad ( f, 99 ) );
        fclose ( f );
        // a truncated block fails cleanly
        FILE *t = tmpfile ();
        if ( t ) { int32_t one = 1; fwrite ( &one, 4, 1, t ); rewind ( t ); CHECK ( !RiStoryStateLoad ( t, 1 ) ); fclose ( t ); }
        RiStoryStateReset ();
        f = tmpfile ();
    }
    if ( f ) fclose ( f );

    // ---- reply missions, deadline, forced beats, scheduler entry (fresh state)
    host = Host ();
    g_said.clear ();
    g_world.fileThere = true;
    RiStoryStart ( "t" );
    RiStoryStart ( "t" );
    CHECK ( host.Count ( "cast t" ) == 1 );
    CHECK ( RiStoryRunBeat ( "t", "after_m1" ) && RiStoryMissionState ( "t", "m2" ) == RI_STORY_MISSION_ACCEPTED );
    CHECK ( !RiStoryRunBeat ( "t", "no_such_beat" ) && !RiStoryRunBeat ( "nope", "intro" ) );

    RiOutgoingMail mail;
    mail.to = "chief@x.net"; mail.hasAttachment = true; mail.attachTitle = "Ledger of Someone Else";
    CHECK ( !RiStoryOnPlayerMail ( mail ) );
    mail.attachTitle = "Ledger of Dana Okafor";
    CHECK ( RiStoryOnPlayerMail ( mail ) && RiStoryMissionState ( "t", "m2" ) == RI_STORY_MISSION_DONE && Said ( "m2 done" ) == 1 );
    CHECK ( !RiStoryOnPlayerMail ( mail ) );                                        // already done

    RiStoryStateReset ();
    host = Host (); g_said.clear ();
    RiStoryStart ( "t" );
    RiStoryRunBeat ( "t", "after_m1" );
    g_world.now += 2 * 24 * 60; RiStoryTick ();
    CHECK ( RiStoryMissionState ( "t", "m2" ) == RI_STORY_MISSION_ACCEPTED );      // exactly at the deadline: still running
    g_world.now += 1; RiStoryTick ();
    CHECK ( RiStoryMissionState ( "t", "m2" ) == RI_STORY_MISSION_FAILED && host.Count ( "failed m2" ) == 1 && Said ( "m2 failed" ) == 1 );
    RiStoryTick ();
    CHECK ( Said ( "sorry" ) == 1 );
    RiStoryCompleteMission ( "t", "m2" );
    CHECK ( RiStoryMissionState ( "t", "m2" ) == RI_STORY_MISSION_FAILED );

    CHECK ( !RiStoryRunScene ( 5, 6 ) );                                            // vanilla acts are not ours
    size_t before = g_said.size ();
    CHECK ( RiStoryRunScene ( 150, 1 ) && g_said.size () == before + 1 && g_said.back () == "second" );
    CHECK ( RiStoryRunScene ( 150, 99 ) && RiStoryRunScene ( 177, 0 ) && g_said.size () == before + 1 );

    // ---- conditions on story state
    RiCondContext ctx; ctx.storyline = "t";
    CHECK ( RiCondCheck ( J ( "{ \"beat\": \"second\" }" ), &ctx ) && RiCondCheck ( J ( "{ \"beat\": \"t.second\" }" ) ) && !RiCondCheck ( J ( "{ \"beat\": \"timed\" }" ), &ctx ) );
    CHECK ( RiCondCheck ( J ( "{ \"storyline\": \"t\" }" ) ) && !RiCondCheck ( J ( "{ \"storyline\": \"other\" }" ) ) );
    CHECK ( RiCondCheck ( J ( "{ \"var\": { \"name\": \"target\", \"equals\": \"Target\" } }" ), &ctx ) && !RiCondCheck ( J ( "{ \"var\": \"unset\" }" ), &ctx ) );
    CHECK ( RiCondCheck ( J ( "{ \"mission\": { \"id\": \"t.m2\", \"state\": \"failed\" } }" ) ) );
    CHECK ( RiStoryExpand ( "t", "{cast:chief} at {var:target}, {cast:nobody}" ) == "Dana Okafor at Target, {cast:nobody}" );

    // ---- "new_game" storylines start on the first tick, also for saves made before they existed
    CHECK ( Add ( "{ \"storyline\": { \"id\": \"auto\", \"start\": \"new_game\", \"beats\": [ { \"id\": \"hello\", \"do\": [ { \"say\": \"hello\" } ] } ] } }" ) );
    RiStoryTick ();
    CHECK ( RiStoryStarted ( "auto" ) && Said ( "hello" ) == 1 );

    // ---- state of a storyline whose data is gone is kept, and ignored
    CHECK ( Add ( "{ \"storyline\": { \"id\": \"auto\", \"remove\": true } }" ) );
    RiStoryTick ();
    CHECK ( RiStoryStarted ( "auto" ) && RiStoryBeatDone ( "auto", "hello" ) );

    // ---- shipped background storylines (data/story/bg_*.json): all parse and validate
    {
        static const char *ids [] = { "thief", "breaker", "conartist", "sysadmin", "fence", "broker", "hacktivist", NULL };
        for ( int k = 0; ids [k]; ++k ) {
            std::string text, err;
            RiJson bj;
            CHECK ( RiReadWholeFile ( ( std::string ( RI_CONTENT_DIR ) + "/data/story/bg_" + ids [k] + ".json" ).c_str (), text ) );
            CHECK ( RiJsonParse ( text, bj, err ) );
            CHECK ( RiStoryAddFromJson ( bj, ( std::string ( "bg_" ) + ids [k] + ".json" ).c_str (), err ) );
            const RiStorylineDef *def = RiStoryFind ( ( std::string ( "bg_" ) + ids [k] ).c_str () );
            CHECK ( def && def->missions.size () == 3 && def->beats.size () >= 9 );   // actions such as grant_shares and call are game-registered
        }
    }

    // ---- shipped opening-day chain: valid data and an exact mid-chain save round trip
    std::string openingText, openingError;
    CHECK ( RiReadWholeFile ( ( std::string ( RI_CONTENT_DIR ) + "/data/story/opening.json" ).c_str (), openingText ) );
    RiJson openingJson;
    CHECK ( RiJsonParse ( openingText, openingJson, openingError ) );
    CHECK ( RiStoryAddFromJson ( openingJson, "opening.json", openingError ) );
    const RiStorylineDef *opening = RiStoryFind ( "opening" );
    CHECK ( opening && opening->missions.size () == 4 && opening->beats.size () == 4 );
    CHECK ( opening && RiStoryValidate ( *opening ) == 0 );
    int openingPay = 0;
    for ( size_t i = 0; opening && i < opening->missions.size (); ++i ) openingPay += opening->missions [i].payment;
    CHECK ( openingPay == 2000 );                                      // below three ordinary early contracts
    RiStoryStart ( "opening" );
    CHECK ( !RiStoryBeatDone ( "opening", "offer" ) );                  // tutorial opt-in is mandatory
    RiStorySetFlag ( "c6.opening_opted_in", 1 );
    CHECK ( RiStoryRunBeat ( "opening", "offer" ) && RiStoryMissionState ( "opening", "route" ) == RI_STORY_MISSION_OFFERED );
    host.has ["route"] = true; RiStoryTick ();
    CHECK ( RiStoryMissionState ( "opening", "route" ) == RI_STORY_MISSION_ACCEPTED );
    CHECK ( RiStoryRunBeat ( "opening", "practice" ) );
    host.has ["practice"] = true; RiStoryTick ();
    CHECK ( RiStoryMissionState ( "opening", "practice" ) == RI_STORY_MISSION_ACCEPTED );
    FILE *mid = tmpfile ();
    CHECK ( mid != NULL );
    if ( mid ) {
        RiStoryStateSave ( mid );
        RiStoryStateReset ();
        rewind ( mid );
        CHECK ( RiStoryStateLoad ( mid, RI_STORY_SAVE_VERSION ) );
        CHECK ( RiStoryStarted ( "opening" ) && RiStoryFlag ( "c6.opening_opted_in" ) );
        CHECK ( RiStoryMissionState ( "opening", "route" ) == RI_STORY_MISSION_ACCEPTED );
        CHECK ( RiStoryMissionState ( "opening", "practice" ) == RI_STORY_MISSION_ACCEPTED );
        CHECK ( RiStoryMissionState ( "opening", "finance" ) == RI_STORY_MISSION_NONE );
        fclose ( mid );
    }

    RiStoryClearDefs ();
    CHECK ( RiStoryCount () == 0 );

    if ( failures == 0 ) printf ( "ri_story_tests: all passed\n" );
    return failures == 0 ? 0 : 1;
}
