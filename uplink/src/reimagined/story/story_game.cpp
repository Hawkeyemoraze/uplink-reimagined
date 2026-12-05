// ReImagined (F-BEATS / B3): the story engine in the real game: data loading, the host
// (missions, cast), the world actions, the vanilla plot gates and the save block.
// See story_game.h.

#include "stdafx.h"

#include <string>
#include <vector>

#include "eclipse.h"
#include "soundgarden.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "game/data/data.h"
#include "interface/interface.h"

#include "world/world.h"
#include "world/player.h"
#include "world/person.h"
#include "world/message.h"
#include "world/vlocation.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/company/news.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/computer/recordbank.h"
#include "world/computer/securitysystem.h"
#include "world/generator/consequencegenerator.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/numbergenerator.h"
#include "world/generator/plotgenerator.h"
#include "world/generator/worldgenerator.h"
#include "world/scheduler/runplotsceneevent.h"

#include "reimagined/cond/cond_game.h"
#include "reimagined/core/saveext.h"
#include "reimagined/corresp/corresp.h"
#include "reimagined/corresp/corresp_game.h"
#include "reimagined/corresp/mailtemplate.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/localization/localization.h"
#include "reimagined/stats/agentstats.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/story/story.h"
#include "reimagined/story/story_game.h"
#include "reimagined/daemon/daemon_api.h"
#include "reimagined/ngplus/ngplus.h"
#include "reimagined/world/worldstate.h"
#include "reimagined/world/worlddata.h"

#include "mmgr.h"

