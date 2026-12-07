// ReImagined: bot commands "shop" and "buy <title> [version]" for the Uplink software sales list (docs/reimagined/BOT.md).
//   shop                 title|type|v<N>:cost/size ... (cost after the starting-city bonus), owned marked
//   buy <title> [ver]    pays and installs it the way the Purchase button does (plain programs only)
#include "stdafx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include "eclipse.h"
#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "game/data/data.h"
#include "world/world.h"
#include "world/player.h"
#include "world/company/sale.h"
#include "world/company/companyuplink.h"
#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "world/connection.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"
#include "world/computer/recordbank.h"
#include "reimagined/bot/bot.h"
#include "reimagined/location/locbonus.h"
#include "reimagined/opening/opening.h"

namespace {

std::string Fmt ( const char *fmt, int a, int b, int c ) { char buf [128]; snprintf ( buf, sizeof ( buf ), fmt, a, b, c ); return buf; }

std::string Shop ()
{
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
    Player *p = game->GetWorld ()->GetPlayer ();
    std::string out;
    for ( int i = 0; cu->GetSWSale ( i ); ++i ) {
        Sale *s = cu->GetSWSale ( i );
        out += std::string ( s->title ) + "|type=" + Fmt ( "%d", s->swhwTYPE, 0, 0 );
        for ( int v = 1; s->GetVersion ( v ); ++v ) {
            SaleVersion *sv = s->GetVersion ( v );
            out += "|" + Fmt ( "v%d:%dc/%dGq", sv->data, RiLocScaleI ( "shop_software", sv->cost ), sv->size );
        }
        Data *owned = p->gateway.databank.GetData ( s->title );
        out += owned ? "|owned\n" : "\n";
    }
    return out;
}

std::string Buy ( const std::string &args )
{
    CompanyUplink *cu = (CompanyUplink *) game->GetWorld ()->GetCompany ( (char *) "Uplink" );
    Player *p = game->GetWorld ()->GetPlayer ();
    size_t sp = args.find ( ' ' );
    std::string title = args.substr ( 0, sp );
    int ver = sp == std::string::npos ? 1 : atoi ( args.c_str () + sp + 1 );
    for ( int i = 0; cu->GetSWSale ( i ); ++i ) {
        Sale *s = cu->GetSWSale ( i );
        if ( title != s->title ) continue;
        SaleVersion *sv = s->GetVersion ( ver );
        if ( !sv ) return "error: no such version (see shop; version is the 1-based list position)\n";
        if ( s->swhwTYPE == SOFTWARETYPE_HUDUPGRADE || s->swhwTYPE == SOFTWARETYPE_BYPASSER || s->swhwTYPE == SOFTWARETYPE_LANTOOL )
            return "error: use the Purchase button for HUD upgrades, bypassers and LAN tools\n";
        int cost = RiLocScaleI ( "shop_software", sv->cost );
        if ( p->GetBalance () < cost ) return "error: not enough credits\n";
        Data *d = new Data ();
        d->SetTitle ( s->title );
        d->SetDetails ( DATATYPE_PROGRAM, sv->size, 0, 0, (float) sv->data, s->swhwTYPE );
        int at = p->gateway.databank.FindValidPlacement ( d );
        if ( at == -1 ) { delete d; return "error: not enough gateway memory\n"; }
        p->gateway.databank.PutData ( d, at );
        p->ChangeBalance ( -cost, "Uplink Corporation Software sales" );
        RiOpeningOnSoftwarePurchase ();
        return Fmt ( "bought=1 cost=%d balance=%d\n", cost, p->GetBalance (), 0 );
    }
    return "error: unknown title (see shop)\n";
}

// route <ip> [hops]: bounce through that many known computers, connect, and open the target's first screen, as the world map's Connect does
std::string BotRoute ( const std::string &args )
{
    if ( !game || !game->IsRunning () ) return "error: no game running\n";
    Player *p = game->GetWorld ()->GetPlayer ();
    char ip [64]; int hops = 3;
    if ( sscanf ( args.c_str (), "%63s %d", ip, &hops ) < 1 ) return "error: route <ip> [hops]\n";
    VLocation *vl = game->GetWorld ()->GetVLocation ( ip );
    if ( !vl || !vl->GetComputer () ) return "error: unknown ip\n";
    Connection *c = p->GetConnection ();
    c->Disconnect (); c->Reset ();
    int used = 0;
    for ( int i = 0; i < p->links.Size () && used < hops; ++i ) {
        char *l = p->links.GetData ( i );
        VLocation *lv = l ? game->GetWorld ()->GetVLocation ( l ) : NULL;
        if ( !lv || !lv->GetComputer () || strcmp ( l, ip ) == 0 || strcmp ( l, p->localhost ) == 0 || c->LocationIncluded ( l ) ) continue;
        c->AddVLocation ( l ); ++used;
    }
    c->AddVLocation ( ip );
    c->Connect ();
    game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
    return Fmt ( "connected=%d hops=%d\n", c->Connected () ? 1 : 0, used + 1, 0 );
}

// peek <ip>: the user records (name, password, security) of a computer - for debugging a bot run, not for play
std::string BotPeek ( const std::string &args )
{
    if ( !game || !game->IsRunning () ) return "error: no game running\n";
    VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) args.c_str () );
    if ( !vl || !vl->GetComputer () ) return "error: unknown ip\n";
    Computer *c = vl->GetComputer ();
    std::string out;
    for ( int i = 0; c->recordbank.GetRecord ( i ); ++i ) {
        Record *r = c->recordbank.GetRecord ( i );
        char *n = r->GetField ( (char *) "Name" ), *pw = r->GetField ( (char *) "Password" ), *sec = r->GetField ( (char *) "Security" );
        if ( pw ) out += std::string ( n ? n : "?" ) + "|" + pw + "|sec=" + ( sec ? sec : "?" ) + "\n";
    }
    if ( !out.empty () ) {
        Button *nb = EclGetButton ( (char *) "useridscreen_name" ), *cb = EclGetButton ( (char *) "useridscreen_code" );
        if ( nb && cb ) {
            Record *r = c->recordbank.GetRecordFromNamePassword ( nb->caption, cb->caption );
            out += std::string ( "login fields: [" ) + nb->caption + "] [" + cb->caption + "] -> " + ( r ? "match" : "no match" ) + "\n";
        }
    }
    return out.empty () ? "none\n" : out;
}

