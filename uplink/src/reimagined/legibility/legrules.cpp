// ReImagined (Batch 2, legibility): digest, receipts and radar rules. See legrules.h.

#include <algorithm>
#include <map>

#include "reimagined/core/saveio.h"
#include "reimagined/legibility/legrules.h"

static int Abs ( int v ) { return v < 0 ? -v : v; }
static int Min ( int a, int b ) { return a < b ? a : b; }

void RiDigestSnap::Clear ()
{
    valid = false;
    rels.clear ();
    feds = notoriety = cases = priors = threatsSeen = ransomFeds = 0;
    banned = bounty = frame = marked = false;
}

const RiDigestRel *RiDigestSnap::Find ( const std::string &company ) const
{
    for ( size_t i = 0; i < rels.size (); ++i )
        if ( rels [i].company == company ) return &rels [i];
    return NULL;
}


// --- digest ----------------------------------------------------------------------

int RiDigestFedsBand ( int heat )
{
    if ( heat >= 80 ) return 4;
    if ( heat >= 60 ) return 3;
    if ( heat >= 40 ) return 2;
    if ( heat >= 20 ) return 1;
    return 0;
}

int RiDigestNotorietyBand ( int level )
{
    int b = level / 20;
    return b < 0 ? 0 : ( b > 5 ? 5 : b );
}

static int HeatBand ( int heat ) { return heat >= 75 ? 3 : heat >= 50 ? 2 : heat >= 25 ? 1 : 0; }

int RiDigestWeight ( const RiDigestEvent &e )
{
    switch ( e.kind ) {
        case RI_DG_FALLOUT:     return e.yours ? 85 : 50 + Min ( 20, Abs ( e.value ) / 10 );
        case RI_DG_ADMIN:       return 80;
        case RI_DG_LIQUIDATED:  return 90;
        case RI_DG_RESCUED:     return 55;
        case RI_DG_TAKEOVER:    return 45;
        case RI_DG_PANIC:       return 70;
        case RI_DG_BIGMOVE:     return ( e.yours ? 60 : 30 ) + Min ( 15, Abs ( e.value ) / 20 );
        case RI_DG_STANDING:    return 65 + Min ( 15, Abs ( e.value ) / 5 );
        case RI_DG_SUSPICION:   return 60 + Min ( 10, e.value / 10 );
        case RI_DG_REGULATOR:   return 85 + e.value * 3;
        case RI_DG_FEDS:        return 75 + Min ( 12, e.value * 3 );
        case RI_DG_NOTORIETY:   return 55;
        case RI_DG_THREAT:      return 88;
        case RI_DG_RANSOM:      return 82;
        case RI_DG_WRAP:        return 5;
    }
    return 0;
}

// Balance playtest: the digest went out almost every day (about 29 a month) because some other
// agent's hack moved a share price somewhere. A day is worth a mail when something touches the
// player (their holdings, standing, suspicion, the regulator, the feds, threats, ransom cases) or a
// company fails or the market panics; hack fallout, big moves and takeovers then come along as
// context, but never on their own. The player's own fallout is news only when it was too small for
// a receipt mail of its own (RI_RECEIPT_MIN_FALL).
bool RiDigestNewsworthy ( const RiDigestEvent &e )
{
    switch ( e.kind ) {
        case RI_DG_FALLOUT:     return e.yours && e.value > -RI_RECEIPT_MIN_FALL;
        case RI_DG_BIGMOVE:     return e.yours;
        case RI_DG_TAKEOVER:
        case RI_DG_WRAP:        return false;
    }
    return true;
}

