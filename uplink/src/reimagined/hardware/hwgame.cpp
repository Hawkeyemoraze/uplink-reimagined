// ReImagined (HW): modern hardware, game side. See hwgame.h and hwmodel.h.

#include <stdio.h>
#include <string.h>
#include <math.h>

#include <algorithm>
#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"
#include "vanbakel.h"
#include "taskwrapper.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"

#include "game/game.h"
#include "game/data/data.h"

#include "world/world.h"
#include "world/player.h"
#include "world/message.h"
#include "world/company/companyuplink.h"
#include "world/company/sale.h"
#include "world/computer/gateway.h"
#include "world/computer/databank.h"
#include "world/computer/gatewaydef.h"
#include "world/computer/bankaccount.h"

#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/localinterface/memory_interface.h"

#include "reimagined/core/saveext.h"
#include "reimagined/core/hooks.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/hardware/hwgame.h"
#include "reimagined/bounce/bounce_game.h"
#include "reimagined/hardware/hwmodel.h"
#include "reimagined/localization/localization.h"
#include "reimagined/economy/econ_game.h"      // ReImagined (Batch 4): line plans

namespace {

RiHwModel g_model;
bool      g_loaded = false;
double    g_carry = 0.0;             // fractional CPU ticks carried to the next cycle
bool      g_arrange = false;         // auto-arrange files; saved in "HW.state" (on for new agents)

// Power and heat. Saved ("HW.state" v2):
bool      g_powerfitted = false;     // false in saves from before power mattered: they get a supply and cooler once, free
int       g_debt = 0;                // unpaid power bills
int       g_lastbill = 0;            // the last weekly bill
double    g_billsecs = 0.0;          // game seconds into the current billing week
double    g_wh = 0.0;                // watt-hours used in it
// Not saved:
double    g_lastt = -1.0;            // game clock at the last tick
double    g_hot = 0.0;               // game seconds spent over the cooler's capacity (capped)
double    g_throttle = 1.0;          // speed factor: 1.0, or less while overheating
double    g_draw = 0.0;              // watts now
double    g_warnwait = 0.0;          // game seconds until the next overheating mail may be sent
double    g_collectwait = 0.0;       // game seconds until the next try at collecting a debt

const double BILL_PERIOD = 7 * 86400.0;

void Power_ResetTransient ()
{
    g_lastt = -1.0; g_hot = 0.0; g_throttle = 1.0; g_draw = 0.0; g_warnwait = 0.0; g_collectwait = 0.0;
}

void State_Reset ()
{
    g_arrange = false;
    g_powerfitted = false; g_debt = 0; g_lastbill = 0; g_billsecs = 0.0; g_wh = 0.0;
    Power_ResetTransient ();
}

void State_Save ( FILE *file )
{
    int v[4] = { g_arrange ? 1 : 0, g_powerfitted ? 1 : 0, g_debt, g_lastbill };
    double d[2] = { g_billsecs, g_wh };
    fwrite ( v, sizeof ( int ), 4, file );
    fwrite ( d, sizeof ( double ), 2, file );
}

bool State_Load ( FILE *file, int version )
{
    int v[4] = { 0, 0, 0, 0 };
    double d[2] = { 0.0, 0.0 };
    if ( fread ( v, sizeof ( int ), 1, file ) != 1 ) return false;
    if ( version >= 2 ) {
        if ( fread ( v + 1, sizeof ( int ), 3, file ) != 3 ) return false;
        if ( fread ( d, sizeof ( double ), 2, file ) != 2 ) return false;
    }
    g_arrange = ( v[0] != 0 );
    g_powerfitted = ( v[1] != 0 );
    g_debt = v[2] > 0 ? v[2] : 0;
    g_lastbill = v[3] > 0 ? v[3] : 0;
    g_billsecs = ( d[0] >= 0 && d[0] < BILL_PERIOD * 2 ) ? d[0] : 0.0;
    g_wh = d[1] >= 0 ? d[1] : 0.0;
    Power_ResetTransient ();
    return true;
}

RI_REGISTER_SAVE_EXTENSION ( "HW.state", 2, State_Save, State_Load, State_Reset );

void HardwareFileFn ( const RiJson &root, const std::string &source, int /*layer*/, void *context )
{
    std::vector<std::string> &w = *(std::vector<std::string> *) context;
    g_model.AddHardwareFile ( root, source, w );
}

void ModelFileFn ( const RiJson &root, const std::string &source, int /*layer*/, void *context )
{
    std::vector<std::string> &w = *(std::vector<std::string> *) context;
    g_model.AddModelFile ( root, source, w );
}

bool GameReady ()
{
    return game && game->GetWorld () && game->GetWorld ()->GetPlayer ();
}

Gateway &TheGateway () { return game->GetWorld ()->GetPlayer ()->gateway; }

std::vector<std::string> Installed ( Gateway &g )
{
    std::vector<std::string> v;
    for ( int i = 0; i < g.hardware.Size (); ++i )
        if ( g.hardware.ValidIndex ( i ) && g.hardware.GetData ( i ) ) v.push_back ( g.hardware.GetData ( i ) );
    return v;
}

void SetInstalled ( Gateway &g, const std::vector<std::string> &names )
{
    for ( int i = 0; i < g.hardware.Size (); ++i )
        if ( g.hardware.ValidIndex ( i ) ) delete [] g.hardware.GetData ( i );
    g.hardware.Empty ();
    for ( size_t i = 0; i < names.size (); ++i ) {
        char *copy = new char [names[i].size () + 1];
        memcpy ( copy, names[i].c_str (), names[i].size () + 1 );
        g.hardware.PutData ( copy );
    }
}

std::string GatewayName ( Gateway &g ) { return g.curgatewaydef ? g.curgatewaydef->name : ""; }

const RiHwPlatform &PlayerPlatform ()
{
    return RiHw ().PlatformFor ( GatewayName ( TheGateway () ) );
}

void SendMail ( const char *subject, const std::string &body )
{
    Message *msg = new Message ();
    msg->SetTo ( "PLAYER" );
    msg->SetFrom ( "Uplink Corporation" );
    msg->SetSubject ( (char *) subject );
    msg->SetBody ( (char *) body.c_str () );
    msg->Send ();
}

std::string List ( const std::vector<std::string> &v )
{
    std::string s;
    for ( size_t i = 0; i < v.size (); ++i ) s += "    " + v[i] + "\n";
    return s;
}

// Applies RiHwFixGateway to the player's gateway. 'why' picks the mail.
enum FixWhy { FIX_SILENT, FIX_MIGRATION, FIX_EXCHANGE };

void FixPlayerGateway ( FixWhy why )
{
    if ( !GameReady () ) return;
    Gateway &g = TheGateway ();
    if ( !g.curgatewaydef ) return;
    RiHwFixResult r = RiHwFixGateway ( RiHw (), Installed ( g ), GatewayName ( g ), g.curgatewaydef->maxcpus, g.curgatewaydef->cost );

    bool legacy = false;
    for ( size_t i = 0; i < r.removed.size (); ++i ) {
        const RiHwPart *p = RiHw ().FindPart ( r.removed[i] );
        if ( p && p->legacy ) legacy = true;
    }

    // A gateway from before power mattered (or one whose old processors were just replaced)
    // gets the power supply and cooler its parts need, once, free.
    bool powered = false;
    if ( why != FIX_EXCHANGE && ( !g_powerfitted || legacy ) )
        powered = RiHw ().PowerFit ( r.installed, true, &r.added, &r.removed );

    if ( !r.changed && !powered ) return;
    SetInstalled ( g, r.installed );

    if ( why == FIX_SILENT && !legacy && !powered ) return;
    if ( !r.changed ) {         // only the power fit
        std::string body = UT ( "reimagined.hw.mail_power_body",
            "Gateways are now billed for the power they use, and hardware that draws more than its cooler can handle "
            "overheats and slows down. So that your gateway carries on as before, Uplink Corporation has fitted it, free of charge, with "
            "a power supply and cooling that suit its hardware.\n\n" );
        body += std::string ( UT ( "reimagined.hw.mail_fitted", "Fitted:\n" ) ) + List ( r.added ) + "\n";
        body += UT ( "reimagined.hw.mail_power_tail",
            "Power is billed weekly; a starter gateway uses less than the allowance in your rental and pays nothing. "
            "Bigger power supplies and coolers are on sale at the Uplink hardware market." );
        SendMail ( UT ( "reimagined.hw.mail_power_subject", "Gateway power and cooling" ), body );
    }
    else if ( why == FIX_SILENT || why == FIX_MIGRATION ) {
        std::string body = UT ( "reimagined.hw.mail_migrated_body",
            "Uplink Corporation has refitted your gateway with current hardware. "
            "Your old processors have been replaced with modern equivalents of similar total power, "
            "and the gateway has been fitted with RAM.\n\n" );
        if ( !r.removed.empty () ) body += std::string ( UT ( "reimagined.hw.mail_removed", "Removed:\n" ) ) + List ( r.removed ) + "\n";
        if ( !r.added.empty () )   body += std::string ( UT ( "reimagined.hw.mail_fitted", "Fitted:\n" ) ) + List ( r.added ) + "\n";
        body += UT ( "reimagined.hw.mail_migrated_tail",
            "Processors now have cores: each program can only use so many of them, so a chip with many cores "
            "runs more programs at full speed at once. Graphics cards speed up password and encryption cracking. "
            "RAM decides how many programs you can run. All three are on sale at the Uplink hardware market." );
        SendMail ( UT ( "reimagined.hw.mail_migrated_subject", "Gateway hardware refit" ), body );
    }
    else {
        std::string body = UT ( "reimagined.hw.mail_exchange_body",
            "Some of your hardware does not fit your new gateway's platform (processor socket, RAM type or "
            "graphics slots).\n\n" );
        if ( !r.removed.empty () ) body += std::string ( UT ( "reimagined.hw.mail_removed", "Removed:\n" ) ) + List ( r.removed ) + "\n";
        if ( !r.added.empty () )   body += std::string ( UT ( "reimagined.hw.mail_fitted_free", "Fitted free of charge so that your gateway runs:\n" ) ) + List ( r.added );
        SendMail ( UT ( "reimagined.hw.mail_exchange_subject", "Hardware and your new gateway" ), body );
    }
}

// Rebuilds Uplink's hardware market from the data when it differs (legacy rows dropped,
// new parts added, prices changed). Pending install events own copies of their sale.
void ResyncShop ()
{
    if ( !GameReady () ) return;
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( "Uplink" );
    if ( !cu ) return;

    struct Want { std::string title; int type; std::vector<int> idx; };
    std::vector<Want> want;
    for ( int ih = 0; ih < NUM_STARTINGHARDWAREUPGRADES; ++ih ) {
        const ComputerUpgrade &u = HARDWARE_UPGRADES [ih];
        const RiHwPart *p = RiHw ().FindPart ( u.name );
        if ( p && p->legacy ) continue;
        if ( !want.empty () && want.back ().title == u.name ) { want.back ().idx.push_back ( ih ); continue; }
        Want w; w.title = u.name; w.type = u.TYPE; w.idx.push_back ( ih );
        want.push_back ( w );
    }

    bool same = cu->hw_sales.Size () == (int) want.size ();
    for ( int i = 0; same && i < cu->hw_sales.Size (); ++i ) {
        Sale *s = cu->hw_sales.GetData ( i );
        if ( !s || want[i].title != s->title || s->swhwTYPE != want[i].type ) { same = false; break; }
        for ( size_t k = 0; k < want[i].idx.size (); ++k ) {
            SaleVersion *sv = s->GetVersion ( (int) k + 1 );
            const ComputerUpgrade &u = HARDWARE_UPGRADES [want[i].idx[k]];
            if ( !sv || sv->cost != u.cost || sv->data != u.data ) { same = false; break; }
        }
    }
    if ( same ) return;

    for ( int i = 0; i < cu->hw_sales.Size (); ++i ) if ( cu->hw_sales.ValidIndex ( i ) ) delete cu->hw_sales.GetData ( i );
    cu->hw_sales.Empty ();

    // Same construction as WorldGenerator::GenerateCompanyUplink
    for ( size_t i = 0; i < want.size (); ++i ) {
        Sale *sale = new Sale ();
        sale->SetTitle   ( (char *) want[i].title.c_str () );
        sale->SetSaleTYPE ( SALETYPE_HARDWARE );
        sale->SetSwhwTYPE ( want[i].type );
        sale->AddVersion ( (char *) " ", -1, -1, -1 );
        for ( size_t k = 0; k < want[i].idx.size (); ++k ) {
            const ComputerUpgrade &u = HARDWARE_UPGRADES [want[i].idx[k]];
            sale->AddVersion ( u.description, u.cost, u.size, u.data );
        }
        cu->CreateHWSale ( sale );
    }
}

void Refund ( int cost )
{
    if ( cost > 0 ) game->GetWorld ()->GetPlayer ()->ChangeBalance ( cost, (char *) "Refund from Uplink Corporation" );
}

// ---- power and heat ------------------------------------------------------------

// The share of the processors in use and whether the graphics cards are working.
void CurrentLoad ( const RiHwModel &m, const RiHwRig &rig, double *cpuload, double *gpuload )
{
    double cpu = 0.0, gpu = 0.0;
    int n = SvbNumTasks ();
    for ( int i = 0; i < n; ++i ) {
        TaskWrapper *tw = SvbGetTaskWrapperAtIndex ( i );
        if ( !tw || !tw->name ) continue;
        if ( rig.cputotal > 0 ) cpu += m.ToolCap ( rig, tw->name ) / rig.cputotal;
        if ( rig.gputotal > 0 && m.ToolUsesGpu ( tw->name ) ) gpu = 1.0;
    }
    *cpuload = cpu > 1.0 ? 1.0 : cpu;
    *gpuload = gpu;
}

// Money in the account bills are paid from (Person::ChangeBalance uses the current account;
// taking more than it holds would be an unauthorised overdraft).
int CurrentAccountBalance ()
{
    Player *player = game->GetWorld ()->GetPlayer ();
    if ( player->accounts.Size () <= 0 || !player->accounts.ValidIndex ( player->currentaccount ) ) return 0;
    char ip [SIZE_VLOCATION_IP];
    char accno [16];
    if ( sscanf ( player->accounts.GetData ( player->currentaccount ), "%s %s", ip, accno ) != 2 ) return 0;
    BankAccount *ba = BankAccount::GetAccount ( ip, accno );
    return ba ? ba->balance : 0;
}

void CollectDebt ()
{
    if ( g_debt <= 0 ) return;
    int have = CurrentAccountBalance ();
    int pay = have < g_debt ? have : g_debt;
    if ( pay <= 0 ) return;
    game->GetWorld ()->GetPlayer ()->ChangeBalance ( -pay, UT ( "reimagined.hw.bill_statement", "Gateway power and cooling" ) );
    g_debt -= pay;
}

void ChargeBill ( const RiHwRig &rig )
{
    double days = g_billsecs / 86400.0;
    int cost = (int) ( RiHw ().Bill ( rig, g_wh, days ) * RiDiff ( "hw_power_cost" ) + 0.5 );
    g_billsecs = 0.0;
    g_wh = 0.0;
    g_lastbill = cost;
    if ( cost <= 0 ) return;
    bool owed = g_debt > 0;
    g_debt += cost;
    CollectDebt ();
    if ( g_debt > 0 && !owed ) {
        char buf[512];
        UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.hw.mail_debt_body",
            "Your gateway's power and cooling bill for the week was {1}c and your account could not cover it. "
            "You owe {2}c.\n\nThe balance will be taken as soon as your account can pay. Until then Uplink Corporation "
            "will not fit new hardware to your gateway." ), UtArg ( cost ), UtArg ( g_debt ) );
        SendMail ( UT ( "reimagined.hw.mail_debt_subject", "Power bill unpaid" ), buf );
    }
}

