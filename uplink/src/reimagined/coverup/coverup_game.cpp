// ReImagined: cover-ups, game side. See coverup_game.h, coverrules.h and docs/reimagined/COVERUP.md.

#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "stdafx.h"
#include "app/globals.h"
#include "app/serialise.h"
#include "game/game.h"
#include "game/data/data.h"

#include "world/world.h"
#include "world/player.h"
#include "world/agent.h"
#include "world/person.h"
#include "world/message.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/computer/logbank.h"
#include "world/computer/recordbank.h"
#include "world/computer/security.h"
#include "world/computer/securitysystem.h"
#include "world/computer/computerscreen/passwordscreen.h"
#include "world/computer/computerscreen/cypherscreen.h"
#include "world/computer/computerscreen/menuscreen.h"
#include "world/computer/computerscreen/genericscreen.h"
#include "world/computer/computerscreen/logscreen.h"
#include "world/company/companyuplink.h"
#include "world/company/news.h"
#include "world/generator/worldgenerator.h"
#include "world/generator/namegenerator.h"
#include "world/generator/numbergenerator.h"
#include "world/generator/recordgenerator.h"

#include "interface/remoteinterface/remoteinterface.h"

#include "reimagined/core/gamestart.h"
#include "reimagined/core/saveext.h"
#include "reimagined/core/notifyregistry.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/daemon/daemon_api.h"
#include "reimagined/defense/defense_game.h"
#include "reimagined/defense/defenserules.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/heat/heat.h"
#include "reimagined/localization/localization.h"
#include "reimagined/rivals/rivalrules.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/coverup/coverrules.h"
#include "reimagined/coverup/coverup_game.h"
#include "reimagined/coverup/coverup_ids.h"
#include "reimagined/taskmanager/softwarerules.h"		// ReImagined: Log_Modifier V3

#include "mmgr.h"

#define GCD_NAME    "Global Criminal Database"

// ---- helpers ---------------------------------------------------------------------

static bool Ready () { return game && game->GetWorld () && game->GetWorld ()->GetPlayer (); }
static Player *ThePlayer () { return game->GetWorld ()->GetPlayer (); }

static std::string F ( const char *tmpl, const char *a1 = NULL, const char *a2 = NULL, const char *a3 = NULL )
{
    char buffer [1536];
    UtFormat ( buffer, sizeof ( buffer ), tmpl, a1, a2, a3 );
    return buffer;
}

static std::string Int ( int v )
{
    char b [32];
    snprintf ( b, sizeof ( b ), "%d", v );
    return b;
}

static void Mail ( const char *from, const std::string &subject, const std::string &body )
{
    if ( !Ready () || RiBeforeGameStart () ) return;
    Message *m = new Message ();
    m->SetTo ( (char *) "PLAYER" );
    m->SetFrom ( (char *) from );
    m->SetSubject ( (char *) subject.c_str () );
    m->SetBody ( (char *) body.c_str () );
    m->Send ();
}

static const char *Informant () { return UT ( "reimagined.c1.informant", "An informant" ); }

static void Announce ( const std::string &headline, const std::string &body )
{
    if ( !Ready () || RiBeforeGameStart () ) return;
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
    if ( !cu ) return;
    std::string h = headline;
    if ( h.size () >= SIZE_NEWS_HEADLINE ) h.resize ( SIZE_NEWS_HEADLINE - 1 );
    News *news = new News ();
    news->SetHeadline ( (char *) h.c_str () );
    news->SetDetails ( (char *) body.c_str () );
    cu->CreateNews ( news );
}

static RiCoverConfig g_config;
static bool          g_configLoaded = false;

static void ConfigFile ( const RiJson &root, const std::string &, int, void * ) { g_config.Apply ( root ); }

const RiCoverConfig &RiCoverConfigGet ()
{
    if ( !g_configLoaded ) {
        g_configLoaded = true;
        g_config = RiCoverConfig ();
        RiForEachDataFile ( "data/coverup/", ConfigFile, NULL );
    }
    return g_config;
}

std::string RiCoverCaseFileTitle ()
{
    std::string t = std::string ( RI_CASE_FILE_TITLE ) + "_" + ( Ready () ? ThePlayer ()->handle : "" );
    for ( size_t i = 0; i < t.size (); ++i ) if ( t [i] == ' ' ) t [i] = '_';
    if ( t.size () > SIZE_DATA_TITLE - 1 ) t.resize ( SIZE_DATA_TITLE - 1 );
    return t;
}

