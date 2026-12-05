// ReImagined (C7 extortion): rules for the five-stage ransom case, see extortion.h

#include <math.h>
#include <string.h>

#include "reimagined/data/rijson.h"
#include "reimagined/c7/extortion.h"

// ---- tuning -------------------------------------------------------------------------------

RiExtTuning::RiExtTuning ()
{
    reserveBase = 15000;
    tierMult [0] = 1.0f; tierMult [1] = 2.0f; tierMult [2] = 2.9f;
    lockWeight = 1.0f; leakWeight = 0.3f;
    sensitivity [RI_DATA_CUSTOMERS] = 1.2f; sensitivity [RI_DATA_SECRETS] = 1.0f; sensitivity [RI_DATA_FINANCIALS] = 0.9f;
    sensitivity [RI_DATA_EXECMAIL] = 1.1f;  sensitivity [RI_DATA_RESEARCH] = 1.0f;
    insuranceMult [0] = 1.0f; insuranceMult [1] = 1.3f; insuranceMult [2] = 1.6f;
    machineMult [0] = 1.0f; machineMult [1] = 1.3f; machineMult [2] = 0.8f;
    machineHeat [0] = 1.0f; machineHeat [1] = 1.5f; machineHeat [2] = 1.0f;
    demandMin = 3000; demandCap = 45000;
    demandCapHigh [0] = 45000; demandCapHigh [1] = 60000; demandCapHigh [2] = 80000;
    highLeverage = 0.8f;
    restoreRate = 3.0f;
    tierResist [0] = 1.0f; tierResist [1] = 1.2f; tierResist [2] = 1.4f;
    backupRestore [0] = 0.0f; backupRestore [1] = 0.5f; backupRestore [2] = 1.0f; backupRestore [3] = 1.5f;
    wipedBackups [0] = 1.0f; wipedBackups [1] = 0.9f; wipedBackups [2] = 0.5f;
    partialLock = 2.0f;
    irRestore = 1.5f;
    irChanceSmall = 0.3f; irChanceLarge = 0.6f;
    irHoursMin = 6; irHoursMax = 12;
    fedsChance = 0.2f; fedsChanceLeaked = 0.4f;
    fedsReserve = 0.7f;
    markedChance = 0.3f;
    refuseBase [0] = 0.45f; refuseBase [1] = 0.37f; refuseBase [2] = 0.15f;
    refuseLeverageCut = 0.3f;
    refuseExpandingAdd = 0.2f;
    threatReengage = 0.25f;
    refuseAtProgress = 70.0f;
    refuseLeverage = 0.3f;
    roundHours = 4;
    deadlineChoices [0] = 24; deadlineChoices [1] = 48; deadlineChoices [2] = 72;
    openMin = 0.3f; openMax = 0.5f;
    concede = 0.15f;
    concedeDeadline = 1.0f;
    meetAt = 0.9f;
    concedeAfterLower = 0.67f;
    lowerStep = 0.2f; raiseStep = 0.15f;
    raiseMinLeverage = 0.5f;
    raiseWalkBonus = 0.10f;
    walkOverReserve = 2.0f;
    walkChance = 0.15f;
    proofReserve = 1.1f;
    threatReserve = 1.25f;
    threatHours = 12;
    payDelayMin = 2; payDelayMax = 6; payDelayInsurer = 8;
    suggestOver = 1.3f;
    saleExchange = 0.1f; saleRival = 0.14f;
    leakShockMin = 0.5f; leakShockMax = 0.9f;
    credStart = 50; credPaid = 5; credBetray = 20;
    credPer10 = 0.05f;
    transferAlarmPerGq = 2.0f;
    encryptSecondsMin = 30.0f; encryptSecondsMax = 90.0f;
    encryptTierSpeed [0] = 1.0f; encryptTierSpeed [1] = 1.25f; encryptTierSpeed [2] = 1.5f;
    encryptMinSeconds = 15.0f;
    wipeSeconds = 30.0f;
    fileCountMin = 4; fileCountMax = 7;
    fileSizeMin = 6; fileSizeMax = 20;
    fileValueMin = 10; fileValueMax = 30;
    backupOdds [0] = 15; backupOdds [1] = 25; backupOdds [2] = 40; backupOdds [3] = 20;
    insuranceOdds [0] = 50; insuranceOdds [1] = 30; insuranceOdds [2] = 20;
    alarmTraceSpeed = 1.25f;
    npcDailyChance = 150; npcMinDays = 5; npcMax = 1; npcHoursMin = 24; npcHoursMax = 72; npcPaidChance = 0.5f;
    irOwnChance = 0.4f; irFeeBase = 1500; irFeePerSize = 60;
    bountyHeat = 60; markedDailyHeat = 2; markedLeadMult = 3.0f;
    heatLock = 20; heatExfil = 5; heatLeakCorp = 10; heatLeakFeds = 3; heatWipe = 5; heatFeds = 8;
    heatSaleExchange = 6; heatSaleRival = 8;
}

static RiExtTuning g_tune;
RiExtTuning &RiExtTune ()   { return g_tune; }
void RiExtTuneReset ()      { g_tune = RiExtTuning (); }

namespace {

struct Merger
{
    const RiJson *obj;
    const std::string *source;
    std::vector<std::string> *warnings;

