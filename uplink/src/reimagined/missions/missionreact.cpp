// ReImagined (D2-c/B6 + living economy): see missionreact.h.

#include <stdio.h>
#include <string.h>

#include "world/company/company.h"

#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/missions/missionreact.h"
#include "reimagined/worldecon/worldecon.h"

#include "mmgr.h"

static int SectorMood ( const RiMarket &m, const RiWorldEcon &e, int sector )
{
    int total = 0, flush = 0, crunch = 0;
    for ( int i = 0; i < m.NumCompanies (); ++i ) {
        const RiMktCompany *c = m.GetCompany ( i );
        if ( !c || c->sector != sector || !c->IsTrading () ) continue;
        ++total;
        int s = e.Stress ( *c );
        if ( s == RI_ECO_FLUSH ) ++flush; else if ( s == RI_ECO_CRUNCH ) ++crunch;
    }
    if ( total < 3 ) return RI_WMOOD_STEADY;
    // The same thresholds as the sector news (worldecon.h): boom above half flush, slump from a third in a crunch.
    if ( crunch * 3 >= total ) return RI_WMOOD_SLUMP;
    if ( flush * 2 > total )   return RI_WMOOD_BOOM;
    return RI_WMOOD_STEADY;
}

RiMissionWorldView RiMissionViewOfName ( const char *name )
{
    RiMissionWorldView v;
    RiMarket &m = RiMarketGet ();
    const RiMktCompany *c = name ? m.Find ( name ) : NULL;
    if ( !c ) return v;
    RiWorldEcon &e = RiWorldEconGet ();
    int s = e.Stress ( *c );
    v.stress  = s == RI_ECO_FLUSH ? RI_WSTRESS_FLUSH : s == RI_ECO_TIGHT ? RI_WSTRESS_TIGHT : RI_WSTRESS_CRUNCH;
    v.life    = c->life < RI_LIFE_ADMINISTRATION ? c->life : RI_LIFE_DISTRESSED;
    v.mood    = SectorMood ( m, e, c->sector );
    v.state   = ( c->breachTimer > 0 ? RI_WSTATE_BREACH : 0 ) | ( c->scandalTimer > 0 ? RI_WSTATE_SCANDAL : 0 ) |
                ( c->takeoverTimer > 0 ? RI_WSTATE_TAKEOVER : 0 );
    v.budget  = e.ContractBudget ( c->name.c_str () );
    v.runway  = c->runway;
    return v;
}

RiMissionWorldView RiMissionViewOf ( Company *employer )
{
    return RiMissionViewOfName ( employer ? employer->name : NULL );
}

std::string RiMissionViewText ( const RiMissionWorldView &v )
{
    static const char *const stress [3] = { "flush", "tight", "crunch" };
    static const char *const mood [3]   = { "slump", "steady", "boom" };
    char buf [256];
    int si = v.stress == RI_WSTRESS_FLUSH ? 0 : v.stress == RI_WSTRESS_TIGHT ? 1 : 2;
    int mi = v.mood == RI_WMOOD_SLUMP ? 0 : v.mood == RI_WMOOD_STEADY ? 1 : 2;
    snprintf ( buf, sizeof ( buf ), "stress=%s life=%s sector=%s state=%s%s%s budget=%.0f runway=%.1f", stress [si],
               RiMarket::LifestyleName ( v.life ), mood [mi], v.state ? "" : "none",
               ( v.state & RI_WSTATE_BREACH ) ? "breach," : "", ( v.state & RI_WSTATE_SCANDAL ) ? "scandal," : "", v.budget, v.runway );
    std::string s = buf;
    for ( size_t i = 0; i < s.size (); ++i ) if ( s [i] >= 'A' && s [i] <= 'Z' ) s [i] = (char) ( s [i] + 32 );   // "Ruthless" -> "ruthless"
    if ( v.state & RI_WSTATE_TAKEOVER ) s += " takeover=1";
    return s;
}