// ---- the agencies' servers ----------------------------------------------------------

// The computer that holds a copy. Created on first use, so old profiles get it too.
static Computer *EnsureServer ( const char *name )
{
    Computer *comp = game->GetWorld ()->GetComputer ( (char *) name );
    if ( comp ) return comp;
    const RiCoverServer *def = RiCoverConfigGet ().FindServer ( name );
    if ( !def ) return NULL;                                    // a holder that names a computer the world does not have

    if ( !game->GetWorld ()->GetCompany ( (char *) "Government" ) ) return NULL;
    VLocation *vl = WorldGenerator::GenerateLocation ();
    if ( !vl ) return NULL;
    vl->SetListed ( false );

    comp = new Computer ();
    comp->SetTYPE ( COMPUTER_TYPE_UNKNOWN );
    comp->SetName ( (char *) name );
    comp->SetCompanyName ( (char *) "Government" );
    comp->SetTraceSpeed ( def->traceSpeed );
    comp->SetTraceAction ( COMPUTER_TRACEACTION_DISCONNECT | ( def->cypher ? COMPUTER_TRACEACTION_LEGAL : COMPUTER_TRACEACTION_FINE ) );
    comp->SetIsTargetable ( false );
    comp->SetIP ( vl->ip );
    comp->databank.SetSize ( 16 );
    if ( def->proxy > 0 )    comp->security.AddSystem ( SECURITY_TYPE_PROXY, def->proxy );
    if ( def->firewall > 0 ) comp->security.AddSystem ( SECURITY_TYPE_FIREWALL, def->firewall );
    if ( def->monitor > 0 )  comp->security.AddSystem ( SECURITY_TYPE_MONITOR, def->monitor );

    // 0 password ( -> 4 cypher ) -> 1 menu; 2 file server, 3 logs.
    PasswordScreen *ps = new PasswordScreen ();
    ps->SetMainTitle ( (char *) name );
    ps->SetSubTitle ( UT ( "reimagined.cover.server_login", "Law enforcement system. Authorised officers only" ) );
    char *password = NameGenerator::GeneratePassword ();
    ps->SetPassword ( password );
    ps->SetDifficulty ( def->hackDifficulty );
    ps->SetNextPage ( def->cypher ? 4 : 1 );
    comp->AddComputerScreen ( ps, 0 );

    MenuScreen *ms = new MenuScreen ();
    ms->SetMainTitle ( (char *) name );
    ms->SetSubTitle ( UT ( "reimagined.cover.server_menu", "Records menu" ) );
    ms->AddOption ( UT ( "reimagined.cover.server_files", "Case archive" ), UT ( "reimagined.cover.server_files_tip", "Open case files" ), 2 );
    ms->AddOption ( UT ( "reimagined.cover.server_logs", "View logs" ), UT ( "reimagined.cover.server_logs_tip", "View the access logs on this system" ), 3 );
    comp->AddComputerScreen ( ms, 1 );

    GenericScreen *fs = new GenericScreen ();
    fs->SetScreenType ( SCREEN_FILESERVERSCREEN );
    fs->SetMainTitle ( (char *) name );
    fs->SetSubTitle ( UT ( "reimagined.cover.server_files", "Case archive" ) );
    fs->SetNextPage ( 1 );
    comp->AddComputerScreen ( fs, 2 );

    LogScreen *ls = new LogScreen ();
    ls->SetTARGET ( LOGSCREEN_TARGET_ACCESSLOGS );
    ls->SetMainTitle ( (char *) name );
    ls->SetSubTitle ( UT ( "reimagined.cover.server_logs_title", "Access Logs" ) );
    ls->SetNextPage ( 1 );
    comp->AddComputerScreen ( ls, 3 );

    if ( def->cypher ) {
        CypherScreen *cs = new CypherScreen ();
        cs->SetMainTitle ( (char *) name );
        cs->SetSubTitle ( UT ( "reimagined.cover.server_cypher", "Enter elliptic-curve encryption cypher" ) );
        cs->SetDifficulty ( def->hackDifficulty );
        cs->SetNextPage ( 1 );
        comp->AddComputerScreen ( cs, 4 );
    }

    // Other people's cases, so the archive is not a one-file room.
    static const char *others [] = { "casefile_closed_0417", "casefile_closed_0932", "warrants_pending" };
    for ( int i = 0; i < 3; ++i ) {
        Data *d = new Data ();
        d->SetTitle ( (char *) others [i] );
        d->SetDetails ( DATATYPE_DATA, 1 + i, 0, 0 );
        if ( !comp->databank.PutData ( d ) ) delete d;
    }

    game->GetWorld ()->CreateComputer ( comp );
    return comp;
}

