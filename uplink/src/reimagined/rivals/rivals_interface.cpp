// ReImagined: the Rivals screen, a ZephyrOS window. Each rival's goal as far as the player has learned it
// (rivalintel.h), the trails they left and where they lead (Follow hands over the rival's gateway), the frames
// planted against the player (Locate puts the server with the forged log in the links), and the alliance and
// exposure actions. Design: docs/reimagined/RIVALGOALS.md, "Rivals screen".
//
// One background button draws the window and everything in it from the live data; the clickable parts are small
// buttons in front of it, rebuilt whenever the data or the window's place changes (the panel can be dragged and
// resized like the other sidebar screens).
#include "stdafx.h"

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"
#include "app/app.h"
#include "app/globals.h"
#include "app/opengl.h"
#include "app/opengl_interface.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "world/world.h"
#include "world/player.h"
#include "reimagined/core/hudbuttons.h"
#include "reimagined/core/screenregistry.h"
#include "reimagined/defense/defense_game.h"
#include "reimagined/localization/localization.h"
#include "reimagined/rivals/rivalgoals.h"
#include "reimagined/rivals/rivalgoals_game.h"
#include "reimagined/rivals/rivalintel.h"
#include "reimagined/rivals/rivalrules.h"
#include "reimagined/rivals/rivals_game.h"
#include "reimagined/rivals/rivals_ids.h"
#include "reimagined/rivals/rivals_interface.h"
#include "reimagined/ui/themepalette.h"
#include "reimagined/ui/windowdrag.h"
#include "reimagined/zephyr/zdraw.h"
#include "reimagined/zephyr/zlayout.h"

#define RV_X        20
#define RV_Y        56
#define RV_W        700
#define RV_H        580
#define RV_MIN_W    560         // smallest box: one card, one trail and one frame row (WindowLayoutPanelBox)
#define RV_MIN_H    330
#define RV_ACCENT   0xEF4444    // the Missions app's accent: the window opens from its dock menu
#define RV_PAD      16
#define RV_CARD_H   50
#define RV_CARD_GAP 6
#define RV_ROW_H    22
#define RV_LABEL_H  20
#define RV_BTN_H    16
#define RV_MAX_CARDS 5
#define RV_MAX_FRAMES 3

#define RV_BG       "ri_b3rivals_bg"

