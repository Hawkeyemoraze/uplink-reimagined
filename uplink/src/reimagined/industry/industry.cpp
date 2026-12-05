// ReImagined (parody companies): industries, industry-driven contracts. See industry.h.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "app/globals.h"

#include "game/game.h"

#include "world/world.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "world/computer/databank.h"
#include "world/company/company.h"
#include "world/company/mission.h"
#include "world/generator/missiongenerator.h"
#include "world/generator/numbergenerator.h"

#include "reimagined/data/gamedata.h"
#include "reimagined/data/rijson.h"
#include "reimagined/industry/industry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/core/ids.h"
#include "reimagined/core/notifyregistry.h"
#include "reimagined/core/saveext.h"
#include "reimagined/market/market.h"
#include "reimagined/market/market_game.h"
#include "reimagined/market/market_ids.h"
#include "reimagined/missions/missionhooks.h"
#include "reimagined/missions/missiontwists.h"

#include "mmgr.h"

namespace {

struct Asset { std::string file, text; };
struct News  { std::string headline, body; };
struct Scandal { double shock; std::vector<News> stages; };

struct Industry
{
    std::string id, name, about, sector;
    std::map<std::string, double> bias;
    std::vector<Asset> assets;
    std::vector<std::string> client;
    std::vector<News> news;
    std::vector<Scandal> scandals;                       // multi-day stories, one stage every few days
    std::map<std::string, std::vector<News> > aftermath; // after the player's contract against it, by contract kind
};

Industry                            g_common;           // "common": scandals and aftermath any company can have

std::vector<Industry>               g_industries;
std::map<std::string, std::string>  g_company;          // company name -> industry id
std::vector<std::string>            g_companyOrder;
bool                                g_loaded = false;

void ReadStrings ( const RiJson *arr, std::vector<std::string> &out )
{
    if ( !arr || !arr->IsArray () ) return;
    for ( size_t i = 0; i < arr->items.size (); ++i )
        if ( arr->items [i].IsString () ) out.push_back ( RiUtf8ToLatin1 ( arr->items [i].string ) );
}

void ReadNewsList ( const RiJson *n, std::vector<News> &out )
{
    if ( !n || !n->IsArray () ) return;
    out.clear ();
    for ( size_t m = 0; m < n->items.size (); ++m ) {
        News ne;
        ne.headline = RiUtf8ToLatin1 ( n->items [m].GetString ( "headline", "" ) );
        ne.body     = RiUtf8ToLatin1 ( n->items [m].GetString ( "body", "" ) );
        if ( !ne.headline.empty () ) out.push_back ( ne );
    }
}

void ReadStories ( const RiJson &j, Industry &in )
{
    if ( const RiJson *sc = j.Get ( "scandals" ) ) {
        if ( sc->IsArray () ) {
            in.scandals.clear ();
            for ( size_t m = 0; m < sc->items.size (); ++m ) {
                Scandal s;
                const RiJson *sh = sc->items [m].Get ( "shock" );
                s.shock = sh && sh->IsNumber () ? sh->number : 0.5;
                ReadNewsList ( sc->items [m].Get ( "stages" ), s.stages );
                if ( !s.stages.empty () ) in.scandals.push_back ( s );
            }
        }
    }
    if ( const RiJson *af = j.Get ( "aftermath" ) ) {
        if ( af->IsObject () )
            for ( size_t m = 0; m < af->members.size (); ++m )
                ReadNewsList ( &af->members [m].second, in.aftermath [af->members [m].first] );
    }
}

void IndustryFile ( const RiJson &root, const std::string &source, int layer, void * )
{
    if ( const RiJson *common = root.Get ( "common" ) ) {
        g_common.id = "common";
        if ( common->IsObject () ) ReadStories ( *common, g_common );
    }
    const RiJson *list = root.Get ( "industries" );
    if ( !list || !list->IsArray () ) return;
    for ( size_t i = 0; i < list->items.size (); ++i ) {
        const RiJson &j = list->items [i];
        if ( !j.IsObject () ) continue;
        std::string id = j.GetString ( "id", "" );
        if ( id.empty () ) { printf ( "DATA : %s line %d: industry without an id (skipped)\n", source.c_str (), j.line ); continue; }

        size_t at = g_industries.size ();
        for ( size_t k = 0; k < g_industries.size (); ++k ) if ( g_industries [k].id == id ) at = k;
        if ( j.GetBool ( "remove", false ) ) { if ( at < g_industries.size () ) g_industries.erase ( g_industries.begin () + at ); continue; }
        if ( at == g_industries.size () ) { g_industries.push_back ( Industry () ); g_industries [at].id = id; }
        Industry &in = g_industries [at];

        if ( j.Has ( "name" ) )   in.name   = RiUtf8ToLatin1 ( j.GetString ( "name", "" ) );
        if ( j.Has ( "about" ) )  in.about  = RiUtf8ToLatin1 ( j.GetString ( "about", "" ) );
        if ( j.Has ( "sector" ) ) in.sector = j.GetString ( "sector", "" );

        if ( const RiJson *b = j.Get ( "bias" ) ) {
            if ( b->IsObject () )
                for ( size_t m = 0; m < b->members.size (); ++m )
                    if ( b->members [m].second.IsNumber () ) in.bias [b->members [m].first] = b->members [m].second.number;
        }
        if ( const RiJson *a = j.Get ( "assets" ) ) {
            if ( a->IsArray () ) {
                in.assets.clear ();
                for ( size_t m = 0; m < a->items.size (); ++m ) {
                    Asset as;
                    as.file = a->items [m].GetString ( "file", "" );
                    as.text = RiUtf8ToLatin1 ( a->items [m].GetString ( "text", "" ) );
                    if ( !as.file.empty () && !as.text.empty () && as.file.size () < 40 ) in.assets.push_back ( as );
                }
            }
        }
        if ( const RiJson *c = j.Get ( "client" ) ) { in.client.clear (); ReadStrings ( c, in.client ); }
        ReadNewsList ( j.Get ( "news" ), in.news );
        ReadStories ( j, in );
    }
}

void CompanyFile ( const RiJson &root, const std::string &source, int layer, void * )
{
    const RiJson *list = root.Get ( "companies" );
    if ( !list || !list->IsArray () ) return;
    for ( size_t i = 0; i < list->items.size (); ++i ) {
        const RiJson &j = list->items [i];
        if ( !j.IsObject () || !j.Has ( "industry" ) ) continue;
        std::string name = RiUtf8ToLatin1 ( j.GetString ( "name", "" ) );
        if ( name.empty () ) continue;
        if ( g_company.find ( name ) == g_company.end () ) g_companyOrder.push_back ( name );
        g_company [name] = j.GetString ( "industry", "" );
    }
}

void Load ()
{
    if ( g_loaded ) return;
    g_loaded = true;
    RiForEachDataFile ( "data/industries/", IndustryFile, NULL );
    RiForEachDataFile ( "data/companies/",  CompanyFile,  NULL );
}

const Industry *Find ( const char *id )
{
    Load ();
    if ( !id ) return NULL;
    for ( size_t i = 0; i < g_industries.size (); ++i ) if ( g_industries [i].id == id ) return &g_industries [i];
    return NULL;
}

const Industry *OfCompany ( const char *company )
{
    Load ();
    if ( !company ) return NULL;
    std::map<std::string, std::string>::const_iterator it = g_company.find ( company );
    return it == g_company.end () ? NULL : Find ( it->second.c_str () );
}

// Locale-aware text from the data: key is built from the industry id.
const char *Tr ( const Industry &in, const char *what, size_t index, const std::string &english )
{
    char key [128];
    snprintf ( key, sizeof ( key ), "industry.%s.%s.%d", in.id.c_str (), what, (int) index );
    return UT ( key, english.c_str () );
}

std::string Fill ( const std::string &tmpl, const char *company, const char *industry, const char *asset, const char *ceo = NULL )
{
    std::string out;
    for ( size_t i = 0; i < tmpl.size (); ) {
        if ( tmpl [i] == '{' ) {
            size_t e = tmpl.find ( '}', i );
            if ( e != std::string::npos ) {
                std::string t = tmpl.substr ( i + 1, e - i - 1 );
                const char *v = t == "company" ? company : t == "industry" ? industry : t == "asset" ? asset : t == "ceo" ? ceo : NULL;
                if ( v ) { out += v; i = e + 1; continue; }
            }
        }
        out += tmpl [i++];
    }
    return out;
}

std::string Lower ( const std::string &s )
{
    std::string r = s;
    for ( size_t i = 0; i < r.size (); ++i ) if ( r [i] >= 'A' && r [i] <= 'Z' ) r [i] = (char) ( r [i] + 32 );
    return r;
}

int SectorFromName ( const std::string &name )
{
    std::string n = Lower ( name );
    for ( int s = 0; s < RI_SECTOR_COUNT; ++s )
        if ( Lower ( RiMarket::SectorName ( s ) ) == n ) return s;
    if ( n == "tech" ) return RI_SECTOR_TECH;
    return -1;
}

} // namespace