static bool HasCopy ( Computer *comp )
{
    return comp && comp->databank.ContainsData ( (char *) RiCoverCaseFileTitle ().c_str () );
}

static void RemoveCopy ( Computer *comp )
{
    if ( !comp ) return;
    std::string title = RiCoverCaseFileTitle ();
    for ( int i = comp->databank.GetDataSize () - 1; i >= 0; --i ) {
        Data *d = comp->databank.GetDataFile ( i );
        if ( d && strcmp ( d->title, title.c_str () ) == 0 ) comp->databank.RemoveDataFile ( i );
    }
}

static bool WriteCopy ( Computer *comp )
{
    if ( !comp ) return false;
    if ( HasCopy ( comp ) ) return true;
    Data *d = new Data ();
    d->SetTitle ( (char *) RiCoverCaseFileTitle ().c_str () );
    d->SetDetails ( DATATYPE_DATA, 2, 0, 0 );
    if ( comp->databank.PutData ( d ) ) return true;
    delete d;
    return false;
}

static std::string List ( const std::vector<std::string> &names )
{
    std::string out;
    for ( size_t i = 0; i < names.size (); ++i ) {
        if ( i ) out += ", ";
        out += names [i];
    }
    return out;
}

// ---- case file -----------------------------------------------------------------------

static void OpenCase ( int previousTier )
{
    RiCoverState &st = RiCoverStateGet ();
    const RiCoverConfig &cfg = RiCoverConfigGet ();

    // Copies of an older tier are superseded.
    for ( size_t i = 0; i < cfg.servers.size (); ++i ) {
        bool holds = false;
        for ( size_t k = 0; k < st.pending.size (); ++k ) if ( st.pending [k] == cfg.servers [i].name ) holds = true;
        if ( !holds ) RemoveCopy ( game->GetWorld ()->GetComputer ( (char *) cfg.servers [i].name.c_str () ) );
    }

    std::vector<std::string> written;
    for ( size_t i = 0; i < st.pending.size (); ++i ) {
        Computer *comp = EnsureServer ( st.pending [i].c_str () );
        if ( WriteCopy ( comp ) ) {
            written.push_back ( st.pending [i] );
            ThePlayer ()->GiveLink ( comp->ip );
        }
    }
    st.pending = written;
    if ( written.empty () ) return;

    int days = (int) ( RiHeatFloorDaysLeft ( "feds" ) + 0.5 );
    if ( st.caseTier > previousTier ) {
        std::string body = F ( written.size () == 1
            ? UT ( "reimagined.cover.mail_case_one", "Your case file now sits at {1}. As long as it does, the people hunting you will not let this cool for about {2} days.\n\nDelete the file ({3}) from their case archive and the investigation loses most of its paperwork: the wait is cut, though they will not forget you.\n\nI have added the address to your links. Leave no logs behind, and do not let them trace you in there. That would make the case bigger, not smaller." )
            : UT ( "reimagined.cover.mail_case_many", "Your case file is now mirrored on several systems: {1}. As long as any copy survives, this will not cool for about {2} days.\n\nDelete the file ({3}) from every one of them and the wait is cut, though they will not forget you.\n\nThe addresses are in your links. Leave no logs behind, and do not let them trace you in there." ),
            List ( written ).c_str (), Int ( days ).c_str (), RiCoverCaseFileTitle ().c_str () );
        Mail ( Informant (), UT ( "reimagined.cover.mail_case_subject", "Where they keep your file" ), body );
        st.introMailed = true;
    }
    RiDaemonSay ( "cover.case_open", F ( UT ( "reimagined.cover.daemon_case_open", "your case file is at {1}. delete it and the clock runs short." ), List ( written ).c_str () ).c_str () );
}

