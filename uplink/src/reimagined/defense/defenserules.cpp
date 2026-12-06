// ReImagined (C1): defensive gameplay rules. See defenserules.h.

#include <string.h>

#include "reimagined/data/rijson.h"
#include "reimagined/defense/defenserules.h"

static const char *kAttackerNames [RI_ATTACKER_COUNT] = { "agent", "corp", "feds" };
static const char *kStrikeNames [RI_STRIKE_COUNT] = { "intrusion", "backtrace", "flood", "frame", "bounty", "raid" };

RiDefConfig::RiDefConfig ()
{
    graceDays = 7;
    baseRate = 0.15;
    cooldownDays = 2.0;
    warnMin = 15;
    warnMax = 60;
    heatCurve.push_back ( std::make_pair ( 15.0, 0.0 ) );
    heatCurve.push_back ( std::make_pair ( 60.0, 1.0 ) );
    heatCurve.push_back ( std::make_pair ( 100.0, 1.5 ) );
    memset ( weights, 0, sizeof ( weights ) );
    weights [RI_ATTACKER_AGENT][RI_STRIKE_INTRUSION] = 4;
    weights [RI_ATTACKER_AGENT][RI_STRIKE_BACKTRACE] = 3;
    weights [RI_ATTACKER_AGENT][RI_STRIKE_FLOOD] = 2;
    weights [RI_ATTACKER_AGENT][RI_STRIKE_FRAME] = 1;
    weights [RI_ATTACKER_CORP][RI_STRIKE_BACKTRACE] = 4;
    weights [RI_ATTACKER_CORP][RI_STRIKE_FLOOD] = 2;
    weights [RI_ATTACKER_CORP][RI_STRIKE_BOUNTY] = 3;
    weights [RI_ATTACKER_FEDS][RI_STRIKE_BACKTRACE] = 1;
    weights [RI_ATTACKER_FEDS][RI_STRIKE_RAID] = 1;
    fedsMinHeat = 20;
    raidMinHeat = 80;
    raidWarnMinutes = 180;
    repairFraction = 0.25;
    repairMinutes = 10;
    intrusionMinutes = 20;
    backtraceHopMinutes = 4;
    floodHoursMin = 2;
    floodHoursMax = 12;
    frameDays = 3;
    bountyDays = 5;
    heatDecayPerDay = 2.0;
    heatTiers.enabled = true;
    crimeBankFeds = 2;
    crimeBankCorp = 2;
    crimeGovFeds = 3;
    crimeRepeatHeat = 2.0;
}

static double Num ( const RiJson *v, double def )
{
    return v && v->IsNumber () ? v->number : def;
}

