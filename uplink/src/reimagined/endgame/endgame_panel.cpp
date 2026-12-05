// ReImagined (E5): endgame screens. The Standing panel (toolbar), the Hall of Agents, legacy and
// New Game+ variant choices (login screen), and Retire this agent (Agent Status). State: endgame_game.cpp.

#include "stdafx.h"

#include <GL/gl.h>
#include <GL/glu.h>

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "eclipse.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"
#include "game/game.h"
#include "network/network.h"
#include "options/options.h"
#include "world/world.h"
#include "world/player.h"

#include "reimagined/core/hudbuttons.h"
#include "reimagined/difficulty/difficulty_game.h"
#include "reimagined/endgame/endgame.h"
#include "reimagined/localization/localization.h"
#include "reimagined/ngplus/ngplus.h"
#include "reimagined/ui/themedraw.h"

#include "mmgr.h"

namespace {

#define HALL_W    560
#define HALL_H    330
#define HALL_ROWS 10
#define STAND_W   440
#define STAND_H   330
#define STAND_ROWS 11

void PanelDraw ( Button *button, bool, bool )
{
    bool glassPanel = RiGlassPanelBox ( button->x, button->y, button->width, button->height );
    if ( !glassPanel ) {
        glBegin ( GL_QUADS );
            SetColour ( "PanelBackgroundA" );  glVertex2i ( button->x, button->y + button->height );
            SetColour ( "PanelBackgroundB" );  glVertex2i ( button->x, button->y );
            SetColour ( "PanelBackgroundA" );  glVertex2i ( button->x + button->width, button->y );
            SetColour ( "PanelBackgroundB" );  glVertex2i ( button->x + button->width, button->y + button->height );
        glEnd ();
        SetColour ( "PanelBorder" );
        border_draw ( button );
    }
}

int ScreenW () { return app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ); }
int ScreenH () { return app->GetOptions ()->GetOptionValue ( "graphics_screenheight" ); }

void Text ( int x, int y, int w, int h, const char *caption, const char *name )
{
    EclRegisterButton ( x, y, w, h, (char *) caption, (char *) "", (char *) name );
    EclRegisterButtonCallbacks ( (char *) name, textbutton_draw, NULL, NULL, NULL );
}

void Push ( int x, int y, int w, int h, const char *caption, const char *tip, const char *name, void (*click) ( Button * ),
            void (*draw) ( Button *, bool, bool ) = NULL )
{
    EclRegisterButton ( x, y, w, h, (char *) caption, (char *) tip, (char *) name );
    EclRegisterButtonCallbacks ( (char *) name, draw ? draw : textbutton_draw, click, button_click, button_highlight );
}

std::string Credits ( long long n )
{
    char digits [32], out [48];
    snprintf ( digits, sizeof ( digits ), "%lld", n < 0 ? -n : n );
    int len = (int) strlen ( digits ), o = 0;
    if ( n < 0 ) out [o++] = '-';
    for ( int i = 0; i < len; ++i ) {
        out [o++] = digits [i];
        if ( ( len - i - 1 ) % 3 == 0 && i < len - 1 ) out [o++] = ',';
    }
    out [o++] = 'c';
    out [o] = 0;
    return out;
}

// Captions are set at once (EclRegisterCaptionChange types them in over a moment).
void Caption ( const char *name, const char *text )
{
    Button *b = EclGetButton ( (char *) name );
    if ( !b ) return;
    b->SetCaption ( (char *) text );
    EclDirtyButton ( (char *) name );
}

std::string Int ( long long n ) { char b [32]; snprintf ( b, sizeof ( b ), "%lld", n ); return b; }

std::string VariantTitle ( const std::string &id )
{
    if ( id.empty () || id == "standard" ) return UT ( "reimagined.e5.variant_standard", "Standard" );
    const RiEgVariant *v = RiEndgameData ().FindVariant ( id );
    return UT ( ( "reimagined.e5.variant_" + id ).c_str (), v ? v->title.c_str () : id.c_str () );
}