namespace {

const RiRGB kWhite = { 1.0f, 1.0f, 1.0f };
const RiRGB kBlack = { 0.0f, 0.0f, 0.0f };
const unsigned kHues [RV_MAX_CARDS] = { 0x60A5FA, 0xF472B6, 0xFBBF24, 0x34D399, 0xA78BFA };

enum { TONE_DIM = 0, TONE_TEXT, TONE_GOOD, TONE_WARN, TONE_BAD, TONE_INFO };

RiRGB Tone ( int tone )
{
    switch ( tone ) {
        case TONE_GOOD: return ZHex ( 0x4ADE80 );
        case TONE_WARN: return ZHex ( 0xFBBF24 );
        case TONE_BAD:  return ZHex ( 0xF87171 );
        case TONE_INFO: return ZHex ( 0x93C5FD );
        case TONE_TEXT: return RiPal ( RI_PAL_TEXT );
        default:        return RiPal ( RI_PAL_DIM );
    }
}

std::string T ( const char *tmpl, const char *a1 = NULL, const char *a2 = NULL, const char *a3 = NULL )
{
    char b [1024];
    UtFormat ( b, sizeof ( b ), tmpl, a1, a2, a3 );
    return b;
}
std::string N ( long long v ) { char b [32]; snprintf ( b, sizeof ( b ), "%lld", v ); return b; }

bool Ready () { return game && game->GetWorld () && game->GetWorld ()->GetPlayer (); }
long long Today () { return RiDefenseNow () / ( 24 * 60 ); }
LocalInterface *LI () { return game->GetInterface ()->GetLocalInterface (); }

std::string g_status;
int g_trailPage = 0;
int g_cardPage = 0;                     // rival cards page when the window is too short for all of them
std::string g_sig;
std::vector<std::string> g_dyn;
std::vector<int> g_trails, g_frames;    // trace indices on show, in screen order

// ---- what each row says (shared by the window and the bot's text view) -----------------------------

struct RivalRow
{
    int index;
    std::string handle, name, spec, status, goal, note;
    int statusTone, goalTone, grudge;
    RiRivalIntel intel;
    bool canAlly, canExpose;
};

std::string Age ( long long days )
{
    if ( days <= 0 ) return UT ( "rivals.ui.today", "today" );
    return T ( UT ( "rivals.ui.days_ago", "{1}d ago" ), N ( days ).c_str () );
}

std::string GoalText ( const RiRivalIntel &in, long long today, int &tone )
{
    tone = TONE_TEXT;
    if ( in.level == RI_INTEL_NONE ) { tone = TONE_DIM; return UT ( "rivals.goal.unknown", "Unknown. Follow their trails to learn more." ); }
    bool known = !in.target.empty ();
    const char *t = in.target.c_str ();
    std::string s;
    switch ( in.kind ) {
        case RI_GOAL_EARN:   s = UT ( "rivals.goal.earn", "Chasing contracts on the board" ); break;
        case RI_GOAL_HIT:    s = known ? T ( UT ( "rivals.goal.hit", "Raiding {1}" ), t ) : UT ( "rivals.goal.hit_unknown", "Planning a raid, target unknown" ); break;
        case RI_GOAL_SHADOW: s = known ? T ( UT ( "rivals.goal.shadow", "Shadowing you into {1}" ), t ) : UT ( "rivals.goal.shadow_unknown", "Shadowing your hits, target unknown" ); break;
        case RI_GOAL_FRAME:  s = known ? T ( UT ( "rivals.goal.frame", "Framing you at {1}" ), t ) : UT ( "rivals.goal.frame_unknown", "Framing you, target unknown" ); break;
        default:             tone = TONE_DIM; return UT ( "rivals.goal.idle", "Lying low between jobs" );
    }
    if ( in.kind == RI_GOAL_FRAME ) tone = TONE_BAD;
    else if ( in.level < RI_INTEL_TARGET ) tone = TONE_WARN;
    if ( in.level >= RI_INTEL_FULL && in.needed > 0 ) {
        long long due = in.dueDay - today;
        s += due > 0 ? T ( UT ( "rivals.goal.progress", ", {1} of {2} done, due in {3} days" ), N ( in.progress ).c_str (), N ( in.needed ).c_str (), N ( due ).c_str () )
                     : T ( UT ( "rivals.goal.progress_due", ", {1} of {2} done, due now" ), N ( in.progress ).c_str (), N ( in.needed ).c_str () );
    }
    return s;
}

RivalRow BuildRival ( int i, long long today )
{
    RiRivalWorld &w = RiRivals ();
    const RiRivalDef &d = w.defs [i];
    const RiRivalState &s = w.states [i];
    RivalRow r;
    r.index = i;
    r.handle = d.handle;
    r.name = d.name;
    const char *spec = d.specialty == "steal" ? "Data theft" : d.specialty == "destroy" ? "Sabotage" : d.specialty == "fraud" ? "Fraud"
                     : d.specialty == "trace" ? "Tracing" : d.specialty.c_str ();
    r.spec = UT ( ( "rivals.ui.spec." + d.specialty ).c_str (), spec );
    r.status = RiRivalsStatus ( i );
    r.statusTone = s.exposed ? TONE_DIM : s.allied ? TONE_GOOD : s.grudge >= 70 ? TONE_BAD : s.grudge >= 25 ? TONE_WARN : TONE_INFO;
    r.grudge = s.grudge;
    r.intel = RiRivalIntelFor ( w, RiGoals (), i, today );
    r.goal = s.exposed ? std::string ( UT ( "rivals.goal.exposed", "Out of the game: exposed to the authorities" ) ) : GoalText ( r.intel, today, r.goalTone );
    if ( s.exposed ) r.goalTone = TONE_DIM;
    r.canAlly = !s.exposed && !s.allied;
    r.canExpose = r.canAlly && d.exposable;
    if ( s.allied ) r.note = UT ( "rivals.ui.allied_note", "Ally: keeps off your contracts" );
    return r;
}

struct TrailRow
{
    int trace, rival, strength, grade, leadsTone;
    std::string age, who, company, gradeText, leads;
    bool named, follow;
};

TrailRow BuildTrail ( int i, long long today )
{
    RiRivalWorld &w = RiRivals ();
    const RiTraceLead &t = RiGoals ().traces [i];
    TrailRow r;
    r.trace = i; r.rival = t.rival; r.strength = t.strength;
    r.grade = RiTrailGradeOf ( t.strength );
    r.age = Age ( today - t.day );
    r.named = RiTrailNamesRival ( t, w ) && t.rival >= 0 && t.rival < (int) w.defs.size ();
    r.who = r.named ? w.defs [t.rival].handle : std::string ( UT ( "rivals.ui.unknown", "Unknown" ) );
    r.company = t.company;
    r.gradeText = r.grade == RI_TRAIL_CLEAR ? UT ( "rivals.trail.clear", "Clear" ) : r.grade == RI_TRAIL_LEAD ? UT ( "rivals.trail.lead", "Lead" ) : UT ( "rivals.trail.cold_short", "Cold" );
    r.follow = RiTrailFollowable ( t, w );
    if ( t.followed ) { r.leads = UT ( "rivals.trail.in_links", "Their gateway, in your links" ); r.leadsTone = TONE_GOOD; }
    else if ( r.follow ) { r.leads = T ( UT ( "rivals.trail.leads", "{1}'s gateway" ), r.who.c_str () ); r.leadsTone = TONE_TEXT; }
    else if ( r.named ) { r.leads = UT ( "rivals.trail.leads_exposed", "Nowhere now: exposed" ); r.leadsTone = TONE_DIM; }
    else { r.leads = UT ( "rivals.trail.goes_cold", "Goes cold" ); r.leadsTone = TONE_DIM; }
    return r;
}

struct FrameRow
{
    int trace, rival, tone;
    std::string age, who, company, state;
    bool named, locate, linked;
};

FrameRow BuildFrame ( int i, long long today )
{
    RiRivalWorld &w = RiRivals ();
    const RiTraceLead &t = RiGoals ().traces [i];
    FrameRow r;
    r.trace = i; r.rival = t.rival;
    r.age = Age ( today - t.day );
    r.named = RiTrailNamesRival ( t, w ) && t.rival >= 0 && t.rival < (int) w.defs.size ();
    r.who = r.named ? w.defs [t.rival].handle : std::string ( UT ( "rivals.ui.unknown", "Unknown" ) );
    r.company = t.company;
    r.linked = false;
    std::string ip = RiRivalGoalsFrameServer ( i, &r.linked );
    bool live = !t.scrubbed && RiRivalGoalsFrameLogPresent ( i );
    if ( t.scrubbed )  { r.state = UT ( "rivals.frame.scrubbed", "Scrubbed, heat taken back" ); r.tone = TONE_GOOD; }
    else if ( live )   { r.state = T ( UT ( "rivals.frame.live", "Forged log live, +{1} heat" ), N ( t.heat + t.fedsHeat ).c_str () ); r.tone = TONE_BAD; }
    else               { r.state = UT ( "rivals.frame.gone", "Log gone, heat back tomorrow" ); r.tone = TONE_WARN; }
    r.locate = live && !ip.empty () && !r.linked;
    return r;
}

// ---- layout ------------------------------------------------------------------------------------------

struct Layout
{
    ZChrome chrome;
    int x0, w;
    int headerY;
    int rivalsLabelY, cardsY, cards, cardFirst, cardsAll, cardPages;
    int trailsLabelY, trailsY, trailRows;
    int framesLabelY, framesY, frameRows, hintY;
    int statusY;
};

Layout Compute ( const ZRect &frame, int rivals, int frames )
{
    Layout l;
    ZChromeCompute ( l.chrome, frame );
    const ZRect &b = l.chrome.body;
    l.x0 = b.x + RV_PAD;
    l.w = b.w - 2 * RV_PAD;
    int y = b.y + 10;
    l.headerY = y + 10;
    y += 22;
    l.rivalsLabelY = y; y += RV_LABEL_H;
    l.cardsY = y;
    l.statusY = b.y + b.h - 14;
    int bottom = l.statusY - 16;
    l.frameRows = frames < 1 ? 1 : frames > RV_MAX_FRAMES ? RV_MAX_FRAMES : frames;
    // as many cards as leave room for a trail row and the frame rows; the rest on further pages
    l.cardsAll = rivals < 0 ? 0 : rivals < RV_MAX_CARDS ? rivals : RV_MAX_CARDS;
    int room = bottom - y - 6 - ( 2 * RV_LABEL_H + 18 + 8 ) - ( 1 + l.frameRows ) * RV_ROW_H;
    int fit = room / ( RV_CARD_H + RV_CARD_GAP );
    if ( fit < 1 ) fit = 1;
    l.cards = l.cardsAll < fit ? l.cardsAll : fit;
    l.cardPages = l.cards > 0 ? ( l.cardsAll + l.cards - 1 ) / l.cards : 1;
    l.cardFirst = ( g_cardPage >= 0 && g_cardPage < l.cardPages ? g_cardPage : 0 ) * l.cards;
    y += l.cards * ( RV_CARD_H + RV_CARD_GAP ) + 6;
    int rows = ( bottom - y - ( 2 * RV_LABEL_H + 18 + 8 ) ) / RV_ROW_H;
    l.trailRows = rows - l.frameRows;
    if ( l.trailRows < 1 ) l.trailRows = 1;
    l.trailsLabelY = y; l.trailsY = y + RV_LABEL_H;
    y = l.trailsY + l.trailRows * RV_ROW_H + 8;
    l.framesLabelY = y; l.framesY = y + RV_LABEL_H;
    y = l.framesY + l.frameRows * RV_ROW_H;
    l.hintY = y + 13;
    return l;
}

// Columns of the trail and frame rows, from the content's left edge.
#define COL_AGE     0
#define COL_WHO     58
#define COL_WHERE   166
#define COL_GRADE   350
#define COL_LEADS   452
#define COL_STATE   400
#define BTN_W       72

ZRect FrameRect ()
{
    Button *b = EclGetButton ( (char *) RV_BG );
    return b ? ZRectMake ( b->x, b->y, b->width, b->height ) : ZRectMake ( RV_X, RV_Y, RV_W, RV_H );
}
int RivalCount () { return (int) ( RiRivals ().defs.size () < RiRivals ().states.size () ? RiRivals ().defs.size () : RiRivals ().states.size () ); }
int FrameCount () { int n = 0; for ( size_t i = 0; i < RiGoals ().traces.size (); ++i ) if ( RiGoals ().traces [i].framed ) ++n; return n; }

std::string Fit ( const std::string &s, int font, int maxW )
{
    if ( maxW <= 0 ) return "";
    if ( ZTextWidth ( s.c_str (), font ) <= maxW ) return s;
    std::string t = s;
    while ( !t.empty () ) {
        size_t n = t.size () - 1;
        while ( n > 0 && ( (unsigned char) t [n] & 0xC0 ) == 0x80 ) --n;
        t.resize ( n );
        std::string c = t + "...";
        if ( ZTextWidth ( c.c_str (), font ) <= maxW ) return c;
    }
    return "";
}

void Text ( int x, int y, const std::string &s, int tone, float alpha = 1.0f ) { ZText ( x, y, s.c_str (), HELVETICA_10, Tone ( tone ), alpha ); }

void Hairline ( int x, int y, int w, float alpha ) { ZFillRound ( ZRectMake ( x, y, w, 1 ), 0, kWhite, alpha, kWhite, alpha ); }

void Meter ( int x, int y, int w, int value, RiRGB colour )
{
    ZFillRound ( ZRectMake ( x, y, w, 4 ), 2, kWhite, 0.10f, kWhite, 0.10f );
    int f = value <= 0 ? 0 : value >= 100 ? w : w * value / 100;
    if ( f > 0 ) ZFillRound ( ZRectMake ( x, y, f < 4 ? 4 : f, 4 ), 2, colour, 0.95f, colour, 0.95f );
}

RiRGB GradeColour ( int grade ) { return grade == RI_TRAIL_CLEAR ? ZHex ( 0x4ADE80 ) : grade == RI_TRAIL_LEAD ? ZHex ( 0xFBBF24 ) : ZHex ( 0x64748B ); }

void SectionLabel ( const Layout &l, int y, const std::string &label, const std::string &count )
{
    ZText ( l.x0, y + 13, label.c_str (), HELVETICA_10, ZHex ( RV_ACCENT ), 1.0f );
    if ( !count.empty () ) Text ( l.x0 + ZTextWidth ( label.c_str (), HELVETICA_10 ) + 8, y + 13, count, TONE_DIM );
    Hairline ( l.x0, y + RV_LABEL_H - 2, l.w, 0.10f );
}

void Avatar ( int cx, int cy, int index, const std::string &handle )
{
    RiRGB hue = ZHex ( kHues [index % RV_MAX_CARDS] );
    ZDisc ( (float) cx, (float) cy, 15.0f, RiMix ( hue, kBlack, 0.35f ), 0.95f );
    ZDisc ( (float) cx, (float) cy - 1.0f, 13.5f, hue, 0.80f );
    std::string init = handle.empty () ? "?" : handle.substr ( 0, 1 );
    int tw = ZTextWidth ( init.c_str (), HELVETICA_12 );
    ZText ( cx - tw / 2, cy + 5, init.c_str (), HELVETICA_12, kWhite, 1.0f );
}

void DrawCard ( const Layout &l, int slot, const RivalRow &r )
{
    int y = l.cardsY + slot * ( RV_CARD_H + RV_CARD_GAP );
    ZRect card = ZRectMake ( l.x0, y, l.w, RV_CARD_H );
    ZFillRound ( card, 8, kWhite, 0.07f, kWhite, 0.03f );
    ZOutlineRound ( card, 8, kWhite, 0.09f );
    Avatar ( l.x0 + 24, y + RV_CARD_H / 2, r.index, r.handle );

    int x = l.x0 + 50;
    ZText ( x, y + 19, r.handle.c_str (), HELVETICA_10, kWhite, 1.0f );
    x += ZTextWidth ( r.handle.c_str (), HELVETICA_10 ) + 8;
    Text ( x, y + 19, r.name, TONE_DIM );
    x += ZTextWidth ( r.name.c_str (), HELVETICA_10 ) + 10;
    RiRGB hue = ZHex ( kHues [r.index % RV_MAX_CARDS] );
    int sw = ZTextWidth ( r.spec.c_str (), HELVETICA_10 ) + 14;
    ZDrawPill ( ZRectMake ( x, y + 7, sw, 16 ), hue, 0.22f );
    ZText ( x + 7, y + 19, r.spec.c_str (), HELVETICA_10, RiMix ( hue, kWhite, 0.55f ), 1.0f );

    // right of line 1: grudge meter, then the status pill
    int pw = ZTextWidth ( r.status.c_str (), HELVETICA_10 ) + 16;
    int px = l.x0 + l.w - 12 - pw;
    ZDrawPill ( ZRectMake ( px, y + 7, pw, 16 ), Tone ( r.statusTone ), 0.28f );
    ZText ( px + 8, y + 19, r.status.c_str (), HELVETICA_10, RiMix ( Tone ( r.statusTone ), kWhite, 0.45f ), 1.0f );
    std::string g = UT ( "rivals.ui.grudge", "Grudge" );
    int mx = px - 14 - 60;
    Meter ( mx, y + 13, 60, r.grudge, r.grudge >= 70 ? Tone ( TONE_BAD ) : r.grudge >= 25 ? Tone ( TONE_WARN ) : Tone ( TONE_INFO ) );
    Text ( mx - 6 - ZTextWidth ( g.c_str (), HELVETICA_10 ), y + 19, g, TONE_DIM );

    // line 2: "Goal", how much is known (three dots), what they are after
    int gx = l.x0 + 50;
    std::string gl = UT ( "rivals.ui.goal", "Goal" );
    Text ( gx, y + 38, gl, TONE_DIM );
    int dx = gx + ZTextWidth ( gl.c_str (), HELVETICA_10 ) + 8;
    for ( int k = 0; k < 3; ++k ) {
        bool on = r.intel.level > k;
        ZDisc ( (float) ( dx + k * 8 + 3 ), (float) ( y + 34 ), 2.6f, on ? ZHex ( RV_ACCENT ) : kWhite, on ? 0.95f : 0.18f );
    }
    int tx = dx + 30;
    int right = l.x0 + l.w - 12;
    if ( r.canAlly ) right -= r.canExpose ? ( 110 + 6 + 76 ) : 110;
    else if ( !r.note.empty () ) { int nw = ZTextWidth ( r.note.c_str (), HELVETICA_10 ); Text ( l.x0 + l.w - 12 - nw, y + 38, r.note, TONE_GOOD ); right -= nw + 10; }
    Text ( tx, y + 38, Fit ( r.goal, HELVETICA_10, right - 10 - tx ), r.goalTone );
}

void DrawTrail ( const Layout &l, int slot, const TrailRow &r )
{
    int y = l.trailsY + slot * RV_ROW_H;
    if ( slot % 2 == 0 ) ZFillRound ( ZRectMake ( l.x0, y + 1, l.w, RV_ROW_H - 2 ), 5, kWhite, 0.035f, kWhite, 0.035f );
    int b = y + 15;
    Text ( l.x0 + 8 + COL_AGE, b, r.age, TONE_DIM );
    if ( r.named ) {
        ZDisc ( (float) ( l.x0 + COL_WHO + 4 ), (float) ( b - 4 ), 3.0f, ZHex ( kHues [r.rival % RV_MAX_CARDS] ), 0.95f );
        Text ( l.x0 + COL_WHO + 12, b, Fit ( r.who, HELVETICA_10, COL_WHERE - COL_WHO - 18 ), TONE_TEXT );
    } else Text ( l.x0 + COL_WHO + 12, b, r.who, TONE_DIM );
    Text ( l.x0 + COL_WHERE, b, Fit ( r.company, HELVETICA_10, COL_GRADE - COL_WHERE - 10 ), TONE_TEXT );
    Meter ( l.x0 + COL_GRADE, b - 6, 44, r.strength, GradeColour ( r.grade ) );
    ZText ( l.x0 + COL_GRADE + 52, b, r.gradeText.c_str (), HELVETICA_10, GradeColour ( r.grade ), 1.0f );
    int leadsR = l.x0 + l.w - ( r.follow ? BTN_W + 12 : 8 );
    Text ( l.x0 + COL_LEADS, b, Fit ( r.leads, HELVETICA_10, leadsR - l.x0 - COL_LEADS ), r.leadsTone );
}

void DrawFrame ( const Layout &l, int slot, const FrameRow &r )
{
    int y = l.framesY + slot * RV_ROW_H;
    if ( slot % 2 == 0 ) ZFillRound ( ZRectMake ( l.x0, y + 1, l.w, RV_ROW_H - 2 ), 5, kWhite, 0.035f, kWhite, 0.035f );
    int b = y + 15;
    Text ( l.x0 + 8 + COL_AGE, b, r.age, TONE_DIM );
    if ( r.named ) {
        ZDisc ( (float) ( l.x0 + COL_WHO + 4 ), (float) ( b - 4 ), 3.0f, ZHex ( kHues [r.rival % RV_MAX_CARDS] ), 0.95f );
        Text ( l.x0 + COL_WHO + 12, b, Fit ( r.who, HELVETICA_10, COL_WHERE - COL_WHO - 18 ), TONE_TEXT );
    } else Text ( l.x0 + COL_WHO + 12, b, r.who, TONE_DIM );
    Text ( l.x0 + COL_WHERE, b, Fit ( r.company, HELVETICA_10, COL_STATE - COL_WHERE - 10 ), TONE_TEXT );
    ZDisc ( (float) ( l.x0 + COL_STATE + 4 ), (float) ( b - 4 ), 3.0f, Tone ( r.tone ), 0.95f );
    int stateR = l.x0 + l.w - ( r.locate || r.linked ? BTN_W + 12 : 8 );
    Text ( l.x0 + COL_STATE + 12, b, Fit ( r.state, HELVETICA_10, stateR - l.x0 - COL_STATE - 12 ), r.tone );
    if ( r.linked && !r.locate && r.tone != TONE_GOOD ) {
        std::string s = UT ( "rivals.frame.in_links", "In your links" );
        Text ( l.x0 + l.w - 8 - ZTextWidth ( s.c_str (), HELVETICA_10 ), b, s, TONE_DIM );
    }
}

void ColumnHead ( int x, int y, const char *key, const char *english )
{
    ZText ( x, y + 13, UT ( key, english ), HELVETICA_10, RiPal ( RI_PAL_DIM ), 0.75f );
}

void WindowDraw ( Button *button, bool highlighted, bool )
{
    if ( !Ready () ) return;
    long long today = Today ();
    RiGoalBook &book = RiGoals ();
    Layout l = Compute ( ZRectMake ( button->x, button->y, button->width, button->height ), RivalCount (), FrameCount () );
    int mx = highlighted ? get_mouseX () : -10000, my = highlighted ? get_mouseY () : -10000;
    ZDrawWindowChrome ( l.chrome, UT ( "rivals.ui.window", "Rival hackers" ), RV_ACCENT, true, ZChromeHit ( l.chrome, mx, my ) );

    Text ( l.x0, l.headerY, UT ( "rivals.ui.subtitle", "What you have learned about the freelancers working against you." ), TONE_DIM );
    std::string counts = T ( UT ( "rivals.ui.counts", "Trails {1}    Frames {2}    Scrubbed {3}" ), N ( (long long) book.traces.size () ).c_str (),
                             N ( book.framesPlanted ).c_str (), N ( book.framesScrubbed ).c_str () );
    Text ( l.x0 + l.w - ZTextWidth ( counts.c_str (), HELVETICA_10 ), l.headerY, counts, TONE_DIM );

    SectionLabel ( l, l.rivalsLabelY, UT ( "rivals.ui.rivals", "RIVALS" ), "" );
    for ( int i = 0; i < l.cards && l.cardFirst + i < l.cardsAll; ++i ) DrawCard ( l, i, BuildRival ( l.cardFirst + i, today ) );

    SectionLabel ( l, l.trailsLabelY, UT ( "rivals.ui.trails", "TRAILS" ), N ( (long long) book.traces.size () ) );
    ColumnHead ( l.x0 + COL_WHERE, l.trailsLabelY, "rivals.ui.col_where", "Started at" );
    ColumnHead ( l.x0 + COL_GRADE, l.trailsLabelY, "rivals.ui.col_strength", "Strength" );
    ColumnHead ( l.x0 + COL_LEADS, l.trailsLabelY, "rivals.ui.col_leads", "Leads to" );
    int shown = 0;
    for ( size_t k = 0; k < g_trails.size () && shown < l.trailRows; ++k )
        if ( g_trails [k] < (int) book.traces.size () ) DrawTrail ( l, shown++, BuildTrail ( g_trails [k], today ) );
    if ( book.traces.empty () )
        Text ( l.x0 + 8, l.trailsY + 15, UT ( "rivals.ui.no_trails", "No trails yet. Rivals leave them when they raid a company." ), TONE_DIM );

    SectionLabel ( l, l.framesLabelY, UT ( "rivals.ui.frames", "FRAMES AGAINST YOU" ), N ( (long long) FrameCount () ) );
    ColumnHead ( l.x0 + COL_WHERE, l.framesLabelY, "rivals.ui.col_log", "Forged log on" );
    ColumnHead ( l.x0 + COL_STATE + 12, l.framesLabelY, "rivals.ui.col_state", "State" );
    shown = 0;
    for ( size_t k = 0; k < g_frames.size () && shown < l.frameRows; ++k )
        if ( g_frames [k] < (int) book.traces.size () ) DrawFrame ( l, shown++, BuildFrame ( g_frames [k], today ) );
    if ( g_frames.empty () ) Text ( l.x0 + 8, l.framesY + 15, UT ( "rivals.ui.no_frames", "Nobody has framed you yet." ), TONE_DIM );
    else if ( (int) g_frames.size () > l.frameRows ) {
        std::string more = T ( UT ( "rivals.ui.more_frames", "+{1} older" ), N ( (long long) g_frames.size () - l.frameRows ).c_str () );
        Text ( l.x0 + l.w - ZTextWidth ( more.c_str (), HELVETICA_10 ), l.framesLabelY + 13, more, TONE_DIM );
    }
    Text ( l.x0, l.hintY, UT ( "rivals.ui.frame_hint", "Delete a forged log with a Log Deleter and the heat it added is taken back." ), TONE_DIM, 0.8f );

    Hairline ( l.x0, l.statusY - 14, l.w, 0.08f );
    if ( !g_status.empty () ) ZText ( l.x0, l.statusY, Fit ( g_status, HELVETICA_10, l.w ).c_str (), HELVETICA_10, kWhite, 1.0f );
    else Text ( l.x0, l.statusY, Fit ( UT ( "rivals.ui.help2", "Counter-trace an attack and copy a rival's case notes to unlock alliance and exposure." ), HELVETICA_10, l.w ), TONE_DIM );
}

void WindowClick ( Button *button )
{
    ZChrome c;
    ZChromeCompute ( c, ZRectMake ( button->x, button->y, button->width, button->height ) );
    int hit = ZChromeHit ( c, get_mouseX (), get_mouseY () );
    if ( hit == ZOS_HIT_CLOSE || hit == ZOS_HIT_MINIMISE ) LI ()->RunScreen ( SCREEN_NONE );
}

// ---- the clickable parts ---------------------------------------------------------------------------

void NoDraw ( Button *, bool, bool ) {}

void PillDraw ( Button *b, bool highlighted, bool clicked )
{
    ZRect r = ZRectMake ( b->x, b->y, b->width, b->height );
    RiRGB a = ZHex ( RV_ACCENT );
    float k = clicked ? 0.75f : highlighted ? 0.55f : 0.28f;
    ZFillRound ( r, r.h / 2, a, k, RiMix ( a, kBlack, 0.35f ), k );
    ZOutlineRound ( r, r.h / 2, RiMix ( a, kWhite, 0.35f ), highlighted ? 0.95f : 0.55f );
    const char *t = b->caption ? b->caption : "";
    int tw = ZTextWidth ( t, HELVETICA_10 );
    ZText ( r.x + ( r.w - tw ) / 2, r.y + r.h / 2 + 4, t, HELVETICA_10, kWhite, 1.0f );
}

void Rebuild ();

void SetStatus ( const std::string &s ) { g_status = s; g_sig.clear (); }

void AllyClick ( Button *b )
{
    std::string why;
    int index = atoi ( b->name + strlen ( "ri_b3rivals_act " ) );
    if ( RiRivalsAlly ( index, &why ) ) SetStatus ( UT ( "rivals.ui.allied", "Alliance formed. They will no longer claim your contracts." ) );
    else SetStatus ( why );
}
void ExposeClick ( Button *b )
{
    std::string why;
    int index = atoi ( b->name + strlen ( "ri_b3rivals_expose " ) );
    if ( RiRivalsExpose ( index, &why ) ) SetStatus ( UT ( "rivals.ui.exposed", "Evidence delivered. The rival has been exposed." ) );
    else SetStatus ( why );
}
void FollowClick ( Button *b )
{
    std::string why;
    int trace = atoi ( b->name + strlen ( "ri_b3rivals_follow " ) );
    std::string ip = RiRivalGoalsFollow ( trace, &why );
    if ( ip.empty () ) { SetStatus ( why ); return; }
    const RiTraceLead &t = RiGoals ().traces [trace];
    SetStatus ( T ( UT ( "rivals.ui.followed", "Trail followed: {1}'s gateway at {2} is in your links. Trace speed there is short." ),
                    RiRivals ().defs [t.rival].handle.c_str (), ip.c_str () ) );
}
void LocateClick ( Button *b )
{
    std::string why;
    int trace = atoi ( b->name + strlen ( "ri_b3rivals_locate " ) );
    std::string ip = RiRivalGoalsLocateFrame ( trace, &why );
    if ( ip.empty () ) { SetStatus ( why ); return; }
    SetStatus ( T ( UT ( "rivals.ui.located", "{1} Internal Services Machine ({2}) is in your links. Delete the forged log there." ),
                    RiGoals ().traces [trace].company.c_str (), ip.c_str () ) );
}
void PageClick ( Button * ) { ++g_trailPage; g_sig.clear (); }
void CardPageClick ( Button * ) { ++g_cardPage; g_sig.clear (); }

void Add ( const std::string &name, const ZRect &r, const char *caption, const char *tip,
           void (*draw) ( Button *, bool, bool ), void (*click) ( Button * ) )
{
    char n [96], c [128], t [128];
    UplinkStrncpy ( n, name.c_str (), sizeof ( n ) );
    UplinkStrncpy ( c, caption, sizeof ( c ) );
    UplinkStrncpy ( t, tip, sizeof ( t ) );         // tooltips stay under 128 characters
    EclRegisterButton ( r.x, r.y, r.w, r.h, c, t, n );
    EclRegisterButtonCallbacks ( n, draw, click, button_click, button_highlight );
    g_dyn.push_back ( name );
}

void RemoveDynamic ()
{
    for ( size_t i = 0; i < g_dyn.size (); ++i ) {
        char n [96];
        UplinkStrncpy ( n, g_dyn [i].c_str (), sizeof ( n ) );
        if ( EclGetButton ( n ) ) EclRemoveButton ( n );
    }
    g_dyn.clear ();
}

std::string Signature ()
{
    std::string s;
    ZRect f = FrameRect ();
    char b [160];
    snprintf ( b, sizeof ( b ), "%d,%d,%d,%d|%d|%d|", f.x, f.y, f.w, f.h, g_trailPage, g_cardPage );
    s += b;
    RiRivalWorld &w = RiRivals ();
    for ( size_t i = 0; i < w.states.size (); ++i ) s += w.states [i].exposed ? 'x' : w.states [i].allied ? 'a' : '-';
    RiGoalBook &book = RiGoals ();
    for ( size_t i = 0; i < book.traces.size (); ++i ) {
        const RiTraceLead &t = book.traces [i];
        bool linked = false;
        if ( t.framed ) RiRivalGoalsFrameServer ( (int) i, &linked );
        snprintf ( b, sizeof ( b ), "|%d,%lld,%d,%d%d%d%d%d", t.rival, t.day, t.strength, t.followed, t.framed, t.scrubbed,
                   t.framed && RiRivalGoalsFrameLogPresent ( (int) i ) ? 1 : 0, linked ? 1 : 0 );
        s += b;
    }
    return s;
}

void Rebuild ()
{
    RemoveDynamic ();
    if ( !Ready () ) return;
    long long today = Today ();
    RiRivalWorld &w = RiRivals ();
    RiGoalBook &book = RiGoals ();
    Layout l = Compute ( FrameRect (), RivalCount (), FrameCount () );
    if ( l.cardFirst == 0 ) g_cardPage = 0;             // past the last page: back to the first

    if ( l.cardPages > 1 ) {
        int first = l.cardFirst + 1, last = l.cardFirst + l.cards < l.cardsAll ? l.cardFirst + l.cards : l.cardsAll;
        std::string cap = T ( UT ( "rivals.ui.page", "{1}-{2} of {3}  >" ), N ( first ).c_str (), N ( last ).c_str (), N ( (long long) l.cardsAll ).c_str () );
        int pw = ZTextWidth ( cap.c_str (), HELVETICA_10 ) + 18;
        Add ( "ri_b3rivals_cpage", ZRectMake ( l.x0 + l.w - pw, l.rivalsLabelY + 1, pw, RV_BTN_H ), cap.c_str (),
              UT ( "rivals.ui.card_page_tip", "Next page of rivals" ), PillDraw, CardPageClick );
    }
    for ( int i = l.cardFirst; i < l.cardFirst + l.cards && i < l.cardsAll; ++i ) {
        int y = l.cardsY + ( i - l.cardFirst ) * ( RV_CARD_H + RV_CARD_GAP );
        char n [64];
        snprintf ( n, sizeof ( n ), "ri_b3rivals_row %d", i );
        std::string tip = UT ( ( "rivals.data." + w.defs [i].id + ".personality" ).c_str (), w.defs [i].personality.c_str () );
        Add ( n, ZRectMake ( l.x0, y, 260, RV_CARD_H / 2 ), "", tip.c_str (), NoDraw, NULL );
        RivalRow r = BuildRival ( i, today );
        if ( !r.canAlly ) continue;
        int bx = l.x0 + l.w - 12, by = y + 27;
        if ( r.canExpose ) {
            bx -= 76;
            snprintf ( n, sizeof ( n ), "ri_b3rivals_expose %d", i );
            Add ( n, ZRectMake ( bx, by, 76, RV_BTN_H ), UT ( "rivals.ui.expose", "Expose" ), UT ( "rivals.ui.expose_tip", "Send their case notes to the authorities" ), PillDraw, ExposeClick );
            bx -= 6;
        }
        bx -= 110;
        snprintf ( n, sizeof ( n ), "ri_b3rivals_act %d", i );
        Add ( n, ZRectMake ( bx, by, 110, RV_BTN_H ), UT ( "rivals.ui.ally", "Offer alliance" ), UT ( "rivals.ui.ally_tip", "Requires their case notes on your gateway" ), PillDraw, AllyClick );
    }

    std::vector<int> order;
    RiTrailOrder ( w, book, order );
    int pages = order.empty () ? 1 : ( (int) order.size () + l.trailRows - 1 ) / l.trailRows;
    if ( g_trailPage >= pages || g_trailPage < 0 ) g_trailPage = 0;
    g_trails.clear ();
    for ( int k = g_trailPage * l.trailRows; k < (int) order.size () && (int) g_trails.size () < l.trailRows; ++k ) g_trails.push_back ( order [k] );
    for ( size_t k = 0; k < g_trails.size (); ++k ) {
        if ( !RiTrailFollowable ( book.traces [g_trails [k]], w ) ) continue;
        char n [64];
        snprintf ( n, sizeof ( n ), "ri_b3rivals_follow %d", g_trails [k] );
        Add ( n, ZRectMake ( l.x0 + l.w - 4 - BTN_W, l.trailsY + (int) k * RV_ROW_H + 3, BTN_W, RV_BTN_H ), UT ( "rivals.ui.follow", "Follow" ),
              UT ( "rivals.ui.follow_tip", "Follow the trail: the rival's gateway goes into your links" ), PillDraw, FollowClick );
    }
    if ( pages > 1 ) {
        int first = g_trailPage * l.trailRows + 1, last = first + (int) g_trails.size () - 1;
        std::string cap = T ( UT ( "rivals.ui.page", "{1}-{2} of {3}  >" ), N ( first ).c_str (), N ( last ).c_str (), N ( (long long) order.size () ).c_str () );
        int pw = ZTextWidth ( cap.c_str (), HELVETICA_10 ) + 18;
        Add ( "ri_b3rivals_page", ZRectMake ( l.x0 + l.w - pw, l.trailsLabelY + 1, pw, RV_BTN_H ), cap.c_str (),
              UT ( "rivals.ui.page_tip", "Next page of trails" ), PillDraw, PageClick );
    }

    RiFrameOrder ( book, g_frames );
    for ( int k = 0; k < (int) g_frames.size () && k < l.frameRows; ++k ) {
        FrameRow r = BuildFrame ( g_frames [k], today );
        if ( !r.locate ) continue;
        char n [64];
        snprintf ( n, sizeof ( n ), "ri_b3rivals_locate %d", g_frames [k] );
        Add ( n, ZRectMake ( l.x0 + l.w - 4 - BTN_W, l.framesY + k * RV_ROW_H + 3, BTN_W, RV_BTN_H ), UT ( "rivals.ui.locate", "Locate" ),
              UT ( "rivals.ui.locate_tip", "Put the server with the forged log in your links" ), PillDraw, LocateClick );
    }
    g_sig = Signature ();
}

}   // namespace