// Advances power use, heat and billing by 'dt' game seconds.
void PowerStep ( double dt )
{
    if ( dt <= 0 || !GameReady () ) return;
    const RiHwModel &m = RiHw ();
    RiHwRig rig = m.Rig ( Installed ( TheGateway () ) );
    double cpuload, gpuload;
    CurrentLoad ( m, rig, &cpuload, &gpuload );
    g_draw = m.Draw ( rig, cpuload, gpuload );

    // Heat: the gateway slows down once it has been over the cooler's capacity for the
    // delay, and recovers after as long under it.
    double delay = m.rules.throttledelay > 0 ? m.rules.throttledelay : 0;
    if ( g_draw > rig.cooling ) g_hot += dt; else g_hot -= dt;
    if ( g_hot > delay * 2 ) g_hot = delay * 2;
    if ( g_hot < 0 ) g_hot = 0;
    bool was = g_throttle < 1.0;
    g_throttle = ( g_draw > rig.cooling && g_hot >= delay ) ? m.Throttle ( rig, g_draw )
               : ( was && g_hot >= delay ) ? g_throttle : 1.0;
    if ( g_warnwait > 0 ) g_warnwait -= dt;
    if ( g_throttle < 1.0 && !was && g_warnwait <= 0 ) {
        g_warnwait = 86400.0;
        char buf[512];
        UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.hw.mail_hot_body",
            "Your gateway is overheating. Under load it draws {1} W and its cooling handles {2} W, so it has slowed "
            "itself down to {3}% of its speed.\n\nRun fewer programs at once, or fit better cooling from the Uplink hardware market." ),
            UtArg ( (int) ( g_draw + 0.5 ) ), UtArg ( (int) rig.cooling ), UtArg ( (int) ( g_throttle * 100 + 0.5 ) ) );
        SendMail ( UT ( "reimagined.hw.mail_hot_subject", "Gateway overheating" ), buf );
    }

    // Energy and the weekly bill
    g_wh += g_draw * dt / 3600.0;
    g_billsecs += dt;
    if ( g_billsecs >= BILL_PERIOD ) ChargeBill ( rig );

    if ( g_debt > 0 ) {
        g_collectwait -= dt;
        if ( g_collectwait <= 0 ) { g_collectwait = 3600.0; CollectDebt (); }
    }
}