namespace {

bool (*g_puzzleHook) ( const RiJson &, RiActionContext & ) = 0;
void (*g_heatHook)   ( const char *, int, const char * ) = 0;
void (*g_daemonHook) ( const char * ) = 0;
void (*g_endingHook) ( const char * ) = 0;

bool g_loaded = false;

char *Ch ( const std::string &s ) { return (char *) s.c_str (); }
std::string L1 ( const std::string &s ) { return RiUtf8ToLatin1 ( s ); }

bool HaveWorld () { return game && game->GetWorld () && game->GetWorld ()->people.LookupTree ( "PLAYER" ); }
World  *TheWorld ()  { return game->GetWorld (); }
Player *ThePlayer () { return game->GetWorld ()->GetPlayer (); }

void DataWarn ( RiActionContext &ctx, const char *action, const std::string &msg )
{
    printf ( "DATA : %s: action \"%s\" in \"%s\": %s\n", ctx.source.c_str (), action, ctx.beat.c_str (), msg.c_str () );
}

void SendMail ( const std::string &from, const std::string &subject, const std::string &body )
{
    Message *msg = new Message ();
    msg->SetTo ( (char *) "PLAYER" );
    msg->SetFrom ( Ch ( from ) );
    msg->SetSubject ( Ch ( L1 ( subject ) ) );
    msg->SetBody ( Ch ( L1 ( body ) ) );
    msg->Send ();
}

// ---- world tokens: {player}, {handle}, {ip:Server Name}, {date} -------------------------

bool GameTokens ( const std::string &token, std::string &out, void * )
{
    if ( !HaveWorld () ) return false;
    if ( token == "player" || token == "handle" ) { out = ThePlayer ()->handle; return true; }
    if ( token == "date" ) { out = TheWorld ()->date.GetLongString (); return true; }
    if ( token.compare ( 0, 3, "ip:" ) == 0 ) {
        Computer *c = RiCondFindComputer ( token.substr ( 3 ) );
        if ( !c ) return false;
        out = c->ip;
        return true;
    }
    return false;
}

// ---- cast ---------------------------------------------------------------------------------

bool InCast ( const std::string &storyline, const RiStorylineDef *def, const std::string &name )
{
    if ( !def || !def->cast.IsObject () ) return false;
    for ( size_t i = 0; i < def->cast.members.size (); ++i )
        if ( RiStoryCast ( storyline, def->cast.members [i].first ) == name ) return true;
    return false;
}

// Fills a role. "{var:<role>.phone}" is then the person's phone number (for records and mail text).
void SetCast ( const std::string &storyline, const std::string &role, const std::string &name )
{
    RiStorySetCast ( storyline, role, name );
    Person *p = TheWorld ()->GetPerson ( Ch ( name ) );
    if ( p && p->phonenumber [0] ) RiStorySetVar ( storyline, role + ".phone", p->phonenumber );
}

// "random_person", "random_agent", "plot:act1scene3agent", "plot:act1scene4agent",
// "plot:act2scene1agent", "contact:<id>", "name:<text>". Returns "" if nobody fits.
std::string PickPerson ( const std::string &storyline, const std::string &how )
{
    World *w = TheWorld ();
    const RiStorylineDef *def = RiStoryFind ( storyline );
    if ( how.compare ( 0, 5, "name:" ) == 0 ) return how.substr ( 5 );
    if ( how.compare ( 0, 8, "contact:" ) == 0 ) return RiContactAddress ( how.substr ( 8 ) );
    if ( how.compare ( 0, 5, "plot:" ) == 0 ) {
        std::string which = how.substr ( 5 );
        const char *name = w->plotgenerator.RiGetPlotAgent ( which == "act1scene3agent" ? 3 : which == "act1scene4agent" ? 4 : 2 );
        if ( name && *name && w->GetPerson ( (char *) name ) ) return name;
        return PickPerson ( storyline, "random_agent" );            // a save from before the plot picked its agents
    }
    for ( int tries = 0; tries < 60; ++tries ) {
        Person *p = how == "random_agent" ? (Person *) WorldGenerator::GetRandomAgent () : WorldGenerator::GetRandomPerson ();
        if ( !p || strcmp ( p->name, "PLAYER" ) == 0 ) continue;
        if ( p->GetStatus () != PERSON_STATUS_NONE ) continue;
        if ( InCast ( storyline, def, p->name ) ) continue;
        return p->name;
    }
    return "";
}

// ---- missions -----------------------------------------------------------------------------

std::string MissionTitle ( const RiStorylineDef &def, const RiStoryMissionDef &m )
{
    return L1 ( RiStoryExpand ( def.id, m.title ) ).substr ( 0, SIZE_MISSION_DESCRIPTION - 1 );
}

std::string ContactAddress ( const RiStorylineDef &def, const RiStoryMissionDef &m )
{
    std::string c = RiContactAddress ( RiStoryExpand ( def.id, m.contact ) );
    const RiContactDef *contact = RiContactByAddress ( c );
    if ( contact ) RiCorrespEnsurePerson ( contact->id );
    return c.empty () ? "internal@Uplink.net" : c;
}

Mission *BuildMission ( const RiStorylineDef &def, const RiStoryMissionDef &m )
{
    Mission *mission = new Mission ();
    mission->SetTYPE ( MISSION_SPECIAL );                           // NPC agents never take these (notificationevent.cpp)
    mission->SetCompletion ( Ch ( def.id.substr ( 0, SIZE_MISSION_COMPLETION - 1 ) ), Ch ( m.id.substr ( 0, SIZE_MISSION_COMPLETION - 1 ) ), NULL, NULL, NULL );
    // The engine asserts that the employer is a Company and the contact a Person: make both true for any data.
    std::string employer = L1 ( RiStoryExpand ( def.id, m.employer ) ).substr ( 0, SIZE_MISSION_EMPLOYER - 1 );
    if ( employer.empty () ) employer = "Uplink";
    if ( !TheWorld ()->GetCompany ( Ch ( employer ) ) ) TheWorld ()->CreateCompany ( Ch ( employer ) );
    mission->SetEmployer ( Ch ( employer ) );
    std::string contact = ContactAddress ( def, m ).substr ( 0, SIZE_PERSON_NAME - 1 );
    const RiContactDef *cdef = RiContactByAddress ( contact );
    if ( cdef ) RiCorrespEnsurePerson ( cdef->id );
    if ( !TheWorld ()->GetPerson ( Ch ( contact ) ) ) contact = "internal@Uplink.net";
    mission->SetContact ( Ch ( contact ) );
    mission->SetDescription ( Ch ( MissionTitle ( def, m ) ) );
    mission->SetDetails ( Ch ( L1 ( RiStoryExpand ( def.id, m.details ) ) ) );
    mission->SetFullDetails ( Ch ( L1 ( RiStoryExpand ( def.id, m.fullDetails ) ) ) );
    mission->SetPayment ( RiNgScalePayment ( m.payment ), RiNgScalePayment ( m.payment ) );      // New Game+ pays more
    mission->SetDifficulty ( m.difficulty );
    mission->SetMinRating ( m.minRating );
    mission->SetAcceptRating ( m.minRating );
    mission->SetNpcPriority ( false );
    mission->SetCreateDate ( &(TheWorld ()->date) );
    if ( m.links.IsArray () ) for ( size_t i = 0; i < m.links.items.size (); ++i ) {
        if ( !m.links.items [i].IsString () ) continue;
        Computer *c = RiCondFindComputer ( RiStoryExpand ( def.id, m.links.items [i].string ) );
        if ( c ) mission->GiveLink ( c->ip );
    }
    return mission;
}

int FindMission ( LList <Mission *> &list, const std::string &title )
{
    for ( int i = 0; i < list.Size (); ++i ) {
        Mission *mis = list.GetData ( i );
        if ( mis && title == mis->description ) return i;
    }
    return -1;
}

struct GameHost : RiStoryHost
{
    long long Now () { return RiCondGameNow (); }