static void Scrubbed ()
{
    const RiCoverConfig &cfg = RiCoverConfigGet ();
    double before = RiHeatFloorDaysLeft ( "feds" );
    RiHeatFloorScale ( "feds", RiCoverScrubFactor ( cfg, RiDiff ( "scrub_effect" ) ) );
    double after = RiHeatFloorDaysLeft ( "feds" );
    RiStatAdd ( "cover.case_scrubs" );
    printf ( "ReImagined: case file scrubbed, feds floor %.1f -> %.1f days\n", before, after );
    Announce ( UT ( "reimagined.cover.news_scrub_h", "Police admit case records lost in system fault" ),
               UT ( "reimagined.cover.news_scrub_b", "Investigators working on a computer intrusion inquiry have lost a substantial part of their case records. A spokesperson blamed a storage fault and said the inquiry would continue with reduced resources." ) );
    RiDaemonSay ( "cover.scrubbed", F ( UT ( "reimagined.cover.daemon_scrubbed", "case file gone. about {1} days until they lose interest, down from {2}." ),
                  Int ( (int) ( after + 0.5 ) ).c_str (), Int ( (int) ( before + 0.5 ) ).c_str () ).c_str (), true );
}

static void CaseTick ()
{
    RiCoverState &st = RiCoverStateGet ();
    const RiCoverConfig &cfg = RiCoverConfigGet ();
    int previous = st.caseTier;
    int tier = RiHeatTierConfigGet ().enabled ? RiHeatTier ( "feds" ) : 0;

    if ( ( tier >= 2 ? tier : 0 ) != previous ) {
        bool write = st.SyncCase ( cfg, tier );
        if ( write ) OpenCase ( previous );
        else if ( st.caseTier == 0 ) {
            for ( size_t i = 0; i < cfg.servers.size (); ++i )
                RemoveCopy ( game->GetWorld ()->GetComputer ( (char *) cfg.servers [i].name.c_str () ) );
        }
        return;
    }
    if ( st.caseTier < 2 || st.scrubbed ) return;

    std::vector<std::string> holders = st.pending;
    for ( size_t i = 0; i < holders.size (); ++i ) {
        Computer *comp = game->GetWorld ()->GetComputer ( (char *) holders [i].c_str () );
        if ( HasCopy ( comp ) ) continue;
        if ( st.CopyGone ( holders [i].c_str () ) ) { Scrubbed (); return; }
        RiDaemonSay ( "cover.copy_gone", F ( UT ( "reimagined.cover.daemon_copy_gone", "one copy of the case file is gone. {1} still out there." ), Int ( (int) st.pending.size () ).c_str () ).c_str () );
    }
}

static bool HoldsCase ( const char *computer )
{
    const RiCoverState &st = RiCoverStateGet ();
    if ( !computer || st.caseTier < 2 ) return false;
    const std::vector<std::string> &h = RiCoverConfigGet ().holders [st.caseTier];
    for ( size_t i = 0; i < h.size (); ++i ) if ( h [i] == computer ) return true;
    return false;
}

// ---- fall guy ---------------------------------------------------------------------------

struct Candidate
{
    std::string name, alias;
    int  skill;                 // 0 .. 100
    int  roster;                // index into RiRivals ().defs, -1 for an ordinary agent
};

static bool FindCandidate ( const char *name, Candidate &c )
{
    if ( !name || !name [0] || !Ready () ) return false;
    Player *player = ThePlayer ();
    if ( strcmp ( name, player->handle ) == 0 || strcmp ( name, player->name ) == 0 || strcmp ( name, "PLAYER" ) == 0 ) return false;
    c.name = name;
    c.roster = RiRivals ().Find ( name );
    if ( c.roster >= 0 ) {
        if ( RiRivals ().states [c.roster].exposed ) return false;
        c.name = RiRivals ().defs [c.roster].name;
        c.alias = c.name;
        c.skill = RiRivals ().defs [c.roster].skill;
        return true;
    }
    Person *p = game->GetWorld ()->GetPerson ( (char *) name );
    if ( !p || p == (Person *) player || p->GetOBJECTID () != OID_AGENT || p->GetStatus () != PERSON_STATUS_NONE ) return false;
    c.alias = ( (Agent *) p )->handle [0] ? ( (Agent *) p )->handle : name;
    c.skill = p->rating.uplinkrating * 6;
    if ( c.skill > 100 ) c.skill = 100;
    return true;
}

static Record *GcdRecord ( const char *name )
{
    Computer *gcd = game->GetWorld ()->GetComputer ( (char *) GCD_NAME );
    return gcd ? gcd->recordbank.GetRecordFromName ( (char *) name ) : NULL;
}

static bool HasConviction ( const char *name )
{
    Record *rec = GcdRecord ( name );
    char *c = rec ? rec->GetField ( (char *) "Convictions" ) : NULL;
    return c && c [0] && strcmp ( c, "None" ) != 0;
}