double GameClock ()
{
    Date &d = game->GetWorld ()->date;      // 12 months of 30 days (Date::AdvanceDay)
    return ( ( ( d.GetYear () * 12.0 + ( d.GetMonth () - 1 ) ) * 30.0 + ( d.GetDay () - 1 ) ) * 24.0 + d.GetHour () ) * 3600.0
           + d.GetMinute () * 60.0 + d.GetSecond ();
}

void Hw_Tick ()
{
    if ( !GameReady () ) return;
    double t = GameClock ();
    if ( g_lastt < 0 || t < g_lastt ) g_lastt = t;
    double dt = t - g_lastt;
    g_lastt = t;
    if ( dt > BILL_PERIOD ) dt = BILL_PERIOD;
    PowerStep ( dt );
}

RI_REGISTER_TICK ( Hw_Tick );

}   // namespace

// ---- public ---------------------------------------------------------------------

const RiHwModel &RiHw ()
{
    if ( !g_loaded ) {
        g_loaded = true;
        g_model.Clear ();
        std::vector<std::string> warnings;
        RiForEachDataFile ( "data/hardware/", HardwareFileFn, &warnings );
        RiForEachDataFile ( "data/hwmodel/", ModelFileFn, &warnings );
        for ( size_t i = 0; i < warnings.size (); ++i ) printf ( "DATA : %s\n", warnings[i].c_str () );
    }
    return g_model;
}