    void FillCast ( const RiStorylineDef &def )
    {
        if ( !HaveWorld () || !def.cast.IsObject () ) return;
        for ( size_t i = 0; i < def.cast.members.size (); ++i ) {
            const std::string &role = def.cast.members [i].first;
            const RiJson &spec = def.cast.members [i].second;
            if ( !RiStoryCast ( def.id, role ).empty () ) continue;
            std::string how = spec.IsString () ? spec.string : spec.IsObject () ? spec.GetString ( "pick", "random_person" ) : "random_person";
            std::string name = PickPerson ( def.id, how );
            if ( name.empty () ) printf ( "ReImagined story: storyline \"%s\": nobody fits the role \"%s\"\n", def.id.c_str (), role.c_str () );
            else SetCast ( def.id, role, name );
        }
    }

    void OfferMission ( const RiStorylineDef &def, const RiStoryMissionDef &m )
    {
        if ( !HaveWorld () ) return;
        CompanyUplink *cu = (CompanyUplink *) TheWorld ()->GetCompany ( (char *) "Uplink" );
        if ( cu ) cu->CreateMission ( BuildMission ( def, m ) );
    }

    void GiveMission ( const RiStorylineDef &def, const RiStoryMissionDef &m )
    {
        if ( !HaveWorld () || PlayerHasMission ( def, m ) ) return;
        ThePlayer ()->GiveMission ( BuildMission ( def, m ) );
    }

    bool PlayerHasMission ( const RiStorylineDef &def, const RiStoryMissionDef &m )
    {
        return HaveWorld () && FindMission ( ThePlayer ()->missions, MissionTitle ( def, m ) ) >= 0;
    }

    void RemoveMission ( const RiStorylineDef &def, const RiStoryMissionDef &m )
    {
        if ( !HaveWorld () ) return;
        std::string title = MissionTitle ( def, m );
        int i = FindMission ( ThePlayer ()->missions, title );
        if ( i >= 0 ) { Mission *mis = ThePlayer ()->missions.GetData ( i ); ThePlayer ()->missions.RemoveData ( i ); delete mis; }
        CompanyUplink *cu = (CompanyUplink *) TheWorld ()->GetCompany ( (char *) "Uplink" );
        if ( !cu ) return;
        i = FindMission ( cu->missions, title );
        if ( i >= 0 ) { Mission *mis = cu->missions.GetData ( i ); cu->missions.RemoveData ( i ); delete mis; }
    }

    void MissionDone ( const RiStorylineDef &def, const RiStoryMissionDef &m )
    {
        if ( !HaveWorld () ) return;
        std::string employer = L1 ( RiStoryExpand ( def.id, m.employer ) );
        int payment = RiNgScalePayment ( m.payment );
        if ( payment > 0 ) ThePlayer ()->ChangeBalance ( payment, Ch ( employer ) );
        ThePlayer ()->rating.ChangeUplinkScore ( m.difficulty );

        char body [512], amount [32];
        UplinkSnprintf ( amount, sizeof ( amount ), "%d", payment );
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.b3.mission_done_body", "{1}\n\nDone. Funds transferred: {2}c." ), MissionTitle ( def, m ).c_str (), amount );
        std::string subject = m.doneSubject.empty () ? UT ( "reimagined.b3.mission_done_subject", "Mission completed" ) : RiStoryExpand ( def.id, m.doneSubject );
        SendMail ( ContactAddress ( def, m ), subject, m.doneBody.empty () ? body : RiStoryExpand ( def.id, m.doneBody ) );

        RiStatAdd ( "b3.story_missions_done", 1 );
        RiAgentStatAdd ( "b3.story_missions_done", 1 );
        SgPlaySound ( RsArchiveFileOpen ( "sounds/success.wav" ), "sounds/success.wav", false );
    }