    void Warn ( const char *key, const char *what )
    {
        warnings->push_back ( *source + ": extortion." + key + " " + what + " (kept the previous value)" );
    }
    const RiJson *Num ( const char *key, double lo, double hi )
    {
        const RiJson *v = obj ? obj->Get ( key ) : NULL;
        if ( !v ) return NULL;
        if ( !v->IsNumber () || v->number < lo || v->number > hi ) { Warn ( key, "is out of range" ); return NULL; }
        return v;
    }
    void Int ( const char *key, int &out, int lo, int hi )        { const RiJson *v = Num ( key, lo, hi ); if ( v ) out = (int) floor ( v->number + 0.5 ); }
    void Flt ( const char *key, float &out, float lo, float hi )  { const RiJson *v = Num ( key, lo, hi ); if ( v ) out = (float) v->number; }
    const RiJson *Arr ( const char *key, int n, double lo, double hi )
    {
        const RiJson *v = obj ? obj->Get ( key ) : NULL;
        if ( !v ) return NULL;
        if ( !v->IsArray () || (int) v->items.size () != n ) { Warn ( key, "needs an array of the right length" ); return NULL; }
        for ( int i = 0; i < n; ++i )
            if ( !v->items [i].IsNumber () || v->items [i].number < lo || v->items [i].number > hi ) { Warn ( key, "has a value out of range" ); return NULL; }
        return v;
    }
    void ArrF ( const char *key, float *out, int n, double lo, double hi ) { const RiJson *v = Arr ( key, n, lo, hi ); if ( v ) for ( int i = 0; i < n; ++i ) out [i] = (float) v->items [i].number; }
    void ArrI ( const char *key, int *out, int n, double lo, double hi )   { const RiJson *v = Arr ( key, n, lo, hi ); if ( v ) for ( int i = 0; i < n; ++i ) out [i] = (int) floor ( v->items [i].number + 0.5 ); }
};

}

