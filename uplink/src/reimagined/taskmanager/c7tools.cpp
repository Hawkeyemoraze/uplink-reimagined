// ReImagined (C7): tool bars for Ransomware (and, in later PRs, Botnet_Controller and
// Update_Implant). Engine: reimagined/c7/c7game.h. Design: docs/reimagined/design/C7_CYBERCRIME.md
//
// Each tool is one status bar under the top toolbar, in the rows below the C1 tools.
// Ransomware: click once to arm against the connected system, click again to lock it.
// Once a result is shown, a click closes the tool.
// On profiles with the extortion flow, a click while not on a target opens the Ransom Desk:
// a window listing the cases, with the negotiation moves and the leak outlets.

#ifdef WIN32
#include <windows.h>
#endif

#include <stdio.h>
#include <string.h>
#include <time.h>

#include <string>
#include <vector>

#include <GL/gl.h>

#include "eclipse.h"
#include "gucci.h"
#include "vanbakel.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"

#include "game/game.h"

#include "interface/taskmanager/uplinktask.h"

#include "reimagined/core/toolregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/c7/c7game.h"
#include "reimagined/c7/extortgame.h"
#include "reimagined/taskmanager/c7bar.h"

#include "mmgr.h"

namespace {

// ---- Ransomware ---------------------------------------------------------------------

class Ransomware : public C7Bar
{
    // IDLE, ARMED and DONE are the old lock-and-wait flow. Profiles with the extortion feature
    // (extortgame.h) go ARMED -> ENCRYPTING -> LOCKED -> (WIPING) -> DONE.
    enum { IDLE, ARMED, ENCRYPTING, LOCKED, WIPING, DONE };
    int    state;
    time_t armedAt;
    std::string targetIp, targetName;
    int    ticksDone, ticksNeeded;

    std::string Line ( const char *text ) { return C7Bar::Line ( UT ( "reimagined.c7.ransom_label", "Ransomware" ), text ); }

    // ---- the Ransom Desk ----
    enum { DESK_X = 250, DESK_Y = 290, DESK_W = 300 };
    size_t      deskCase;
    std::string deskMessage, deskArmed;
    time_t      deskMessageAt, deskArmedAt, deskRefreshed;

    struct DeskAction { const char *what; const char *key; const char *english; const char *tipKey; const char *tip; int move; int leak; bool confirm; };
    static const DeskAction *Actions ( int *count )
    {
        static const DeskAction actions [] = {
            { "lower",   "reimagined.c7x.btn_lower",   "Lower",    "reimagined.c7x.tip_lower",   "Drop your demand. They move towards you faster next round",                   RI_MOVE_LOWER,    -1, false },
            { "raise",   "reimagined.c7x.btn_raise",   "Raise",    "reimagined.c7x.tip_raise",   "Raise your demand. Needs stolen files, and they may walk away",               RI_MOVE_RAISE,    -1, false },
            { "proof",   "reimagined.c7x.btn_proof",   "Proof",    "reimagined.c7x.tip_proof",   "Send a sample of the stolen files. They take the leak more seriously",       RI_MOVE_PROOF,    -1, false },
            { "accept",  "reimagined.c7x.btn_accept",  "Accept",   "reimagined.c7x.tip_accept",  "Take their current offer",                                                    RI_MOVE_ACCEPT,   -1, true  },
            { "extend",  "reimagined.c7x.btn_extend",  "Extend",   "reimagined.c7x.tip_extend",  "Give them 24 more hours, once",                                               RI_MOVE_EXTEND,   -1, false },
            { "walk",    "reimagined.c7x.btn_walk",    "Walk away", "reimagined.c7x.tip_walk",   "End the talks with no deal. You keep any files you took",                     RI_MOVE_WALK,     -1, true  },
            { "threat",  "reimagined.c7x.btn_threat",  "Threaten", "reimagined.c7x.tip_threat",  "After no deal: threaten to publish their files. One last round of talks",     RI_MOVE_THREATEN, -1, false },
            { "publish", "reimagined.c7x.btn_publish", "Publish",  "reimagined.c7x.tip_publish", "Dump their files in public. Pays nothing, hurts their share price",          -1, RI_LEAK_PUBLISH, true },
            { "rival",   "reimagined.c7x.btn_rival",   "Sell to rival", "reimagined.c7x.tip_rival", "Sell their files to their strongest rival for dirty money",              -1, RI_LEAK_RIVAL,   true },
        };
        *count = (int) ( sizeof ( actions ) / sizeof ( actions [0] ) );
        return actions;
    }