void RiDefConfig::Apply ( const RiJson &root )
{
    const RiJson *p = root.Get ( "pacing" );
    if ( p && p->IsObject () ) {
        graceDays    = (int) Num ( p->Get ( "grace_days" ), graceDays );
        baseRate     = Num ( p->Get ( "base_rate" ), baseRate );
        cooldownDays = Num ( p->Get ( "cooldown_days" ), cooldownDays );
        const RiJson *w = p->Get ( "warning_minutes" );
        if ( w && w->IsArray () && w->items.size () == 2 && w->items [0].IsNumber () && w->items [1].IsNumber () ) {
            warnMin = (int) w->items [0].number;
            warnMax = (int) w->items [1].number;
        }
        const RiJson *c = p->Get ( "heat_curve" );
        if ( c && c->IsArray () && !c->items.empty () ) {
            std::vector< std::pair<double, double> > curve;
            for ( size_t i = 0; i < c->items.size (); ++i ) {
                const RiJson &pt = c->items [i];
                if ( pt.IsArray () && pt.items.size () == 2 && pt.items [0].IsNumber () && pt.items [1].IsNumber () )
                    curve.push_back ( std::make_pair ( pt.items [0].number, pt.items [1].number ) );
            }
            if ( !curve.empty () ) heatCurve = curve;
        }
    }
    const RiJson *a = root.Get ( "attackers" );
    if ( a && a->IsObject () ) {
        for ( int k = 0; k < RI_ATTACKER_COUNT; ++k ) {
            const RiJson *one = a->Get ( kAttackerNames [k] );
            if ( !one || !one->IsObject () ) continue;
            const RiJson *s = one->Get ( "strikes" );
            if ( s && s->IsObject () ) {
                for ( int i = 0; i < RI_STRIKE_COUNT; ++i ) weights [k][i] = (int) Num ( s->Get ( kStrikeNames [i] ), 0 );
            }
            if ( k == RI_ATTACKER_FEDS ) {
                fedsMinHeat = (int) Num ( one->Get ( "min_heat" ), fedsMinHeat );
                raidMinHeat = (int) Num ( one->Get ( "raid_min_heat" ), raidMinHeat );
            }
        }
    }
    const RiJson *r = root.Get ( "repair" );
    if ( r && r->IsObject () ) {
        repairFraction = Num ( r->Get ( "price_fraction" ), repairFraction );
        repairMinutes  = (int) Num ( r->Get ( "minutes" ), repairMinutes );
    }
    const RiJson *s = root.Get ( "strikes" );
    if ( s && s->IsObject () ) {
        intrusionMinutes    = (int) Num ( s->Get ( "intrusion_minutes" ), intrusionMinutes );
        backtraceHopMinutes = (int) Num ( s->Get ( "backtrace_hop_minutes" ), backtraceHopMinutes );
        frameDays           = (int) Num ( s->Get ( "frame_days" ), frameDays );
        bountyDays          = (int) Num ( s->Get ( "bounty_days" ), bountyDays );
        raidWarnMinutes     = (int) Num ( s->Get ( "raid_warning_minutes" ), raidWarnMinutes );
        const RiJson *f = s->Get ( "flood_hours" );
        if ( f && f->IsArray () && f->items.size () == 2 && f->items [0].IsNumber () && f->items [1].IsNumber () ) {
            floodHoursMin = (int) f->items [0].number;
            floodHoursMax = (int) f->items [1].number;
        }
    }
    const RiJson *h = root.Get ( "heat" );
    if ( h && h->IsObject () ) {
        heatDecayPerDay = Num ( h->Get ( "decay_per_day" ), heatDecayPerDay );
        const RiJson *t = h->Get ( "tiers" );
        if ( t && t->IsObject () ) {
            const char *names [3] = { "entry_heat", "decay_per_day", "floor_days" };
            double *dst [3] = { heatTiers.entry, heatTiers.decay, heatTiers.floorDays };
            for ( int k = 0; k < 3; ++k ) {
                const RiJson *a = t->Get ( names [k] );
                if ( !a || !a->IsArray () || a->items.size () != RI_HEAT_TIERS ) continue;
                bool good = true;
                for ( size_t i = 0; i < a->items.size (); ++i ) if ( !a->items [i].IsNumber () ) good = false;
                if ( !good ) continue;
                for ( int i = 0; i < RI_HEAT_TIERS; ++i ) dst [k][i + 1] = a->items [i].number;
            }
            const RiJson *c = t->Get ( "crimes" );
            if ( c && c->IsObject () ) {
                const RiJson *bank = c->Get ( "bank" );
                if ( bank && bank->IsObject () ) {
                    crimeBankFeds = (int) Num ( bank->Get ( "feds" ), crimeBankFeds );
                    crimeBankCorp = (int) Num ( bank->Get ( "corp" ), crimeBankCorp );
                }
                const RiJson *gov = c->Get ( "government" );
                if ( gov && gov->IsObject () ) crimeGovFeds = (int) Num ( gov->Get ( "feds" ), crimeGovFeds );
                const RiJson *named = c->Get ( "named" );
                if ( named && named->IsObject () ) {
                    crimeNamed.clear ();
                    for ( size_t i = 0; i < named->members.size (); ++i )
                        if ( named->members [i].second.IsNumber () )
                            crimeNamed.push_back ( std::make_pair ( named->members [i].first, (int) named->members [i].second.number ) );
                }
                crimeRepeatHeat = Num ( c->Get ( "repeat_heat" ), crimeRepeatHeat );
            }
            // Keep the tiers ordered and sane: entry heat ascending, nothing negative.
            for ( int i = 1; i <= RI_HEAT_TIERS; ++i ) {
                if ( heatTiers.decay [i] < 0.0 ) heatTiers.decay [i] = 0.0;
                if ( heatTiers.floorDays [i] < 0.0 ) heatTiers.floorDays [i] = 0.0;
                if ( heatTiers.entry [i] < 0.5 ) heatTiers.entry [i] = 0.5;
                if ( i > 1 && heatTiers.entry [i] <= heatTiers.entry [i - 1] ) heatTiers.entry [i] = heatTiers.entry [i - 1] + 1.0;
            }
        }
    }

    if ( warnMin < 1 ) warnMin = 1;
    if ( warnMax < warnMin ) warnMax = warnMin;
    if ( intrusionMinutes < 1 ) intrusionMinutes = 1;
    if ( backtraceHopMinutes < 1 ) backtraceHopMinutes = 1;
    if ( floodHoursMin < 1 ) floodHoursMin = 1;
    if ( floodHoursMax < floodHoursMin ) floodHoursMax = floodHoursMin;
}

// --- pacing ---------------------------------------------------------------------