void RiDigestDiff ( const RiDigestSnap &prev, const RiDigestSnap &cur, int64_t hour, std::vector<RiDigestEvent> &out )
{
    if ( !prev.valid ) return;                  // first look: nothing to compare with

    for ( size_t i = 0; i < cur.rels.size (); ++i ) {
        const RiDigestRel &now = cur.rels [i];
        const RiDigestRel *was = prev.Find ( now.company );
        int wasStanding = was ? was->standing : 0, wasHeat = was ? was->heat : 0;

        if ( Abs ( now.standing - wasStanding ) >= 10 ) {
            RiDigestEvent e; e.hour = hour; e.kind = RI_DG_STANDING; e.a = now.company; e.value = now.standing - wasStanding;
            out.push_back ( e );
        }
        if ( HeatBand ( now.heat ) != HeatBand ( wasHeat ) && ( HeatBand ( now.heat ) > HeatBand ( wasHeat ) || now.heat < 25 ) ) {
            RiDigestEvent e; e.hour = hour; e.kind = RI_DG_SUSPICION; e.a = now.company; e.value = now.heat;
            out.push_back ( e );
        }
    }

    if ( RiDigestFedsBand ( cur.feds ) != RiDigestFedsBand ( prev.feds ) ) {
        RiDigestEvent e; e.hour = hour; e.kind = RI_DG_FEDS; e.value = RiDigestFedsBand ( cur.feds );
        e.b = cur.feds > prev.feds ? "up" : "down";
        out.push_back ( e );
    }
    if ( RiDigestNotorietyBand ( cur.notoriety ) != RiDigestNotorietyBand ( prev.notoriety ) ) {
        RiDigestEvent e; e.hour = hour; e.kind = RI_DG_NOTORIETY; e.value = RiDigestNotorietyBand ( cur.notoriety );
        e.b = cur.notoriety > prev.notoriety ? "up" : "down";
        out.push_back ( e );
    }

    int regulator = -1;
    if ( cur.banned && !prev.banned )        regulator = 2;
    else if ( cur.priors > prev.priors )     regulator = 1;
    else if ( cur.cases > prev.cases )       regulator = 0;
    if ( regulator >= 0 ) { RiDigestEvent e; e.hour = hour; e.kind = RI_DG_REGULATOR; e.value = regulator; out.push_back ( e ); }

    int threat = -1;
    if ( cur.frame && !prev.frame )                  threat = 2;
    else if ( cur.bounty && !prev.bounty )           threat = 1;
    else if ( cur.threatsSeen > prev.threatsSeen )   threat = 0;
    if ( threat >= 0 ) { RiDigestEvent e; e.hour = hour; e.kind = RI_DG_THREAT; e.value = threat; out.push_back ( e ); }

    int ransom = -1;
    if ( cur.ransomFeds > prev.ransomFeds )          ransom = 0;
    else if ( cur.marked && !prev.marked )           ransom = 1;
    if ( ransom >= 0 ) { RiDigestEvent e; e.hour = hour; e.kind = RI_DG_RANSOM; e.value = ransom; out.push_back ( e ); }
}

void RiDigestPick ( const std::vector<RiDigestEvent> &events, int64_t nowHour, int max, std::vector<int> &picked )
{
    picked.clear ();
    if ( max < 1 ) return;

    // The window, merged: one line for each (kind, company); the heavier one wins, then the later one.
    std::map<std::string, int> best;
    int wrap = -1;
    for ( size_t i = 0; i < events.size (); ++i ) {
        const RiDigestEvent &e = events [i];
        if ( e.hour <= nowHour - RI_DIGEST_WINDOW_HOURS || e.hour > nowHour ) continue;
        if ( e.kind == RI_DG_WRAP ) {
            if ( wrap < 0 || e.hour >= events [wrap].hour ) wrap = (int) i;
            continue;
        }
        char kind [16];
        snprintf ( kind, sizeof ( kind ), "%d|", e.kind );
        std::string key = std::string ( kind ) + e.a;
        std::map<std::string, int>::iterator it = best.find ( key );
        if ( it == best.end () ) { best [key] = (int) i; continue; }
        const RiDigestEvent &old = events [it->second];
        int wo = RiDigestWeight ( old ), wn = RiDigestWeight ( e );
        if ( wn > wo || ( wn == wo && e.hour >= old.hour ) ) it->second = (int) i;
    }

    std::vector<int> list;
    for ( std::map<std::string, int>::iterator it = best.begin (); it != best.end (); ++it ) list.push_back ( it->second );

    struct Order
    {
        const std::vector<RiDigestEvent> &ev;
        Order ( const std::vector<RiDigestEvent> &e ) : ev ( e ) {}
        bool operator() ( int x, int y ) const
        {
            int wx = RiDigestWeight ( ev [x] ), wy = RiDigestWeight ( ev [y] );
            if ( wx != wy ) return wx > wy;
            if ( ev [x].hour != ev [y].hour ) return ev [x].hour > ev [y].hour;
            return x < y;
        }
    };
    std::sort ( list.begin (), list.end (), Order ( events ) );

    if ( list.empty () ) return;                // nothing but the closing wrap: no mail
    bool worth = false;
    for ( size_t i = 0; i < list.size () && !worth; ++i ) worth = RiDigestNewsworthy ( events [list [i]] );
    if ( !worth ) return;                       // only other people's news today: no mail (balance playtest)
    int room = max - ( wrap >= 0 && (int) list.size () < RI_DIGEST_MIN_LINES ? 1 : 0 );
    for ( size_t i = 0; i < list.size () && (int) picked.size () < room; ++i ) picked.push_back ( list [i] );
    if ( wrap >= 0 && (int) picked.size () < RI_DIGEST_MIN_LINES && (int) picked.size () < max ) picked.push_back ( wrap );
}