// ---- queries -------------------------------------------------------------------

const char *RiIndustryOf ( const char *companyname )
{
    const Industry *in = OfCompany ( companyname );
    return in ? in->id.c_str () : "";
}

int RiIndustryAssetCount ( const char *companyname )
{
    const Industry *in = OfCompany ( companyname );
    return in ? (int) in->assets.size () : 0;
}

const char *RiIndustryAssetFile ( const char *companyname, int index )
{
    const Industry *in = OfCompany ( companyname );
    return in && index >= 0 && index < (int) in->assets.size () ? in->assets [index].file.c_str () : "";
}

const char *RiIndustryNameOf ( const char *companyname )
{
    const Industry *in = OfCompany ( companyname );
    return in ? Tr ( *in, "name", 0, in->name ) : "";
}

const char *RiIndustryAboutOf ( const char *companyname )
{
    const Industry *in = OfCompany ( companyname );
    return in ? Tr ( *in, "about", 0, in->about ) : "";
}

int RiIndustrySectorOf ( const char *companyname )
{
    const Industry *in = OfCompany ( companyname );
    return in ? SectorFromName ( in->sector ) : -1;
}

int RiIndustryCount ()        { Load (); return (int) g_industries.size (); }
int RiIndustryCompanyCount () { Load (); return (int) g_company.size (); }

