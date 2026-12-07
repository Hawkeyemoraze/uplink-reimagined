// ReImagined: the list of views the UI QA modes visit (screens, dock apps, one server screen of each kind), see uiqa_views.h.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <set>
#include <string>
#include <vector>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"
#include "app/serialise.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "world/world.h"
#include "world/player.h"
#include "world/connection.h"
#include "world/computer/computer.h"
#include "world/computer/computerscreen/computerscreen.h"
#include "world/computer/computerscreen/genericscreen.h"

#include "reimagined/core/screenregistry.h"
#include "reimagined/tutorial/tutorial_game.h"
#include "reimagined/zephyr/zshell.h"
#include "reimagined/uiqa/uiqa_views.h"
#include "reimagined/zephyr/zapps.h"

void RiUiQaBuildViews ( std::vector<RiUiQaView> &g_views )
{
    g_views.clear ();
    RiUiQaView v;
    v.a = 0;

    v.kind = RIUIQA_K_DESKTOP; v.name = "desktop"; g_views.push_back ( v );
    v.kind = RIUIQA_K_TUTORIAL; v.name = "tutorial-question"; g_views.push_back ( v );
    v.kind = RIUIQA_K_TUTORIAL_RECONNECT; v.name = "tutorial-question-after-links-rebuild"; g_views.push_back ( v );
    v.kind = RIUIQA_K_MSGBOX; v.name = "msgbox"; g_views.push_back ( v );

    for ( int i = 0; i < ZAppCount (); ++i ) {
        const ZApp *a = ZGetApp ( i );
        if ( !a ) continue;
        if ( a->visible && !a->visible () ) continue;
        v.kind = RIUIQA_K_DOCK; v.a = i; v.name = std::string ( "dock-" ) + a->id; g_views.push_back ( v );
    }

    // Classic local screens, then every registered one
    static const int classic [] = { SCREEN_HW, SCREEN_MEMORY, SCREEN_STATUS, SCREEN_EMAIL, SCREEN_FINANCE, SCREEN_MISSION, SCREEN_SENDMAIL, SCREEN_EVTQUEUE, 0 };
    for ( int i = 0; classic [i]; ++i ) {
        char nm [48]; snprintf ( nm, sizeof ( nm ), "local-%d", classic [i] );
        v.kind = RIUIQA_K_LOCAL; v.a = classic [i]; v.name = nm; g_views.push_back ( v );
    }
    for ( int code = 100; code < 4000; ++code )
        if ( RiHasLocalScreen ( code ) ) {
            char nm [48]; snprintf ( nm, sizeof ( nm ), "local-%d", code );
            v.kind = RIUIQA_K_LOCAL; v.a = code; v.name = nm; g_views.push_back ( v );
        }

    // One server screen of each kind: (computer type, screen class, generic screen type)
    std::set<long> seen;
    DArray<Computer *> *comps = game->GetWorld ()->computers.ConvertToDArray ();
    int servers = 0;
    for ( int c = 0; c < comps->Size () && servers < 90; ++c ) {
        if ( !comps->ValidIndex ( c ) ) continue;
        Computer *comp = comps->GetData ( c );
        if ( !comp || !comp->name [0] ) continue;
        for ( int s = 0; s < comp->screens.Size () && servers < 90; ++s ) {
            if ( !comp->screens.ValidIndex ( s ) ) continue;
            ComputerScreen *cs = comp->screens.GetData ( s );
            if ( !cs ) continue;
            int oid = cs->GetOBJECTID ();
            int sub = oid == OID_GENERICSCREEN ? ( (GenericScreen *) cs )->SCREEN_TYPE : 0;
            if ( comp->TYPE == COMPUTER_TYPE_PUBLICBANKSERVER && oid == OID_LOGSCREEN ) continue;       // asserts without a bank login
            long key = ( (long) comp->TYPE * 100000 + oid ) * 1000 + sub;
            if ( !seen.insert ( key ).second ) continue;
            char nm [96];
            snprintf ( nm, sizeof ( nm ), "server-t%d-o%d-s%d", comp->TYPE, oid, sub );
            v.kind = RIUIQA_K_SERVER; v.a = s; v.comp = comp->name; v.name = nm; g_views.push_back ( v );
            ++servers;
        }
    }
    delete comps;
}

void RiUiQaOpenView ( const RiUiQaView &v )
{
    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    RemoteInterface *ri = game->GetInterface ()->GetRemoteInterface ();
    switch ( v.kind ) {
        case RIUIQA_K_DESKTOP:  li->RunScreen ( SCREEN_NONE ); break;
        case RIUIQA_K_TUTORIAL: RiTutAskCreate (); break;
        case RIUIQA_K_TUTORIAL_RECONNECT:      // the Gateway window is rebuilt while the question is up (PR 211: it drew over the dialog)
            RiTutAskCreate ();
            ri->RunNewLocation ();
            ri->RunScreen ( 0 );
            break;
        case RIUIQA_K_MSGBOX:   create_msgbox ( (char *) "Quality check", (char *) "A message box with a few words so its layout can be judged." ); break;
        case RIUIQA_K_DOCK: {
            const ZApp *a = ZGetApp ( v.a );
            if ( a->open ) a->open (); else if ( a->screencode ) li->RunScreen ( a->screencode );
            break;
        }
        case RIUIQA_K_LOCAL: li->RunScreen ( v.a ); break;
        case RIUIQA_K_SERVER: {
            Computer *comp = game->GetWorld ()->GetComputer ( (char *) v.comp.c_str () );
            if ( !comp || !comp->screens.ValidIndex ( v.a ) ) break;
            Connection *conn = game->GetWorld ()->GetPlayer ()->GetConnection ();
            conn->Disconnect (); conn->Reset ();
            conn->AddVLocation ( comp->ip );
            conn->Connect ();
            ri->RunNewLocation ();
            ri->RunScreen ( v.a, comp );
            break;
        }
    }
}

void RiUiQaCloseAll ()
{
    // back to a clean desktop between views: no local screen, no connection, no message box
    game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE );
    Connection *conn = game->GetWorld ()->GetPlayer ()->GetConnection ();
    if ( conn->Connected () ) { conn->Disconnect (); conn->Reset (); game->GetInterface ()->GetRemoteInterface ()->RunNewLocation (); }
    game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 0 );
    RiTutAskRemove ();
    if ( ZosConnectionIsOpen () ) ZosConnectionToggle ();      // the dock Connection window is not a screen
    if ( EclGetButton ( (char *) "msgbox_title" ) ) remove_msgbox ();
}

