// ReImagined (Batch 4): economy pacing rules, see econrules.h.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "reimagined/economy/econrules.h"
#include "reimagined/data/rijson.h"

static double Clamp ( double v, double lo, double hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }

static const char *kLifeKeys [RI_ECON_LIFE_COUNT] = {
    "stable", "expanding", "defensive", "ruthless", "distressed", "investigated", "administration", "defunct"
};

RiEconTuning::RiEconTuning ()
{
    RiEconTuningDefaults ( *this );
}

const RiEmployerChainDef *RiEconTuning::FindChain ( const std::string &id ) const
{
    for ( size_t i = 0; i < chains.size (); ++i ) if ( chains [i].id == id ) return &chains [i];
    return NULL;
}

const RiFixerOfferDef *RiEconTuning::FindOffer ( const std::string &id ) const
{
    for ( size_t i = 0; i < offers.size (); ++i ) if ( offers [i].id == id ) return &offers [i];
    return NULL;
}

void RiEconTuningDefaults ( RiEconTuning &t )
{
    t.dueDays = 3;
    t.networkShare = 0.7;
    t.floodShieldMax = 0.75;

    t.plans.clear ();
    const RiLinePlan plans [] = {
        { "standard", "Standard line",          0, 1.0, 0.00, 1.00 },
        { "business", "Business line",        600, 1.3, 0.15, 0.90 },
        { "fibre",    "Fibre",               1800, 1.7, 0.25, 0.75 },
        { "backbone", "Dedicated backbone",  5000, 2.2, 0.35, 0.60 },
    };
    for ( size_t i = 0; i < sizeof ( plans ) / sizeof ( plans [0] ); ++i ) t.plans.push_back ( plans [i] );
    t.uplinks.clear ();
    const RiUplinkTier ups [] = { { 0, 0.0, 1.0 }, { 900, 0.25, 1.5 }, { 2400, 0.45, 2.0 } };
    for ( size_t i = 0; i < sizeof ( ups ) / sizeof ( ups [0] ); ++i ) t.uplinks.push_back ( ups [i] );

    t.fixerName = "Corvin Hale";
    t.fixerContact = "econ.fixer";
    t.offerEveryHours = 48;
    t.offerLifeHours = 48;
    t.ignoredBackoffMax = 1;
    t.quietFedHeat = 90;
    t.payCap = 1.5;
    t.cutDiscountPerJob = 0.005;
    t.cutDiscountMax = 0.05;
    t.tiers.clear ();
    const RiFixerTier tiers [] = { { "errands", 3, 1.45, 0.15 }, { "jobs", 6, 1.6, 0.15 }, { "specials", 9, 1.75, 0.15 } };
    for ( size_t i = 0; i < sizeof ( tiers ) / sizeof ( tiers [0] ); ++i ) t.tiers.push_back ( tiers [i] );
    t.offers.clear ();

    RiFrontTuning &f = t.fronts;
    f.stakeMin = 40000;
    f.setupFee = 5000;
    f.weeklyYield = 0.015;
    const double life [RI_ECON_LIFE_COUNT] = { 1.0, 1.25, 0.8, 0.9, 0.0, 0.4, 0.0, 0.0 };
    for ( int i = 0; i < RI_ECON_LIFE_COUNT; ++i ) f.life [i] = life [i];
    f.trendMin = 0.6;
    f.trendMax = 1.4;
    f.distressUpkeep = 0.004;
    f.adminUpkeep = 0.006;
    f.loseBelow = 0.5;
    f.launderFee = 0.07;
    f.launderDailyCap = 20000;
    f.launderSettleHours = 24;
    f.investigatedHeat = 6;
    f.regulatorRisk = 1.5;
    f.maxFronts = 3;
    f.shellCost = 120000;
    f.shellWeekly = 1500;
    f.shellLaunderFee = 0.05;
    f.shellLaunderDailyCap = 40000;
    f.shellNames.clear ();
    f.shellNames.push_back ( "Halvard Consulting" );

    t.chainCooldownDays = 10;
    t.chainDailyChance = 0.15;
    t.chains.clear ();

    t.pacingMidIncome = 12000;
    t.pacingMidPower = 424;
    t.pacingRichIncome = 50000;

    t.warnings.clear ();
}