    void MissionFailed ( const RiStorylineDef &def, const RiStoryMissionDef &m )
    {
        if ( !HaveWorld () ) return;
        char body [512];
        UtFormat ( body, sizeof ( body ), UT ( "reimagined.b3.mission_failed_body", "{1}\n\nIt is too late for this now. The job is off." ), MissionTitle ( def, m ).c_str () );
        std::string subject = m.failSubject.empty () ? UT ( "reimagined.b3.mission_failed_subject", "Mission failed" ) : RiStoryExpand ( def.id, m.failSubject );
        SendMail ( ContactAddress ( def, m ), subject, m.failBody.empty () ? body : RiStoryExpand ( def.id, m.failBody ) );
        RiStatAdd ( "b3.story_missions_failed", 1 );
    }

    bool PuzzlesAvailable () { return g_puzzleHook != 0; }
};

GameHost g_host;

// ---- world actions ------------------------------------------------------------------------

std::string Text ( const RiJson &a, const char *field, RiActionContext &ctx )
{
    const RiJson *v = a.IsObject () ? a.Get ( field ) : NULL;
    if ( v && v->IsArray () ) {
        std::string out;
        for ( size_t i = 0; i < v->items.size (); ++i ) { if ( i ) out += "\n"; if ( v->items [i].IsString () ) out += v->items [i].string; }
        return RiCondExpand ( out, &ctx.cond );
    }
    return RiActionArg ( a, field, ctx );
}

int Int ( const RiJson &a, const char *field, int def )
{
    if ( a.IsNumber () ) return (int) a.number;
    return a.IsObject () ? a.GetInt ( field, def ) : def;
}

void A_News ( const RiJson &a, RiActionContext &ctx )
{
    if ( !HaveWorld () ) return;
    CompanyUplink *cu = (CompanyUplink *) TheWorld ()->GetCompany ( (char *) "Uplink" );
    std::string headline = L1 ( Text ( a, "headline", ctx ) ), body = L1 ( Text ( a, "body", ctx ) );
    if ( !cu || headline.empty () ) return;
    News *news = new News ();
    news->SetHeadline ( Ch ( headline ) );
    news->SetDetails ( Ch ( body ) );
    cu->CreateNews ( news );
}

void A_Stat ( const RiJson &a, RiActionContext &ctx )
{
    std::string key = RiActionArg ( a, "key", ctx );
    if ( !key.empty () ) RiStatAdd ( key.c_str (), Int ( a, "amount", 1 ) );
}

void A_AgentStat ( const RiJson &a, RiActionContext &ctx )
{
    std::string key = RiActionArg ( a, "key", ctx );
    if ( !key.empty () ) RiAgentStatAdd ( key.c_str (), Int ( a, "amount", 1 ) );
}

void A_Server ( const RiJson &a, RiActionContext &ctx )
{
    if ( !HaveWorld () ) return;
    std::string id = RiActionArg ( a, "id", ctx );
    Computer *comp = RiWorldEnsureServer ( id.c_str () );
    if ( !comp ) { DataWarn ( ctx, "server", "could not create \"" + id + "\"" ); return; }
    if ( a.IsObject () && a.GetBool ( "link", false ) && !ThePlayer ()->HasLink ( comp->ip ) ) ThePlayer ()->GiveLink ( comp->ip );
    if ( a.IsObject () && a.Has ( "var" ) ) {
        std::string var = a.GetString ( "var", "" );
        RiStorySetVar ( ctx.storyline, var, comp->name );
        RiStorySetVar ( ctx.storyline, var + ".ip", comp->ip );
    }
}

void A_File ( const RiJson &a, RiActionContext &ctx )
{
    if ( !HaveWorld () || !a.IsObject () ) return;
    std::string server = RiActionArg ( a, "server", ctx ), title = RiActionArg ( a, "title", ctx ).substr ( 0, SIZE_DATA_TITLE - 1 );
    DataBank *bank = NULL;
    if ( server == "gateway" ) bank = &ThePlayer ()->gateway.databank;
    else { Computer *comp = RiCondFindComputer ( server ); if ( comp ) bank = &comp->databank; }
    if ( !bank || title.empty () ) { DataWarn ( ctx, "file", "no server \"" + server + "\" or no title" ); return; }

    if ( a.GetBool ( "remove", false ) ) {
        for ( int i = bank->GetDataSize () - 1; i >= 0; --i ) {          // slots, with holes: not NumDataFiles
            Data *d = bank->GetDataFile ( i );
            if ( d && title == d->title ) bank->RemoveDataFile ( i );
        }
        return;
    }
    for ( int i = 0; i < bank->GetDataSize (); ++i ) {             // idempotent
        Data *d = bank->GetDataFile ( i );
        if ( d && title == d->title ) return;
    }
    Data *data = new Data ();
    data->SetTitle ( Ch ( title ) );
    int size = a.GetInt ( "size", 1 ), encrypted = a.GetInt ( "encrypted", 0 );
    if ( a.GetBool ( "program", false ) ) data->SetDetails ( DATATYPE_PROGRAM, size, encrypted, 0, 1.0f, SOFTWARETYPE_OTHER );
    else                                  data->SetDetails ( DATATYPE_DATA, size, encrypted, 0 );
    if ( !bank->PutData ( data ) ) {                                // full: a story file must not be lost to that
        bank->SetSize ( bank->GetSize () + size + 8 );
        if ( !bank->PutData ( data ) ) { delete data; DataWarn ( ctx, "file", "no room on \"" + server + "\"" ); }
    }
}

void A_Record ( const RiJson &a, RiActionContext &ctx )
{
    if ( !HaveWorld () || !a.IsObject () ) return;
    std::string server = RiActionArg ( a, "server", ctx ), name = RiActionArg ( a, "name", ctx );
    std::string field = RiActionArg ( a, "field", ctx ), value = L1 ( RiActionArg ( a, "value", ctx ) );
    Computer *comp = RiCondFindComputer ( server );
    if ( comp && a.GetBool ( "remove_all", false ) ) {             // { "record": { "server": "...", "remove_all": true } }
        while ( comp->recordbank.records.Size () > 0 ) {
            Record *r = comp->recordbank.records.GetData ( 0 );
            comp->recordbank.records.RemoveData ( 0 );
            delete r;
        }
        return;
    }
    if ( !comp || name.empty () ) { DataWarn ( ctx, "record", "no server \"" + server + "\" or no name" ); return; }
    Record *rec = RiCondFindRecord ( comp, name );
    if ( !rec ) {
        rec = new Record ();
        rec->AddField ( (char *) RECORDBANK_NAME, Ch ( name ) );
        comp->recordbank.AddRecordSorted ( rec );
    }
    if ( field.empty () ) return;
    if ( rec->GetField ( Ch ( field ) ) ) rec->ChangeField ( Ch ( field ), Ch ( value ) );
    else rec->AddField ( Ch ( field ), Ch ( value ) );
}

void A_Person ( const RiJson &a, RiActionContext &ctx )
{
    if ( !HaveWorld () || !a.IsObject () ) return;
    std::string name = a.Has ( "role" ) ? RiStoryCast ( ctx.storyline, a.GetString ( "role", "" ) ) : RiActionArg ( a, "name", ctx );
    Person *p = TheWorld ()->GetPerson ( Ch ( name ) );
    if ( !p || strcmp ( p->name, "PLAYER" ) == 0 ) { DataWarn ( ctx, "person", "nobody called \"" + name + "\"" ); return; }
    std::string what = a.GetString ( "do", "arrest" );
    std::string reason = L1 ( Text ( a, "reason", ctx ) );
    if ( what == "arrest" ) {
        if ( p->GetStatus () != PERSON_STATUS_NONE ) return;
        p->SetStatus ( PERSON_STATUS_INJAIL );
        ConsequenceGenerator::Arrested ( p, NULL, Ch ( reason ) );
    }
    else if ( what == "kill" ) {
        if ( p->GetStatus () & PERSON_STATUS_DEAD ) return;
        p->SetStatus ( PERSON_STATUS_DEAD );
        ConsequenceGenerator::ShotByFeds ( p, Ch ( reason ) );
    }
    else if ( what == "release" ) p->SetStatus ( PERSON_STATUS_NONE );
    else DataWarn ( ctx, "person", "\"do\" must be arrest, kill or release" );
}

void A_Money ( const RiJson &a, RiActionContext &ctx )
{
    if ( !HaveWorld () ) return;
    int amount = Int ( a, "amount", 0 );
    std::string reason = a.IsObject () ? L1 ( RiActionArg ( a, "reason", ctx, "Anonymous benefactor" ) ) : "Anonymous benefactor";
    if ( amount != 0 ) ThePlayer ()->ChangeBalance ( amount, Ch ( reason ) );
}

void A_Rating ( const RiJson &a, RiActionContext & )
{
    if ( !HaveWorld () || !a.IsObject () ) return;
    if ( a.Has ( "uplink" ) )      ThePlayer ()->rating.ChangeUplinkScore ( a.GetInt ( "uplink", 0 ) );
    if ( a.Has ( "neuromancer" ) ) ThePlayer ()->rating.ChangeNeuromancerScore ( a.GetInt ( "neuromancer", 0 ) );
}

void A_Link ( const RiJson &a, RiActionContext &ctx )
{
    if ( !HaveWorld () ) return;
    std::string server = RiActionArg ( a, "server", ctx );
    Computer *comp = RiCondFindComputer ( server );
    if ( !comp ) { DataWarn ( ctx, "link", "no server \"" + server + "\"" ); return; }
    if ( !ThePlayer ()->HasLink ( comp->ip ) ) ThePlayer ()->GiveLink ( comp->ip );
}

int ComputerTypes ( const RiJson *v )
{
    static const struct { const char *name; int type; } kTypes [] = {
        { "publicaccess", COMPUTER_TYPE_PUBLICACCESSSERVER }, { "internal", COMPUTER_TYPE_INTERNALSERVICESMACHINE },
        { "mainframe", COMPUTER_TYPE_CENTRALMAINFRAME }, { "bank", COMPUTER_TYPE_PUBLICBANKSERVER }, { "lan", COMPUTER_TYPE_LAN }, { NULL, 0 } };
    int types = 0;
    if ( v && v->IsArray () ) for ( size_t i = 0; i < v->items.size (); ++i )
        for ( int k = 0; kTypes [k].name; ++k ) if ( v->items [i].IsString () && v->items [i].string == kTypes [k].name ) types |= kTypes [k].type;
    return types ? types : COMPUTER_TYPE_INTERNALSERVICESMACHINE;
}

// { "pick_server": { "var": "res1", "from": "infected" | "random", "types": [ "internal", "mainframe" ], "distinct_from": [ "res2" ] } }
// Sets the variable to the computer's name and "<var>.ip" to its address.
void A_PickServer ( const RiJson &a, RiActionContext &ctx )
{
    if ( !HaveWorld () || !a.IsObject () ) return;
    std::string var = a.GetString ( "var", "" );
    if ( var.empty () ) { DataWarn ( ctx, "pick_server", "needs a \"var\"" ); return; }
    if ( !RiStoryVar ( ctx.storyline, var ).empty () ) return;                  // already picked

    std::vector<std::string> taken;
    const RiJson *distinct = a.Get ( "distinct_from" );
    if ( distinct && distinct->IsArray () ) for ( size_t i = 0; i < distinct->items.size (); ++i )
        if ( distinct->items [i].IsString () ) taken.push_back ( RiStoryVar ( ctx.storyline, distinct->items [i].string + ".ip" ) );

    Computer *pick = NULL;
    if ( a.GetString ( "from", "random" ) == "infected" ) {
        LList <char *> &infected = TheWorld ()->plotgenerator.infected;
        for ( int i = 0; i < infected.Size () && !pick; ++i ) {
            char *ip = infected.GetData ( i );
            if ( !ip ) continue;
            bool used = false;
            for ( size_t k = 0; k < taken.size (); ++k ) if ( taken [k] == ip ) used = true;
            Computer *c = used ? NULL : RiCondFindComputer ( ip );
            if ( c && c->isrunning ) pick = c;
        }
    }
    int types = ComputerTypes ( a.Get ( "types" ) );
    for ( int tries = 0; tries < ( a.Has ( "security_max" ) ? 400 : 40 ) && !pick; ++tries ) {
        Computer *c = WorldGenerator::GetRandomComputer ( types );
        if ( !c ) break;
        bool used = false;
        for ( size_t k = 0; k < taken.size (); ++k ) if ( taken [k] == c->ip ) used = true;
        int securityMax = a.GetInt ( "security_max", 1000 );       // opening-day and other low-security picks
        bool lowEnough = true;
        for ( int k = 0; k < c->security.NumSystems (); ++k ) {
            SecuritySystem *sys = c->security.GetSystem ( k );
            if ( sys && sys->level > securityMax ) lowEnough = false;
        }
        if ( !used && lowEnough && !PlotGenerator::IsPlotCompany ( c->companyname ) ) pick = c;
    }
    if ( !pick ) { DataWarn ( ctx, "pick_server", "no computer fits" ); return; }
    RiStorySetVar ( ctx.storyline, var, pick->name );
    RiStorySetVar ( ctx.storyline, var + ".ip", pick->ip );
    RiStorySetVar ( ctx.storyline, var + ".company", pick->companyname );
}

// { "pick_person": { "role": "arc_cfo", "pick": "random_person" } }
void A_PickPerson ( const RiJson &a, RiActionContext &ctx )
{
    if ( !HaveWorld () || !a.IsObject () ) return;
    std::string role = a.GetString ( "role", "" );
    if ( role.empty () || !RiStoryCast ( ctx.storyline, role ).empty () ) return;
    std::string name = PickPerson ( ctx.storyline, a.GetString ( "pick", "random_person" ) );
    if ( name.empty () ) DataWarn ( ctx, "pick_person", "nobody fits the role \"" + role + "\"" );
    else SetCast ( ctx.storyline, role, name );
}

void A_Puzzle ( const RiJson &a, RiActionContext &ctx )
{
    if ( g_puzzleHook ) g_puzzleHook ( a, ctx );            // C5; until then the mission's "fallback" completion applies
}

void A_Heat ( const RiJson &a, RiActionContext &ctx )
{
    std::string faction = RiActionArg ( a, "faction", ctx );
    int amount = Int ( a, "amount", 10 );
    if ( faction.empty () ) return;
    if ( g_heatHook ) { g_heatHook ( faction.c_str (), amount, ctx.beat.c_str () ); return; }
    // A company: the B5 world state keeps its heat. Any other faction ("feds", "lattice"): a story flag.
    if ( HaveWorld () && TheWorld ()->GetCompany ( Ch ( faction ) ) ) { RiWorldAdjustHeat ( faction.c_str (), amount ); return; }
    std::string flag = "heat." + faction;
    RiStorySetFlag ( flag.c_str (), RiStoryFlagValue ( flag.c_str () ) + amount );
}

void A_DaemonSay ( const RiJson &a, RiActionContext &ctx )
{
    std::string text = L1 ( RiActionArg ( a, "text", ctx ) );
    if ( g_daemonHook ) g_daemonHook ( text.c_str () );
    else RiDaemonSay ( "story", text.c_str () );            // silent when the Script Daemon is not installed
}

void A_Ending ( const RiJson &a, RiActionContext &ctx )
{
    std::string id = RiActionArg ( a, "id", ctx );
    if ( !id.empty () ) RiStoryEndingReached ( id.c_str () );
}

// { "vanilla": { "act": 5, "scene": 6, "delay": "+2d" } }: run (or schedule) a scene of the original plot.
void A_Vanilla ( const RiJson &a, RiActionContext &ctx )
{
    if ( !HaveWorld () || !a.IsObject () ) return;
    int act = a.GetInt ( "act", 0 ), scene = a.GetInt ( "scene", 0 );
    if ( act < 1 || act > 6 ) { DataWarn ( ctx, "vanilla", "\"act\" must be 1 to 6" ); return; }
    long long delay = 0;
    const RiJson *d = a.Get ( "delay" );
    if ( d && d->IsString () ) delay = RiCondDurationMinutes ( d->string );
    else if ( d && d->IsNumber () ) delay = (long long) d->number;
    if ( delay <= 0 ) { TheWorld ()->plotgenerator.Run_Scene ( act, scene ); return; }
    Date rundate;
    rundate.SetDate ( &(TheWorld ()->date) );
    rundate.AdvanceMinute ( (int) delay );
    RunPlotSceneEvent *rns = new RunPlotSceneEvent ();
    rns->SetActAndScene ( act, scene );
    rns->SetRunDate ( &rundate );
    TheWorld ()->scheduler.ScheduleEvent ( rns );
}

void A_GameOver ( const RiJson &a, RiActionContext &ctx )
{
    if ( !HaveWorld () ) return;
    std::string reason = L1 ( RiActionArg ( a, "reason", ctx ) );
    game->GameOver ( Ch ( reason ) );
}

RI_REGISTER_ACTION ( "news", A_News );
RI_REGISTER_ACTION ( "stat", A_Stat );
RI_REGISTER_ACTION ( "agent_stat", A_AgentStat );
RI_REGISTER_ACTION ( "server", A_Server );
RI_REGISTER_ACTION ( "file", A_File );
RI_REGISTER_ACTION ( "record", A_Record );
RI_REGISTER_ACTION ( "person", A_Person );
RI_REGISTER_ACTION ( "money", A_Money );
RI_REGISTER_ACTION ( "rating", A_Rating );
RI_REGISTER_ACTION ( "link", A_Link );
RI_REGISTER_ACTION ( "pick_server", A_PickServer );
RI_REGISTER_ACTION ( "pick_person", A_PickPerson );
RI_REGISTER_ACTION ( "puzzle", A_Puzzle );
RI_REGISTER_ACTION ( "heat", A_Heat );
RI_REGISTER_ACTION ( "daemon_say", A_DaemonSay );
RI_REGISTER_ACTION ( "ending", A_Ending );
RI_REGISTER_ACTION ( "vanilla", A_Vanilla );
RI_REGISTER_ACTION ( "game_over", A_GameOver );

// ---- data ---------------------------------------------------------------------------------

void StoryFileFn ( const RiJson &root, const std::string &source, int, void * )
{
    const RiJson *s = root.Get ( "storyline" );
    std::string id = s && s->IsObject () ? s->GetString ( "id", "" ) : "";
    RiCorrespAddFromJson ( root, source, id );              // a storyline file may carry its contacts, dialogues and mails
    if ( !s ) return;
    std::string error;
    if ( !RiStoryAddFromJson ( root, source, error ) ) printf ( "DATA : %s: %s (skipped)\n", source.c_str (), error.c_str () );
}

// ---- save ---------------------------------------------------------------------------------

void Story_Save  ( FILE *f )        { RiStoryStateSave ( f ); }
bool Story_Load  ( FILE *f, int v ) { return RiStoryStateLoad ( f, v ); }
void Story_Reset ()                 { RiStoryStateReset (); }

RI_REGISTER_SAVE_EXTENSION ( "B3.story", RI_STORY_SAVE_VERSION, Story_Save, Story_Load, Story_Reset );

} // namespace


