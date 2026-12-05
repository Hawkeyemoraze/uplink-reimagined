// ReImagined (C7 extortion): smoke mode "ransom".
//
//   uplink --smoketest=ransom
//
// In a real new world, through the real engine paths:
//   stage 0  recon and theft: a company machine gets its valuable and recon files on first
//            visit; copying the backup schedule fills in the case file; copying valuable files
//            raises the leverage and the payout estimate. Then the Ransomware tool bar itself:
//            arm, encrypt (timed), lock, wipe the backups.
//   stage 1  the hourly step runs the negotiation until the case closes: the system comes back,
//            a paid ransom reaches the account, the log left behind brings a fine.
// Then the save / log out / load round trip, and the C7.extort block comes back.

#include <string.h>

#include <string>
#include <vector>

#include "eclipse.h"
#include "vanbakel.h"

#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "interface/taskmanager/taskmanager.h"
#include "interface/taskmanager/uplinktask.h"
#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "world/company/company.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"

#include "reimagined/core/notifyregistry.h"
#include "reimagined/heat/heat.h"
#include "reimagined/smoketest/smoketest.h"
#include "reimagined/stats/lifestats.h"
#include "reimagined/c7/c7_ids.h"
#include "reimagined/c7/c7rules.h"
#include "reimagined/c7/c7game.h"
#include "reimagined/c7/extortion.h"
#include "reimagined/c7/extortgame.h"
#include "reimagined/c8/exchange.h"
#include "reimagined/market/trading.h"
#include "reimagined/market/trading_game.h"
#include "world/company/companyuplink.h"
#include "world/company/mission.h"
#include "world/message.h"
#include "world/generator/missiongenerator.h"