void RiExtTuneMerge ( const RiJson &root, const std::string &source, std::vector<std::string> &warnings )
{
    RiExtTuning &t = g_tune;
    Merger m; m.source = &source; m.warnings = &warnings;
    m.obj = root.Get ( "extortion" );
    if ( !m.obj ) return;

    m.Int  ( "reserve_base", t.reserveBase, 0, 1000000 );
    m.ArrF ( "tier_mult", t.tierMult, 3, 0.0, 10.0 );
    m.Flt  ( "lock_weight", t.lockWeight, 0.0f, 10.0f );
    m.Flt  ( "leak_weight", t.leakWeight, 0.0f, 10.0f );
    m.ArrF ( "sensitivity", t.sensitivity, RI_DATA_KINDS, 0.0, 5.0 );
    m.ArrF ( "insurance_mult", t.insuranceMult, 3, 0.0, 10.0 );
    m.ArrF ( "machine_mult", t.machineMult, 3, 0.0, 10.0 );
    m.ArrF ( "machine_heat", t.machineHeat, 3, 0.0, 10.0 );
    m.Int  ( "demand_min", t.demandMin, 0, 10000000 );
    m.Int  ( "demand_cap", t.demandCap, 0, 10000000 );
    m.ArrI ( "demand_cap_high", t.demandCapHigh, 3, 0, 10000000 );
    m.Flt  ( "high_leverage", t.highLeverage, 0.0f, 1.0f );
    m.Flt  ( "restore_rate", t.restoreRate, 0.0f, 100.0f );
    m.ArrF ( "tier_resist", t.tierResist, 3, 0.1, 10.0 );
    m.ArrF ( "backup_restore", t.backupRestore, 4, 0.0, 10.0 );
    m.ArrF ( "wiped_backups", t.wipedBackups, 3, 0.0, 1.0 );
    m.Flt  ( "partial_lock", t.partialLock, 1.0f, 10.0f );
    m.Flt  ( "ir_restore", t.irRestore, 1.0f, 10.0f );
    m.Flt  ( "ir_chance_small", t.irChanceSmall, 0.0f, 1.0f );
    m.Flt  ( "ir_chance_large", t.irChanceLarge, 0.0f, 1.0f );
    m.Int  ( "ir_hours_min", t.irHoursMin, 0, 24 * 30 );
    m.Int  ( "ir_hours_max", t.irHoursMax, 0, 24 * 30 );
    m.Flt  ( "feds_chance", t.fedsChance, 0.0f, 1.0f );
    m.Flt  ( "feds_chance_leaked", t.fedsChanceLeaked, 0.0f, 1.0f );
    m.Flt  ( "feds_reserve", t.fedsReserve, 0.0f, 1.0f );
    m.Flt  ( "marked_chance", t.markedChance, 0.0f, 1.0f );
    m.ArrF ( "refuse_base", t.refuseBase, 3, 0.0, 1.0 );
    m.Flt  ( "refuse_leverage_cut", t.refuseLeverageCut, 0.0f, 1.0f );
    m.Flt  ( "refuse_expanding_add", t.refuseExpandingAdd, 0.0f, 1.0f );
    m.Flt  ( "threat_reengage", t.threatReengage, 0.0f, 1.0f );
    m.Flt  ( "refuse_at_progress", t.refuseAtProgress, 0.0f, 100.0f );
    m.Flt  ( "refuse_leverage", t.refuseLeverage, 0.0f, 1.0f );
    m.Int  ( "round_hours", t.roundHours, 1, 48 );
    m.ArrI ( "deadline_choices", t.deadlineChoices, 3, 1, 24 * 30 );
    m.Flt  ( "open_min", t.openMin, 0.0f, 1.0f );
    m.Flt  ( "open_max", t.openMax, 0.0f, 1.0f );
    m.Flt  ( "concede", t.concede, 0.0f, 1.0f );
    m.Flt  ( "concede_deadline", t.concedeDeadline, 0.0f, 10.0f );
    m.Flt  ( "meet_at", t.meetAt, 0.1f, 1.0f );
    m.Flt  ( "concede_after_lower", t.concedeAfterLower, 0.0f, 1.0f );
    m.Flt  ( "lower_step", t.lowerStep, 0.0f, 0.9f );
    m.Flt  ( "raise_step", t.raiseStep, 0.0f, 5.0f );
    m.Flt  ( "raise_min_leverage", t.raiseMinLeverage, 0.0f, 1.0f );
    m.Flt  ( "raise_walk_bonus", t.raiseWalkBonus, 0.0f, 1.0f );
    m.Flt  ( "walk_over_reserve", t.walkOverReserve, 1.0f, 100.0f );
    m.Flt  ( "walk_chance", t.walkChance, 0.0f, 1.0f );
    m.Flt  ( "proof_reserve", t.proofReserve, 1.0f, 5.0f );
    m.Flt  ( "threat_reserve", t.threatReserve, 1.0f, 5.0f );
    m.Int  ( "threat_hours", t.threatHours, 1, 24 * 7 );
    m.Int  ( "pay_delay_min", t.payDelayMin, 0, 24 * 7 );
    m.Int  ( "pay_delay_max", t.payDelayMax, 0, 24 * 7 );
    m.Int  ( "pay_delay_insurer", t.payDelayInsurer, 0, 24 * 7 );
    m.Flt  ( "suggest_over", t.suggestOver, 0.5f, 10.0f );
    m.Flt  ( "sale_exchange", t.saleExchange, 0.0f, 10.0f );
    m.Flt  ( "sale_rival", t.saleRival, 0.0f, 10.0f );
    m.Flt  ( "leak_shock_min", t.leakShockMin, 0.0f, 1.0f );
    m.Flt  ( "leak_shock_max", t.leakShockMax, 0.0f, 1.0f );
    m.Int  ( "cred_start", t.credStart, 0, 100 );
    m.Int  ( "cred_paid", t.credPaid, 0, 100 );
    m.Int  ( "cred_betray", t.credBetray, 0, 100 );
    m.Flt  ( "cred_per_10", t.credPer10, 0.0f, 0.2f );
    m.Flt  ( "transfer_alarm_per_gq", t.transferAlarmPerGq, 0.0f, 100.0f );
    m.Flt  ( "encrypt_seconds_min", t.encryptSecondsMin, 1.0f, 3600.0f );
    m.Flt  ( "encrypt_seconds_max", t.encryptSecondsMax, 1.0f, 3600.0f );
    m.ArrF ( "encrypt_tier_speed", t.encryptTierSpeed, 3, 0.1, 10.0 );
    m.Flt  ( "encrypt_min_seconds", t.encryptMinSeconds, 1.0f, 3600.0f );
    m.Flt  ( "wipe_seconds", t.wipeSeconds, 1.0f, 3600.0f );
    m.Int  ( "file_count_min", t.fileCountMin, 1, 12 );
    m.Int  ( "file_count_max", t.fileCountMax, 1, 12 );
    m.Int  ( "file_size_min", t.fileSizeMin, 1, 200 );
    m.Int  ( "file_size_max", t.fileSizeMax, 1, 200 );
    m.Int  ( "file_value_min", t.fileValueMin, 1, 1000 );
    m.Int  ( "file_value_max", t.fileValueMax, 1, 1000 );
    m.ArrI ( "backup_odds", t.backupOdds, 4, 0, 100 );
    m.ArrI ( "insurance_odds", t.insuranceOdds, 3, 0, 100 );
    m.Flt  ( "alarm_trace_speed", t.alarmTraceSpeed, 1.0f, 10.0f );
    m.Int  ( "npc_daily_chance", t.npcDailyChance, 0, 1000 );
    m.Int  ( "npc_min_days", t.npcMinDays, 0, 365 );
    m.Int  ( "npc_max", t.npcMax, 0, 10 );
    m.Int  ( "npc_hours_min", t.npcHoursMin, 1, 720 );
    m.Int  ( "npc_hours_max", t.npcHoursMax, 1, 720 );
    m.Flt  ( "npc_paid_chance", t.npcPaidChance, 0.0f, 1.0f );
    m.Flt  ( "ir_own_chance", t.irOwnChance, 0.0f, 1.0f );
    m.Int  ( "ir_fee_base", t.irFeeBase, 0, 100000 );
    m.Int  ( "ir_fee_per_size", t.irFeePerSize, 0, 10000 );
    m.Int  ( "bounty_heat", t.bountyHeat, 0, 100 );
    m.Int  ( "marked_daily_heat", t.markedDailyHeat, 0, 100 );
    m.Flt  ( "marked_lead_mult", t.markedLeadMult, 1.0f, 10.0f );
    m.Int  ( "heat_lock", t.heatLock, 0, 100 );
    m.Int  ( "heat_exfil", t.heatExfil, 0, 100 );
    m.Int  ( "heat_leak_corp", t.heatLeakCorp, 0, 100 );
    m.Int  ( "heat_leak_feds", t.heatLeakFeds, 0, 100 );
    m.Int  ( "heat_wipe", t.heatWipe, 0, 100 );
    m.Int  ( "heat_feds", t.heatFeds, 0, 100 );
    m.Int  ( "heat_sale_exchange", t.heatSaleExchange, 0, 100 );
    m.Int  ( "heat_sale_rival", t.heatSaleRival, 0, 100 );

    if ( t.npcHoursMax < t.npcHoursMin ) t.npcHoursMax = t.npcHoursMin;
    if ( t.demandMin > t.demandCap )      { warnings.push_back ( source + ": extortion.demand_min is above demand_cap (raised the cap)" ); t.demandCap = t.demandMin; }
    for ( int i = 0; i < 3; ++i ) if ( t.demandCapHigh [i] < t.demandCap ) t.demandCapHigh [i] = t.demandCap;
    if ( t.fileCountMax < t.fileCountMin ) t.fileCountMax = t.fileCountMin;
    if ( t.fileSizeMax < t.fileSizeMin )   t.fileSizeMax = t.fileSizeMin;
    if ( t.fileValueMax < t.fileValueMin ) t.fileValueMax = t.fileValueMin;
    if ( t.irHoursMax < t.irHoursMin )    t.irHoursMax = t.irHoursMin;
    if ( t.openMax < t.openMin )          t.openMax = t.openMin;
    if ( t.payDelayMax < t.payDelayMin )  t.payDelayMax = t.payDelayMin;
    if ( t.leakShockMax < t.leakShockMin ) t.leakShockMax = t.leakShockMin;
    if ( t.encryptSecondsMax < t.encryptSecondsMin ) t.encryptSecondsMax = t.encryptSecondsMin;
}