void RiStoryInit ()
{
    if ( g_loaded ) return;
    g_loaded = true;

    RiCondGameInstall ();
    RiTokenSetFallback ( GameTokens );
    RiStorySetHost ( &g_host );
    RiCorrespLoadData ();

    RiStoryClearDefs ();
    RiForEachDataFile ( "data/story/", StoryFileFn, NULL );

    int problems = RiCorrespValidate ();
    for ( int i = 0; i < RiStoryCount (); ++i ) problems += RiStoryValidate ( *RiStoryAt ( i ) );
    printf ( "DATA : story: %d storylines, %d contacts, %d problems\n", RiStoryCount (), RiContactCount (), problems );
}

void RiStoryUpdateNow ()
{
    if ( !HaveWorld () || !game->GetInterface () ) return;
    RiStoryDelayUpdate ();
    RiCorrespUpdate ();
    RiStoryPuzzlesUpdate ();
    RiStoryTick ();
}

void RiStoryUpdate ()
{
    static double last = 0;
    double now = EclGetAccurateTime ();
    if ( now >= last && now - last < 2000.0 ) return;       // at most every 2 real seconds, never per frame
    last = now;
    RiStoryUpdateNow ();
}

bool RiStoryBlocksVanillaOffers ()
{
    return RiStoryFlag ( "b3.lattice.joined" );
}