    void DeskName ( char *out, size_t size, const char *what ) { UplinkSnprintf ( out, size, "ri_c7_desk_%s %d", what, SvbLookupPID ( this ) ); }

    static Ransomware *DeskOwner ( Button *button, char *what, size_t size )
    {
        int pid = -1;
        char w [32];
        if ( sscanf ( button->name, "ri_c7_desk_%31s %d", w, &pid ) != 2 ) return NULL;
        if ( what ) UplinkSnprintf ( what, size, "%s", w );
        return static_cast<Ransomware *> ( (UplinkTask *) SvbGetTask ( pid ) );
    }

    static void DeskPanelDraw ( Button *button, bool, bool )
    {
        glBegin ( GL_QUADS );
            glColor4f ( 0.18f, 0.05f, 0.05f, ALPHA );   glVertex2i ( button->x, button->y );
            glColor4f ( 0.28f, 0.08f, 0.06f, ALPHA );   glVertex2i ( button->x + button->width, button->y );
            glColor4f ( 0.18f, 0.05f, 0.05f, ALPHA );   glVertex2i ( button->x + button->width, button->y + button->height );
            glColor4f ( 0.28f, 0.08f, 0.06f, ALPHA );   glVertex2i ( button->x, button->y + button->height );
        glEnd ();
        glColor4f ( 0.9f, 0.4f, 0.3f, 1.0f );
        border_draw ( button );
        glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
        int y = button->y + 10;
        const char *line = button->caption;
        while ( line && *line ) {
            const char *end = strchr ( line, '\n' );
            std::string one = end ? std::string ( line, end - line ) : std::string ( line );
            GciDrawText ( button->x + 5, y, (char *) one.c_str (), HELVETICA_10 );
            y += 11;
            line = end ? end + 1 : NULL;
        }
    }

    bool DeskCan ( const char *what )
    {
        int count;
        const DeskAction *actions = Actions ( &count );
        for ( int i = 0; i < count; ++i )
            if ( strcmp ( what, actions [i].what ) == 0 )
                return actions [i].move >= 0 ? RiExtDeskCanMove ( deskCase, actions [i].move ) : RiExtDeskCanLeak ( deskCase );
        return true;                // prev, next, close
    }

    // A desk button: dim while its move is not possible.
    static void DeskButtonDraw ( Button *button, bool highlighted, bool clicked )
    {
        char what [32];
        Ransomware *r = DeskOwner ( button, what, sizeof ( what ) );
        bool can = r && r->DeskCan ( what );
        float lit = !can ? 0.5f : ( highlighted || clicked ) ? 1.6f : 1.0f;
        glBegin ( GL_QUADS );
            glColor4f ( 0.22f * lit, 0.07f * lit, 0.06f * lit, ALPHA );
            glVertex2i ( button->x, button->y );
            glVertex2i ( button->x + button->width, button->y );
            glVertex2i ( button->x + button->width, button->y + button->height );
            glVertex2i ( button->x, button->y + button->height );
        glEnd ();
        glColor4f ( 0.9f, 0.4f, 0.3f, can ? 1.0f : 0.4f );
        border_draw ( button );
        glColor4f ( 1.0f, 1.0f, 1.0f, can ? 1.0f : 0.45f );
        GciDrawText ( button->x + ( button->width > 20 ? 5 : 3 ), button->y + 10, button->caption, HELVETICA_10 );
    }

    bool DeskOpen ()
    {
        char name [48];
        DeskName ( name, sizeof ( name ), "body" );
        return EclGetButton ( name ) != NULL;
    }