// ---- helpers --------------------------------------------------------------------------------

static int    Round ( double x )                  { return (int) floor ( x + 0.5 ); }
static double Clamp ( double x, double lo, double hi ) { return x < lo ? lo : x > hi ? hi : x; }
static int    Tier  ( int t )                     { return t < 1 ? 1 : t > 3 ? 3 : t; }
static int    Idx   ( int v, int n )              { return v < 0 ? 0 : v >= n ? n - 1 : v; }

static uint32_t Next ( uint32_t &s )
{
    if ( s == 0 ) s = 0x6D2B79F5u;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return s;
}
static int    RollPm ( uint32_t &s )              { return (int) ( Next ( s ) % 1000u ); }
static bool   Chance ( uint32_t &s, double p )    { return RollPm ( s ) < Round ( p * 1000.0 ); }
static int    Range  ( uint32_t &s, int lo, int hi ) { return hi <= lo ? lo : lo + (int) ( Next ( s ) % (uint32_t) ( hi - lo + 1 ) ); }

static double SizeFactor ( int size ) { return Clamp ( size / 20.0, 0.5, 2.0 ); }

// ---- exfiltration and encryption ------------------------------------------------------------

float RiExtLeverage ( int valueTaken, int valueTotal )
{
    if ( valueTotal <= 0 || valueTaken <= 0 ) return 0.0f;
    return (float) Clamp ( (double) valueTaken / valueTotal, 0.0, 1.0 );
}

float RiExtSensitivity ( const std::vector<RiExtFile> &taken )
{
    double sum = 0, weight = 0;
    for ( size_t i = 0; i < taken.size (); ++i ) {
        if ( taken [i].value <= 0 ) continue;
        sum += taken [i].value * g_tune.sensitivity [Idx ( taken [i].kind, RI_DATA_KINDS )];
        weight += taken [i].value;
    }
    return weight > 0 ? (float) ( sum / weight ) : 1.0f;
}

int RiExtTransferAlarm ( int security, bool monitored, bool flood )
{
    if ( !monitored ) return 0;
    double pm = g_tune.transferAlarmPerGq * 10.0 * Clamp ( security, 0, 5 ) / 3.0;
    if ( flood ) pm *= 0.5;
    return (int) Clamp ( Round ( pm ), 0, 1000 );
}

float RiExtEncryptSeconds ( int machineSize, int tier )
{
    double span = g_tune.encryptSecondsMax - g_tune.encryptSecondsMin;
    double s = ( g_tune.encryptSecondsMin + span * Clamp ( machineSize, 0, 2 ) / 2.0 ) / g_tune.encryptTierSpeed [Tier ( tier ) - 1];
    return (float) ( s < g_tune.encryptMinSeconds ? g_tune.encryptMinSeconds : s );
}

// ---- credibility and state ------------------------------------------------------------------

void RiExtState::Clear ()
{
    cases.clear ();
    credibility = g_tune.credStart;
}

static RiExtState g_state;
RiExtState &RiExtGet () { return g_state; }

int   RiExtCredibility ()           { return g_state.credibility; }
void  RiExtCredSet ( int v )        { g_state.credibility = (int) Clamp ( v, 0, 100 ); }
void  RiExtCredOnPaid ()            { RiExtCredSet ( g_state.credibility + g_tune.credPaid ); }
void  RiExtCredOnBetray ()          { RiExtCredSet ( g_state.credibility - g_tune.credBetray ); }
float RiExtCredMult ( int cred )    { return (float) ( 1.0 + ( Clamp ( cred, 0, 100 ) - g_tune.credStart ) / 10.0 * g_tune.credPer10 ); }

// ---- the case -------------------------------------------------------------------------------

RiExtCaseSetup::RiExtCaseSetup ()
{
    tier = 1; companySize = 20; security = 0; valuation = 1.0f; payMod = 100;
    lockType = RI_LOCK_FILESERVER; backups = RI_BACKUP_NIGHTLY; insurance = RI_INSURE_NONE; retainer = -1;
    partialLock = wipedBackups = expanding = false;
    valueTotal = 0; deadlineHours = 0; payKnob = 1.0f; credibility = 50; seed = 0;
}

RiExtCase::RiExtCase ()
{
    tier = 1; companySize = 20; security = 0; payMod = 100; lockType = RI_LOCK_FILESERVER;
    backups = RI_BACKUP_NIGHTLY; insurance = RI_INSURE_NONE;
    valuation = 1.0f; payKnob = 1.0f;
    partialLock = wipedBackups = false;
    valueTotal = valueTaken = 0;
    leverage = 0.0f; sensitivity = 1.0f;
    state = RI_EXT_OPEN;
    hours = 0; deadline = 48;
    progress = 0.0f; restoreStep = 0.0f;
    demand = offer = 0;
    rounds = 0;
    extended = proofSent = lowered = threatened = leaked = sold = false;
    walkBonus = 0;
    irHour = -1; irArrived = false;
    feds = marked = refuseAtOpen = false;
    credAtOpen = 50;
    paid = 0; payHour = 0; payLanded = false; settled = false;
    rng = 1;
}