// ---- merging -------------------------------------------------------------------------------------

static void Warn ( RiEconTuning &t, const std::string &source, int line, const std::string &what )
{
    char b [64];
    snprintf ( b, sizeof ( b ), " line %d: ", line );
    t.warnings.push_back ( source + b + what );
}

static double Num ( const RiJson &o, const char *key, double def )
{
    const RiJson *v = o.Get ( key );
    return v && v->IsNumber () ? v->number : def;
}

static std::string Str ( const RiJson &o, const char *key, const std::string &def )
{
    const RiJson *v = o.Get ( key );
    if ( !v ) return def;
    if ( v->IsString () ) return v->string;
    if ( v->IsArray () ) {          // a list of lines is joined with blank lines
        std::string s;
        for ( size_t i = 0; i < v->items.size (); ++i ) {
            if ( !v->items [i].IsString () ) continue;
            if ( !s.empty () ) s += "\n\n";
            s += v->items [i].string;
        }
        return s;
    }
    return def;
}

static void StrList ( const RiJson &o, const char *key, std::vector<std::string> &out )
{
    const RiJson *v = o.Get ( key );
    if ( !v ) return;
    out.clear ();
    if ( v->IsString () ) { out.push_back ( v->string ); return; }
    if ( !v->IsArray () ) return;
    for ( size_t i = 0; i < v->items.size (); ++i ) if ( v->items [i].IsString () ) out.push_back ( v->items [i].string );
}

static void MergeFixer ( RiEconTuning &t, const RiJson &f, const std::string &source )
{
    t.fixerName       = Str ( f, "name", t.fixerName );
    t.fixerContact    = Str ( f, "contact", t.fixerContact );
    t.offerEveryHours = (int) Num ( f, "offer_every_hours", t.offerEveryHours );
    t.offerLifeHours  = (int) Num ( f, "offer_life_hours", t.offerLifeHours );
    t.ignoredBackoffMax = (int) Num ( f, "ignored_backoff_max", t.ignoredBackoffMax );
    if ( t.ignoredBackoffMax < 1 ) t.ignoredBackoffMax = 1;
    t.quietFedHeat    = Num ( f, "quiet_fed_heat", t.quietFedHeat );
    t.payCap          = Num ( f, "pay_cap", t.payCap );
    t.cutDiscountPerJob = Num ( f, "cut_discount_per_job", t.cutDiscountPerJob );
    t.cutDiscountMax  = Num ( f, "cut_discount_max", t.cutDiscountMax );

    if ( const RiJson *tiers = f.Get ( "tiers" ) ) {
        if ( !tiers->IsArray () ) Warn ( t, source, tiers->line, "\"tiers\" must be a list" );
        else {
            t.tiers.clear ();
            for ( size_t i = 0; i < tiers->items.size (); ++i ) {
                const RiJson &r = tiers->items [i];
                if ( !r.IsObject () ) continue;
                RiFixerTier tier;
                tier.name   = Str ( r, "name", "" );
                tier.rating = (int) Num ( r, "rating", 0 );
                tier.pay    = Num ( r, "pay", 1.0 );
                tier.cut    = Clamp ( Num ( r, "cut", 0.15 ), 0.0, 0.9 );
                t.tiers.push_back ( tier );
            }
        }
    }

    if ( const RiJson *offers = f.Get ( "offers" ) ) {
        if ( !offers->IsArray () ) { Warn ( t, source, offers->line, "\"offers\" must be a list" ); return; }
        for ( size_t i = 0; i < offers->items.size (); ++i ) {
            const RiJson &r = offers->items [i];
            std::string id = r.IsObject () ? Str ( r, "id", "" ) : "";
            if ( id.empty () ) { Warn ( t, source, r.line, "fixer offer without an id" ); continue; }
            int at = -1;
            for ( size_t k = 0; k < t.offers.size (); ++k ) if ( t.offers [k].id == id ) at = (int) k;
            if ( r.GetBool ( "remove", false ) ) { if ( at >= 0 ) t.offers.erase ( t.offers.begin () + at ); continue; }
            RiFixerOfferDef o;
            if ( at >= 0 ) o = t.offers [at];
            else { o.id = id; o.tier = 1; o.weight = 1; o.pay = 1; o.hours = 0; o.dirty = 0; o.enabled = true; }
            o.entry   = Str ( r, "entry", o.entry );
            o.tier    = (int) Num ( r, "tier", o.tier );
            o.weight  = Num ( r, "weight", o.weight );
            o.pay     = Num ( r, "pay", o.pay );
            o.hours   = (int) Num ( r, "hours", o.hours );
            o.tool    = Str ( r, "tool", o.tool );
            o.dirty   = Clamp ( Num ( r, "dirty", o.dirty ), 0.0, 1.0 );
            o.pitch   = Str ( r, "pitch", o.pitch );
            o.enabled = r.GetBool ( "enabled", o.enabled );
            if ( o.entry.empty () ) { Warn ( t, source, r.line, "fixer offer \"" + id + "\" names no mission entry" ); continue; }
            if ( at >= 0 ) t.offers [at] = o; else t.offers.push_back ( o );
        }
    }
}