RiHwRig RiHwPlayerRig ()
{
    if ( !GameReady () ) return RiHwRig ();
    return RiHw ().Rig ( Installed ( TheGateway () ) );
}

int RiHwTaskCycle ( int cyclespersecond )
{
    if ( cyclespersecond < 1 ) cyclespersecond = 1;
    if ( !GameReady () ) return 0;

    const RiHwModel &m = RiHw ();
    RiHwRig rig = m.Rig ( Installed ( TheGateway () ) );

    int n = SvbNumTasks ();
    std::vector<std::string> names;
    std::vector<int> pids;
    for ( int i = 0; i < n; ++i ) {
        TaskWrapper *tw = SvbGetTaskWrapperAtIndex ( i );
        if ( !tw ) continue;
        names.push_back ( tw->name ? tw->name : "" );
        pids.push_back ( tw->pid );
    }

    std::vector<double> gpu = RiHwGpuSplit ( m, rig, names );
    bool changed = false;
    for ( size_t i = 0; i < pids.size (); ++i ) {
        double ceiling = rig.cputotal > 0 ? m.ToolCap ( rig, names[i] ) / rig.cputotal : 1.0;
        if ( SvbSetHardwareLimits ( pids[i], ceiling, gpu[i] * g_throttle / cyclespersecond ) ) changed = true;
    }
    if ( changed ) SvbApplyLimits ();

    double ticks = rig.cputotal * g_throttle / cyclespersecond + g_carry;       // g_throttle: 1.0 unless overheating
    int whole = (int) floor ( ticks );
    g_carry = ticks - whole;
    return whole;
}