static float RestoreStep ( const RiExtCaseSetup &s )
{
    double step = g_tune.restoreRate * ( 1.0 + 0.15 * Clamp ( s.security, 0, 5 ) ) * ( s.companySize > 30 ? 1.25 : 1.0 )
                / g_tune.tierResist [Tier ( s.tier ) - 1];
    step *= g_tune.backupRestore [Idx ( s.backups, 4 )];
    if ( s.wipedBackups ) step *= g_tune.wipedBackups [Tier ( s.tier ) - 1];
    if ( s.partialLock )  step *= g_tune.partialLock;
    return (float) step;
}

// Reserve for an arbitrary insurance value and lock share (shared by the case and the estimates).
static double ReserveRaw ( int tier, int size, float valuation, int payMod, int lockType, float lock,
                           float leverage, float sens, double insureMult, int cred, float payKnob )
{
    double pressure = g_tune.lockWeight * Clamp ( lock, 0, 1 ) * g_tune.machineMult [Idx ( lockType, 3 )]
                    + g_tune.leakWeight * leverage * sens;
    return g_tune.reserveBase * SizeFactor ( size ) * Clamp ( valuation, 0.1, 10.0 ) * g_tune.tierMult [Tier ( tier ) - 1]
         * pressure * insureMult * ( payMod > 0 ? payMod / 100.0 : 0.0 ) * RiExtCredMult ( cred ) * ( payKnob > 0 ? payKnob : 0 );
}

int RiExtDemandCap ( const RiExtCase &c )
{
    return c.leverage >= g_tune.highLeverage ? g_tune.demandCapHigh [Tier ( c.tier ) - 1] : g_tune.demandCap;
}

int RiExtReserve ( const RiExtCase &c )
{
    float lock = c.progress >= 100.0f ? 0.0f : 1.0f - c.progress / 100.0f;
    double r = ReserveRaw ( c.tier, c.companySize, c.valuation, c.payMod, c.lockType, lock, c.leverage, c.sensitivity,
                            g_tune.insuranceMult [Idx ( c.insurance, 3 )], c.credAtOpen, c.payKnob );
    if ( c.feds )       r *= g_tune.fedsReserve;
    if ( c.proofSent )  r *= g_tune.proofReserve;
    if ( c.threatened ) r *= g_tune.threatReserve;
    double cap = RiExtDemandCap ( c );
    return Round ( r > cap ? cap : r );
}

static int RoundDemand ( double d, const RiExtCase &c )
{
    double cap = RiExtDemandCap ( c );
    d = Clamp ( d, g_tune.demandMin, cap );
    return Round ( d / 100.0 ) * 100;
}

RiExtCase RiExtOpen ( const RiExtCaseSetup &s )
{
    RiExtCase c;
    c.ip = s.ip; c.company = s.company; c.machine = s.machine;
    c.tier = Tier ( s.tier ); c.companySize = s.companySize; c.security = s.security; c.payMod = s.payMod;
    c.lockType = Idx ( s.lockType, 3 ); c.backups = Idx ( s.backups, 4 ); c.insurance = Idx ( s.insurance, 3 );
    c.valuation = s.valuation; c.payKnob = s.payKnob;
    c.partialLock = s.partialLock; c.wipedBackups = s.wipedBackups;
    c.valueTotal = s.valueTotal;
    c.valueTaken = 0;
    for ( size_t i = 0; i < s.taken.size (); ++i ) { c.valueTaken += s.taken [i].value; c.takenFiles.push_back ( s.taken [i].name ); }
    c.leverage = RiExtLeverage ( c.valueTaken, c.valueTotal );
    c.sensitivity = RiExtSensitivity ( s.taken );
    c.deadline = s.deadlineHours > 0 ? s.deadlineHours : g_tune.deadlineChoices [1];
    c.restoreStep = RestoreStep ( s );
    c.credAtOpen = s.credibility;
    c.rng = s.seed ? s.seed : 0x2545F491u;

    float irChance = s.companySize >= 30 ? g_tune.irChanceLarge : g_tune.irChanceSmall;
    if ( s.retainer < 0 ? Chance ( c.rng, irChance ) : s.retainer > 0 ) c.irHour = Range ( c.rng, g_tune.irHoursMin, g_tune.irHoursMax );
    c.feds = Chance ( c.rng, g_tune.fedsChance );
    double refuse = g_tune.refuseBase [c.tier - 1] * ( 1.0 - g_tune.refuseLeverageCut * c.leverage ) + ( s.expanding ? g_tune.refuseExpandingAdd : 0.0 );
    c.refuseAtOpen = Chance ( c.rng, Clamp ( refuse, 0, 1 ) );
    if ( c.payMod <= 0 ) c.feds = true;                     // banks and Government go straight to the feds

    c.demand = RoundDemand ( RiExtSuggestDemand ( s, s.backups, s.insurance ), c );
    double open = g_tune.openMin + ( g_tune.openMax - g_tune.openMin ) * RollPm ( c.rng ) / 999.0;
    c.offer = Round ( RiExtReserve ( c ) * open / 100.0 ) * 100;
    return c;
}