double RiDefHeatCurve ( const RiDefConfig &cfg, double heat )
{
    const std::vector< std::pair<double, double> > &c = cfg.heatCurve;
    if ( c.empty () ) return 0.0;
    if ( heat <= c [0].first ) return heat < c [0].first ? 0.0 : c [0].second;
    for ( size_t i = 1; i < c.size (); ++i ) {
        if ( heat <= c [i].first ) {
            double span = c [i].first - c [i-1].first;
            double t = span > 0.0 ? ( heat - c [i-1].first ) / span : 1.0;
            return c [i-1].second + t * ( c [i].second - c [i-1].second );
        }
    }
    return c.back ().second;
}

double RiDefThreatChance ( const RiDefConfig &cfg, double heat, double aggression )
{
    double chance = cfg.baseRate * RiDefHeatCurve ( cfg, heat ) * aggression;
    return chance < 0.0 ? 0.0 : ( chance > 1.0 ? 1.0 : chance );
}

bool RiDefMayStartThreat ( const RiDefConfig &cfg, const RiDefPacing &p )
{
    if ( p.threatActive || p.tutorialRunning || p.revelationActive ) return false;
    if ( p.nowMinute - p.agentStartMinute < (long long) cfg.graceDays * 24 * 60 ) return false;
    if ( p.lastThreatEndMinute >= 0 ) {
        double cooldown = cfg.cooldownDays * 24.0 * 60.0 * ( p.cooldownKnob > 0.0 ? p.cooldownKnob : 1.0 );
        if ( (double) ( p.nowMinute - p.lastThreatEndMinute ) < cooldown ) return false;
    }
    return true;
}

int RiDefThreatLevel ( int heat )
{
    if ( heat < 15 ) return RI_THREATLEVEL_QUIET;
    if ( heat < 35 ) return RI_THREATLEVEL_RUMOURS;
    if ( heat < 60 ) return RI_THREATLEVEL_INTEREST;
    return RI_THREATLEVEL_HOSTILE;
}

int RiDefAttackerClass ( const char *heatkey )
{
    if ( !heatkey ) return -1;
    if ( strncmp ( heatkey, "agent:", 6 ) == 0 ) return RI_ATTACKER_AGENT;
    if ( strncmp ( heatkey, "corp:", 5 ) == 0 )  return RI_ATTACKER_CORP;
    if ( strcmp ( heatkey, "feds" ) == 0 )       return RI_ATTACKER_FEDS;
    return -1;
}

int RiDefPickAttacker ( const std::vector<double> &heats, int roll )
{
    double total = 0.0;
    for ( size_t i = 0; i < heats.size (); ++i ) if ( heats [i] > 0.0 ) total += heats [i];
    if ( total <= 0.0 ) return -1;
    if ( roll < 0 ) roll = -roll;
    double at = ( roll % 10000 ) / 10000.0 * total;
    for ( size_t i = 0; i < heats.size (); ++i ) {
        if ( heats [i] <= 0.0 ) continue;
        if ( at < heats [i] ) return (int) i;
        at -= heats [i];
    }
    return (int) heats.size () - 1;
}

int RiDefPickStrike ( const RiDefConfig &cfg, int attackerClass, const RiDefGatewayFacts &g, int roll )
{
    if ( attackerClass < 0 || attackerClass >= RI_ATTACKER_COUNT ) return RI_STRIKE_NONE;
    if ( attackerClass == RI_ATTACKER_FEDS && g.attackerHeat < cfg.fedsMinHeat ) return RI_STRIKE_NONE;

    int w [RI_STRIKE_COUNT];
    int total = 0;
    for ( int i = 0; i < RI_STRIKE_COUNT; ++i ) {
        w [i] = cfg.weights [attackerClass][i];
        if ( i == RI_STRIKE_FLOOD && g.modemSlowest ) w [i] = 0;
        if ( i == RI_STRIKE_INTRUSION && !g.hasLoot ) w [i] = 0;
        if ( i == RI_STRIKE_BACKTRACE && !g.hasRoute ) w [i] = 0;
        if ( i == RI_STRIKE_RAID && ( attackerClass != RI_ATTACKER_FEDS || g.attackerHeat < cfg.raidMinHeat ) ) w [i] = 0;
        if ( w [i] < 0 ) w [i] = 0;
        total += w [i];
    }
    if ( total <= 0 ) return RI_STRIKE_NONE;
    if ( roll < 0 ) roll = -roll;
    int at = roll % total;
    for ( int i = 0; i < RI_STRIKE_COUNT; ++i ) {
        if ( at < w [i] ) return i;
        at -= w [i];
    }
    return RI_STRIKE_NONE;
}

// --- warning --------------------------------------------------------------------