    void DeskRefresh ()
    {
        if ( !DeskOpen () ) return;
        size_t n = RiExtGet ().cases.size ();
        if ( deskCase >= n ) deskCase = n ? n - 1 : 0;
        std::string body = RiExtDeskText ( deskCase );
        if ( !deskMessage.empty () && time ( NULL ) <= deskMessageAt + 6 ) body += "\n> " + deskMessage;
        char name [48];
        DeskName ( name, sizeof ( name ), "title" );
        Button *b = EclGetButton ( name );
        std::string title = RiExtDeskTitle ( deskCase );
        if ( b && title != b->caption ) b->SetCaption ( (char *) title.c_str () );
        DeskName ( name, sizeof ( name ), "body" );
        b = EclGetButton ( name );
        if ( b && body != b->caption ) b->SetCaption ( (char *) body.c_str () );
    }

    void DeskSay ( const std::string &text ) { deskMessage = text; deskMessageAt = time ( NULL ); DeskRefresh (); }

    void DeskDo ( const char *what )
    {
        if ( strcmp ( what, "close" ) == 0 ) { DeskClose (); return; }
        size_t n = RiExtGet ().cases.size ();
        if ( strcmp ( what, "prev" ) == 0 ) { if ( n ) deskCase = ( deskCase + n - 1 ) % n; deskMessage.clear (); DeskRefresh (); return; }
        if ( strcmp ( what, "next" ) == 0 ) { if ( n ) deskCase = ( deskCase + 1 ) % n; deskMessage.clear (); DeskRefresh (); return; }
        int count;
        const DeskAction *actions = Actions ( &count );
        for ( int i = 0; i < count; ++i ) {
            const DeskAction &a = actions [i];
            if ( strcmp ( what, a.what ) != 0 ) continue;
            bool can = a.move >= 0 ? RiExtDeskCanMove ( deskCase, a.move ) : RiExtDeskCanLeak ( deskCase );
            if ( can && a.confirm && !( deskArmed == a.what && time ( NULL ) <= deskArmedAt + 6 ) ) {
                deskArmed = a.what;
                deskArmedAt = time ( NULL );
                char text [160];
                UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.desk_confirm", "Click {1} again to confirm" ), UT ( a.key, a.english ) );
                DeskSay ( text );
                return;
            }
            deskArmed.clear ();
            DeskSay ( a.move >= 0 ? RiExtDeskMove ( deskCase, a.move ) : RiExtDeskLeak ( deskCase, a.leak ) );
            return;
        }
    }

    static void DeskClick ( Button *button )
    {
        char what [32];
        Ransomware *r = DeskOwner ( button, what, sizeof ( what ) );
        if ( r ) r->DeskDo ( what );
    }

    void DeskButton ( const char *what, int x, int y, int w, const char *caption, const char *tip )
    {
        char name [48];
        DeskName ( name, sizeof ( name ), what );
        EclRegisterButton ( x, y, w, 14, (char *) caption, (char *) tip, name );
        EclRegisterButtonCallbacks ( name, DeskButtonDraw, DeskClick, button_click, button_highlight );
    }

