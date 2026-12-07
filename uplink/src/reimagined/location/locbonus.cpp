// ReImagined: starting-location bonuses. See locbonus.h.
#include "stdafx.h"

#include <map>
#include <string>
#include <vector>

#include "app/globals.h"
#include "game/game.h"
#include "game/data/data.h"
#include "world/world.h"
#include "world/player.h"
#include "world/vlocation.h"
#include "world/company/company.h"

#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/difficulty/difficulty.h"
#include "reimagined/industry/industry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/missions/missionhooks.h"
#include "reimagined/location/locbonus.h"

#include "mmgr.h"

namespace {

struct PayRule { std::vector<std::string> industries, types; float mult; };
struct LocDef
{
    std::string city, title, payText, perkText;
    std::vector<PayRule> pay;
    std::map<std::string, float> stats;
};
std::vector<LocDef> g_defs;
bool g_loaded = false;

void Strings ( const RiJson *a, std::vector<std::string> &out )
{
    if ( !a || !a->IsArray () ) return;
    for ( size_t i = 0; i < a->items.size (); ++i ) if ( a->items [i].IsString () ) out.push_back ( a->items [i].string );
}

void FileFn ( const RiJson &root, const std::string &source, int, void * )
{
    const RiJson *list = root.Get ( "locations" );
    if ( !list || !list->IsArray () ) { printf ( "DATA : %s: needs a \"locations\" array\n", source.c_str () ); return; }
    for ( size_t i = 0; i < list->items.size (); ++i ) {
        const RiJson &e = list->items [i];
        std::string city = e.GetString ( "city", "" );
        if ( !e.IsObject () || city.empty () ) { printf ( "DATA : %s: location needs a \"city\"\n", source.c_str () ); continue; }
        for ( size_t j = 0; j < g_defs.size (); ++j ) if ( g_defs [j].city == city ) { g_defs.erase ( g_defs.begin () + j ); break; }
        if ( e.GetBool ( "remove", false ) ) continue;
        LocDef d;
        d.city = city;
        d.title = e.GetString ( "title", "" );
        d.payText = e.GetString ( "pay_text", "" );
        d.perkText = e.GetString ( "perk_text", "" );
        const RiJson *pay = e.Get ( "pay" );
        if ( pay && pay->IsArray () ) for ( size_t k = 0; k < pay->items.size (); ++k ) {
            PayRule r;
            const RiJson *m = pay->items [k].Get ( "mult" );
            r.mult = m && m->IsNumber () && m->number > 0 ? (float) m->number : 1.0f;
            Strings ( pay->items [k].Get ( "industries" ), r.industries );
            Strings ( pay->items [k].Get ( "types" ), r.types );
            d.pay.push_back ( r );
        }
        const RiJson *st = e.Get ( "stats" );
        if ( st && st->IsObject () ) for ( size_t k = 0; k < st->members.size (); ++k )
            if ( st->members [k].second.IsNumber () && st->members [k].second.number > 0 ) d.stats [st->members [k].first] = (float) st->members [k].second.number;
        g_defs.push_back ( d );
    }
}

const LocDef *Find ( const std::string &city )
{
    if ( !g_loaded ) { g_loaded = true; RiForEachDataFile ( "data/locbonus/", FileFn, NULL ); }
    for ( size_t i = 0; i < g_defs.size (); ++i ) if ( g_defs [i].city == city ) return &g_defs [i];
    return NULL;
}

bool TypeIs ( const std::string &name, int type )
{
    if ( name == "industrial" ) return type == COMPANYTYPE_INDUSTRIAL;
    if ( name == "commercial" ) return type == COMPANYTYPE_COMMERCIAL;
    if ( name == "financial" ) return type == COMPANYTYPE_FINANCIAL;
    if ( name == "academic" ) return type == COMPANYTYPE_ACADEMIC;
    if ( name == "government" ) return type == COMPANYTYPE_GOVERNMENT;
    return false;
}

float KnobScale ( const char *knob ) { return RiLocMult ( knob ); }

double LocPay ( const RiMissionOffer &o, Mission *, void * )
{
    const LocDef *d = Find ( RiLocCity () );
    if ( !d || !o.employer ) return 1.0;
    const char *ind = RiIndustryOf ( o.employer->name );
    double best = 1.0;
    for ( size_t i = 0; i < d->pay.size (); ++i ) {
        const PayRule &r = d->pay [i];
        bool hit = false;
        for ( size_t k = 0; k < r.industries.size () && !hit; ++k ) hit = ind && r.industries [k] == ind;
        for ( size_t k = 0; k < r.types.size () && !hit; ++k ) hit = TypeIs ( r.types [k], o.employer->TYPE );
        if ( hit && r.mult > best ) best = r.mult;        // rules do not stack inside one city
    }
    return best;
}
RiMissionHookRegistrar g_payHook ( "C6.location", NULL, LocPay, NULL );

struct Installer { Installer () { RiDiffAddScaleProvider ( KnobScale ); } };
Installer g_install;

} // namespace

std::string RiLocCity ()
{
    if ( !game || !game->GetWorld () || !game->GetWorld ()->GetPlayer () ) return "";
    Player *pl = game->GetWorld ()->GetPlayer ();
    if ( !pl->localhost [0] ) return "";
    VLocation *lh = game->GetWorld ()->GetVLocation ( pl->localhost );     // no assert: RiDiff is read before the world is complete
    if ( !lh ) return "";
    for ( int pass = 0; pass < 2; ++pass ) {
        int n = pass ? NUM_PHYSICALGATEWAYLOCATIONS_DEFCON : NUM_PHYSICALGATEWAYLOCATIONS;
        for ( int i = 0; i < n; ++i ) {
            const PhysicalGatewayLocation &p = pass ? PHYSICALGATEWAYLOCATIONS_DEFCON [i] : PHYSICALGATEWAYLOCATIONS [i];
            if ( p.x == lh->x && p.y == lh->y ) return p.city;
        }
    }
    return "";
}

float RiLocMult ( const char *key )
{
    if ( !key ) return 1.0f;
    const LocDef *d = Find ( RiLocCity () );
    if ( !d ) return 1.0f;
    std::map<std::string, float>::const_iterator it = d->stats.find ( key );
    return it == d->stats.end () ? 1.0f : it->second;
}

int RiLocScaleI ( const char *key, int value )
{
    float m = RiLocMult ( key );
    return m == 1.0f ? value : (int) ( value * m + 0.5f );
}

bool RiLocBonusParts ( const char *city, std::string &title, std::string &pay, std::string &perk )
{
    const LocDef *d = city ? Find ( city ) : NULL;
    if ( !d ) return false;
    std::string k = "reimagined.loc." + d->city + ".";
    title = UT ( ( k + "title" ).c_str (), d->title.c_str () );
    pay = UT ( ( k + "pay" ).c_str (), d->payText.c_str () );
    perk = UT ( ( k + "perk" ).c_str (), d->perkText.c_str () );
    return true;
}

std::string RiLocBonusText ( const char *city )
{
    const LocDef *d = city ? Find ( city ) : NULL;
    if ( !d ) return "";
    std::string k = "reimagined.loc." + d->city + ".";
    std::string s = UT ( ( k + "title" ).c_str (), d->title.c_str () );
    s += ": " + std::string ( UT ( ( k + "pay" ).c_str (), d->payText.c_str () ) ) + ". " + UT ( ( k + "perk" ).c_str (), d->perkText.c_str () ) + ".";
    return s;
}