int RiDefWarningMinutes ( const RiDefConfig &cfg, double roll01, double warningKnob, bool intrusionMonitor )
{
    if ( roll01 < 0.0 ) roll01 = 0.0;
    if ( roll01 > 1.0 ) roll01 = 1.0;
    if ( warningKnob <= 0.0 ) warningKnob = 1.0;
    double minimum = cfg.warnMin * warningKnob;
    double rolled = cfg.warnMin + roll01 * ( cfg.warnMax - cfg.warnMin );
    double minutes = rolled > minimum ? rolled : minimum;
    if ( intrusionMonitor ) minutes *= 1.5;
    return (int) ( minutes + 0.5 );
}

int RiDefRaidWarningMinutes ( const RiDefConfig &cfg, int warningMinutes, double warningKnob )
{
    if ( warningKnob <= 0.0 ) warningKnob = 1.0;
    int minimum = (int) ( cfg.raidWarnMinutes * warningKnob + 0.5 );
    return warningMinutes > minimum ? warningMinutes : minimum;
}

bool RiDefRaidGoesAhead ( const RiDefConfig &cfg, int fedsHeat )
{
    return fedsHeat >= cfg.raidMinHeat;
}

int RiDefSignCount ( int signmask )
{
    int n = 0;
    for ( int bit = 1; bit <= RI_SIGN_LAST; bit <<= 1 ) if ( signmask & bit ) ++n;
    return n;
}

int RiDefNextSign ( int strike, int signmask )
{
    static const int normal [] = { RI_SIGN_PROBE, RI_SIGN_MAIL, RI_SIGN_INBOUND, 0 };
    static const int frame []  = { RI_SIGN_MAIL, RI_SIGN_PROBE, RI_SIGN_INBOUND, 0 };
    static const int bounty [] = { RI_SIGN_NOTICE, RI_SIGN_MAIL, RI_SIGN_PROBE, 0 };
    static const int raid []   = { RI_SIGN_MAIL, RI_SIGN_PROXIMITY, RI_SIGN_INBOUND, 0 };
    const int *order = strike == RI_STRIKE_FRAME ? frame : ( strike == RI_STRIKE_BOUNTY ? bounty : ( strike == RI_STRIKE_RAID ? raid : normal ) );
    for ( int i = 0; order [i]; ++i ) if ( !( signmask & order [i] ) ) return order [i];
    return 0;
}

int RiDefSignDueMinute ( int warningMinutes, int index )
{
    static const double at [] = { 0.10, 0.45, 0.80 };
    if ( index < 0 ) index = 0;
    if ( index > 2 ) index = 2;
    return (int) ( warningMinutes * at [index] );
}

bool RiDefStrikeAllowed ( int signmask, long long nowMinute, long long reconStartMinute, int warningMinutes )
{
    if ( RiDefSignCount ( signmask ) < 2 ) return false;
    return nowMinute - reconStartMinute >= warningMinutes;
}

long long RiDefStrikeTimeAfterJump ( long long strikeAt, long long previousNow, long long now, int jumpMinutes )
{
    if ( now - previousNow > jumpMinutes && strikeAt > previousNow && strikeAt <= now + 2 ) return now + 2;
    return strikeAt;
}

// --- damage ---------------------------------------------------------------------

double RiDefIntrusionSpeed ( int firewallTier )
{
    if ( firewallTier < 0 ) firewallTier = 0;
    if ( firewallTier > 3 ) firewallTier = 3;
    return 1.0 - 0.25 * firewallTier;
}

int RiDefIntrusionLosses ( double progress01 )
{
    if ( progress01 < 0.0 ) progress01 = 0.0;
    if ( progress01 > 1.0 ) progress01 = 1.0;
    return (int) ( progress01 * 4.0 + 1e-9 );
}

bool RiDefCanDisconnect ( int firewallTier )
{
    return firewallTier >= 1;
}

double RiDefFloodFactor ( int firewallTier, int filterVersion )
{
    if ( firewallTier >= 3 ) return 1.0;
    double effect = 0.5;                                // share of bandwidth lost
    if ( firewallTier == 2 ) effect *= 0.75;
    if ( filterVersion >= 2 )      effect *= 0.25;
    else if ( filterVersion == 1 ) effect *= 0.5;
    return 1.0 - effect;
}

int RiDefBacktraceWalk ( const std::vector<bool> &logPresent )
{
    for ( size_t i = 0; i < logPresent.size (); ++i ) if ( !logPresent [i] ) return (int) i;
    return -1;
}

int RiDefRepairCost ( const RiDefConfig &cfg, int shopPrice, bool backupArray )
{
    if ( backupArray || shopPrice <= 0 ) return 0;
    int cost = (int) ( shopPrice * cfg.repairFraction + 0.5 );
    return cost < 1 ? 1 : cost;
}

int RiDefCounterTraceLevel ( float version )
{
    if ( version >= 3.0f ) return 3;
    if ( version >= 2.0f ) return 2;
    return 1;
}