    void DeskCreate ()
    {
        if ( DeskOpen () ) return;
        char name [48];
        DeskName ( name, sizeof ( name ), "title" );
        EclRegisterButton ( DESK_X, DESK_Y, DESK_W - 42, 14, (char *) "", (char *) UT ( "reimagined.c7x.desk_tip", "Ransom Desk: your open and closed cases" ), name );
        EclRegisterButtonCallbacks ( name, DeskPanelDraw, NULL, NULL, NULL );
        DeskButton ( "prev",  DESK_X + DESK_W - 41, DESK_Y, 13, "<", UT ( "reimagined.c7x.desk_prev_tip", "Previous case" ) );
        DeskButton ( "next",  DESK_X + DESK_W - 27, DESK_Y, 13, ">", UT ( "reimagined.c7x.desk_next_tip", "Next case" ) );
        DeskButton ( "close", DESK_X + DESK_W - 13, DESK_Y, 13, "x", UT ( "reimagined.c7x.desk_close_tip", "Close the Ransom Desk" ) );
        DeskName ( name, sizeof ( name ), "body" );
        EclRegisterButton ( DESK_X, DESK_Y + 15, DESK_W, 72, (char *) "", (char *) UT ( "reimagined.c7x.desk_body_tip", "The case as it stands" ), name );
        EclRegisterButtonCallbacks ( name, DeskPanelDraw, NULL, NULL, NULL );
        int count;
        const DeskAction *actions = Actions ( &count );
        for ( int i = 0; i < count; ++i ) {
            bool top = i < 5;
            int w = top ? 58 : 73, col = top ? i : i - 5;
            DeskButton ( actions [i].what, DESK_X + col * ( w + 2 ), DESK_Y + ( top ? 88 : 104 ), w, UT ( actions [i].key, actions [i].english ), UT ( actions [i].tipKey, actions [i].tip ) );
        }
        DeskRefresh ();
    }

    void DeskEach ( void (*fn) ( char * ) )
    {
        static const char *fixed [] = { "title", "prev", "next", "close", "body" };
        char name [48];
        for ( int i = 0; i < 5; ++i ) { DeskName ( name, sizeof ( name ), fixed [i] ); fn ( name ); }
        int count;
        const DeskAction *actions = Actions ( &count );
        for ( int i = 0; i < count; ++i ) { DeskName ( name, sizeof ( name ), actions [i].what ); fn ( name ); }
    }

    static void DeskRemoveOne ( char *name ) { if ( EclGetButton ( name ) ) EclRemoveButton ( name ); }
    static void DeskFrontOne  ( char *name ) { if ( EclGetButton ( name ) ) EclButtonBringToFront ( name ); }

    void DeskClose () { DeskEach ( DeskRemoveOne ); }

    void Say ( const char *key, const char *english, const char *arg = NULL, int number = -1 )
    {
        char text [160];
        if ( arg && number >= 0 ) UtFormat ( text, sizeof ( text ), UT ( key, english ), arg, UtArg ( number ) );
        else if ( arg )           UtFormat ( text, sizeof ( text ), UT ( key, english ), arg );
        else if ( number >= 0 )   UtFormat ( text, sizeof ( text ), UT ( key, english ), UtArg ( number ) );
        else                      UtFormat ( text, sizeof ( text ), UT ( key, english ) );
        SetStatus ( Line ( text ) );
    }

    bool OnTarget ()
    {
        std::string name;
        RiExtCaseFile file;
        int r = RiExtCheckTarget ( version, &file );
        return ( r == RI_C7_OK || r == RI_C7_EXISTS ) && file.ip == targetIp;
    }

    void Refresh ()
    {
        if ( state != IDLE ) return;
        if ( RiExtEnabled () ) {
            RiExtCaseFile file;
            int r = RiExtCheckTarget ( version, &file );
            std::string summary = RiExtSummary ();
            if ( r == RI_C7_OK ) {
                char text [160];
                UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.ready", "data {1}/{2}, est {3}k-{4}k: click to arm" ),
                           UtArg ( file.filesTaken ), UtArg ( file.filesTotal ), UtArg ( file.low / 1000 ), UtArg ( ( file.high + 999 ) / 1000 ) );
                SetStatus ( Line ( text ) );
            }
            else if ( ( r == RI_C7_NOTCONNECTED || r == RI_C7_NOACCESS || r == RI_C7_EXISTS ) && !RiExtGet ().cases.empty () ) {
                if ( summary.empty () ) {
                    char text [160];
                    UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7x.summary_closed", "{1} closed case(s) with data" ), UtArg ( (int) RiExtGet ().cases.size () ) );
                    summary = text;
                }
                if ( !DeskOpen () ) summary += UT ( "reimagined.c7x.summary_desk", ", click: desk" );
                SetStatus ( Line ( summary.c_str () ) );
            }
            else
                SetStatus ( Line ( ErrorText ( r ) ) );
            return;
        }
        std::string name;
        int r = RiRansomCheckTarget ( version, &name );
        std::string summary = RiRansomSummary ();
        if ( r == RI_C7_OK ) {
            char text [160];
            UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.ransom_ready", "click to arm against {1}" ), name.c_str () );
            SetStatus ( Line ( text ) );
        }
        else if ( r == RI_C7_NOTCONNECTED && !summary.empty () )
            SetStatus ( Line ( summary.c_str () ) );
        else
            SetStatus ( Line ( ErrorText ( r ) ) );
    }