int RiIndustryMemberCount ( const char *industryid )
{
    Load ();
    int n = 0;
    for ( size_t i = 0; i < g_companyOrder.size (); ++i ) if ( g_company [g_companyOrder [i]] == ( industryid ? industryid : "" ) ) ++n;
    return n;
}

const char *RiIndustryMember ( const char *industryid, int index )
{
    Load ();
    int n = 0;
    for ( size_t i = 0; i < g_companyOrder.size (); ++i )
        if ( g_company [g_companyOrder [i]] == ( industryid ? industryid : "" ) && n++ == index ) return g_companyOrder [i].c_str ();
    return NULL;
}

bool RiIndustryRandomNews ( const char *companyname, std::string &headline, std::string &body )
{
    const Industry *in = OfCompany ( companyname );
    if ( !in || in->news.empty () ) return false;
    size_t k = (size_t) NumberGenerator::RandomNumber ( (int) in->news.size () );
    const char *nm = RiIndustryNameOf ( companyname );
    std::string lowname = Lower ( nm );
    headline = Fill ( Tr ( *in, "news.headline", k, in->news [k].headline ), companyname, lowname.c_str (), "" );
    body     = Fill ( Tr ( *in, "news.body",     k, in->news [k].body ),     companyname, lowname.c_str (), "" );
    return true;
}

extern int ( *g_riIndustrySectorHook ) ( const char *name );
static struct IndustrySectorHookInstaller { IndustrySectorHookInstaller () { g_riIndustrySectorHook = RiIndustrySectorOf; } } s_sectorHook;

// ---- contracts: who posts what ---------------------------------------------------

// An oil company posts more clean-up (and cover-up) jobs, a chipmaker more design theft, ...
static double IndustryWeight ( const RiMissionOffer &o, void * )
{
    const Industry *in = o.employer ? OfCompany ( o.employer->name ) : NULL;
    if ( !in || !o.id ) return 1.0;
    std::map<std::string, double>::const_iterator it = in->bias.find ( o.id );
    if ( it == in->bias.end () ) return 1.0;
    return it->second < 0.0 ? 0.0 : it->second;
}
static RiMissionHookRegistrar s_industryWeights ( "industry.weights", IndustryWeight, NULL, NULL );