int RiHwProgramBonus ()
{
    return RiHwPlayerRig ().rambonus;
}

bool RiHwCanBuy ( const Sale *sale, std::string *reason )
{
    if ( !sale || !GameReady () ) return true;
    if ( g_debt > 0 ) {
        if ( reason ) {
            char buf[256];
            UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.hw.buy_debt", "You owe {1}c for gateway power. No hardware will be fitted until the bill is paid." ), UtArg ( g_debt ) );
            *reason = buf;
        }
        return false;
    }
    const RiHwPart *p = RiHw ().FindPart ( sale->title );
    if ( !p || p->kind == RI_HW_OTHER ) return true;

    std::string why;
    if ( p->legacy ) {
        if ( reason ) *reason = UT ( "reimagined.hw.buy_discontinued", "This item has been discontinued." );
        return false;
    }
    if ( !RiHw ().Fits ( *p, PlayerPlatform (), &why ) ) {
        if ( reason ) {
            char buf[256];
            UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.hw.buy_incompatible", "This part does not fit your gateway: {1}." ), why.c_str () );
            *reason = buf;
        }
        return false;
    }
    if ( p->kind == RI_HW_RAM ) {
        std::vector<std::string> inst = Installed ( TheGateway () );
        if ( !RiHw ().AddRam ( inst, *p, PlayerPlatform (), NULL, &why ) ) {
            if ( reason ) {
                char buf[256];
                UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.hw.buy_ram_refused", "This stick cannot be fitted: {1}." ), why.c_str () );
                *reason = buf;
            }
            return false;
        }
    }
    if ( p->kind == RI_HW_STORAGE && p->value / 10.0 <= RiHwStorageFactor () ) {
        if ( reason ) *reason = UT ( "reimagined.hw.buy_drive_slower", "Your gateway already has a drive this fast or faster." );
        return false;
    }
    if ( p->kind == RI_HW_GPU ) {
        Gateway &g = TheGateway ();
        int slots = RiHw ().GpuSlots ( PlayerPlatform (), g.curgatewaydef ? g.curgatewaydef->maxcpus : 1 );
        std::vector<std::string> inst = Installed ( g );
        int used = 0, weakest = -1;
        for ( size_t i = 0; i < inst.size (); ++i ) {
            const RiHwPart *q = RiHw ().FindPart ( inst[i] );
            if ( q && q->kind == RI_HW_GPU ) { ++used; if ( weakest < 0 || q->value < weakest ) weakest = q->value; }
        }
        if ( used >= slots && p->value <= weakest ) {
            if ( reason ) *reason = UT ( "reimagined.hw.buy_gpu_full", "Your graphics slots are full of cards at least this fast." );
            return false;
        }
    }
    if ( p->kind == RI_HW_COOLING || p->kind == RI_HW_PSU ) {
        RiHwRig rig = RiHwPlayerRig ();
        if ( p->value <= ( p->kind == RI_HW_COOLING ? rig.cooling : rig.psu ) ) {
            if ( reason ) *reason = p->kind == RI_HW_COOLING ? UT ( "reimagined.hw.buy_cooling_smaller", "Your gateway's cooling is already this good or better." )
                                                             : UT ( "reimagined.hw.buy_psu_smaller", "Your gateway's power supply is already this big or bigger." );
            return false;
        }
    }
    if ( p->kind == RI_HW_CPU || p->kind == RI_HW_GPU ) {       // the power supply must run the gateway at full load
        Gateway &g = TheGateway ();
        RiHwRig after = RiHw ().Rig ( RiHw ().AfterInstall ( Installed ( g ), *p, PlayerPlatform (), g.curgatewaydef ? g.curgatewaydef->maxcpus : 1 ) );
        double need = RiHw ().FullDraw ( after );
        if ( need > after.psu && need > RiHw ().FullDraw ( RiHwPlayerRig () ) ) {
            if ( reason ) {
                char buf[256];
                UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.hw.buy_psu_short", "Your power supply delivers {1} W. With this part the gateway needs {2} W: fit a bigger power supply first." ),
                           UtArg ( (int) after.psu ), UtArg ( (int) ( need + 0.5 ) ) );
                *reason = buf;
            }
            return false;
        }
    }
    return true;
}