// ---- screen --------------------------------------------------------------------------------------------

void RivalsInterface::Create ()
{
    if ( IsVisible () ) return;
    RiRivalsEnsureData ();
    RiGoals ().Resize ( RiRivals ().defs.size () );
    int x = RV_X, y = RV_Y, w = RV_W, h = RV_H;
    WindowLayoutPanelBox ( x, y, w, h, RV_MIN_W, RV_MIN_H );   // lays itself out in the box the player gives it, between menu bar and dock
    EclRegisterButton ( x, y, w, h, "", "", (char *) RV_BG );
    EclRegisterButtonCallbacks ( (char *) RV_BG, WindowDraw, WindowClick, button_click, button_highlight );
    g_sig.clear ();
    Rebuild ();
}
void RivalsInterface::Remove ()
{
    if ( !IsVisible () ) return;
    RemoveDynamic ();
    EclRemoveButton ( (char *) RV_BG );
    g_sig.clear ();
    LocalInterfaceScreen::Remove ();
}
void RivalsInterface::Update ()
{
    if ( !IsVisible () || !Ready () ) return;
    if ( Signature () != g_sig ) Rebuild ();
}
bool RivalsInterface::IsVisible () { return EclGetButton ( (char *) RV_BG ) != NULL; }
int RivalsInterface::ScreenID () { return SCREEN_RI_RIVALS; }