    void ClickedExtortion ()
    {
        if ( state == ENCRYPTING || state == WIPING ) return;
        if ( state == LOCKED ) {
            if ( RiExtCanWipe ( targetIp.c_str () ) ) {
                state = WIPING;
                ticksDone = 0;
                ticksNeeded = RiExtWipeTicks ();
            }
            else Close ();
            return;
        }
        RiExtCaseFile file;
        int r = RiExtCheckTarget ( version, &file );
        if ( r != RI_C7_OK ) {
            if ( state == IDLE && !RiExtGet ().cases.empty () ) { if ( DeskOpen () ) DeskClose (); else DeskCreate (); }
            else SetStatus ( Line ( ErrorText ( r ) ) );
            return;
        }
        if ( state == IDLE ) {
            state = ARMED;
            armedAt = time ( NULL );
            Say ( "reimagined.c7x.confirm", "click again to encrypt {1}", file.machine.c_str () );
            return;
        }
        state = ENCRYPTING;
        targetIp = file.ip;
        targetName = file.machine;
        ticksDone = 0;
        ticksNeeded = RiExtEncryptTicks ( version );
        if ( ticksNeeded < 1 ) ticksNeeded = 1;
    }

    void Finish ( bool partial )
    {
        int r = RiExtLock ( targetIp.c_str (), version, partial );
        if ( r != RI_C7_OK ) { state = DONE; SetStatus ( Line ( ErrorText ( r ) ) ); return; }
        if ( !partial && RiExtCanWipe ( targetIp.c_str () ) ) {
            state = LOCKED;
            Say ( "reimagined.c7x.locked_wipe", "locked. click to wipe their backups" );
        }
        else {
            state = DONE;
            if ( partial ) Say ( "reimagined.c7x.locked_partial", "{1} partly locked, demand sent", targetName.c_str () );
            else           Say ( "reimagined.c7.ransom_locked", "{1} locked, demand sent", targetName.c_str () );
        }
    }

    void TickExtortion ( int n )
    {
        if ( state == ENCRYPTING ) {
            if ( !OnTarget () ) {
                // cut off: past the half-way mark the lock still bites, but they restore twice as fast
                if ( ticksDone * 2 >= ticksNeeded ) Finish ( true );
                else { state = DONE; Say ( "reimagined.c7x.interrupted", "encryption interrupted, nothing locked" ); }
                return;
            }
            ticksDone += n;
            if ( ticksDone >= ticksNeeded ) { Finish ( false ); return; }
            Say ( "reimagined.c7x.encrypting", "encrypting {1}: {2}%", targetName.c_str (), ticksDone * 100 / ticksNeeded );
        }
        else if ( state == WIPING ) {
            if ( !RiExtCanWipe ( targetIp.c_str () ) ) { state = DONE; Say ( "reimagined.c7x.wipe_stopped", "wipe interrupted, backups intact" ); return; }
            ticksDone += n;
            if ( ticksDone >= ticksNeeded ) {
                RiExtWipe ( targetIp.c_str () );
                state = DONE;
                Say ( "reimagined.c7x.wiped", "backups wiped, demand sent" );
                return;
            }
            Say ( "reimagined.c7x.wiping", "wiping backups: {1}%", NULL, ticksDone * 100 / ticksNeeded );
        }
        else if ( state == LOCKED && !RiExtCanWipe ( targetIp.c_str () ) ) {
            state = DONE;
            Say ( "reimagined.c7.ransom_locked", "{1} locked, demand sent", targetName.c_str () );
        }
    }

public:
    Ransomware () : C7Bar ( 3 ), state ( IDLE ), armedAt ( 0 ), ticksDone ( 0 ), ticksNeeded ( 0 ),
                    deskCase ( 0 ), deskMessageAt ( 0 ), deskArmedAt ( 0 ), deskRefreshed ( 0 ) { status = Line ( "" ); }