bool RiHwInstall ( const Sale *csale, int cost, bool &success, char *failure, size_t failuresize )
{
    if ( !csale || !GameReady () ) return false;
    const RiHwPart *p = RiHw ().FindPart ( csale->title );
    if ( !p || p->kind == RI_HW_OTHER ) return false;

    std::string why;
    if ( !RiHwCanBuy ( csale, &why ) ) {
        success = false;
        snprintf ( failure, failuresize, "%s", why.c_str () );      // not UplinkStrncpy: that aborts on long text
        Refund ( cost );
        return true;
    }

    if ( p->kind == RI_HW_CPU ) return false;          // the original GiveCPU fits it (replacing the slowest when full)

    Gateway &g = TheGateway ();
    std::vector<std::string> inst = Installed ( g );

    if ( p->kind == RI_HW_RAM ) {
        std::vector<std::string> removed;
        RiHw ().AddRam ( inst, *p, PlayerPlatform (), &removed, NULL );      // checked by RiHwCanBuy above
        SetInstalled ( g, inst );
        if ( !removed.empty () )
            SendMail ( UT ( "reimagined.hw.mail_ram_subject", "RAM sticks removed" ),
                       std::string ( UT ( "reimagined.hw.mail_ram_body", "To fit your new RAM, the engineer removed these sticks from your gateway:\n\n" ) ) + List ( removed ) );
    }
    else {
        // A graphics card takes a free slot or replaces the weakest card; a drive, cooler or
        // power supply replaces the one installed (files are kept).
        SetInstalled ( g, RiHw ().AfterInstall ( inst, *p, PlayerPlatform (), g.curgatewaydef ? g.curgatewaydef->maxcpus : 1 ) );
    }

    success = true;
    return true;
}

// ---- storage and bandwidth ---------------------------------------------------------

double RiHwStorageFactor ()
{
    return RiHwPlayerRig ().storage;
}

int RiHwCopyTicks ( int baseticks, bool remote )
{
    if ( !GameReady () ) return baseticks;
    int ticks = RiHw ().CopyTicks ( baseticks, TheGateway ().GetBandwidth (), RiHwStorageFactor (), remote );
    if ( remote ) {     // bounce routing: a long, slow route keeps less of the modem's bandwidth
        double bw = RiBounceBandwidthNow ();
        if ( bw > 0.0 && bw < 1.0 ) ticks = (int) ( ticks / bw );
        ticks = (int) ( ticks * RiEconCopyFactorNow () + 0.5 );    // ReImagined (Batch 4): a faster line plan
        if ( ticks < 1 ) ticks = 1;
    }
    return ticks;
}

int RiHwLocalTicks ( int baseticks, DataBank *bank )
{
    if ( !GameReady () || bank != &TheGateway ().databank ) return baseticks;
    return RiHw ().LocalTicks ( baseticks, RiHwStorageFactor () );
}

double RiHwFloodFactor ()
{
    if ( !GameReady () ) return 1.0;
    double f = 0.75 + 0.05 * TheGateway ().GetBandwidth ();
    return f < 0.8 ? 0.8 : f > 1.25 ? 1.25 : f;
}

bool RiHwAutoArrange () { return g_arrange; }
void RiHwSetAutoArrange ( bool on ) { g_arrange = on; }