static void MergeFronts ( RiEconTuning &t, const RiJson &j )
{
    RiFrontTuning &f = t.fronts;
    f.stakeMin           = (int) Num ( j, "stake_min", f.stakeMin );
    f.setupFee           = (int) Num ( j, "setup_fee", f.setupFee );
    f.weeklyYield        = Num ( j, "weekly_yield", f.weeklyYield );
    f.trendMin           = Num ( j, "trend_min", f.trendMin );
    f.trendMax           = Num ( j, "trend_max", f.trendMax );
    f.distressUpkeep     = Num ( j, "distress_upkeep", f.distressUpkeep );
    f.adminUpkeep        = Num ( j, "admin_upkeep", f.adminUpkeep );
    f.loseBelow          = Num ( j, "lose_below", f.loseBelow );
    f.launderFee         = Num ( j, "launder_fee", f.launderFee );
    f.launderDailyCap    = (int) Num ( j, "launder_daily_cap", f.launderDailyCap );
    f.launderSettleHours = (int) Num ( j, "launder_settle_hours", f.launderSettleHours );
    f.investigatedHeat   = Num ( j, "investigated_heat", f.investigatedHeat );
    f.regulatorRisk      = Num ( j, "regulator_risk", f.regulatorRisk );
    f.maxFronts          = (int) Num ( j, "max_fronts", f.maxFronts );
    if ( const RiJson *life = j.Get ( "life" ) )
        for ( int i = 0; i < RI_ECON_LIFE_COUNT; ++i ) f.life [i] = Num ( *life, kLifeKeys [i], f.life [i] );
    if ( const RiJson *s = j.Get ( "shell" ) ) {
        f.shellCost            = (int) Num ( *s, "cost", f.shellCost );
        f.shellWeekly          = (int) Num ( *s, "weekly", f.shellWeekly );
        f.shellLaunderFee      = Num ( *s, "launder_fee", f.shellLaunderFee );
        f.shellLaunderDailyCap = (int) Num ( *s, "launder_daily_cap", f.shellLaunderDailyCap );
        StrList ( *s, "names", f.shellNames );
    }
}

static int EndType ( const std::string &s )
{
    if ( s == "betrayal" ) return RI_CHAIN_END_BETRAYAL;
    if ( s == "choice" )   return RI_CHAIN_END_CHOICE;
    return RI_CHAIN_END_LOYAL;
}