std::string VariantTip ( const std::string &id )
{
    if ( id.empty () || id == "standard" ) return UT ( "reimagined.e5.variant_standard_tip", "New Game+ as usual. Click to choose a variant ruleset." );
    const RiEgVariant *v = RiEndgameData ().FindVariant ( id );
    return UT ( ( "reimagined.e5.variant_" + id + "_tip" ).c_str (), v ? v->tip.c_str () : "" );
}

std::string LegacyTitle ( const std::string &id )
{
    if ( id.empty () || id == "none" ) return UT ( "reimagined.e5.legacy_none", "keep for later" );
    const RiEgLegacyOption *o = RiEndgameData ().FindLegacy ( id );
    return UT ( ( "reimagined.e5.legacy_" + id ).c_str (), o ? o->title.c_str () : id.c_str () );
}

std::string LegacyTip ( const std::string &id )
{
    if ( id.empty () || id == "none" ) return UT ( "reimagined.e5.legacy_none_tip", "A retired agent left you something. Click to choose it for this new agent; it can be used once." );
    const RiEgLegacyOption *o = RiEndgameData ().FindLegacy ( id );
    return UT ( ( "reimagined.e5.legacy_" + id + "_tip" ).c_str (), o ? o->tip.c_str () : "" );
}

std::string TitleFor ( int score )
{
    int t = RiEgTitleIndex ( RiEndgameData (), score );
    if ( t < 0 ) return "";
    const RiEgTitle &title = RiEndgameData ().titles [t];
    return UT ( ( "reimagined.e5.title_" + title.id ).c_str (), title.title.c_str () );
}

std::string DifficultyLabel ( const std::string &id ) { return id.empty () ? std::string () : RiDiffChoiceLabel ( id ); }

// ---- login screen: Hall of Agents, legacy, variant ------------------------------------------------------

int  g_mx = 0, g_my = 0;
bool g_menu = false;
void (*g_draw) ( Button *, bool, bool ) = NULL;

void HallOpen ();
void HallClose ();
bool g_hallOpen = false;
int  g_hallTop = 0;

void HallClick ( Button * ) { if ( g_hallOpen ) HallClose (); else HallOpen (); }

void LegacyRefresh ()
{
    if ( !EclGetButton ( (char *) "ri_e5_legacy" ) ) return;
    std::string id = RiEndgameLegacyId ( RiEndgamePendingLegacy () );
    char caption [160];
    UtFormat ( caption, sizeof ( caption ), UT ( "reimagined.e5.legacy_button", "Legacy: {1}" ), LegacyTitle ( id ).c_str () );
    Caption ( "ri_e5_legacy", caption );
    EclGetButton ( (char *) "ri_e5_legacy" )->SetTooltip ( (char *) LegacyTip ( id ).c_str () );
}

void LegacyClick ( Button * )
{
    RiEndgameSetPendingLegacy ( ( RiEndgamePendingLegacy () + 1 ) % RiEndgameLegacyCount () );
    LegacyRefresh ();
}

void VariantClick ( Button * )
{
    RiEndgameSetPendingVariant ( ( RiEndgamePendingVariant () + 1 ) % RiEndgameVariantCount () );
    RiEndgameVariantPanelRefresh ();
}

// ---- Hall of Agents panel -------------------------------------------------------------------------------------