// Memory indexes held by running file tools would go stale if the banks moved under them.
static int FileToolsRunning ()
{
    return SvbCountTasks ( "File_Copier" ) + SvbCountTasks ( "File_Deleter" ) + SvbCountTasks ( "Decrypter" ) + SvbCountTasks ( "Defrag" );
}

static void RefreshMemoryScreen ()
{
    if ( game->GetInterface ()->GetLocalInterface ()->InScreen () != SCREEN_MEMORY ) return;
    MemoryInterface *mi = (MemoryInterface *) game->GetInterface ()->GetLocalInterface ()->GetInterfaceScreen ();
    if ( mi ) { mi->SpecialHighlight ( -1 ); mi->ForceUpdateAll (); }
}

int RiHwFindPlacement ( DataBank *bank, Data *file )
{
    if ( !bank || !file ) return -1;
    int index = bank->FindValidPlacement ( file );
    if ( index != -1 || !g_arrange || !GameReady () || bank != &TheGateway ().databank ) return index;
    if ( FileToolsRunning () > 1 ) return -1;              // the caller is one of them
    if ( bank->Compact () < file->size ) return -1;        // closed up, still no room
    RefreshMemoryScreen ();
    return bank->FindValidPlacement ( file );
}

void RiHwAfterLocalDelete ( DataBank *bank )
{
    if ( !g_arrange || !GameReady () || bank != &TheGateway ().databank ) return;
    if ( FileToolsRunning () > 1 ) return;
    bank->Compact ();
    RefreshMemoryScreen ();
}

static const char *ARRANGE_BUTTON = "ri_hw_arrange";

static char *ArrangeCaption ()
{
    return g_arrange ? UT ( "reimagined.hw.arrange_on", "Auto-arrange: ON" ) : UT ( "reimagined.hw.arrange_off", "Auto-arrange: OFF" );
}

static void ArrangeClick ( Button *button )
{
    g_arrange = !g_arrange;
    if ( button ) button->SetCaption ( ArrangeCaption () );
    if ( g_arrange && GameReady () && FileToolsRunning () == 0 ) {      // switching it on tidies up straight away
        TheGateway ().databank.Compact ();
        RefreshMemoryScreen ();
    }
}

void RiHwCreateArrangeButton ( int x, int y, int w, int h )
{
    EclRegisterButton ( x, y, w, h, ArrangeCaption (),
                        UT ( "reimagined.hw.arrange_tip", "When on, files close up gaps by themselves: no need to defrag" ), (char *) ARRANGE_BUTTON );
    EclRegisterButtonCallback ( (char *) ARRANGE_BUTTON, ArrangeClick );
}

void RiHwRemoveArrangeButton ()
{
    EclRemoveButton ( (char *) ARRANGE_BUTTON );
}

void RiHwOnGatewayChanged ( Gateway *gateway )
{
    if ( !GameReady () || gateway != &TheGateway () ) return;
    FixPlayerGateway ( FIX_EXCHANGE );
}

void RiHwOnGameLoaded ()
{
    g_carry = 0.0;
    FixPlayerGateway ( FIX_MIGRATION );
    g_powerfitted = true;
    ResyncShop ();
}

double RiHwThrottle ()   { return g_throttle; }
int    RiHwPowerDebt ()  { return g_debt; }
int    RiHwLastBill ()   { return g_lastbill; }
double RiHwPowerDraw ()  { return g_draw; }
void   RiHwPowerAdvance ( double gameseconds ) { PowerStep ( gameseconds ); }

void RiHwOnNewGame ()
{
    g_carry = 0.0;
    g_arrange = true;                      // new agents arrange files automatically (old saves keep it off)
    g_powerfitted = true;                  // the starter gateway runs on the stock supply and cooler
    FixPlayerGateway ( FIX_SILENT );       // the starting CPU is modern: this only fits the starter RAM
    ResyncShop ();
}

std::string RiHwCpuLine ( int maxWidth )
{
    RiHwRig rig = RiHwPlayerRig ();
    int rating = (int) ( rig.cputotal + 0.5 );
    std::string line;
    // Longest form first; fall back to shorter ones so the label is never clipped by its button.
    for ( int form = 0; form < 3; ++form ) {
        if ( form == 0 )
            line = UtFormatStr ( UT ( "reimagined.hw.cpu_line", "CPU rating: {1} ({2}C / {3}T)" ),
                                 UtArg ( rating ), UtArg ( rig.cores ), UtArg ( rig.threads ) );
        else if ( form == 1 )
            line = UtFormatStr ( UT ( "reimagined.hw.cpu_line_short", "CPU: {1} ({2}C/{3}T)" ),
                                 UtArg ( rating ), UtArg ( rig.cores ), UtArg ( rig.threads ) );
        else
            line = UtFormatStr ( UT ( "reimagined.hw.cpu_line_min", "CPU: {1}" ), UtArg ( rating ) );
        if ( maxWidth <= 0 || GciTextWidth ( (char *) line.c_str () ) <= maxWidth ) break;
    }
    return line;
}