// ---- contracts: what the text says -----------------------------------------------

static Computer *TargetOf ( Mission *m )
{
    if ( !m || m->links.Size () < 1 ) return NULL;
    char *ip = m->links.GetData ( 0 );
    VLocation *vl = ip ? game->GetWorld ()->GetVLocation ( ip ) : NULL;
    return vl ? game->GetWorld ()->GetComputer ( vl->computer ) : NULL;
}

static void ReplaceAll ( std::string &s, const std::string &from, const std::string &to )
{
    if ( from.empty () ) return;
    for ( size_t p = s.find ( from ); p != std::string::npos; p = s.find ( from, p + to.size () ) ) s.replace ( p, from.size (), to );
}

// Gives the file a theme: "GPU_DieLayouts_412" instead of "Nov-data-12345", and says what it is.
static bool ThemeFile ( Mission *m, Computer *target, const Industry &tin, const Asset &asset )
{
    if ( m->TYPE != MISSION_STEALFILE && m->TYPE != MISSION_DESTROYFILE ) return false;
    if ( !m->completionB [0] ) return false;
    Data *d = target->databank.GetData ( m->completionB );
    if ( !d ) return false;                                 // "all files" contracts have no single file

    char title [SIZE_DATA_TITLE];
    snprintf ( title, sizeof ( title ), "%s_%d", asset.file.c_str (), 100 + NumberGenerator::RandomNumber ( 900 ) );
    if ( target->databank.GetData ( title ) ) return false;

    std::string oldtitle = m->completionB;
    d->SetTitle ( title );
    UplinkStrncpy ( m->completionB, title, sizeof ( m->completionB ) );
    if ( m->GetFullDetails () ) {
        std::string f = m->GetFullDetails ();
        ReplaceAll ( f, "FILENAME: " + oldtitle, std::string ( "FILENAME: " ) + title );
        m->SetFullDetails ( (char *) f.c_str () );
    }
    return true;
}

static void OnMissionPosted ( const RiMissionEventInfo &e, void * )
{
    if ( e.event != RI_MISSION_POSTED || !e.mission ) return;
    Mission *m = e.mission;

    const Industry *emp = OfCompany ( e.employer );
    Computer *target = TargetOf ( m );
    const Industry *tin = target ? OfCompany ( target->companyname ) : NULL;
    if ( !emp && !tin ) return;

    std::string fullnote;
    char buf [512];

    // What the target holds: the contract title and the file name say it.
    if ( tin && !tin->assets.empty () && target ) {
        size_t k = (size_t) NumberGenerator::RandomNumber ( (int) tin->assets.size () );
        const Asset &asset = tin->assets [k];
        const char *text = Tr ( *tin, "asset", k, asset.text );

        bool themed = ThemeFile ( m, target, *tin, asset );
        if ( themed ) {
            const char *tmpl = m->TYPE == MISSION_STEALFILE
                ? UT ( "industry.desc.steal",   "Steal {1} from {2}" )
                : UT ( "industry.desc.destroy", "Destroy {1} held by {2}" );
            UtFormat ( buf, sizeof ( buf ), tmpl, text, target->companyname );

            // keep a prefix added by a twist or a chain ("URGENT: ", "STAGE 1/2: "); the game's own titles have no colon
            std::string desc = buf;
            const char *colon = strstr ( m->description, ": " );
            if ( colon && colon - m->description < 24 ) desc = std::string ( m->description, colon + 2 - m->description ) + desc;
            RiMissionSetDescription ( m, desc.c_str () );
        }

        const char *ind = RiIndustryNameOf ( target->companyname );
        UtFormat ( buf, sizeof ( buf ), UT ( "industry.note.target", "TARGET: {1}, in the {2} business. It is believed to hold {3}." ),
                   target->companyname, Lower ( ind ).c_str (), text );
        fullnote += buf;
    }

    // What the employer says.
    if ( emp && !emp->client.empty () ) {
        size_t k = (size_t) NumberGenerator::RandomNumber ( (int) emp->client.size () );
        UtFormat ( buf, sizeof ( buf ), UT ( "industry.note.client", "{1} says: \"{2}\"" ), e.employer, Tr ( *emp, "client", k, emp->client [k] ) );
        if ( !fullnote.empty () ) fullnote += "\n\n";
        fullnote += buf;
        RiMissionAddNote ( m, buf, fullnote.c_str () );
    }
    else if ( !fullnote.empty () ) RiMissionAddNote ( m, NULL, fullnote.c_str () );
}
static RiMissionObserverRegistrar s_industryText ( "industry.text", OnMissionPosted, NULL );