// --- saved state -----------------------------------------------------------------------

RiLegState &RiLegGet ()
{
    static RiLegState state;
    return state;
}

void RiLegState::Reset ()
{
    events.clear ();
    snap.Clear ();
    receipts.clear ();
    lastDigestHour = -1;
    digestSetting = -1;
    digestsSent = 0;
}

void RiLegState::AddEvent ( const RiDigestEvent &e )
{
    if ( e.kind <= 0 || e.kind >= RI_DG_COUNT ) return;
    events.push_back ( e );
    while ( (int) events.size () > RI_DIGEST_MAX_EVENTS ) events.erase ( events.begin () );
}

void RiLegState::Prune ( int64_t nowHour )
{
    std::vector<RiDigestEvent> keep;
    for ( size_t i = 0; i < events.size (); ++i )
        if ( events [i].hour > nowHour - RI_DIGEST_WINDOW_HOURS - 1 ) keep.push_back ( events [i] );
    events.swap ( keep );

    std::vector<RiReceipt> rk;
    for ( size_t i = 0; i < receipts.size (); ++i )
        if ( receipts [i].hour > nowHour - RI_RECEIPT_LIFE_HOURS ) rk.push_back ( receipts [i] );
    receipts.swap ( rk );
}

int RiLegState::FindReceipt ( const std::string &company, int kind ) const
{
    for ( size_t i = 0; i < receipts.size (); ++i )
        if ( receipts [i].company == company && receipts [i].kind == kind ) return (int) i;
    return -1;
}

void RiLegState::AddReceipt ( const RiReceipt &r )
{
    int at = FindReceipt ( r.company, r.kind );
    if ( at >= 0 ) receipts.erase ( receipts.begin () + at );
    receipts.push_back ( r );
    while ( (int) receipts.size () > RI_RECEIPT_MAX ) receipts.erase ( receipts.begin () );
}

void RiLegState::Save ( FILE *f ) const
{
    RiWriteI64 ( f, lastDigestHour );
    RiWriteInt ( f, digestSetting );
    RiWriteInt ( f, digestsSent );

    RiWriteInt ( f, (int32_t) events.size () );
    for ( size_t i = 0; i < events.size (); ++i ) {
        const RiDigestEvent &e = events [i];
        RiWriteI64 ( f, e.hour ); RiWriteInt ( f, e.kind ); RiWriteStr ( f, e.a ); RiWriteStr ( f, e.b );
        RiWriteInt ( f, e.value ); RiWriteInt ( f, e.yours ? 1 : 0 );
    }

    RiWriteInt ( f, snap.valid ? 1 : 0 );
    RiWriteInt ( f, (int32_t) snap.rels.size () );
    for ( size_t i = 0; i < snap.rels.size (); ++i ) {
        RiWriteStr ( f, snap.rels [i].company ); RiWriteInt ( f, snap.rels [i].standing ); RiWriteInt ( f, snap.rels [i].heat );
    }
    RiWriteInt ( f, snap.feds ); RiWriteInt ( f, snap.notoriety ); RiWriteInt ( f, snap.cases ); RiWriteInt ( f, snap.priors );
    RiWriteInt ( f, snap.banned ? 1 : 0 ); RiWriteInt ( f, snap.threatsSeen ); RiWriteInt ( f, snap.bounty ? 1 : 0 );
    RiWriteInt ( f, snap.frame ? 1 : 0 ); RiWriteInt ( f, snap.ransomFeds ); RiWriteInt ( f, snap.marked ? 1 : 0 );

    RiWriteInt ( f, (int32_t) receipts.size () );
    for ( size_t i = 0; i < receipts.size (); ++i ) {
        const RiReceipt &r = receipts [i];
        RiWriteStr ( f, r.company ); RiWriteInt ( f, r.kind ); RiWriteInt ( f, r.sector ); RiWriteInt ( f, r.sentiment1000 );
        RiWriteI64 ( f, r.hour ); RiWriteStr ( f, r.beneficiary );
        RiWriteInt ( f, (int32_t) r.rivals.size () );
        for ( size_t k = 0; k < r.rivals.size (); ++k ) { RiWriteStr ( f, r.rivals [k].company ); RiWriteInt ( f, r.rivals [k].price100 ); }
    }
}