int RiExtSuggestDemand ( const RiExtCaseSetup &s, int knownBackups, int knownInsurance )
{
    (void) knownBackups;
    double insure = knownInsurance < 0 ? g_tune.insuranceMult [0] : g_tune.insuranceMult [Idx ( knownInsurance, 3 )];
    int taken = 0;
    for ( size_t i = 0; i < s.taken.size (); ++i ) taken += s.taken [i].value;
    float lev = RiExtLeverage ( taken, s.valueTotal );
    double r = ReserveRaw ( s.tier, s.companySize, s.valuation, s.payMod > 0 ? s.payMod : 100, s.lockType, 1.0f,
                            lev, RiExtSensitivity ( s.taken ), insure, s.credibility, s.payKnob );
    double cap = lev >= g_tune.highLeverage ? g_tune.demandCapHigh [Tier ( s.tier ) - 1] : g_tune.demandCap;
    double d = Clamp ( r * g_tune.suggestOver, g_tune.demandMin, cap );
    return Round ( d / 100.0 ) * 100;
}

void RiExtEstimateBand ( const RiExtCaseSetup &s, int knownBackups, int knownInsurance, int *lo, int *hi )
{
    // share of the opening reserve a well-run case usually ends with, by backup quality
    static const float lowShare [5]  = { 0.3f, 0.8f, 0.6f, 0.45f, 0.3f };   // unknown, none, stale, nightly, offsite
    static const float highShare [5] = { 1.0f, 1.0f, 0.9f, 0.8f, 0.6f };
    int b = knownBackups < 0 ? 0 : 1 + Idx ( knownBackups, 4 );
    double insLo = knownInsurance < 0 ? g_tune.insuranceMult [0] : g_tune.insuranceMult [Idx ( knownInsurance, 3 )];
    double insHi = knownInsurance < 0 ? g_tune.insuranceMult [2] : insLo;
    int taken = 0;
    for ( size_t i = 0; i < s.taken.size (); ++i ) taken += s.taken [i].value;
    float lev = RiExtLeverage ( taken, s.valueTotal ), sens = RiExtSensitivity ( s.taken );
    double cap = lev >= g_tune.highLeverage ? g_tune.demandCapHigh [Tier ( s.tier ) - 1] : g_tune.demandCap;
    double rLo = ReserveRaw ( s.tier, s.companySize, s.valuation, s.payMod, s.lockType, 1.0f, lev, sens, insLo, s.credibility, s.payKnob );
    double rHi = ReserveRaw ( s.tier, s.companySize, s.valuation, s.payMod, s.lockType, 1.0f, lev, sens, insHi, s.credibility, s.payKnob );
    *lo = Round ( Clamp ( rLo * lowShare [b], 0, cap ) / 100.0 ) * 100;
    *hi = Round ( Clamp ( rHi * highShare [b], 0, cap ) / 100.0 ) * 100;
}

bool RiExtCanWipe ( const RiExtCase &c )
{
    return c.state == RI_EXT_OPEN && !c.wipedBackups && c.backups != RI_BACKUP_NONE && c.progress < 100.0f &&
           g_tune.wipedBackups [Tier ( c.tier ) - 1] < 1.0f;
}

bool RiExtApplyWipe ( RiExtCase &c )
{
    if ( !RiExtCanWipe ( c ) ) return false;
    c.wipedBackups = true;
    c.restoreStep *= g_tune.wipedBackups [Tier ( c.tier ) - 1];
    return true;
}

static void Deal ( RiExtCase &c, int amount )
{
    c.state = RI_EXT_PAID;
    c.paid = amount;
    int delay = c.insurance > RI_INSURE_NONE ? g_tune.payDelayInsurer : Range ( c.rng, g_tune.payDelayMin, g_tune.payDelayMax );
    c.payHour = c.hours + delay;
    c.marked = c.feds && Chance ( c.rng, g_tune.markedChance );
}

bool RiExtCanLeak ( const RiExtCase &c )
{
    return c.valueTaken > 0 && !c.leaked && !c.sold;
}

int RiExtMove ( RiExtCase &c, int move )
{
    if ( move == RI_MOVE_THREATEN ) {
        bool closed = c.state == RI_EXT_REFUSED || c.state == RI_EXT_EXPIRED || c.state == RI_EXT_WALKED;
        if ( !closed || c.threatened || !RiExtCanLeak ( c ) || c.payMod <= 0 ) return RI_MOVE_NOT_ALLOWED;
        c.state = RI_EXT_OPEN;
        c.threatened = true;
        // a company that would not talk at all answers the threat only sometimes
        c.refuseAtOpen = c.refuseAtOpen && !Chance ( c.rng, g_tune.threatReengage );
        c.deadline = c.hours + g_tune.threatHours;
        if ( !c.feds ) c.feds = Chance ( c.rng, g_tune.fedsChanceLeaked );
        if ( c.offer > RiExtReserve ( c ) ) c.offer = RiExtReserve ( c );
        return RI_MOVE_OK;
    }
    if ( c.state != RI_EXT_OPEN ) return RI_MOVE_NOT_ALLOWED;
    switch ( move ) {
        case RI_MOVE_HOLD:
            return RI_MOVE_OK;
        case RI_MOVE_LOWER:
            c.demand = RoundDemand ( c.demand * ( 1.0 - g_tune.lowerStep ), c );
            c.lowered = true;
            if ( c.offer > 0 && c.demand <= c.offer ) Deal ( c, c.demand );
            return RI_MOVE_OK;
        case RI_MOVE_RAISE:
            if ( c.leverage < g_tune.raiseMinLeverage ) return RI_MOVE_NOT_ALLOWED;
            c.demand = RoundDemand ( c.demand * ( 1.0 + g_tune.raiseStep ), c );
            c.walkBonus += Round ( g_tune.raiseWalkBonus * 1000.0 );
            return RI_MOVE_OK;
        case RI_MOVE_PROOF:
            if ( c.valueTaken <= 0 || c.proofSent ) return RI_MOVE_NOT_ALLOWED;
            c.proofSent = true;
            return RI_MOVE_OK;
        case RI_MOVE_ACCEPT:
            if ( c.offer <= 0 ) return RI_MOVE_NOT_ALLOWED;
            Deal ( c, c.offer );
            return RI_MOVE_OK;
        case RI_MOVE_EXTEND:
            if ( c.extended ) return RI_MOVE_NOT_ALLOWED;
            c.extended = true;
            c.deadline += 24;
            return RI_MOVE_OK;
        case RI_MOVE_WALK:
            c.state = RI_EXT_WALKED;
            return RI_MOVE_OK;
    }
    return RI_MOVE_NOT_ALLOWED;
}