// ---- news ---------------------------------------------------------------------------
//
// Three kinds of story, all in the voice of the company's industry:
//   - everyday satire (about every third day)
//   - scandals: a story about a company's (fictional) chief executive that runs over a week
//     or two, one stage every few days, and knocks the share price
//   - aftermath: a day or two after the player completes a contract against a company,
//     the press gets hold of it
// Stories waiting to be posted are saved ("IND.news"), so an arc survives save/load.

#define RI_NOTIFY_INDUSTRY_NEWS     ( RI_NOTIFYTYPE_FIRST ( RI_SLOT_INDUSTRY ) + 0 )
#define RI_INDUSTRY_NEWS_VERSION    1
#define RI_INDUSTRY_MAX_PENDING     64
#define RI_INDUSTRY_MAX_SCANDALS    2       // arcs running at once

struct PendingNews
{
    long long   day;            // post on or after this game day
    std::string company, headline, body;
    int         shock;          // RiShockKind, or -1 for none
    double      severity;
    int         arc;            // scandal arc id (0 = not part of one)
};

static std::vector<PendingNews> g_pending;
static int g_nextArc = 1;

static long long Today () { return RiMarketHourNow () / 24; }

static std::string CeoOf ( const char *company )
{
    Company *c = game && game->GetWorld () ? game->GetWorld ()->GetCompany ( (char *) company ) : NULL;
    if ( c && c->boss [0] ) return c->boss;
    return UT ( "industry.news.ceo_unknown", "its chief executive" );
}

static void Queue ( long long day, const char *company, const std::string &h, const std::string &b, int shock, double sev, int arc )
{
    if ( g_pending.size () >= RI_INDUSTRY_MAX_PENDING ) return;
    PendingNews p = { day, company ? company : "", h, b, shock, sev, arc };
    g_pending.push_back ( p );
}

static int RunningArcs ()
{
    std::vector<int> arcs;
    for ( size_t i = 0; i < g_pending.size (); ++i )
        if ( g_pending [i].arc && std::find ( arcs.begin (), arcs.end (), g_pending [i].arc ) == arcs.end () ) arcs.push_back ( g_pending [i].arc );
    return (int) arcs.size ();
}

static bool CompanyArcRunning ( const std::string &company )
{
    for ( size_t i = 0; i < g_pending.size (); ++i ) if ( g_pending [i].arc && g_pending [i].company == company ) return true;
    return false;
}

static void PostDue ( long long today )
{
    std::vector<PendingNews> keep;
    for ( size_t i = 0; i < g_pending.size (); ++i ) {
        const PendingNews &p = g_pending [i];
        if ( p.day > today ) { keep.push_back ( p ); continue; }
        if ( !p.company.empty () && !game->GetWorld ()->GetCompany ( (char *) p.company.c_str () ) ) continue;    // gone
        RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, p.company.empty () ? NULL : p.company.c_str (), p.headline, p.body );
        RiMarket &market = RiMarketGet ();
        if ( p.shock >= 0 && market.IsSeeded () ) market.ApplyShock ( p.company.c_str (), p.shock, p.severity );
    }
    g_pending.swap ( keep );
}