// The roster rivals of RIVALS.md are not world people, so they have no criminal record to edit. They become
// citizens here, made exactly as WorldGenerator::GeneratePerson makes one (home computer, phone, records in
// all three databases). A bare record would not do: the original mission generator picks random criminal
// records and expects a person behind each. They stay plain people, not Agent objects, so nothing that
// walks the Uplink agents (NPC missions, C1's jealousy roll, the heat table's daily check) sees a change.
static void EnsureRosterPeople ()
{
    if ( !game->GetWorld ()->GetComputer ( (char *) GCD_NAME ) ) return;
    RiRivalWorld &w = RiRivals ();
    for ( size_t i = 0; i < w.defs.size (); ++i ) {
        char name [SIZE_PERSON_NAME];
        UplinkStrncpy ( name, w.defs [i].name.c_str (), sizeof ( name ) );
        if ( !name [0] || game->GetWorld ()->GetPerson ( name ) ) continue;
        Computer *home = WorldGenerator::GeneratePersonalComputer ( name );
        Computer *phone = WorldGenerator::GenerateVoicePhoneSystem ( name );
        if ( !home || !phone ) continue;
        Person *person = new Person ();
        person->SetName ( name );
        person->SetAge ( 24 + NumberGenerator::RandomNumber ( 20 ) );
        person->SetPhotoIndex ( NumberGenerator::RandomNumber ( NUM_STARTING_PHOTOS + 1 ) );
        person->SetVoiceIndex ( NumberGenerator::RandomNumber ( NUM_STARTING_VOICES ) + 1 );
        person->SetLocalHost ( home->ip );
        person->SetRemoteHost ( home->ip );
        person->SetPhoneNumber ( phone->ip );
        game->GetWorld ()->CreatePerson ( person );
        person->connection.Reset ();
        RecordGenerator::GenerateRecords ( name );
    }
}

static bool ForgedLogOn ( Computer *comp, const std::string &ip )
{
    if ( !comp || ip.empty () ) return false;
    for ( int i = 0; i < comp->logbank.logs.Size (); ++i ) {
        if ( !comp->logbank.logs.ValidIndex ( i ) ) continue;
        AccessLog *al = comp->logbank.logs.GetData ( i );
        if ( al && al->TYPE != LOG_TYPE_DELETED && strcmp ( al->fromname, "PLAYER" ) == 0 && strcmp ( al->fromip, ip.c_str () ) == 0 ) return true;
    }
    return false;
}

// Systems whose logs now say the fall guy did it, counted per owning company.
static int CountForged ( const std::string &ip, int limit, std::map<std::string, int> &perCompany )
{
    int count = 0;
    DArray <Computer *> *comps = game->GetWorld ()->computers.ConvertToDArray ();
    for ( int i = 0; comps && i < comps->Size () && count < limit; ++i ) {
        if ( !comps->ValidIndex ( i ) ) continue;
        Computer *c = comps->GetData ( i );
        if ( !c || strcmp ( c->ip, ip.c_str () ) == 0 ) continue;
        if ( !c->companyname [0] || strcmp ( c->companyname, "Player" ) == 0 || strcmp ( c->companyname, "Uplink" ) == 0 ) continue;
        if ( !ForgedLogOn ( c, ip ) ) continue;
        ++count;
        ++perCompany [c->companyname];
    }
    delete comps;
    return count;
}

static void Retaliate ( const Candidate &c )
{
    const RiCoverConfig &cfg = RiCoverConfigGet ();
    std::string key = RiHeatKey ( RI_HEAT_KIND_AGENT, c.name.c_str () );
    RiHeatRaiseTo ( key.c_str (), cfg.retaliationHeat );
    if ( c.roster >= 0 ) {
        RiRivals ().states [c.roster].allied = false;           // nobody stays the ally of the person who framed them
        RiRivals ().AddGrudge ( c.roster, cfg.retaliationGrudge );
    }
    RiDefenseStartThreat ( key.c_str (), RI_STRIKE_NONE, true );    // refused while another threat runs; the heat keeps them coming
}

static void GiveBack ( double fraction )
{
    RiCoverState &st = RiCoverStateGet ();
    if ( st.movedFeds * fraction > 0.0 ) RiHeatAdd ( "feds", st.movedFeds * fraction, "fall guy fell through" );
    for ( size_t i = 0; i < st.movedCorp.size (); ++i )
        if ( st.movedCorp [i].second * fraction > 0.0 ) RiHeatAdd ( st.movedCorp [i].first.c_str (), st.movedCorp [i].second * fraction, "fall guy fell through" );
}