    void RemoveInterface () { C7Bar::RemoveInterface (); DeskClose (); }
    void ShowInterface ()   { C7Bar::ShowInterface (); DeskEach ( DeskFrontOne ); }

    const char *Tooltip () { return UT ( "reimagined.c7.ransom_tip", "Locks the connected system and demands a ransom. Needs admin access" ); }

    void Clicked ()
    {
        if ( state == DONE ) { Close (); return; }
        if ( RiExtEnabled () ) { ClickedExtortion (); return; }
        std::string name;
        int r = RiRansomCheckTarget ( version, &name );
        if ( r != RI_C7_OK ) { SetStatus ( Line ( ErrorText ( r ) ) ); return; }
        if ( state == IDLE ) {
            state = ARMED;
            armedAt = time ( NULL );
            char text [160];
            UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.ransom_confirm", "click again to lock {1}" ), name.c_str () );
            SetStatus ( Line ( text ) );
            return;
        }
        r = RiRansomLock ( version );
        state = DONE;
        if ( r == RI_C7_OK ) {
            char text [160];
            UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.ransom_locked", "{1} locked, demand sent" ), name.c_str () );
            SetStatus ( Line ( text ) );
        }
        else SetStatus ( Line ( ErrorText ( r ) ) );
    }

    void Tick ( int n )
    {
        if ( !game || !game->IsRunning () ) return;
        if ( state == ARMED && time ( NULL ) > armedAt + 6 ) state = IDLE;   // confirmation times out
        if ( state >= ENCRYPTING && state <= WIPING ) TickExtortion ( n );
        Refresh ();
        if ( time ( NULL ) != deskRefreshed ) { deskRefreshed = time ( NULL ); DeskRefresh (); }
    }
};

// ---- Botnet_Controller --------------------------------------------------------------
// The bar recruits the connected system; two small buttons to its right toggle renting and
// flood the connected system.

class BotnetController : public C7Bar
{
    std::string message;
    time_t      messageAt;

    void ExtraName ( char *out, size_t size, const char *what ) { UplinkSnprintf ( out, size, "ri_c7_bot%s %d", what, SvbLookupPID ( this ) ); }

    static BotnetController *Owner ( Button *button )
    {
        int pid = -1;
        const char *space = strrchr ( button->name, ' ' );
        if ( !space || sscanf ( space + 1, "%d", &pid ) != 1 ) return NULL;
        return static_cast<BotnetController *> ( (UplinkTask *) SvbGetTask ( pid ) );
    }

    static void RentClick ( Button *button )
    {
        BotnetController *b = Owner ( button );
        if ( !b ) return;
        RiBotSetRenting ( !RiBotRenting () );
        b->Say ( RiBotRenting () ? UT ( "reimagined.c7.bot_rent_on", "renting out, paid daily" ) : UT ( "reimagined.c7.bot_rent_off", "renting stopped" ) );
    }

    static void FloodClick ( Button *button )
    {
        BotnetController *b = Owner ( button );
        if ( !b ) return;
        std::string name;
        int r = RiBotCheckFlood ( &name );
        if ( r == RI_C7_OK ) r = RiBotFlood ();
        if ( r == RI_C7_OK ) {
            char text [160];
            UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.bot_flooding", "flooding {1}" ), name.c_str () );
            b->Say ( text );
        }
        else b->Say ( ErrorText ( r ) );
    }

    void Say ( const char *text ) { message = text; messageAt = time ( NULL ); Refresh (); }