static void MergeChains ( RiEconTuning &t, const RiJson &list, const std::string &source )
{
    if ( !list.IsArray () ) { Warn ( t, source, list.line, "\"employer_chains\" must be a list" ); return; }
    for ( size_t i = 0; i < list.items.size (); ++i ) {
        const RiJson &r = list.items [i];
        std::string id = r.IsObject () ? Str ( r, "id", "" ) : "";
        if ( id.empty () ) { Warn ( t, source, r.line, "employer chain without an id" ); continue; }
        int at = -1;
        for ( size_t k = 0; k < t.chains.size (); ++k ) if ( t.chains [k].id == id ) at = (int) k;
        if ( r.GetBool ( "remove", false ) ) { if ( at >= 0 ) t.chains.erase ( t.chains.begin () + at ); continue; }

        RiEmployerChainDef d;
        if ( at >= 0 ) d = t.chains [at];
        else {
            d.id = id; d.ratingMin = 0; d.weight = 1; d.target = "rival"; d.hours = 96; d.payStep = 0.08;
            d.intelFrom = 2; d.codeFrom = 0; d.endType = RI_CHAIN_END_LOYAL; d.bonus = 0.5; d.betrayChance = 0;
            d.betrayHeat = 10; d.rivalPay = 2.0; d.rivalDirty = 1.0; d.rivalStanding = -40; d.enabled = true;
        }
        d.title     = Str ( r, "title", d.title.empty () ? id : d.title );
        d.flavor    = Str ( r, "flavor", d.flavor );
        d.character = Str ( r, "character", d.character );
        d.role      = Str ( r, "role", d.role );
        d.ratingMin = (int) Num ( r, "rating_min", d.ratingMin );
        d.weight    = Num ( r, "weight", d.weight );
        StrList ( r, "sectors", d.sectors );
        d.target    = Str ( r, "target", d.target );
        d.hours     = (int) Num ( r, "hours", d.hours );
        d.intro     = Str ( r, "intro", d.intro );
        StrList ( r, "praise", d.praise );
        d.enabled   = r.GetBool ( "enabled", d.enabled );
        d.source    = source;
        if ( const RiJson *tr = r.Get ( "trust" ) ) {
            d.payStep   = Num ( *tr, "pay_step", d.payStep );
            d.intelFrom = (int) Num ( *tr, "intel_from", d.intelFrom );
            d.codeFrom  = (int) Num ( *tr, "code_from", d.codeFrom );
        }
        if ( const RiJson *st = r.Get ( "stages" ) ) {
            if ( !st->IsArray () ) Warn ( t, source, st->line, "chain \"" + id + "\": \"stages\" must be a list" );
            else {
                d.stages.clear ();
                for ( size_t k = 0; k < st->items.size (); ++k ) {
                    const RiJson &s = st->items [k];
                    RiChainStageDef sd;
                    if ( s.IsString () ) { sd.kind = s.string; sd.pay = 1.0; }
                    else if ( s.IsObject () ) { sd.kind = Str ( s, "kind", "" ); sd.pay = Num ( s, "pay", 1.0 ); sd.brief = Str ( s, "brief", "" ); }
                    if ( sd.kind.empty () ) { Warn ( t, source, s.line, "chain \"" + id + "\": stage without a kind" ); continue; }
                    d.stages.push_back ( sd );
                }
            }
        }
        if ( const RiJson *e = r.Get ( "ending" ) ) {
            d.endType      = EndType ( Str ( *e, "type", "loyal" ) );
            d.bonus        = Num ( *e, "bonus", d.bonus );
            d.betrayChance = Clamp ( Num ( *e, "betray_chance", d.endType == RI_CHAIN_END_BETRAYAL ? 1.0 : 0.0 ), 0.0, 1.0 );
            d.betrayHeat   = Num ( *e, "betray_heat", d.betrayHeat );
            d.loyalText    = Str ( *e, "loyal", d.loyalText );
            d.betrayText   = Str ( *e, "betray", d.betrayText );
            if ( const RiJson *rv = e->Get ( "rival" ) ) {
                d.rivalKind     = Str ( *rv, "kind", d.rivalKind );
                d.rivalPay      = Num ( *rv, "pay", d.rivalPay );
                d.rivalDirty    = Clamp ( Num ( *rv, "dirty", d.rivalDirty ), 0.0, 1.0 );
                d.rivalPitch    = Str ( *rv, "pitch", d.rivalPitch );
                d.rivalText     = Str ( *rv, "reaction", d.rivalText );
                d.rivalStanding = Num ( *rv, "standing", d.rivalStanding );
            }
        }
        if ( d.stages.size () < 2 ) { Warn ( t, source, r.line, "chain \"" + id + "\" needs at least 2 stages" ); continue; }
        if ( d.endType == RI_CHAIN_END_CHOICE && d.rivalKind.empty () ) {
            Warn ( t, source, r.line, "chain \"" + id + "\": a choice ending needs \"rival\": { \"kind\": ... }" );
            d.endType = RI_CHAIN_END_LOYAL;
        }
        if ( at >= 0 ) t.chains [at] = d; else t.chains.push_back ( d );
    }
}