// "2 x Name" lines for a sorted-and-counted list of part names
static std::string Grouped ( std::vector<std::string> names )
{
    std::string out;
    std::sort ( names.begin (), names.end () );
    for ( size_t i = 0; i < names.size (); ) {
        size_t j = i;
        while ( j < names.size () && names[j] == names[i] ) ++j;
        if ( j - i > 1 ) { char n[16]; snprintf ( n, sizeof ( n ), "%d x ", (int) ( j - i ) ); out += n; }
        out += names[i] + "\n";
        i = j;
    }
    return out;
}

std::string RiHwPartsText ()
{
    if ( !GameReady () ) return "";
    std::vector<std::string> inst = Installed ( TheGateway () );
    std::vector<std::string> cpus, gpus, sticks;
    for ( size_t i = 0; i < inst.size (); ++i ) {
        const RiHwPart *p = RiHw ().FindPart ( inst[i] );
        if ( !p ) continue;
        if ( p->kind == RI_HW_CPU ) cpus.push_back ( inst[i] );
        else if ( p->kind == RI_HW_GPU ) gpus.push_back ( inst[i] );
        else if ( p->kind == RI_HW_RAM ) sticks.push_back ( inst[i] );
    }
    RiHwRig rig = RiHw ().Rig ( inst );
    char buf[128];

    // Kept short: the panel also has to hold the devices list.
    std::string s = Grouped ( cpus );
    if ( gpus.empty () ) s += std::string ( UT ( "reimagined.hw.parts_no_gpu", "No graphics card" ) ) + "\n";
    else {
        UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.hw.parts_cracking", "Cracking power: {1}" ), UtArg ( (int) rig.gputotal ) );
        s += Grouped ( gpus ) + buf + "\n";
    }
    char bonus[16];
    snprintf ( bonus, sizeof ( bonus ), "%+d", rig.rambonus );
    UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.hw.parts_ram", "RAM: {1} GB, {2} of {3} slots, programs {4}" ),
               UtArg ( rig.ramgb ), UtArg ( rig.ramsticks ), UtArg ( PlayerPlatform ().ramslots ), bonus );
    s += Grouped ( sticks ) + buf + "\n";
    std::string drive = UT ( "reimagined.hw.parts_hdd", "Hard disk" );
    for ( size_t i = 0; i < inst.size (); ++i ) {
        const RiHwPart *p = RiHw ().FindPart ( inst[i] );
        if ( p && p->kind == RI_HW_STORAGE && p->value / 10.0 >= rig.storage ) drive = inst[i];
    }
    s += drive + "\n";

    // Power: what the rig draws flat out against the supply and the cooler, then one status line
    UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.hw.parts_power", "Power: {1} W max, supply {2} W, cooling {3} W" ),
               UtArg ( (int) ( RiHw ().FullDraw ( rig ) + 0.5 ) ), UtArg ( (int) rig.psu ), UtArg ( (int) rig.cooling ) );
    s += std::string ( buf ) + "\n";
    if ( g_throttle < 1.0 ) {
        UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.hw.parts_hot", "OVERHEATING: running at {1}% speed" ), UtArg ( (int) ( g_throttle * 100 + 0.5 ) ) );
        s += std::string ( buf ) + "\n";
    }
    else if ( g_debt > 0 ) {
        UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.hw.parts_debt", "Power bill unpaid: {1}c" ), UtArg ( g_debt ) );
        s += std::string ( buf ) + "\n";
    }
    else if ( g_lastbill > 0 ) {
        UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.hw.parts_bill", "Last weekly power bill: {1}c" ), UtArg ( g_lastbill ) );
        s += std::string ( buf ) + "\n";
    }
    s += "\n";
    return s;
}

std::string RiHwPlatformText ( const char *gatewayname, int maxcpus )
{
    const RiHwPlatform &p = RiHw ().PlatformFor ( gatewayname ? gatewayname : "" );
    std::string sockets;
    for ( size_t i = 0; i < p.sockets.size (); ++i ) sockets += ( i ? " " : "" ) + p.sockets[i];
    char gen[16];
    if ( p.ramgen > 0 ) snprintf ( gen, sizeof ( gen ), "DDR%d", p.ramgen );
    else snprintf ( gen, sizeof ( gen ), "any" );
    char buf[256];
    UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.hw.platform_line", "Sockets: {1}\nRAM: {2}, {3} slots\nGraphics slots: {4}" ),
               sockets.c_str (), gen, UtArg ( p.ramslots ), UtArg ( RiHw ().GpuSlots ( p, maxcpus ) ) );
    return buf;
}