// ---- text view (bot, smoke) -----------------------------------------------------------------------------

std::string RiRivalsScreenText ()
{
    if ( !Ready () ) return "error: no game running\n";
    RiRivalsEnsureData ();
    RiRivalWorld &w = RiRivals ();
    RiGoalBook &book = RiGoals ();
    book.Resize ( w.defs.size () );
    long long today = Today ();
    static const char *kLevels [] = { "none", "kind", "target", "full" };
    std::string out;
    char b [1024];
    for ( int i = 0; i < RivalCount (); ++i ) {
        RivalRow r = BuildRival ( i, today );
        snprintf ( b, sizeof ( b ), "rival|%s|status=%s|intel=%s|goal=%s|ally=%d|expose=%d\n", r.handle.c_str (), r.status.c_str (),
                   kLevels [r.intel.level & 3], r.goal.c_str (), r.canAlly ? 1 : 0, r.canExpose ? 1 : 0 );
        out += b;
    }
    std::vector<int> order;
    RiTrailOrder ( w, book, order );
    for ( size_t k = 0; k < order.size (); ++k ) {
        TrailRow r = BuildTrail ( order [k], today );
        snprintf ( b, sizeof ( b ), "trail|%d|%s|%s|%s|%s|leads=%s|follow=%d\n", r.trace, r.age.c_str (), r.who.c_str (), r.company.c_str (),
                   r.gradeText.c_str (), r.leads.c_str (), r.follow ? 1 : 0 );
        out += b;
    }
    std::vector<int> frames;
    RiFrameOrder ( book, frames );
    for ( size_t k = 0; k < frames.size (); ++k ) {
        FrameRow r = BuildFrame ( frames [k], today );
        snprintf ( b, sizeof ( b ), "frame|%d|%s|%s|%s|%s|locate=%d|linked=%d\n", r.trace, r.age.c_str (), r.who.c_str (), r.company.c_str (),
                   r.state.c_str (), r.locate ? 1 : 0, r.linked ? 1 : 0 );
        out += b;
    }
    bool open = EclGetButton ( (char *) RV_BG ) != NULL;
    snprintf ( b, sizeof ( b ), "screen|open=%d|page=%d|rows=%d|buttons=%d|status=%s\n", open ? 1 : 0, g_trailPage, (int) g_trails.size (), open ? (int) g_dyn.size () : 0, g_status.c_str () );
    out += b;
    return out;
}

void RiRivalsScreenShow ( bool open )
{
    if ( !Ready () ) return;
    if ( open && LI ()->InScreen () != SCREEN_RI_RIVALS ) LI ()->RunScreen ( SCREEN_RI_RIVALS );
    if ( !open && LI ()->InScreen () == SCREEN_RI_RIVALS ) LI ()->RunScreen ( SCREEN_NONE );
}

RI_REGISTER_LOCAL_SCREEN ( SCREEN_RI_RIVALS, RivalsInterface );
static const RiHudButton kRivalsButton = { "ri_b3rivals_open", "Rivals", "Persistent rival hackers", NULL, NULL, NULL, SCREEN_RI_RIVALS, NULL, NULL, 35 };
RI_REGISTER_HUD_BUTTON ( kRivalsButton );