static void EndFallGuy ( int how )
{
    RiCoverState &st = RiCoverStateGet ();
    const RiCoverConfig &cfg = RiCoverConfigGet ();
    long long now = RiDefenseNow ();
    Candidate c;
    bool known = FindCandidate ( st.target.c_str (), c );
    if ( !known ) { c.name = st.target; c.alias = st.target; c.skill = 50; c.roster = RiRivals ().Find ( st.target.c_str () ); }

    switch ( how ) {
        case RI_FALLGUY_END_STUCK:
            ++st.framesStuck;
            RiStatAdd ( "cover.frames_stuck" );
            RiDaemonSay ( "cover.stuck", F ( UT ( "reimagined.cover.daemon_stuck", "{1} never worked out who wrote their file. that one is theirs now." ), c.alias.c_str () ).c_str () );
            break;

        case RI_FALLGUY_END_DISCOVERED:
            GiveBack ( cfg.returnFraction );
            if ( known ) Retaliate ( c );
            RiStatAdd ( "cover.frames_discovered" );
            Announce ( F ( UT ( "reimagined.cover.news_cleared_h", "Agent '{1}' cleared: evidence was forged" ), c.alias.c_str () ),
                       F ( UT ( "reimagined.cover.news_cleared_b", "Investigators have dropped their inquiry into the agent known as '{1}' after the suspect showed that a criminal record and several access logs had been falsified.\n\nPolice say they are now looking for whoever planted the evidence." ), c.alias.c_str () ) );
            Mail ( c.alias.c_str (), UT ( "reimagined.cover.mail_found_subject", "I read my own file" ),
                   UT ( "reimagined.cover.mail_found_body", "A conviction I never earned. Logs that put me on systems I have never touched. It took me a while to find the hand behind it, and it was yours.\n\nThe police have my side of it now. What comes next is between you and me." ) );
            RiDaemonSay ( "cover.discovered", F ( UT ( "reimagined.cover.daemon_discovered", "{1} found the frame. some of the heat is back on us, and they are coming." ), c.alias.c_str () ).c_str (), true );
            break;

        case RI_FALLGUY_END_CAUGHT: {
            GiveBack ( 1.0 );
            int tier = RiHeatTier ( "feds" );
            int to = RiCoverForgeryTier ( cfg, tier );
            if ( to > tier ) RiHeatRaiseToTier ( "feds", to, "caught forging evidence" );
            else RiHeatAdd ( "feds", 10, "caught forging evidence" );
            if ( known ) Retaliate ( c );
            RiStatAdd ( "cover.frames_caught" );
            Announce ( UT ( "reimagined.cover.news_forgery_h", "Hacker caught planting evidence on rival" ),
                       F ( UT ( "reimagined.cover.news_forgery_b", "A hacker already wanted for a string of intrusions was traced while falsifying records to incriminate the agent known as '{1}'.\n\nProsecutors called it an attack on the justice system itself and said the case now has the highest priority." ), c.alias.c_str () ) );
            RiDaemonSay ( "cover.caught", UT ( "reimagined.cover.daemon_caught", "they traced us forging. the frame is dead and the case just got bigger." ), true );
            break;
        }

        default:
            RiDaemonSay ( "cover.withdrawn", F ( UT ( "reimagined.cover.daemon_withdrawn", "the conviction on {1} is gone. no fall guy." ), c.alias.c_str () ).c_str () );
            break;
    }
    st.EndFallGuy ( cfg, now );
    if ( how == RI_FALLGUY_END_WITHDRAWN ) st.cooldownUntil = -1;
}