bool RiLegState::Load ( FILE *f, int )
{
    Reset ();
    int32_t n, v;
    if ( !RiReadI64 ( f, lastDigestHour ) ) return false;
    if ( !RiReadInt ( f, v ) ) return false;
    digestSetting = v < 0 ? -1 : ( v > 0 ? 1 : 0 );
    if ( !RiReadInt ( f, v ) ) return false;
    digestsSent = v;

    if ( !RiReadCount ( f, n, RI_DIGEST_MAX_EVENTS ) ) return false;
    for ( int i = 0; i < n; ++i ) {
        RiDigestEvent e;
        int32_t kind, value, yours;
        if ( !RiReadI64 ( f, e.hour ) || !RiReadInt ( f, kind ) || !RiReadStr ( f, e.a, 256 ) || !RiReadStr ( f, e.b, 256 ) ||
             !RiReadInt ( f, value ) || !RiReadInt ( f, yours ) ) return false;
        e.kind = kind; e.value = value; e.yours = yours != 0;
        if ( e.kind > 0 && e.kind < RI_DG_COUNT ) events.push_back ( e );
    }

    if ( !RiReadInt ( f, v ) ) return false;
    snap.valid = v != 0;
    if ( !RiReadCount ( f, n, 4096 ) ) return false;
    for ( int i = 0; i < n; ++i ) {
        RiDigestRel r; int32_t s, h;
        if ( !RiReadStr ( f, r.company, 256 ) || !RiReadInt ( f, s ) || !RiReadInt ( f, h ) ) return false;
        r.standing = s; r.heat = h;
        snap.rels.push_back ( r );
    }
    int32_t feds, noto, cases, priors, banned, threats, bounty, frame, ransom, marked;
    if ( !RiReadInt ( f, feds ) || !RiReadInt ( f, noto ) || !RiReadInt ( f, cases ) || !RiReadInt ( f, priors ) ||
         !RiReadInt ( f, banned ) || !RiReadInt ( f, threats ) || !RiReadInt ( f, bounty ) || !RiReadInt ( f, frame ) ||
         !RiReadInt ( f, ransom ) || !RiReadInt ( f, marked ) ) return false;
    snap.feds = feds; snap.notoriety = noto; snap.cases = cases; snap.priors = priors; snap.banned = banned != 0;
    snap.threatsSeen = threats; snap.bounty = bounty != 0; snap.frame = frame != 0; snap.ransomFeds = ransom; snap.marked = marked != 0;

    if ( !RiReadCount ( f, n, RI_RECEIPT_MAX ) ) return false;
    for ( int i = 0; i < n; ++i ) {
        RiReceipt r; int32_t kind, sector, sent, rn;
        if ( !RiReadStr ( f, r.company, 256 ) || !RiReadInt ( f, kind ) || !RiReadInt ( f, sector ) || !RiReadInt ( f, sent ) ||
             !RiReadI64 ( f, r.hour ) || !RiReadStr ( f, r.beneficiary, 256 ) || !RiReadCount ( f, rn, 16 ) ) return false;
        r.kind = kind; r.sector = sector; r.sentiment1000 = sent;
        for ( int k = 0; k < rn; ++k ) {
            RiRivalSnap rv; int32_t p;
            if ( !RiReadStr ( f, rv.company, 256 ) || !RiReadInt ( f, p ) ) return false;
            rv.price100 = p;
            r.rivals.push_back ( rv );
        }
        receipts.push_back ( r );
    }
    return true;
}


// --- radar -------------------------------------------------------------------------------

int RiRadarSeverityForHeat ( int heat )
{
    if ( heat >= 80 ) return RI_SEV_CRITICAL;
    if ( heat >= 60 ) return RI_SEV_HIGH;
    if ( heat >= 40 ) return RI_SEV_MEDIUM;
    if ( heat >= 20 ) return RI_SEV_LOW;
    return RI_SEV_INFO;
}

void RiRadarSort ( std::vector<RiRadarRow> &rows )
{
    struct Order
    {
        bool operator() ( const RiRadarRow &a, const RiRadarRow &b ) const
        {
            if ( a.severity != b.severity ) return a.severity > b.severity;
            bool ka = a.etaMinutes >= 0, kb = b.etaMinutes >= 0;
            if ( ka != kb ) return ka;
            if ( ka && a.etaMinutes != b.etaMinutes ) return a.etaMinutes < b.etaMinutes;
            return a.key < b.key;
        }
    };
    std::sort ( rows.begin (), rows.end (), Order () );
}

RiDuration RiRadarDuration ( long long minutes )
{
    RiDuration d;
    if ( minutes < 0 ) minutes = 0;
    if ( minutes < 90 )             { d.unit = 0; d.amount = (int) minutes; }
    else if ( minutes < 48 * 60 )   { d.unit = 1; d.amount = (int) ( ( minutes + 30 ) / 60 ); }
    else                            { d.unit = 2; d.amount = (int) ( ( minutes + 12 * 60 ) / ( 24 * 60 ) ); }
    return d;
}