bool RiStoryTakesOverOutbreak ()
{
    RiStorySetFlag ( "b3.outbreak", 1 );
    return RiStoryFlag ( "b3.lattice.joined" ) && !RiStoryFlag ( "b3.lattice.closed" );
}

bool RiStoryContainsOutbreak ()
{
    return RiStoryFlag ( "b3.lattice.sinkholed" );
}

void RiStoryEndingReached ( const char *id )
{
    if ( !id || !*id ) return;
    std::string ending = id;
    if ( ending == "arunmor" ) {
        // Act 6 runs for everybody who survives; only an Arunmor loyalist has the Arunmor ending.
        RiStorySetFlag ( "b3.act6_done", 1 );
        if ( !HaveWorld () || TheWorld ()->plotgenerator.RiGetPlayerLoyalty () != 1 ) return;
    }
    std::string flag = "b3.ending." + ending;
    if ( RiStoryFlag ( flag.c_str () ) ) return;            // once per agent
    RiStorySetFlag ( flag.c_str (), 1 );
    RiStatAdd ( flag.c_str (), 1 );
    if ( ending != "arc_revelation" && ending != "arc_busted" ) RiStorySetFlag ( "b3.postgame", 1 );
    if ( RiStatGet ( "b3.ending.echoes" ) > 0 && RiStatGet ( "b3.ending.sinkhole" ) > 0 && RiStatGet ( "b3.endings_both" ) == 0 )
        RiStatAdd ( "b3.endings_both", 1 );                 // across agents: lifetime stats
    if ( g_endingHook ) g_endingHook ( id );
    RiStatsFlush ();
}

void RiStorySetPuzzleHook ( bool (*fn) ( const RiJson &, RiActionContext & ) ) { g_puzzleHook = fn; }
void RiStorySetHeatHook   ( void (*fn) ( const char *, int, const char * ) )   { g_heatHook = fn; }
void RiStorySetDaemonHook ( void (*fn) ( const char * ) )                      { g_daemonHook = fn; }
void RiStorySetEndingHook ( void (*fn) ( const char * ) )                      { g_endingHook = fn; }