void RiEconTuningMerge ( RiEconTuning &t, const RiJson &root, const std::string &source )
{
    if ( !root.IsObject () ) { Warn ( t, source, root.line, "the file is not an object" ); return; }

    if ( const RiJson *b = root.Get ( "bills" ) ) {
        t.dueDays        = (int) Num ( *b, "due_days", t.dueDays );
        t.networkShare   = Clamp ( Num ( *b, "network_share", t.networkShare ), 0.0, 1.0 );
        t.floodShieldMax = Clamp ( Num ( *b, "flood_shield_max", t.floodShieldMax ), 0.0, 0.95 );
    }
    if ( const RiJson *p = root.Get ( "line_plans" ) ) {
        if ( !p->IsArray () || p->items.empty () ) Warn ( t, source, p->line, "\"line_plans\" must be a non-empty list" );
        else {
            t.plans.clear ();
            for ( size_t i = 0; i < p->items.size (); ++i ) {
                const RiJson &r = p->items [i];
                RiLinePlan lp;
                lp.id          = Str ( r, "id", "" );
                lp.name        = Str ( r, "name", lp.id );
                lp.weekly      = i == 0 ? 0 : (int) Num ( r, "weekly", 0 );      // the first plan is always free
                lp.speed       = Num ( r, "speed", 1.0 ) < 1.0 ? 1.0 : Num ( r, "speed", 1.0 );
                lp.floodShield = Clamp ( Num ( r, "flood_shield", 0 ), 0.0, 0.95 );
                lp.latency     = Clamp ( Num ( r, "latency", 1.0 ), 0.1, 1.0 );
                t.plans.push_back ( lp );
            }
        }
    }
    if ( const RiJson *u = root.Get ( "uplinks" ) ) {
        if ( !u->IsArray () || u->items.empty () ) Warn ( t, source, u->line, "\"uplinks\" must be a non-empty list" );
        else {
            t.uplinks.clear ();
            for ( size_t i = 0; i < u->items.size (); ++i ) {
                const RiJson &r = u->items [i];
                RiUplinkTier ut;
                ut.weekly      = i == 0 ? 0 : (int) Num ( r, "weekly", 0 );
                ut.floodShield = Clamp ( Num ( r, "flood_shield", 0 ), 0.0, 0.95 );
                ut.reroute     = Num ( r, "reroute", 1.0 ) < 1.0 ? 1.0 : Num ( r, "reroute", 1.0 );
                t.uplinks.push_back ( ut );
            }
        }
    }
    if ( const RiJson *f = root.Get ( "fixer" ) ) MergeFixer ( t, *f, source );
    if ( const RiJson *f = root.Get ( "fronts" ) ) MergeFronts ( t, *f );
    if ( const RiJson *c = root.Get ( "chains" ) ) {
        t.chainCooldownDays = (int) Num ( *c, "cooldown_days", t.chainCooldownDays );
        t.chainDailyChance  = Clamp ( Num ( *c, "daily_chance", t.chainDailyChance ), 0.0, 1.0 );
    }
    if ( const RiJson *c = root.Get ( "employer_chains" ) ) MergeChains ( t, *c, source );
    if ( const RiJson *p = root.Get ( "pacing" ) ) {
        t.pacingMidIncome = (int) Num ( *p, "mid_weekly_income", t.pacingMidIncome );
        t.pacingMidPower  = (int) Num ( *p, "mid_weekly_power", t.pacingMidPower );
        t.pacingRichIncome = (int) Num ( *p, "rich_weekly_income", t.pacingRichIncome );
    }
}

// ---- 4.1 ------------------------------------------------------------------------------------------

int RiEconClampPlan ( const RiEconTuning &t, int plan )
{
    int n = (int) t.plans.size ();
    return n <= 0 ? 0 : ( plan < 0 ? 0 : ( plan >= n ? n - 1 : plan ) );
}

int RiEconClampUplinks ( const RiEconTuning &t, int uplinks )
{
    int n = (int) t.uplinks.size ();
    return n <= 0 ? 0 : ( uplinks < 0 ? 0 : ( uplinks >= n ? n - 1 : uplinks ) );
}