namespace {

Computer *s_target = NULL;
std::string s_company;
int s_known = 0, s_credibility = 0;
size_t s_cases = 0;
int s_marked = 0;
std::string s_npcCompany;
int s_npcActive = 0;

Player *ThePlayer () { return game->GetWorld ()->GetPlayer (); }

void ConnectAdmin ( Computer *comp )
{
    Connection *c = ThePlayer ()->GetConnection ();
    c->Disconnect (); c->Reset (); c->AddVLocation ( comp->ip ); c->Connect ();
    game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
    game->GetInterface ()->GetRemoteInterface ()->security_level = 1;
}

void Tick ( int hours )
{
    const RiNotifyType *t = RiFindNotification ( RI_NOTIFY_C7_TICK );
    for ( int i = 0; t && i < hours; ++i ) t->run ();
}

// What the File Copier does when a download lands in the gateway's memory.
bool Copy ( Computer *from, const std::string &title )
{
    Data *src = from->databank.GetData ( (char *) title.c_str () );
    if ( !src ) return false;
    DataBank &mem = ThePlayer ()->gateway.databank;
    Data *copy = new Data ( src );
    if ( mem.FindValidPlacement ( copy ) == -1 ) mem.SetSize ( mem.GetSize () + copy->size );
    if ( !mem.PutData ( copy ) ) { delete copy; return false; }
    RiExtOnFileCopied ( copy, true );
    return true;
}

Button *Bar ()
{
    for ( int pid = 0; pid < 4096; ++pid ) {
        char name [48];
        UplinkSnprintf ( name, sizeof ( name ), "ri_c7_tool %d", pid );
        if ( Button *b = EclGetButton ( name ) ) return b;
    }
    return NULL;
}

UplinkTask *BarTask ()
{
    Button *b = Bar ();
    int pid = -1;
    if ( !b || sscanf ( b->name, "ri_c7_tool %d", &pid ) != 1 ) return NULL;
    return (UplinkTask *) SvbGetTask ( pid );
}

int ReconAndLock ( std::string &shot, std::string &error )
{
    if ( !RiExtEnabled () ) { error = "a new profile does not have the extortion flow"; return -1; }

    // a V2+ wipe needs backups to wipe, so pick a company that has some
    DArray <Computer *> *all = game->GetWorld ()->computers.ConvertToDArray ();
    RiExtCaseFile file;
    for ( int i = 0; i < all->Size () && !s_target; ++i ) {
        Computer *c = all->ValidIndex ( i ) ? all->GetData ( i ) : NULL;
        if ( !c || c->TYPE != COMPUTER_TYPE_INTERNALSERVICESMACHINE || !c->isrunning ) continue;
        if ( RiC7ProtectedCompany ( c->companyname ) || RiExtTruthBackups ( c->companyname ) == RI_BACKUP_NONE ) continue;
        ConnectAdmin ( c );
        if ( RiExtCheckTarget ( 3.0f, &file ) == RI_C7_OK ) s_target = c;
    }
    delete all;
    if ( !s_target ) { error = "no system the Ransomware tool accepts"; return -1; }
    s_company = s_target->companyname;
    RiSmokeLog ( "ransom target %s (%s)", s_target->name, s_target->companyname );

    // first visit placed the files
    std::vector<RiExtFile> files = RiExtValuables ( s_target );
    if ( (int) files.size () < RiExtTune ().fileCountMin ) { error = "too few valuable files generated"; return -1; }
    for ( size_t i = 0; i < files.size (); ++i )
        if ( !s_target->databank.GetData ( (char *) files [i].name.c_str () ) ) { error = "valuable file not placed: " + files [i].name; return -1; }
    std::string schedule = RiExtReconTitle ( s_target->companyname, 0 );
    if ( !s_target->databank.GetData ( (char *) schedule.c_str () ) ) { error = "backup schedule not placed"; return -1; }
    if ( file.filesTaken != 0 || file.leverage != 0.0f || file.backups != RI_BACKUP_UNKNOWN ) { error = "the case file knows things before any recon"; return -1; }
    if ( file.low <= 0 || file.high < file.low || file.demand < RiExtTune ().demandMin ) { error = "bad payout estimate"; return -1; }
    RiSmokeLog ( "case file before recon: %d files, estimate %d to %d, demand %d", file.filesTotal, file.low, file.high, file.demand );

    // recon: the backup schedule
    int mails = ThePlayer ()->messages.Size ();
    if ( !Copy ( s_target, schedule ) ) { error = "could not copy the backup schedule"; return -1; }
    if ( !( RiExtKnown ( s_target->companyname ) & 1 ) ) { error = "copying the backup schedule taught nothing"; return -1; }
    if ( ThePlayer ()->messages.Size () <= mails ) { error = "no recon mail"; return -1; }
    RiExtCaseFile after;
    if ( RiExtCheckTarget ( 3.0f, &after ) != RI_C7_OK || after.backups != RiExtTruthBackups ( s_target->companyname ) ) { error = "the case file does not show the backups"; return -1; }

    // theft: the two most valuable files
    for ( int pick = 0; pick < 2; ++pick ) {
        size_t best = 0;
        for ( size_t i = 1; i < files.size (); ++i ) if ( files [i].value > files [best].value ) best = i;
        if ( !Copy ( s_target, files [best].name ) ) { error = "could not copy " + files [best].name; return -1; }
        files [best].value = 0;
    }
    RiExtCaseFile stolen;
    if ( RiExtCheckTarget ( 3.0f, &stolen ) != RI_C7_OK ) { error = "target refused after the theft"; return -1; }
    if ( stolen.filesTaken != 2 || stolen.leverage <= 0.2f ) { error = "stolen files do not count as leverage"; return -1; }
    RiSmokeLog ( "case file after recon: estimate %d to %d, demand %d", after.low, after.high, after.demand );
    // the estimate may already sit at the demand cap for a rich company (world dependent), so only
    // require that leverage never lowers it and raises it whenever there was room
    bool capped = after.low >= RiExtTune ().demandCap;
    if ( stolen.low < after.low || stolen.high < after.high || stolen.demand < after.demand || ( !capped && stolen.low <= after.low ) ) { error = "leverage did not raise the estimate"; return -1; }
    RiSmokeLog ( "case file after theft: %d/%d files, leverage %.2f, estimate %d to %d, demand %d",
                 stolen.filesTaken, stolen.filesTotal, stolen.leverage, stolen.low, stolen.high, stolen.demand );

    // the tool bar: arm, encrypt, lock, wipe
    game->GetInterface ()->GetTaskManager ()->RunSoftware ( (char *) "Ransomware", 3.0f );
    Button *bar = Bar ();
    UplinkTask *task = BarTask ();
    if ( !bar || !task || !bar->HasMouseUpFunction () ) { error = "the Ransomware bar did not open"; return -1; }
    int ticks = RiExtEncryptTicks ( 3.0f );
    if ( ticks < 15 * 60 || ticks > 90 * 60 ) { error = "encryption time out of range"; return -1; }
    int heatBefore = RiHeatGet ( RiHeatKey ( RI_HEAT_KIND_CORP, s_target->companyname ).c_str () );
    bar->MouseUp ();                                               // arm
    bar->MouseUp ();                                               // encrypt
    task->Tick ( ticks / 2 );
    if ( !s_target->isrunning || RiExtCountActive () != 0 ) { error = "locked before the encryption finished"; return -1; }
    if ( !strstr ( bar->caption, "%" ) ) { error = std::string ( "no encryption progress on the bar: " ) + bar->caption; return -1; }
    task->Tick ( ticks );
    if ( s_target->isrunning ) { error = "the locked system is still running"; return -1; }
    if ( RiExtCountActive () != 1 ) { error = "no case opened"; return -1; }
    if ( RiHeatGet ( RiHeatKey ( RI_HEAT_KIND_CORP, s_target->companyname ).c_str () ) <= heatBefore ) { error = "locking did not raise the company's heat"; return -1; }
    const RiExtCase &c = RiExtGet ().cases.back ();
    if ( c.takenFiles.size () != 2 || c.leverage <= 0.2f || c.partialLock ) { error = "the case does not hold the stolen data"; return -1; }
    if ( c.demand != stolen.demand ) { error = "the case did not open with the suggested demand"; return -1; }
    if ( !RiExtCanWipe ( s_target->ip ) ) { error = "V3 cannot wipe known backups"; return -1; }
    float step = c.restoreStep;
    bar = Bar ();
    if ( !bar ) { error = "the bar closed before the wipe"; return -1; }
    bar->MouseUp ();                                               // wipe
    task->Tick ( RiExtWipeTicks () + 1 );
    if ( !c.wipedBackups || c.restoreStep >= step ) { error = "the wipe did not slow the restore"; return -1; }
    if ( RiExtCheckTarget ( 3.0f, NULL ) == RI_C7_OK ) { error = "the same system could be locked twice"; return -1; }
    RiSmokeLog ( "locked: demand %d, opening offer %d, reserve %d, restore %.2f%%/h after the wipe", c.demand, c.offer, RiExtReserve ( c ), c.restoreStep );
    shot = "ransom-locked.bmp";
    return 1500;
}

int Negotiate ( std::string &shot, std::string &error )
{
    int balance = ThePlayer ()->GetBalance ();
    int missions = ThePlayer ()->missions.Size ();
    int guard = 0;
    while ( RiExtCountActive () > 0 && ++guard < 200 ) Tick ( 1 );
    if ( RiExtCountActive () != 0 ) { error = "the case never closed"; return -1; }
    if ( !s_target->isrunning ) { error = "the system did not come back after the case closed"; return -1; }
    bool paid = RiStatGet ( "c7.ransom_paid" ) > 0;
    RiSmokeLog ( "case closed after %d hours: %s, balance %d -> %d, credibility %d", guard, paid ? "paid" : "not paid",
                 balance, ThePlayer ()->GetBalance (), RiExtCredibility () );
    if ( paid && ThePlayer ()->GetBalance () <= balance ) { error = "a paid ransom did not reach the account"; return -1; }
    if ( paid && RiExtCredibility () <= RiExtTune ().credStart ) { error = "a paid case did not raise credibility"; return -1; }
    if ( !paid && ThePlayer ()->GetBalance () != balance ) { error = "money moved without a deal"; return -1; }
    if ( ThePlayer ()->missions.Size () <= missions ) { error = "the log left behind did not bring a fine"; return -1; }
    if ( !RiRansomOnCooldown ( s_company.c_str (), RiC7DayNow () ) ) { error = "the company is not on cooldown"; return -1; }
    // unpaid cases keep their stolen data for the leak stage; paid ones too (leaking then costs credibility)
    if ( RiExtGet ().cases.empty () || !RiExtCanLeak ( RiExtGet ().cases.back () ) ) { error = "the stolen data was forgotten when the case closed"; return -1; }

    shot = "ransom-closed.bmp";
    return 500;
}

bool DeskClick ( const char *what )
{
    int pid = -1;
    Button *bar = Bar ();
    if ( !bar || sscanf ( bar->name, "ri_c7_tool %d", &pid ) != 1 ) return false;
    char name [64];
    UplinkSnprintf ( name, sizeof ( name ), "ri_c7_desk_%s %d", what, pid );
    Button *b = EclGetButton ( name );
    if ( !b || !b->HasMouseUpFunction () ) return false;
    b->MouseUp ();
    return true;
}

std::string DeskBody ()
{
    int pid = -1;
    Button *bar = Bar ();
    if ( !bar || sscanf ( bar->name, "ri_c7_tool %d", &pid ) != 1 ) return "";
    char name [64];
    UplinkSnprintf ( name, sizeof ( name ), "ri_c7_desk_body %d", pid );
    Button *b = EclGetButton ( name );
    return b && b->caption ? b->caption : "";
}

// The Ransom Desk: open it from the tool, threaten, then get rid of the data.
int Desk ( std::string &shot, std::string &error )
{
    // a fresh tool, away from the target: a click opens the desk
    Button *bar = Bar ();
    if ( bar ) bar->MouseUp ();                                    // the finished tool closes on a click
    ThePlayer ()->GetConnection ()->Disconnect ();
    ThePlayer ()->GetConnection ()->Reset ();
    game->GetInterface ()->GetTaskManager ()->RunSoftware ( (char *) "Ransomware", 3.0f );
    bar = Bar ();
    UplinkTask *task = BarTask ();
    if ( !bar || !task ) { error = "the Ransomware bar did not reopen"; return -1; }
    task->Tick ( 1 );
    if ( !strstr ( bar->caption, "desk" ) ) { error = std::string ( "the bar does not offer the desk: " ) + bar->caption; return -1; }
    bar->MouseUp ();
    if ( DeskBody ().empty () ) { error = "the Ransom Desk did not open"; return -1; }
    if ( DeskBody ().find ( "Leverage" ) == std::string::npos ) { error = "the desk does not show the case: " + DeskBody (); return -1; }
    RiSmokeLog ( "desk: %s | %s", RiExtDeskTitle ( 0 ).c_str (), DeskBody ().c_str () );

    std::vector<RiExtCase> &cases = RiExtGet ().cases;
    if ( RiExtHeld ( cases [0] ) != 2 ) { error = "the stolen files are not held"; return -1; }

    // the Exchange lists the data while the case is closed
    std::vector<RiExchangeHolding> holdings;
    RiExchangeHoldings ( holdings );
    bool listed = false;
    for ( size_t i = 0; i < holdings.size (); ++i ) if ( holdings [i].label.find ( s_company ) != std::string::npos ) listed = true;
    if ( !listed ) { error = "the Exchange does not list the stolen data"; return -1; }

    // an unpaid case can be reopened once with a threat
    if ( cases [0].state != RI_EXT_PAID ) {
        if ( !RiExtDeskCanMove ( 0, RI_MOVE_THREATEN ) ) { error = "cannot threaten after a refusal"; return -1; }
        if ( !DeskClick ( "threat" ) || !RiExtActive ( cases [0] ) ) { error = "the threat did not reopen the case"; return -1; }
        if ( RiExtDeskCanLeak ( 0 ) ) { error = "data can be sold while the talks are on"; return -1; }
        int mails = ThePlayer ()->messages.Size ();
        if ( RiExtDeskCanMove ( 0, RI_MOVE_PROOF ) && !DeskClick ( "proof" ) ) { error = "could not send proof"; return -1; }
        int guard = 0, balance = ThePlayer ()->GetBalance ();
        while ( RiExtCountActive () > 0 && ++guard < 100 ) Tick ( 1 );
        if ( RiExtCountActive () != 0 || cases.empty () ) { error = "the threat round never closed"; return -1; }
        if ( ThePlayer ()->messages.Size () <= mails ) { error = "the threat round sent no mail"; return -1; }
        if ( RiExtDeskCanMove ( 0, RI_MOVE_THREATEN ) ) { error = "a second threat is allowed"; return -1; }
        RiSmokeLog ( "threat round closed after %d hours: state %d, balance %d -> %d", guard, cases [0].state, balance, ThePlayer ()->GetBalance () );
    }

    // sell to the rival (twice clicked), or publish when the company paid
    task->Tick ( 1 );
    bool paid = cases [0].state == RI_EXT_PAID;
    int balance = ThePlayer ()->GetBalance (), cred = RiExtCredibility ();
    int price = RiExtSalePrice ( cases [0], true );
    const char *outlet = paid ? "publish" : "rival";
    if ( !DeskClick ( outlet ) ) { error = "no leak button on the desk"; return -1; }
    if ( cases [0].leaked || cases [0].sold ) { error = "the leak did not ask for confirmation"; return -1; }
    DeskClick ( outlet );
    if ( paid ) {
        if ( !cases [0].leaked ) { error = "publishing did nothing"; return -1; }
        if ( RiExtCredibility () >= cred ) { error = "leaking after being paid cost no credibility"; return -1; }
    }
    else {
        if ( !cases [0].sold || price <= 0 ) { error = "the rival did not buy: " + DeskBody (); return -1; }
        if ( ThePlayer ()->GetBalance () != balance + price ) { error = "the rival's money did not arrive"; return -1; }
        if ( RiExtCredibility () != cred ) { error = "selling unpaid data cost credibility"; return -1; }
    }
    if ( RiExtHeld ( cases [0] ) != 0 ) { error = "the files stayed in memory after the leak"; return -1; }
    if ( RiExtDeskCanLeak ( 0 ) ) { error = "the same data can be leaked twice"; return -1; }
    RiSmokeLog ( "data %s: balance %d -> %d, credibility %d -> %d", paid ? "published" : "sold to a rival", balance, ThePlayer ()->GetBalance (), cred, RiExtCredibility () );
    task->Tick ( 1 );

    s_known = RiExtKnown ( s_company.c_str () );
    s_credibility = RiExtCredibility ();
    s_cases = RiExtGet ().cases.size ();
    shot = "ransom-desk.bmp";
    return 500;
}

// Responses: a second company with the feds, a response team and a marked payment, forced so the
// test does not depend on the dice.
int Responses ( std::string &shot, std::string &error )
{
    DArray <Computer *> *all = game->GetWorld ()->computers.ConvertToDArray ();
    Computer *other = NULL;
    for ( int i = 0; i < all->Size () && !other; ++i ) {
        Computer *c = all->ValidIndex ( i ) ? all->GetData ( i ) : NULL;
        if ( !c || c->TYPE != COMPUTER_TYPE_INTERNALSERVICESMACHINE || !c->isrunning || s_company == c->companyname ) continue;
        if ( RiC7ProtectedCompany ( c->companyname ) ) continue;
        ConnectAdmin ( c );
        if ( RiExtCheckTarget ( 3.0f, NULL ) == RI_C7_OK ) other = c;
    }
    delete all;
    if ( !other ) { error = "no second system to lock"; return -1; }
    int fedsBefore = RiHeatGet ( "feds" );

    // the trading watchdog: a put bought before the lock is marked by the market shock the lock causes
    int cost = 0;
    int traded = RiTradeBuyOption ( other->companyname, RI_TRADE_PUT, 2, 0, 1, &cost );
    RiTrading &trading = RiTradingGet ();
    if ( traded != RI_TRADE_OK ) RiSmokeLog ( "responses: no put bought on %s (%s), skipping the watchdog check", other->companyname, RiTradeResultText ( traded ) );
    if ( RiExtLock ( other->ip, 3.0f, false ) != RI_C7_OK ) { error = "the second lock failed"; return -1; }
    if ( traded == RI_TRADE_OK ) {
        double taint = 0;
        for ( int i = 0; i < trading.NumOptions (); ++i )
            if ( trading.GetOption ( i )->company == other->companyname ) taint += trading.GetOption ( i )->taint;
        if ( taint <= 0.0 ) { error = "a put bought before the lock was not marked for the regulator"; return -1; }
        RiSmokeLog ( "responses: the put on %s is marked (taint %.2f)", other->companyname, taint );
    }
    RiExtCase &c = RiExtGet ().cases.back ();
    c.feds = true; c.marked = true; c.refuseAtOpen = false; c.irHour = c.hours + 1; c.payMod = 100;
    if ( c.demand < 5000 ) c.demand = 5000;
    c.offer = c.demand - 500;                                      // an offer to take at once
    int mails = ThePlayer ()->messages.Size (), missions = ThePlayer ()->missions.Size ();
    Tick ( 2 );                                                    // the response team arrives, finds the log
    if ( !RiExtGet ().cases.back ().irArrived ) { error = "the response team never arrived"; return -1; }
    if ( ThePlayer ()->missions.Size () <= missions ) { error = "the response team did not trace the log to the player"; return -1; }
    if ( ThePlayer ()->messages.Size () <= mails ) { error = "the sweep sent no mail"; return -1; }
    RiExtCase &cc = RiExtGet ().cases.back ();
    if ( RiExtMove ( cc, RI_MOVE_ACCEPT ) != RI_MOVE_OK || cc.state != RI_EXT_PAID ) { error = "could not take the offer"; return -1; }
    cc.marked = true;                                              // the deal rolls this; force it
    int guard = 0;
    while ( RiExtCountActive () > 0 && ++guard < 40 ) Tick ( 1 );
    if ( RiExtMarkedCredits () <= 0 ) { error = "a marked payment left no mark on the money"; return -1; }
    int heat = RiHeatGet ( "feds" );
    RiSmokeLog ( "responses: feds heat %d -> %d, marked %d", fedsBefore, heat, RiExtMarkedCredits () );
    int beforeDaily = RiHeatGet ( "feds" );
    Tick ( 24 );                                                   // a day passes with the money unwashed
    if ( RiHeatGet ( "feds" ) <= beforeDaily ) { error = "marked money added no daily heat"; return -1; }
    s_credibility = RiExtCredibility ();
    s_known = RiExtKnown ( s_company.c_str () );
    s_cases = RiExtGet ().cases.size ();
    s_marked = RiExtMarkedCredits ();
    shot = "ransom-responses.bmp";
    return 500;
}

Computer *IsmOf ( const std::string &company )
{
    DArray <Computer *> *all = game->GetWorld ()->computers.ConvertToDArray ();
    Computer *found = NULL;
    for ( int i = 0; i < all->Size () && !found; ++i ) {
        Computer *c = all->ValidIndex ( i ) ? all->GetData ( i ) : NULL;
        if ( c && c->TYPE == COMPUTER_TYPE_INTERNALSERVICESMACHINE && company == c->companyname ) found = c;
    }
    delete all;
    return found;
}

Mission *IrOnBoard ( const std::string &company, int *index )
{
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
    for ( int i = 0; cu && i < cu->missions.Size (); ++i ) {
        Mission *m = cu->missions.ValidIndex ( i ) ? cu->missions.GetData ( i ) : NULL;
        if ( m && m->TYPE == MISSION_RI_C7_IR && company == m->employer ) { if ( index ) *index = i; return m; }
    }
    return NULL;
}

// NPC gangs and the incident-response contract.
int Npc ( std::string &shot, std::string &error )
{
    int before = RiExtNpcActive ();
    std::string company = RiExtNpcStart ( s_company.c_str () );
    if ( company.empty () ) { error = "no company for an NPC attack"; return -1; }
    Computer *comp = IsmOf ( company );
    if ( !comp || comp->isrunning || RiExtNpcActive () != before + 1 || !RiExtNpcAttacked ( company.c_str () ) ) { error = "the NPC attack did not lock the system"; return -1; }
    int index = -1;
    Mission *m = IrOnBoard ( company, &index );
    if ( !m ) { error = "the victim posted no incident-response contract"; return -1; }
    RiSmokeLog ( "npc attack on %s, contract pays %d", company.c_str (), m->payment );

    // taking the job: out of the BBS list and into the player's missions
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
    cu->missions.RemoveData ( index );
    ThePlayer ()->missions.PutData ( m );
    if ( !RiExtIrHeld ( company.c_str () ) ) { error = "the taken contract is not recognised"; return -1; }
    Message *msg = new Message ();
    msg->SetFrom ( m->contact );
    if ( MissionGenerator::IsMissionComplete ( m, ThePlayer (), msg ) ) { error = "the contract paid while the system was still locked"; return -1; }

    int guard = 0;
    while ( RiExtNpcActive () > 0 && ++guard < 100 ) Tick ( 1 );
    if ( RiExtNpcActive () != 0 || !comp->isrunning ) { error = "the NPC attack never ended"; return -1; }
    if ( guard > 40 ) { error = "the response team did not speed the restore up"; return -1; }
    int balance = ThePlayer ()->GetBalance ();
    if ( !MissionGenerator::IsMissionComplete ( m, ThePlayer (), msg ) ) { error = "the contract did not complete once the system was back"; return -1; }
    if ( ThePlayer ()->GetBalance () <= balance ) { error = "the incident-response fee did not arrive"; return -1; }
    RiSmokeLog ( "npc attack ended after %d hours, fee paid: balance %d -> %d", guard, balance, ThePlayer ()->GetBalance () );

    // one more attack, left running for the save
    s_npcCompany = RiExtNpcStart ( s_company.c_str () );
    if ( s_npcCompany.empty () ) { error = "no company for the second NPC attack"; return -1; }
    s_npcActive = RiExtNpcActive ();
    shot = "ransom-npc.bmp";
    return 0;
}

int Stage ( int stage, std::string &shot, std::string &error )
{
    // the days that pass in these stages must not start NPC attacks by chance; the NPC stage starts its own
    RiExtTune ().npcDailyChance = 0;
    return stage == 0 ? ReconAndLock ( shot, error ) : stage == 1 ? Negotiate ( shot, error ) : stage == 2 ? Desk ( shot, error ) : stage == 3 ? Responses ( shot, error ) : Npc ( shot, error );
}

bool AfterLoad ( std::string &error )
{
    if ( !RiExtEnabled () ) { error = "the extortion switch did not survive the save"; return false; }
    if ( RiExtKnown ( s_company.c_str () ) != s_known ) { error = "recon knowledge did not survive the save"; return false; }
    if ( RiExtCredibility () != s_credibility ) { error = "credibility did not survive the save"; return false; }
    if ( RiExtGet ().cases.size () != s_cases ) { error = "closed cases with data did not survive the save"; return false; }
    if ( RiExtMarkedCredits () != s_marked ) { error = "marked money did not survive the save"; return false; }
    if ( RiExtNpcActive () != s_npcActive || !RiExtNpcAttacked ( s_npcCompany.c_str () ) ) { error = "the NPC attack did not survive the save"; return false; }
    if ( Computer *c = IsmOf ( s_npcCompany ) ) if ( c->isrunning ) { error = "the NPC victim's system came back up by itself"; return false; }
    RiSmokeLog ( "ransom after load: known %d, credibility %d, %d case(s) kept", s_known, s_credibility, (int) s_cases );
    return true;
}

const RiSmokeMode kMode = { "ransom", Stage, AfterLoad, NULL };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