void HallRows ()
{
    const RiEgProfile &p = RiEndgameProfile ();
    const int x = ScreenW () / 2 - HALL_W / 2, y = ScreenH () / 2 - HALL_H / 2;
    int n = (int) p.hall.size ();
    for ( int i = 0; i < HALL_ROWS; ++i ) {
        char name [48], tipName [48];
        snprintf ( name, sizeof ( name ), "ri_e5_hallrow %d", i );
        snprintf ( tipName, sizeof ( tipName ), "ri_e5_hallsub %d", i );
        EclRemoveButton ( name );
        EclRemoveButton ( tipName );
        int k = n - 1 - ( g_hallTop + i );                      // newest first
        if ( k < 0 ) continue;
        const RiEgHallEntry &e = p.hall [k];
        std::string cause = e.cause == "died" ? UT ( "reimagined.e5.hall_died", "fell" ) : UT ( "reimagined.e5.hall_retired", "retired" );
        std::string title = TitleFor ( e.score );
        char line [256], sub [320];
        UtFormat ( line, sizeof ( line ), UT ( "reimagined.e5.hall_row", "{1}  ({2})   rating {3}{4}   {5}" ),
                   e.handle.c_str (), cause.c_str (), Int ( e.score ).c_str (), title.empty () ? "" : ( ", " + title ).c_str (), Credits ( e.balance ).c_str () );
        std::string mode = DifficultyLabel ( e.difficulty );
        if ( e.ngLevel > 0 ) mode += "  NG+" + Int ( e.ngLevel );
        if ( !e.variant.empty () ) mode += " " + VariantTitle ( e.variant );
        UtFormat ( sub, sizeof ( sub ), UT ( "reimagined.e5.hall_sub", "{1} days, {2} systems hacked, {3} people hurt, {4} high-security hacks.  {5}.  {6}" ),
                   Int ( e.days ).c_str (), Int ( e.systems ).c_str (), Int ( e.people ).c_str (), Int ( e.highsec ).c_str (), mode.c_str (), e.date.c_str () );
        Text ( x + 15, y + 40 + i * 27, HALL_W - 30, 14, line, name );
        Text ( x + 25, y + 53 + i * 27, HALL_W - 40, 13, sub, tipName );
    }
    char count [128];
    if ( n == 0 ) snprintf ( count, sizeof ( count ), "%s", UT ( "reimagined.e5.hall_empty", "No agent has retired or fallen yet. Retire an agent from Agent Status to archive them here." ) );
    else UtFormat ( count, sizeof ( count ), UT ( "reimagined.e5.hall_count", "{1} agents on record." ), Int ( n ).c_str () );
    Caption ( "ri_e5_hallcount", count );
}

void HallPage ( Button *button )
{
    int n = (int) RiEndgameProfile ().hall.size ();
    g_hallTop += strcmp ( button->name, "ri_e5_halldown" ) == 0 ? HALL_ROWS : -HALL_ROWS;
    if ( g_hallTop > n - 1 ) g_hallTop = ( ( n - 1 ) / HALL_ROWS ) * HALL_ROWS;
    if ( g_hallTop < 0 ) g_hallTop = 0;
    HallRows ();
}

void HallCloseClick ( Button * ) { HallClose (); }

void HallOpen ()
{
    if ( g_hallOpen ) return;
    g_hallOpen = true;
    g_hallTop = 0;
    RiEndgameReloadProfile ();
    const int x = ScreenW () / 2 - HALL_W / 2, y = ScreenH () / 2 - HALL_H / 2;
    EclRegisterButton ( x, y, HALL_W, HALL_H, (char *) "", (char *) "", (char *) "ri_e5_hallbg" );
    EclRegisterButtonCallbacks ( (char *) "ri_e5_hallbg", PanelDraw, NULL, NULL, NULL );
    Text ( x + 8, y + 6, HALL_W - 120, 20, UT ( "reimagined.e5.hall_title", "Hall of Agents" ), "ri_e5_halltitle" );
    Push ( x + HALL_W - 28, y + 6, 20, 16, "X", UT ( "reimagined.e5.close", "Close" ), "ri_e5_hallclose", HallCloseClick );
    Push ( x + HALL_W - 70, y + 6, 25, 16, "^", UT ( "reimagined.e5.up", "Newer" ), "ri_e5_hallup", HallPage );
    Push ( x + HALL_W - 100, y + 6, 25, 16, "v", UT ( "reimagined.e5.down", "Older" ), "ri_e5_halldown", HallPage );
    Text ( x + 15, y + HALL_H - 26, HALL_W - 30, 18, "", "ri_e5_hallcount" );
    HallRows ();
}

void HallClose ()
{
    static const char *fixed [] = { "ri_e5_hallbg", "ri_e5_halltitle", "ri_e5_hallclose", "ri_e5_hallup", "ri_e5_halldown", "ri_e5_hallcount", NULL };
    for ( int i = 0; fixed [i]; ++i ) EclRemoveButton ( (char *) fixed [i] );
    for ( int i = 0; i < HALL_ROWS; ++i ) {
        char n [48];
        snprintf ( n, sizeof ( n ), "ri_e5_hallrow %d", i ); EclRemoveButton ( n );
        snprintf ( n, sizeof ( n ), "ri_e5_hallsub %d", i ); EclRemoveButton ( n );
    }
    g_hallOpen = false;
}