static void Review ()
{
    RiCoverState &st = RiCoverStateGet ();
    const RiCoverConfig &cfg = RiCoverConfigGet ();
    long long now = RiDefenseNow ();
    Candidate c;
    if ( !FindCandidate ( st.target.c_str (), c ) || !HasConviction ( c.name.c_str () ) ) { EndFallGuy ( RI_FALLGUY_END_WITHDRAWN ); return; }

    std::map<std::string, int> perCompany;
    st.systems = CountForged ( st.targetIp, cfg.maxSystems, perCompany );
    st.movedFeds = RiHeatMoveOff ( "feds", RiCoverFedsMove ( cfg, st.systems, RiHeatGet ( "feds" ) ) );
    st.movedCorp.clear ();
    for ( std::map<std::string, int>::const_iterator it = perCompany.begin (); it != perCompany.end (); ++it ) {
        std::string key = RiHeatKey ( RI_HEAT_KIND_CORP, it->first.c_str () );
        double moved = RiHeatMoveOff ( key.c_str (), cfg.corpHeatPerSystem * it->second );
        if ( moved > 0.0 ) st.movedCorp.push_back ( std::make_pair ( key, moved ) );
    }
    st.stage = RI_FALLGUY_STANDING;
    st.watchUntil = now + (long long) cfg.watchDays * 24 * 60;
    st.lastRollDay = now / ( 24 * 60 );
    RiStatAdd ( "cover.frames_reviewed" );
    printf ( "ReImagined: fall guy %s reviewed, %d forged systems, feds heat moved %.1f\n", c.name.c_str (), st.systems, st.movedFeds );

    Announce ( F ( UT ( "reimagined.cover.news_suspect_h", "Police question agent '{1}' over intrusions" ), c.alias.c_str () ),
               F ( UT ( "reimagined.cover.news_suspect_b", "Detectives investigating a series of computer intrusions say new evidence points to the freelance agent known as '{1}'. The agent has a recent conviction and, according to police, appears in the access logs of several of the systems involved." ), c.alias.c_str () ) );
    Mail ( Informant (), UT ( "reimagined.cover.mail_review_subject", "They bought it" ),
           F ( st.systems > 0
               ? UT ( "reimagined.cover.mail_review_body", "The case was reviewed today. The record on {1} and the logs on {2} system(s) told the same story, and a good part of the attention you were getting has moved to them.\n\nKeep your head down for the next {3} days. If {1} works out who wrote that record, you will hear about it." )
               : UT ( "reimagined.cover.mail_review_thin", "The case was reviewed today. The record on {1} got their attention, but with no logs to back it up ({2} systems) it only moved a little of the blame.\n\nKeep your head down for the next {3} days. If {1} works out who wrote that record, you will hear about it." ),
               c.alias.c_str (), Int ( st.systems ).c_str (), Int ( cfg.watchDays ).c_str () ) );
    RiDaemonSay ( "cover.reviewed", F ( UT ( "reimagined.cover.daemon_reviewed", "the feds are looking at {1} now. {2} forged systems backed the story." ), c.alias.c_str (), Int ( st.systems ).c_str () ).c_str () );
}

static void FallGuyTick ()
{
    RiCoverState &st = RiCoverStateGet ();
    const RiCoverConfig &cfg = RiCoverConfigGet ();
    long long now = RiDefenseNow ();

    if ( st.stage == RI_FALLGUY_PLANTED ) {
        if ( now >= st.reviewAt ) Review ();
        return;
    }
    if ( st.stage != RI_FALLGUY_STANDING ) return;

    Candidate c;
    if ( !FindCandidate ( st.target.c_str (), c ) ) { EndFallGuy ( RI_FALLGUY_END_STUCK ); return; }    // jailed or gone: nobody left to object
    long long day = now / ( 24 * 60 );
    if ( st.lastRollDay > day ) st.lastRollDay = day;
    int guard = 0;
    while ( st.lastRollDay < day && guard++ < 400 ) {
        ++st.lastRollDay;
        double chance = RiCoverDiscoveryChance ( cfg, RiDiff ( "frame_discovery" ), c.skill ) * RiFrameDiscoveryScale ( RiOwnedToolVersion ( "Log_Modifier" ) );		// ReImagined: Log_Modifier V3
        if ( NumberGenerator::RandomNumber ( 10000 ) < (int) ( chance * 10000 ) ) { EndFallGuy ( RI_FALLGUY_END_DISCOVERED ); return; }
    }
    if ( now >= st.watchUntil ) EndFallGuy ( RI_FALLGUY_END_STUCK );
}