// Builds every stage of a scandal now and queues them a few days apart.
static bool StartScandal ( const std::string &company, long long today )
{
    const Industry *in = OfCompany ( company.c_str () );
    if ( !in || CompanyArcRunning ( company ) ) return false;
    bool own = !in->scandals.empty () && ( g_common.scandals.empty () || NumberGenerator::RandomNumber ( 2 ) == 0 );
    const Industry &src = own ? *in : g_common;
    if ( src.scandals.empty () ) return false;
    size_t k = (size_t) NumberGenerator::RandomNumber ( (int) src.scandals.size () );
    const Scandal &sc = src.scandals [k];

    std::string ceo = CeoOf ( company.c_str () );
    std::string ind = Lower ( RiIndustryNameOf ( company.c_str () ) );
    int arc = g_nextArc++;
    long long day = today;
    for ( size_t st = 0; st < sc.stages.size (); ++st ) {
        char what [48];
        snprintf ( what, sizeof ( what ), "scandal.%d.%d.headline", (int) k, (int) st );
        std::string h = Fill ( Tr ( src, what, 0, sc.stages [st].headline ), company.c_str (), ind.c_str (), "", ceo.c_str () );
        snprintf ( what, sizeof ( what ), "scandal.%d.%d.body", (int) k, (int) st );
        std::string b = Fill ( Tr ( src, what, 0, sc.stages [st].body ), company.c_str (), ind.c_str (), "", ceo.c_str () );
        // the first stage hurts most; the last one is usually a recovery
        bool last = st + 1 == sc.stages.size () && st > 0;
        int shock = last ? RI_SHOCK_GOOD_NEWS : RI_SHOCK_BAD_NEWS;
        double sev = last ? sc.shock * 0.4 : ( st == 0 ? sc.shock : sc.shock * 0.5 );
        Queue ( day, company.c_str (), h, b, shock, sev, arc );
        day += 2 + NumberGenerator::RandomNumber ( 4 );
    }
    return true;
}

static const std::string *RandomCompany ()
{
    Load ();
    for ( int tries = 0; tries < 8 && !g_companyOrder.empty (); ++tries ) {
        const std::string &name = g_companyOrder [(size_t) NumberGenerator::RandomNumber ( (int) g_companyOrder.size () )];
        if ( game->GetWorld ()->GetCompany ( (char *) name.c_str () ) ) return &name;
    }
    return NULL;
}

static void DailyIndustryNews ()
{
    if ( !game || !game->GetWorld () ) return;
    long long today = Today ();
    PostDue ( today );

    // Everyday satire, about every third day.
    if ( NumberGenerator::RandomNumber ( 100 ) < 33 ) {
        const std::string *name = RandomCompany ();
        std::string headline, body;
        if ( name && RiIndustryRandomNews ( name->c_str (), headline, body ) )
            RiMarketPostNews ( RI_NEWS_MARKET_COMPANY, name->c_str (), headline, body );
    }

    // A new scandal about once every eight days.
    if ( RunningArcs () < RI_INDUSTRY_MAX_SCANDALS && NumberGenerator::RandomNumber ( 100 ) < 12 ) {
        const std::string *name = RandomCompany ();
        if ( name && StartScandal ( *name, today ) ) PostDue ( today );
    }
}
RI_REGISTER_NOTIFICATION ( RI_NOTIFY_INDUSTRY_NEWS, "Industry news", DailyIndustryNews, 24 * 60 );

static const char *KindKey ( int TYPE )
{
    switch ( TYPE ) {
        case MISSION_STEALFILE:      return "stealfile";
        case MISSION_DESTROYFILE:    return "destroyfile";
        case MISSION_CHANGEDATA:     return "changedata";
        case MISSION_FINDDATA:       return "finddata";
        case MISSION_REMOVECOMPUTER: return "removecomputer";
        case MISSION_CHANGEACCOUNT:  return "changeaccount";
        case MISSION_FRAMEUSER:      return "frameuser";
    }
    return "default";
}

static const std::vector<News> *AftermathFor ( const Industry &in, const char *key, const Industry **src )
{
    std::map<std::string, std::vector<News> >::const_iterator it = in.aftermath.find ( key );
    if ( it != in.aftermath.end () && !it->second.empty () ) { *src = &in; return &it->second; }
    return NULL;
}