    void Refresh ()
    {
        const char *label = UT ( "reimagined.c7.bot_label", "Bots" );
        if ( !message.empty () && time ( NULL ) <= messageAt + 4 ) { SetStatus ( Line ( label, message.c_str () ) ); }
        else {
            message.clear ();
            std::string name;
            int r = RiBotCheckRecruit ( version, &name );
            std::string text = RiBotSummary ();
            if ( r == RI_C7_OK ) {
                text += UT ( "reimagined.c7.bot_ready", ", click: recruit" );
            }
            SetStatus ( Line ( label, text.c_str () ) );
        }
        char rent [48];
        ExtraName ( rent, sizeof ( rent ), "rent" );
        Button *b = EclGetButton ( rent );
        if ( b ) b->SetCaption ( (char *) ( RiBotRenting () ? UT ( "reimagined.c7.bot_rent_btn_on", "Rent: on" ) : UT ( "reimagined.c7.bot_rent_btn_off", "Rent: off" ) ) );
    }

public:
    BotnetController () : C7Bar ( 4 ), messageAt ( 0 ) { status = Line ( UT ( "reimagined.c7.bot_label", "Bots" ), "" ); }

    const char *Tooltip () { return UT ( "reimagined.c7.bot_tip", "Click to recruit the connected system (needs admin access). Click Close at the right to exit" ); }

    void Clicked ()
    {
        std::string name;
        int r = RiBotRecruit ( version );
        RiBotCheckRecruit ( version, &name );
        if ( r == RI_C7_OK ) {
            char text [160];
            UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.bot_recruited", "recruited {1}" ), name.c_str () );
            Say ( text );
        }
        else Say ( ErrorText ( r ) );
    }

    static void CloseClick ( Button *button )
    {
        BotnetController *b = Owner ( button );
        if ( b ) b->Close ();
    }

    void CreateInterface ()
    {
        if ( IsInterfaceVisible () ) return;
        char name [48];
        BarName ( name, sizeof ( name ) );
        int y = 20 + row * 17;
        EclRegisterButton ( 330, y, 138, 15, (char *) status.c_str (), (char *) Tooltip (), name );
        EclRegisterButtonCallbacks ( name, textbutton_draw, BarClick, button_click, button_highlight );
        ExtraName ( name, sizeof ( name ), "rent" );
        EclRegisterButton ( 470, y, 46, 15, (char *) UT ( "reimagined.c7.bot_rent_btn_off", "Rent: off" ), (char *) UT ( "reimagined.c7.bot_rent_tip", "Rent the botnet out for a daily fee. Nodes are found faster while rented" ), name );
        EclRegisterButtonCallbacks ( name, textbutton_draw, RentClick, button_click, button_highlight );
        ExtraName ( name, sizeof ( name ), "flood" );
        EclRegisterButton ( 518, y, 30, 15, (char *) UT ( "reimagined.c7.bot_flood_btn", "Flood" ), (char *) UT ( "reimagined.c7.bot_flood_tip", "Flood the connected system: its trace runs slower and its monitors go quiet for a few minutes. Then the botnet needs hours to recover" ), name );
        EclRegisterButtonCallbacks ( name, textbutton_draw, FloodClick, button_click, button_highlight );
        ExtraName ( name, sizeof ( name ), "close" );
        EclRegisterButton ( 550, y, 10, 15, (char *) "x", (char *) UT ( "reimagined.c7.close_tip", "Close" ), name );
        EclRegisterButtonCallbacks ( name, textbutton_draw, CloseClick, button_click, button_highlight );
        Refresh ();
    }

    void RemoveInterface ()
    {
        C7Bar::RemoveInterface ();
        static const char *extras [] = { "rent", "flood", "close" };
        for ( int i = 0; i < 3; ++i ) {
            char name [48];
            ExtraName ( name, sizeof ( name ), extras [i] );
            EclRemoveButton ( name );
        }
    }