std::string BotShop ( const std::string &args )
{
    if ( !game || !game->IsRunning () ) return "error: no game running\n";
    return Shop ();
}
std::string BotBuy ( const std::string &args )
{
    if ( !game || !game->IsRunning () ) return "error: no game running\n";
    return Buy ( args );
}
// drop <title>: delete a file from the gateway (frees memory so a scenario can buy the next program)
std::string BotDrop ( const std::string &args )
{
    if ( !game || !game->IsRunning () ) return "error: no game running\n";
    Player *p = game->GetWorld ()->GetPlayer ();
    std::string title = args.substr ( 0, args.find ( ' ' ) );
    if ( title.empty () ) return "error: drop <title>\n";
    int idx = -1;
    for ( int i = 0; i < p->gateway.databank.GetDataSize (); ++i ) {
        Data *d = p->gateway.databank.GetDataFile ( i );
        if ( d && title == d->title ) { idx = i; break; }
    }
    if ( idx < 0 ) return "error: no such file on the gateway\n";
    p->gateway.databank.RemoveDataFile ( idx );
    return "dropped=1\n";
}
struct ShopRegistrar { ShopRegistrar () { RiBotRegisterCommand ( "drop", BotDrop ); RiBotRegisterCommand ( "shop", BotShop ); RiBotRegisterCommand ( "buy", BotBuy ); RiBotRegisterCommand ( "route", BotRoute ); RiBotRegisterCommand ( "peek", BotPeek ); } };
static ShopRegistrar g_shop;

} // namespace