// The player finished a job against a company: the press hears about it a day or two later.
static void OnMissionCompleted ( const RiMissionEventInfo &e, void * )
{
    if ( e.event != RI_MISSION_COMPLETED || !e.mission ) return;
    Mission *m = e.mission;
    Computer *target = TargetOf ( m );
    if ( !target ) return;
    const Industry *in = OfCompany ( target->companyname );
    if ( !in ) return;

    const char *key = KindKey ( m->TYPE );
    bool fileJob = m->TYPE == MISSION_STEALFILE || m->TYPE == MISSION_DESTROYFILE;
    if ( !fileJob && NumberGenerator::RandomNumber ( 100 ) >= 60 ) return;

    const Industry *src = NULL;
    const std::vector<News> *list = AftermathFor ( *in, key, &src );
    if ( !list ) list = AftermathFor ( g_common, key, &src );
    if ( !list ) list = AftermathFor ( *in, "default", &src );
    if ( !list ) list = AftermathFor ( g_common, "default", &src );
    if ( !list ) return;
    size_t k = (size_t) NumberGenerator::RandomNumber ( (int) list->size () );

    // What was taken: the themed file if there was one, otherwise something the industry holds.
    std::string asset = UT ( "industry.news.asset_unknown", "sensitive files" );
    size_t ai = in->assets.size ();
    for ( size_t i = 0; i < in->assets.size (); ++i )
        if ( strncmp ( m->completionB, in->assets [i].file.c_str (), in->assets [i].file.size () ) == 0 ) ai = i;
    if ( ai == in->assets.size () && !in->assets.empty () ) ai = (size_t) NumberGenerator::RandomNumber ( (int) in->assets.size () );
    if ( ai < in->assets.size () ) asset = Tr ( *in, "asset", ai, in->assets [ai].text );

    std::string ceo = CeoOf ( target->companyname );
    std::string ind = Lower ( RiIndustryNameOf ( target->companyname ) );
    char what [64];
    snprintf ( what, sizeof ( what ), "aftermath.%s.headline", key );
    std::string h = Fill ( Tr ( *src, what, k, (*list) [k].headline ), target->companyname, ind.c_str (), asset.c_str (), ceo.c_str () );
    snprintf ( what, sizeof ( what ), "aftermath.%s.body", key );
    std::string b = Fill ( Tr ( *src, what, k, (*list) [k].body ), target->companyname, ind.c_str (), asset.c_str (), ceo.c_str () );
    Queue ( Today () + 1 + NumberGenerator::RandomNumber ( 2 ), target->companyname, h, b, -1, 0.0, 0 );    // the market already reacts to the hack
}
static RiMissionObserverRegistrar s_industryAftermath ( "industry.aftermath", OnMissionCompleted, NULL );

// ---- save --------------------------------------------------------------------------

static void WriteStr ( FILE *f, const std::string &s )
{
    int n = (int) s.size ();
    fwrite ( &n, sizeof ( n ), 1, f );
    if ( n ) fwrite ( s.data (), 1, n, f );
}

static bool ReadStr ( FILE *f, std::string &s )
{
    int n = 0;
    if ( fread ( &n, sizeof ( n ), 1, f ) != 1 || n < 0 || n > 4096 ) return false;
    s.resize ( n );
    return n == 0 || fread ( &s [0], 1, n, f ) == (size_t) n;
}

static void News_Save ( FILE *f )
{
    int n = (int) g_pending.size ();
    fwrite ( &g_nextArc, sizeof ( int ), 1, f );
    fwrite ( &n, sizeof ( int ), 1, f );
    for ( size_t i = 0; i < g_pending.size (); ++i ) {
        const PendingNews &p = g_pending [i];
        fwrite ( &p.day, sizeof ( p.day ), 1, f );
        WriteStr ( f, p.company ); WriteStr ( f, p.headline ); WriteStr ( f, p.body );
        fwrite ( &p.shock, sizeof ( int ), 1, f );
        fwrite ( &p.severity, sizeof ( double ), 1, f );
        fwrite ( &p.arc, sizeof ( int ), 1, f );
    }
}