// ---- Standing (toolbar) ------------------------------------------------------------------------------------------

bool g_standOpen = false;

void StandingRefresh ()
{
    if ( !g_standOpen ) return;
    const RiEgData &d = RiEndgameData ();
    std::vector<RiEgRow> rows = RiEndgameStandings ();
    int rank = RiEgPlayerRank ( rows );
    const int x = ScreenW () / 2 - STAND_W / 2, y = ScreenH () / 2 - STAND_H / 2;
    int score = rank > 0 ? rows [rank - 1].score : 0;

    char line [320];
    UtFormat ( line, sizeof ( line ), UT ( "reimagined.e5.stand_rank", "You are ranked #{1} of {2} agents, rating {3}." ),
               Int ( rank ).c_str (), Int ( (long long) rows.size () ).c_str (), Int ( score ).c_str () );
    Caption ( "ri_e5_st_rank", line );
    if ( rank == 1 ) {
        int second = rows.size () > 1 ? rows [1].score : 0;
        UtFormat ( line, sizeof ( line ), UT ( "reimagined.e5.stand_leader_you", "You lead the board, {1} ahead of {2}." ),
                   Int ( score - second ).c_str (), rows.size () > 1 ? rows [1].handle.c_str () : "-" );
    }
    else UtFormat ( line, sizeof ( line ), UT ( "reimagined.e5.stand_leader", "Leader: {1} at {2}. Gap to #1: {3}." ),
                    rows [0].handle.c_str (), Int ( rows [0].score ).c_str (), Int ( rows [0].score - score ).c_str () );
    Caption ( "ri_e5_st_leader", line );

    int t = RiEgTitleIndex ( d, score );
    std::string now = t >= 0 ? TitleFor ( score ) : std::string ( UT ( "reimagined.e5.stand_no_title", "none yet" ) );
    if ( t + 1 < (int) d.titles.size () ) {
        const RiEgTitle &next = d.titles [t + 1];
        UtFormat ( line, sizeof ( line ), UT ( "reimagined.e5.stand_title_next", "Title: {1}. Next: {2} at rating {3}." ), now.c_str (),
                   UT ( ( "reimagined.e5.title_" + next.id ).c_str (), next.title.c_str () ), Int ( next.score ).c_str () );
    }
    else UtFormat ( line, sizeof ( line ), UT ( "reimagined.e5.stand_title", "Title: {1}." ), now.c_str () );
    Caption ( "ri_e5_st_title", line );

    // The table: the top of the board, then the player's neighbourhood if they are further down.
    std::vector<int> show;
    int head = rank > 0 && rank <= STAND_ROWS - 1 ? STAND_ROWS : STAND_ROWS - 4;
    for ( int i = 0; i < head && i < (int) rows.size (); ++i ) show.push_back ( i );
    if ( rank > head ) {
        show.push_back ( -1 );                                     // "..."
        for ( int i = rank - 2; i <= rank && i < (int) rows.size (); ++i ) if ( i >= head ) show.push_back ( i );
    }
    for ( int r = 0; r < STAND_ROWS; ++r ) {
        char name [48];
        snprintf ( name, sizeof ( name ), "ri_e5_st_row %d", r );
        EclRemoveButton ( name );
        if ( r >= (int) show.size () ) continue;
        if ( show [r] < 0 ) { Text ( x + 20, y + 110 + r * 16, STAND_W - 40, 14, "...", name ); continue; }
        const RiEgRow &row = rows [show [r]];
        std::string title = TitleFor ( row.score );
        snprintf ( line, sizeof ( line ), "%s%3d.  %-16s %6d   %s", row.player ? "> " : "  ", show [r] + 1, row.handle.c_str (), row.score, title.c_str () );
        Text ( x + 20, y + 110 + r * 16, STAND_W - 40, 14, line, name );
    }

    std::string note;
    if ( RiEndgameRaised () ) note = UT ( "reimagined.e5.stand_raised", "You have already raised this agent's difficulty." );
    else if ( RiEndgameRaiseAllowed () ) note = UT ( "reimagined.e5.stand_raise_ready", "You may now raise this agent's difficulty once, from the Level button." );
    else {
        char buf [256];
        UtFormat ( buf, sizeof ( buf ), UT ( "reimagined.e5.stand_raise_rule", "Reach the top {1} or rating {2} to raise this agent's difficulty once." ),
                   Int ( d.raiseTop ).c_str (), Int ( d.raiseMinScore ).c_str () );
        note = buf;
    }
    Caption ( "ri_e5_st_note", note.c_str () );
}