int RiEconWeeklyLineCost ( const RiEconTuning &t, int plan, int uplinks, double knob )
{
    int cost = 0;
    if ( !t.plans.empty () )   cost += t.plans [RiEconClampPlan ( t, plan )].weekly;
    if ( !t.uplinks.empty () ) cost += t.uplinks [RiEconClampUplinks ( t, uplinks )].weekly;
    return (int) floor ( cost * ( knob < 0 ? 0 : knob ) + 0.5 );
}

void RiEconDegrade ( const RiEconTuning &t, int &plan, int &uplinks )
{
    plan = RiEconClampPlan ( t, plan );
    uplinks = RiEconClampUplinks ( t, uplinks );
    if ( uplinks > 0 ) --uplinks;
    else if ( plan > 0 ) --plan;
}

double RiEconCopyFactor ( const RiEconTuning &t, int plan )
{
    if ( t.plans.empty () ) return 1.0;
    double speed = t.plans [RiEconClampPlan ( t, plan )].speed;
    if ( speed <= 1.0 ) return 1.0;
    return ( 1.0 - t.networkShare ) + t.networkShare / speed;
}

double RiEconFloodFactor ( const RiEconTuning &t, int plan, int uplinks, double floodFactor )
{
    if ( floodFactor >= 1.0 ) return floodFactor;
    double a = t.plans.empty () ? 0 : t.plans [RiEconClampPlan ( t, plan )].floodShield;
    double b = t.uplinks.empty () ? 0 : t.uplinks [RiEconClampUplinks ( t, uplinks )].floodShield;
    double shield = Clamp ( 1.0 - ( 1.0 - a ) * ( 1.0 - b ), 0.0, t.floodShieldMax );
    return 1.0 - ( 1.0 - floodFactor ) * ( 1.0 - shield );
}

double RiEconLatencyFactor ( const RiEconTuning &t, int plan )
{
    return t.plans.empty () ? 1.0 : t.plans [RiEconClampPlan ( t, plan )].latency;
}

double RiEconRerouteFactor ( const RiEconTuning &t, int uplinks )
{
    return t.uplinks.empty () ? 1.0 : t.uplinks [RiEconClampUplinks ( t, uplinks )].reroute;
}

// ---- 4.2 ------------------------------------------------------------------------------------------

int RiFixerTierFor ( const RiEconTuning &t, int rating, double fedHeat )
{
    if ( fedHeat >= t.quietFedHeat ) return -1;
    int best = 0;
    for ( size_t i = 0; i < t.tiers.size (); ++i ) if ( rating >= t.tiers [i].rating ) best = (int) i + 1;
    return best;
}

double RiFixerCut ( const RiEconTuning &t, int tier, int jobsDone )
{
    if ( tier < 1 || tier > (int) t.tiers.size () ) return 0.0;
    double discount = Clamp ( jobsDone * t.cutDiscountPerJob, 0.0, t.cutDiscountMax );
    return Clamp ( t.tiers [tier - 1].cut - discount, 0.0, 0.9 );
}

double RiFixerNetPay ( const RiEconTuning &t, int tier, const RiFixerOfferDef &offer, int jobsDone )
{
    if ( tier < 1 || tier > (int) t.tiers.size () ) return 1.0;
    double gross = t.tiers [tier - 1].pay * ( offer.pay > 0 ? offer.pay : 1.0 );
    double net = gross * ( 1.0 - RiFixerCut ( t, tier, jobsDone ) );
    return Clamp ( net, 0.1, t.payCap );
}

int RiFixerPickOffer ( const RiEconTuning &t, int tier, double r )
{
    double total = 0;
    for ( size_t i = 0; i < t.offers.size (); ++i )
        if ( t.offers [i].enabled && t.offers [i].tier <= tier && t.offers [i].weight > 0 ) total += t.offers [i].weight;
    if ( total <= 0 ) return -1;
    double x = r * total;
    int last = -1;
    for ( size_t i = 0; i < t.offers.size (); ++i ) {
        if ( !t.offers [i].enabled || t.offers [i].tier > tier || t.offers [i].weight <= 0 ) continue;
        last = (int) i;
        if ( x < t.offers [i].weight ) return (int) i;
        x -= t.offers [i].weight;
    }
    return last;
}

// ---- 4.3 ------------------------------------------------------------------------------------------