static bool News_Load ( FILE *f, int )
{
    g_pending.clear ();
    int n = 0;
    if ( fread ( &g_nextArc, sizeof ( int ), 1, f ) != 1 || fread ( &n, sizeof ( int ), 1, f ) != 1 ) return false;
    if ( n < 0 || n > RI_INDUSTRY_MAX_PENDING ) return false;
    for ( int i = 0; i < n; ++i ) {
        PendingNews p;
        if ( fread ( &p.day, sizeof ( p.day ), 1, f ) != 1 ) return false;
        if ( !ReadStr ( f, p.company ) || !ReadStr ( f, p.headline ) || !ReadStr ( f, p.body ) ) return false;
        if ( fread ( &p.shock, sizeof ( int ), 1, f ) != 1 || fread ( &p.severity, sizeof ( double ), 1, f ) != 1 ||
             fread ( &p.arc, sizeof ( int ), 1, f ) != 1 ) return false;
        g_pending.push_back ( p );
    }
    return true;
}

static void News_Reset () { g_pending.clear (); g_nextArc = 1; }

RI_REGISTER_SAVE_EXTENSION ( "IND.news", RI_INDUSTRY_NEWS_VERSION, News_Save, News_Load, News_Reset );

int  RiIndustryPendingNews () { return (int) g_pending.size (); }

bool RiIndustryForceScandal ( const char *companyname )
{
    if ( !companyname ) return false;
    long long today = Today ();
    if ( !StartScandal ( companyname, today ) ) return false;
    PostDue ( today );
    return true;
}

// ---- self test ---------------------------------------------------------------------

bool RiIndustrySelfTest ( std::string &report )
{
    Load ();
    char buf [256];
    bool ok = true;
    if ( g_industries.empty () ) { report += "no industries loaded\n"; return false; }
    for ( size_t i = 0; i < g_industries.size (); ++i ) {
        const Industry &in = g_industries [i];
        if ( SectorFromName ( in.sector ) < 0 ) { snprintf ( buf, sizeof ( buf ), "industry %s: unknown sector \"%s\"\n", in.id.c_str (), in.sector.c_str () ); report += buf; ok = false; }
        if ( in.assets.empty () || in.client.empty () || in.name.empty () ) { snprintf ( buf, sizeof ( buf ), "industry %s: needs name, assets and client lines\n", in.id.c_str () ); report += buf; ok = false; }
    }
    for ( size_t i = 0; i < g_companyOrder.size (); ++i ) {
        const std::string &c = g_companyOrder [i];
        if ( !Find ( g_company [c].c_str () ) ) { snprintf ( buf, sizeof ( buf ), "company %s: unknown industry \"%s\"\n", c.c_str (), g_company [c].c_str () ); report += buf; ok = false; }
        if ( !game->GetWorld ()->GetCompany ( (char *) c.c_str () ) ) { snprintf ( buf, sizeof ( buf ), "company %s: not in this world\n", c.c_str () ); report += buf; ok = false; }
    }
    // A multi-stage scandal posts its first stage now and leaves the rest queued.
    // Some valid scandal templates have only one stage, so try another company
    // instead of letting the random template choice make this self test flaky.
    bool queued = false;
    for ( size_t i = 0; i < g_companyOrder.size () && !queued; ++i ) {
        if ( !game->GetWorld ()->GetCompany ( (char *) g_companyOrder [i].c_str () ) || CompanyArcRunning ( g_companyOrder [i] ) ) continue;
        size_t before = g_pending.size ();
        if ( RiIndustryForceScandal ( g_companyOrder [i].c_str () ) && g_pending.size () > before ) {
            snprintf ( buf, sizeof ( buf ), "scandal for %s: %d stages waiting. ", g_companyOrder [i].c_str (), (int) ( g_pending.size () - before ) ); report += buf;
            queued = true;
        }
    }
    if ( !queued ) { report += "no multi-stage scandal queued its later stages\n"; ok = false; }
    if ( g_common.scandals.empty () || g_common.aftermath.empty () ) { report += "no common scandals or aftermath\n"; ok = false; }
    snprintf ( buf, sizeof ( buf ), "%d industries, %d companies with one\n", (int) g_industries.size (), (int) g_company.size () );
    report += buf;
    return ok;
}