    void ShowInterface ()
    {
        if ( !IsInterfaceVisible () ) CreateInterface ();
        static const char *extras [] = { "rent", "flood", "close" };
        char name [48];
        BarName ( name, sizeof ( name ) );
        EclButtonBringToFront ( name );
        for ( int i = 0; i < 3; ++i ) { ExtraName ( name, sizeof ( name ), extras [i] ); EclButtonBringToFront ( name ); }
    }

    void Tick ( int )
    {
        if ( !game || !game->IsRunning () ) return;
        Refresh ();
    }
};


// ---- Update_Implant -----------------------------------------------------------------
// Connected with admin to a vendor: click twice to plant. Otherwise, with a shipped list to
// sell: click twice to sell it.

class UpdateImplant : public C7Bar
{
    enum { IDLE, ARM_PLANT, ARM_SELL, DONE };
    int    state;
    time_t armedAt;

    std::string Line ( const char *text ) { return C7Bar::Line ( UT ( "reimagined.c7.imp_label", "Implant" ), text ); }

    void Refresh ()
    {
        if ( state != IDLE ) return;
        std::string vendor;
        int r = RiImplantCheckTarget ( version, &vendor );
        char text [192];
        if ( r == RI_C7_OK )
            UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.imp_ready", "click to plant in {1}'s build" ), vendor.c_str () );
        else if ( r == RI_C7_NOTCONNECTED && RiImplantSellable () > 0 )
            UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.imp_sell_ready", "click to sell a list for {1}c" ), UtArg ( RiImplantSellable () ) );
        else if ( r == RI_C7_NOTCONNECTED )
            UtFormat ( text, sizeof ( text ), "{1}", RiImplantSummary ().c_str () );
        else
            UtFormat ( text, sizeof ( text ), "{1}", ErrorText ( r ) );
        SetStatus ( Line ( text ) );
    }

public:
    UpdateImplant () : C7Bar ( 5 ), state ( IDLE ), armedAt ( 0 ) { status = Line ( "" ); }

    const char *Tooltip () { return UT ( "reimagined.c7.imp_tip", "Plants a backdoor in a software vendor's next update. Needs admin on a Technology company's internal services machine" ); }

    void Clicked ()
    {
        if ( state == DONE ) { Close (); return; }
        char text [192];
        std::string vendor;
        int r = RiImplantCheckTarget ( version, &vendor );
        if ( state == IDLE ) {
            if ( r == RI_C7_OK ) {
                state = ARM_PLANT;
                UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.imp_confirm", "click again to plant in {1}" ), vendor.c_str () );
            }
            else if ( r == RI_C7_NOTCONNECTED && RiImplantSellable () > 0 ) {
                state = ARM_SELL;
                UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.imp_sell_confirm", "click again to sell for {1}c" ), UtArg ( RiImplantSellable () ) );
            }
            else { SetStatus ( Line ( ErrorText ( r ) ) ); return; }
            armedAt = time ( NULL );
            SetStatus ( Line ( text ) );
            return;
        }
        if ( state == ARM_PLANT ) {
            r = RiImplantPlant ( version );
            if ( r == RI_C7_OK ) UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.imp_planted", "planted in {1}'s build" ), vendor.c_str () );
            else UtFormat ( text, sizeof ( text ), "{1}", ErrorText ( r ) );
        }
        else {
            int credits = RiImplantSell ();
            UtFormat ( text, sizeof ( text ), UT ( "reimagined.c7.imp_sold", "list sold for {1}c" ), UtArg ( credits ) );
        }
        state = DONE;
        SetStatus ( Line ( text ) );
    }

    void Tick ( int )
    {
        if ( !game || !game->IsRunning () ) return;
        if ( ( state == ARM_PLANT || state == ARM_SELL ) && time ( NULL ) > armedAt + 6 ) state = IDLE;
        Refresh ();
    }
};

}

RI_REGISTER_TOOL ( "Ransomware",        Ransomware,       RI_TOOL_NONE );
RI_REGISTER_TOOL ( "Botnet_Controller", BotnetController, RI_TOOL_NONE );
RI_REGISTER_TOOL ( "Update_Implant",    UpdateImplant,    RI_TOOL_NONE );