void StandingClose ()
{
    static const char *fixed [] = { "ri_e5_st_bg", "ri_e5_st_titlebar", "ri_e5_st_close", "ri_e5_st_rank", "ri_e5_st_leader", "ri_e5_st_title", "ri_e5_st_note", NULL };
    for ( int i = 0; fixed [i]; ++i ) EclRemoveButton ( (char *) fixed [i] );
    for ( int i = 0; i < STAND_ROWS; ++i ) { char n [48]; snprintf ( n, sizeof ( n ), "ri_e5_st_row %d", i ); EclRemoveButton ( n ); }
    g_standOpen = false;
}

void StandingCloseClick ( Button * ) { StandingClose (); }

void StandingOpen ()
{
    if ( g_standOpen ) return;
    g_standOpen = true;
    RiEndgameUpdate ();
    const int x = ScreenW () / 2 - STAND_W / 2, y = ScreenH () / 2 - STAND_H / 2;
    EclRegisterButton ( x, y, STAND_W, STAND_H, (char *) "", (char *) "", (char *) "ri_e5_st_bg" );
    EclRegisterButtonCallbacks ( (char *) "ri_e5_st_bg", PanelDraw, NULL, NULL, NULL );
    Text ( x + 8, y + 6, STAND_W - 50, 20, UT ( "reimagined.e5.stand_titlebar", "Standing" ), "ri_e5_st_titlebar" );
    Push ( x + STAND_W - 28, y + 6, 20, 16, "X", UT ( "reimagined.e5.close", "Close" ), "ri_e5_st_close", StandingCloseClick );
    Text ( x + 15, y + 36, STAND_W - 30, 18, "", "ri_e5_st_rank" );
    Text ( x + 15, y + 58, STAND_W - 30, 18, "", "ri_e5_st_leader" );
    Text ( x + 15, y + 80, STAND_W - 30, 18, "", "ri_e5_st_title" );
    Text ( x + 15, y + STAND_H - 28, STAND_W - 30, 18, "", "ri_e5_st_note" );
    StandingRefresh ();
}

void HudClick ( Button * ) { RiEndgameStandingToggle (); }

const RiHudButton kStandingButton = {
    "ri_e5_hud", "Standing", "Your place among Uplink's agents, your title, and the leader",
    NULL, NULL, NULL,
    0, HudClick, NULL, 61
};
RI_REGISTER_HUD_BUTTON ( kStandingButton );

// ---- Agent Status: Retire this agent ------------------------------------------------------------------------------

void RetireFinal ( Button * )
{
    remove_msgbox ();
    RiEndgameRetire ();
}

void RetireFirst ( Button * )
{
    remove_msgbox ();
    Player *p = game && game->GetWorld () ? game->GetWorld ()->GetPlayer () : NULL;
    if ( !p ) return;
    char msg [512];
    const RiEgData &d = RiEndgameData ();
    if ( RiEgLegacyEarned ( d, p->rating.uplinkscore ) )
        UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.e5.retire_confirm2_legacy",
                   "Last chance.\n{1} will be archived in the Hall of Agents and taken off the roster.\nYour next new agent may take one small legacy from them." ), p->handle );
    else
        UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.e5.retire_confirm2",
                   "Last chance.\n{1} will be archived in the Hall of Agents and taken off the roster.\n(Retire at rating {2} or more to leave a legacy.)" ), p->handle, Int ( d.legacyMinScore ).c_str () );
    create_yesnomsgbox ( UT ( "reimagined.e5.retire_title", "Retire this agent" ), msg, RetireFinal );
}