static void Round_ ( RiExtCase &c )
{
    if ( c.refuseAtOpen ) { c.state = RI_EXT_REFUSED; return; }
    int reserve = RiExtReserve ( c );
    if ( reserve <= 0 ) { c.state = RI_EXT_REFUSED; return; }
    if ( c.progress >= g_tune.refuseAtProgress && c.leverage < g_tune.refuseLeverage ) { c.state = RI_EXT_REFUSED; return; }
    if ( c.demand > g_tune.walkOverReserve * reserve ) {
        int pm = Round ( g_tune.walkChance * 1000.0 ) + c.walkBonus;
        if ( RollPm ( c.rng ) < pm ) { c.state = RI_EXT_REFUSED; return; }
    }
    c.walkBonus = 0;
    double rate = g_tune.concede * ( 1.0 + g_tune.concedeDeadline * Clamp ( (double) c.hours / ( c.deadline > 0 ? c.deadline : 1 ), 0, 1 ) );
    if ( c.lowered ) { rate *= g_tune.concedeAfterLower; c.lowered = false; }
    double target = reserve < c.demand ? reserve : c.demand;
    double offer = c.offer + rate * ( target - c.offer );
    if ( offer > reserve ) offer = reserve;                // a falling reserve pulls the offer down
    c.offer = Round ( offer / 100.0 ) * 100;
    c.rounds += 1;
    if ( c.demand <= reserve && c.offer >= c.demand * g_tune.meetAt ) Deal ( c, c.demand );
}

int RiExtHour ( RiExtCase &c )
{
    if ( c.state == RI_EXT_PAID ) {
        c.hours += 1;
        if ( !c.payLanded && c.hours >= c.payHour ) c.payLanded = true;
        return c.state;
    }
    if ( c.state != RI_EXT_OPEN ) return c.state;

    c.hours += 1;
    if ( c.irHour >= 0 && !c.irArrived && c.hours >= c.irHour ) c.irArrived = true;
    if ( c.progress < 100.0f ) {
        c.progress += c.restoreStep * ( c.irArrived ? g_tune.irRestore : 1.0f );
        if ( c.progress >= 100.0f ) {
            c.progress = 100.0f;
            // with little data at stake the company simply carries on; otherwise it still fears the leak
            if ( c.leverage < g_tune.refuseLeverage ) { c.state = RI_EXT_RESTORED; return c.state; }
        }
    }
    if ( c.hours % g_tune.roundHours == 0 ) {
        Round_ ( c );
        if ( c.state != RI_EXT_OPEN ) return c.state;
    }
    if ( c.hours >= c.deadline ) c.state = RI_EXT_EXPIRED;
    return c.state;
}

bool RiExtActive ( const RiExtCase &c )
{
    return c.state == RI_EXT_OPEN || ( c.state == RI_EXT_PAID && !c.payLanded );
}

// ---- leaks ----------------------------------------------------------------------------------

int RiExtSalePrice ( const RiExtCase &c, bool rival )
{
    if ( !RiExtCanLeak ( c ) ) return 0;
    double p = ( rival ? g_tune.saleRival : g_tune.saleExchange ) * g_tune.reserveBase * SizeFactor ( c.companySize )
             * Clamp ( c.valuation, 0.1, 10.0 ) * g_tune.tierMult [Tier ( c.tier ) - 1] * c.leverage * c.sensitivity * ( c.payKnob > 0 ? c.payKnob : 0 );
    return Round ( p / 100.0 ) * 100;
}

float RiExtLeakShock ( const RiExtCase &c )
{
    double k = Clamp ( c.leverage * c.sensitivity, 0, 1 );
    return (float) ( g_tune.leakShockMin + ( g_tune.leakShockMax - g_tune.leakShockMin ) * k );
}

// ---- saves ----------------------------------------------------------------------------------

#define RI_EXT_STR_MAX   256
#define RI_EXT_LIST_MAX  4096

static void PutI ( FILE *f, int32_t v )   { fwrite ( &v, 4, 1, f ); }
static void PutU ( FILE *f, uint32_t v )  { fwrite ( &v, 4, 1, f ); }
static void PutF ( FILE *f, float v )     { int32_t x = (int32_t) Round ( v * 1000.0 ); fwrite ( &x, 4, 1, f ); }
static void PutB ( FILE *f, bool v )      { PutI ( f, v ? 1 : 0 ); }
static void PutS ( FILE *f, const std::string &s )
{
    int32_t n = (int32_t) ( s.size () > RI_EXT_STR_MAX ? RI_EXT_STR_MAX : s.size () );
    fwrite ( &n, 4, 1, f );
    if ( n > 0 ) fwrite ( s.data (), 1, (size_t) n, f );
}
static bool GetI ( FILE *f, int &v )      { int32_t x; if ( fread ( &x, 4, 1, f ) != 1 ) return false; v = x; return true; }
static bool GetU ( FILE *f, uint32_t &v ) { return fread ( &v, 4, 1, f ) == 1; }
static bool GetF ( FILE *f, float &v )    { int32_t x; if ( fread ( &x, 4, 1, f ) != 1 ) return false; v = x / 1000.0f; return true; }
static bool GetB ( FILE *f, bool &v )     { int x; if ( !GetI ( f, x ) ) return false; v = x != 0; return true; }
static bool GetS ( FILE *f, std::string &s )
{
    int32_t n;
    if ( fread ( &n, 4, 1, f ) != 1 || n < 0 || n > RI_EXT_STR_MAX ) return false;
    s.assign ( (size_t) n, ' ' );
    return n == 0 || fread ( &s [0], 1, (size_t) n, f ) == (size_t) n;
}
static bool GetCount ( FILE *f, int &n )  { return GetI ( f, n ) && n >= 0 && n <= RI_EXT_LIST_MAX; }