double RiFrontHealth ( const RiEconTuning &t, int life, double price, double avg30 )
{
    if ( life < 0 || life >= RI_ECON_LIFE_COUNT ) return 0.0;
    double trend = avg30 > 0 && price > 0 ? Clamp ( price / avg30, t.fronts.trendMin, t.fronts.trendMax ) : 1.0;
    return t.fronts.life [life] * trend;
}

int RiFrontWeekly ( const RiEconTuning &t, int life, double stakeValue, double health )
{
    if ( stakeValue < 0 ) stakeValue = 0;
    if ( life == 4 /*distressed*/ )     return -(int) floor ( stakeValue * t.fronts.distressUpkeep + 0.5 );
    if ( life == 6 /*administration*/ ) return -(int) floor ( stakeValue * t.fronts.adminUpkeep + 0.5 );
    if ( health <= 0 ) return 0;
    return (int) floor ( stakeValue * t.fronts.weeklyYield * health + 0.5 );
}

int RiFrontStakeShares ( const RiEconTuning &t, double price )
{
    if ( price < 1.0 ) price = 1.0;
    return (int) ceil ( t.fronts.stakeMin / price );
}

long long RiFrontLaunderAllowance ( const RiEconTuning &t, bool shell, long long launderedToday, long long want )
{
    long long cap = shell ? t.fronts.shellLaunderDailyCap : t.fronts.launderDailyCap;
    long long room = cap - launderedToday;
    if ( room <= 0 || want <= 0 ) return 0;
    return want < room ? want : room;
}

long long RiFrontLaunderFee ( const RiEconTuning &t, bool shell, long long amount )
{
    double fee = shell ? t.fronts.shellLaunderFee : t.fronts.launderFee;
    return amount <= 0 ? 0 : (long long) ceil ( amount * fee - 1e-6 );
}

bool RiFrontLaunderBlocked ( int life )
{
    return life == 6 || life == 7;
}

// ---- 4.4 ------------------------------------------------------------------------------------------

double RiChainStagePay ( const RiEmployerChainDef &d, int stage )
{
    if ( stage < 0 ) stage = 0;
    double own = stage < (int) d.stages.size () ? d.stages [stage].pay : 1.0;
    return ( own > 0 ? own : 1.0 ) * ( 1.0 + d.payStep * stage );
}

int RiChainBonus ( const RiEmployerChainDef &d, long long paid )
{
    if ( paid <= 0 || d.bonus <= 0 ) return 0;
    long long b = (long long) floor ( paid * d.bonus / 100.0 ) * 100;     // whole hundreds
    return (int) ( b < 100 ? 100 : b );
}

bool RiChainEligible ( const RiEmployerChainDef &d, int rating )
{
    return d.enabled && d.weight > 0 && d.stages.size () >= 2 && rating >= d.ratingMin;
}

int RiChainPick ( const RiEconTuning &t, int rating, const std::vector<std::string> &done, double r )
{
    std::vector<int> ok;
    double total = 0;
    for ( size_t i = 0; i < t.chains.size (); ++i ) {
        const RiEmployerChainDef &d = t.chains [i];
        if ( !RiChainEligible ( d, rating ) ) continue;
        bool seen = false;
        for ( size_t k = 0; k < done.size () && !seen; ++k ) seen = done [k] == d.id;
        if ( seen ) continue;
        ok.push_back ( (int) i );
        total += d.weight;
    }
    if ( ok.empty () ) return -1;
    double x = r * total;
    for ( size_t i = 0; i < ok.size (); ++i ) {
        if ( x < t.chains [ok [i]].weight ) return ok [i];
        x -= t.chains [ok [i]].weight;
    }
    return ok.back ();
}

std::string RiEconFill ( const std::string &text, const std::vector< std::pair<std::string, std::string> > &vars )
{
    std::string out;
    out.reserve ( text.size () + 64 );
    for ( size_t i = 0; i < text.size (); ) {
        if ( text [i] == '{' ) {
            size_t end = text.find ( '}', i + 1 );
            if ( end != std::string::npos ) {
                std::string key = text.substr ( i + 1, end - i - 1 );
                bool found = false;
                for ( size_t k = 0; k < vars.size () && !found; ++k )
                    if ( vars [k].first == key ) { out += vars [k].second; found = true; }
                if ( found ) { i = end + 1; continue; }
            }
        }
        out += text [i++];
    }
    return out;
}