void RetireClick ( Button * )
{
    Player *p = game && game->GetWorld () ? game->GetWorld ()->GetPlayer () : NULL;
    if ( !p ) return;
    char msg [512];
    UtFormat ( msg, sizeof ( msg ), UT ( "reimagined.e5.retire_confirm",
               "Retire {1} for good?\nThis ends the agent: you cannot play {1} again. This cannot be undone." ), p->handle );
    create_yesnomsgbox ( UT ( "reimagined.e5.retire_title", "Retire this agent" ), msg, RetireFirst );
}

} // namespace


// ---- login screen ------------------------------------------------------------------------------------------------

void RiEndgameVariantPanelRefresh ()
{
    EclRemoveButton ( (char *) "ri_e5_variant" );
    if ( !g_menu || RiNgPendingChoice ().level <= 0 || RiEndgameVariantCount () <= 1 ) { if ( RiNgPendingChoice ().level <= 0 ) RiEndgameSetPendingVariant ( 0 ); return; }
    std::string id = RiEndgameVariantId ( RiEndgamePendingVariant () );
    char caption [160];
    UtFormat ( caption, sizeof ( caption ), UT ( "reimagined.e5.variant_button", "NG+ rules: {1}" ), VariantTitle ( id ).c_str () );
    Push ( g_mx, g_my + 50, 130, 20, caption, VariantTip ( id ).c_str (), "ri_e5_variant", VariantClick, g_draw );
    if ( app->GetNetwork ()->STATUS == NETWORK_CLIENT ) EclRegisterButtonCallbacks ( (char *) "ri_e5_variant", g_draw ? g_draw : textbutton_draw, NULL, NULL, NULL );
}

void RiEndgameMenuCreate ( int x, int y, void (*draw) ( Button *, bool, bool ) )
{
    RiEndgameMenuRemove ();
    g_menu = true;
    g_mx = x; g_my = y; g_draw = draw;
    RiEndgameReloadProfile ();
    Push ( x, y, 130, 20, UT ( "reimagined.e5.hall_button", "Hall of Agents" ), UT ( "reimagined.e5.hall_button_tip", "Agents of this profile who retired or fell" ), "ri_e5_hall", HallClick, draw );
    if ( RiEndgameProfile ().legacyAvailable ) {
        Push ( x, y + 25, 130, 20, "", "", "ri_e5_legacy", LegacyClick, draw );
        if ( app->GetNetwork ()->STATUS == NETWORK_CLIENT ) EclRegisterButtonCallbacks ( (char *) "ri_e5_legacy", draw ? draw : textbutton_draw, NULL, NULL, NULL );
        LegacyRefresh ();
    }
    else RiEndgameSetPendingLegacy ( 0 );
    RiEndgameVariantPanelRefresh ();
}

void RiEndgameMenuRemove ()
{
    HallClose ();
    EclRemoveButton ( (char *) "ri_e5_hall" );
    EclRemoveButton ( (char *) "ri_e5_legacy" );
    EclRemoveButton ( (char *) "ri_e5_variant" );
    g_menu = false;
}

void RiEndgameMenuRefresh () { if ( g_menu ) RiEndgameMenuCreate ( g_mx, g_my, g_draw ); }

bool RiEndgameHallOpen () { return g_hallOpen; }

// ---- Agent Status ---------------------------------------------------------------------------------------------------

void RiEndgameStatusCreate ( int x, int y, int w )
{
    EclRegisterButton ( x, y, w, 18, (char *) UT ( "reimagined.e5.retire_button", "Retire this agent" ),
                        (char *) UT ( "reimagined.e5.retire_button_tip", "End this agent deliberately and archive them in the Hall of Agents" ), (char *) "ri_e5_retire" );
    EclRegisterButtonCallbacks ( (char *) "ri_e5_retire", textbutton_draw, RetireClick, button_click, button_highlight );
}

void RiEndgameStatusRemove () { EclRemoveButton ( (char *) "ri_e5_retire" ); }

// ---- Standing ----------------------------------------------------------------------------------------------------

bool RiEndgameStandingOpen () { return g_standOpen; }
void RiEndgameStandingToggle () { if ( g_standOpen ) StandingClose (); else StandingOpen (); }