void RiExtSave ( FILE *f )
{
    PutI ( f, g_state.credibility );
    PutI ( f, (int32_t) g_state.cases.size () );
    for ( size_t i = 0; i < g_state.cases.size (); ++i ) {
        const RiExtCase &c = g_state.cases [i];
        PutS ( f, c.ip ); PutS ( f, c.company ); PutS ( f, c.machine );
        PutI ( f, c.tier ); PutI ( f, c.companySize ); PutI ( f, c.security ); PutI ( f, c.payMod );
        PutI ( f, c.lockType ); PutI ( f, c.backups ); PutI ( f, c.insurance );
        PutF ( f, c.valuation ); PutF ( f, c.payKnob );
        PutB ( f, c.partialLock ); PutB ( f, c.wipedBackups );
        PutI ( f, c.valueTotal ); PutI ( f, c.valueTaken ); PutF ( f, c.leverage ); PutF ( f, c.sensitivity );
        PutI ( f, (int32_t) c.takenFiles.size () );
        for ( size_t k = 0; k < c.takenFiles.size (); ++k ) PutS ( f, c.takenFiles [k] );
        PutI ( f, c.state ); PutI ( f, c.hours ); PutI ( f, c.deadline );
        PutF ( f, c.progress ); PutF ( f, c.restoreStep );
        PutI ( f, c.demand ); PutI ( f, c.offer ); PutI ( f, c.rounds );
        PutB ( f, c.extended ); PutB ( f, c.proofSent ); PutB ( f, c.lowered ); PutB ( f, c.threatened );
        PutB ( f, c.leaked ); PutB ( f, c.sold );
        PutI ( f, c.walkBonus ); PutI ( f, c.irHour ); PutB ( f, c.irArrived );
        PutB ( f, c.feds ); PutB ( f, c.marked ); PutB ( f, c.refuseAtOpen );
        PutI ( f, c.credAtOpen ); PutI ( f, c.paid ); PutI ( f, c.payHour ); PutB ( f, c.payLanded ); PutB ( f, c.settled );
        PutU ( f, c.rng );
    }
}

bool RiExtLoad ( FILE *f, int version )
{
    (void) version;
    g_state.Clear ();
    int cred, n;
    if ( !GetI ( f, cred ) || !GetCount ( f, n ) ) return false;
    RiExtCredSet ( cred );
    for ( int i = 0; i < n; ++i ) {
        RiExtCase c;
        int files;
        if ( !GetS ( f, c.ip ) || !GetS ( f, c.company ) || !GetS ( f, c.machine ) ||
             !GetI ( f, c.tier ) || !GetI ( f, c.companySize ) || !GetI ( f, c.security ) || !GetI ( f, c.payMod ) ||
             !GetI ( f, c.lockType ) || !GetI ( f, c.backups ) || !GetI ( f, c.insurance ) ||
             !GetF ( f, c.valuation ) || !GetF ( f, c.payKnob ) ||
             !GetB ( f, c.partialLock ) || !GetB ( f, c.wipedBackups ) ||
             !GetI ( f, c.valueTotal ) || !GetI ( f, c.valueTaken ) || !GetF ( f, c.leverage ) || !GetF ( f, c.sensitivity ) ||
             !GetCount ( f, files ) ) return false;
        for ( int k = 0; k < files; ++k ) { std::string s; if ( !GetS ( f, s ) ) return false; c.takenFiles.push_back ( s ); }
        if ( !GetI ( f, c.state ) || !GetI ( f, c.hours ) || !GetI ( f, c.deadline ) ||
             !GetF ( f, c.progress ) || !GetF ( f, c.restoreStep ) ||
             !GetI ( f, c.demand ) || !GetI ( f, c.offer ) || !GetI ( f, c.rounds ) ||
             !GetB ( f, c.extended ) || !GetB ( f, c.proofSent ) || !GetB ( f, c.lowered ) || !GetB ( f, c.threatened ) ||
             !GetB ( f, c.leaked ) || !GetB ( f, c.sold ) ||
             !GetI ( f, c.walkBonus ) || !GetI ( f, c.irHour ) || !GetB ( f, c.irArrived ) ||
             !GetB ( f, c.feds ) || !GetB ( f, c.marked ) || !GetB ( f, c.refuseAtOpen ) ||
             !GetI ( f, c.credAtOpen ) || !GetI ( f, c.paid ) || !GetI ( f, c.payHour ) || !GetB ( f, c.payLanded ) || !GetB ( f, c.settled ) ||
             !GetU ( f, c.rng ) ) return false;
        c.tier = Tier ( c.tier );
        c.lockType = Idx ( c.lockType, 3 ); c.backups = Idx ( c.backups, 4 ); c.insurance = Idx ( c.insurance, 3 );
        if ( c.state < RI_EXT_OPEN || c.state > RI_EXT_EXPIRED ) c.state = RI_EXT_EXPIRED;
        g_state.cases.push_back ( c );
    }
    return true;
}