void RiCoverOnConvictionAdded ( const char *recordName )
{
    if ( !Ready () || !recordName ) return;
    Candidate c;
    if ( !FindCandidate ( recordName, c ) ) return;             // an ordinary citizen: the original game's business
    RiCoverState &st = RiCoverStateGet ();
    const RiCoverConfig &cfg = RiCoverConfigGet ();
    long long now = RiDefenseNow ();

    if ( st.stage != RI_FALLGUY_NONE ) {
        if ( st.target != c.name )
            RiDaemonSay ( "cover.one_at_a_time", UT ( "reimagined.cover.daemon_one", "one fall guy at a time. a second culprit makes both stories worse." ), true );
        return;
    }
    if ( !st.MayFrame ( now ) ) {
        int days = (int) ( ( st.cooldownUntil - now ) / ( 24 * 60 ) ) + 1;
        Mail ( Informant (), UT ( "reimagined.cover.mail_soon_subject", "Too soon" ),
               F ( UT ( "reimagined.cover.mail_soon_body", "Nobody at the police will look at another convenient suspect from you yet. The record you just wrote on {1} will sit there, but it will not move anything. Try again in about {2} days." ), c.alias.c_str (), Int ( days ).c_str () ) );
        return;
    }
    std::string ip = RiDefenseRivalGateway ( c.name.c_str (), c.alias.c_str () );
    if ( ip.empty () ) return;

    st.BeginFallGuy ( cfg, c.name.c_str (), ip.c_str (), now );
    RiStatAdd ( "cover.frames_planted" );
    Mail ( Informant (), UT ( "reimagined.cover.mail_plant_subject", "A record alone is thin" ),
           F ( UT ( "reimagined.cover.mail_plant_body", "I saw the new conviction on {1}. The case gets its next review in {2} hours, and a record on its own will only move a little of the blame.\n\nMake the evidence agree. On every system you hit, use a Log Modifier to rewrite your own log entries so they come from {3}. That is their gateway, and it is in your links now. Each system that tells the same story moves more.\n\nTwo warnings. If you are traced at the Criminal Database or on one of those systems while this is running, they will know the evidence is forged, and that is a far bigger crime than the ones you are hiding. And if {1} ever works out who did this, expect a visit." ),
               c.alias.c_str (), Int ( cfg.reviewHours ).c_str (), ip.c_str () ) );
    RiDaemonSay ( "cover.planted", F ( UT ( "reimagined.cover.daemon_planted", "record planted on {1}. now point our logs at {2} before the review." ), c.alias.c_str (), ip.c_str () ).c_str (), true );
}

void RiCoverOnCaughtHacking ( Computer *comp )
{
    if ( !Ready () || !comp ) return;
    RiCoverState &st = RiCoverStateGet ();
    const RiCoverConfig &cfg = RiCoverConfigGet ();

    if ( HoldsCase ( comp->name ) ) {
        int tier = RiHeatTier ( "feds" );
        int to = RiCoverCaughtTier ( cfg, tier );
        if ( to > tier ) RiHeatRaiseToTier ( "feds", to, "traced at the case file" );
        else RiHeatAdd ( "feds", 10, "traced at the case file" );
        RiStatAdd ( "cover.case_caught" );
        RiDaemonSay ( "cover.case_caught", UT ( "reimagined.cover.daemon_case_caught", "traced inside the records system. the case just went up a level." ), true );
        CaseTick ();
    }

    if ( st.stage != RI_FALLGUY_NONE && ( strcmp ( comp->name, GCD_NAME ) == 0 || ForgedLogOn ( comp, st.targetIp ) ) )
        EndFallGuy ( RI_FALLGUY_END_CAUGHT );
}

bool RiCoverForceReview ()
{
    if ( !Ready () || RiCoverStateGet ().stage != RI_FALLGUY_PLANTED ) return false;
    Review ();
    return true;
}

bool RiCoverForceDiscovery ()
{
    if ( !Ready () || RiCoverStateGet ().stage != RI_FALLGUY_STANDING ) return false;
    EndFallGuy ( RI_FALLGUY_END_DISCOVERED );
    return true;
}

void RiCoverTick ()
{
    if ( !Ready () ) return;
    EnsureRosterPeople ();
    CaseTick ();
    FallGuyTick ();
}

// ---- save block ------------------------------------------------------------------------

static void Cover_Save  ( FILE *f )         { RiCoverStateGet ().Save ( f ); }
static bool Cover_Load  ( FILE *f, int )    { return RiCoverStateGet ().Load ( f ); }
static void Cover_Reset ()                  { RiCoverStateGet ().Reset (); g_configLoaded = false; RiNotifyRequestEnsure (); }
static bool Cover_ShouldSave ()
{
    const RiCoverState &st = RiCoverStateGet ();
    return st.caseTier != 0 || st.stage != RI_FALLGUY_NONE || st.cooldownUntil >= 0 || st.scrubs > 0 || st.framesStuck > 0 || st.introMailed;
}

static RiSaveExtRegistrar g_coverReg ( "HEAT.cover", 1, Cover_Save, Cover_Load, Cover_Reset, Cover_ShouldSave );
RI_REGISTER_NOTIFICATION ( RI_NOTIFY_COVERUP_TICK, "Case files and cover-ups", RiCoverTick, 60 );
