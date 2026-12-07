// ReImagined (ZephyrOS): glass card behind the main menu. See mainmenuglass.h.

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <string.h>

#include "eclipse.h"
#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "game/game.h"
#include "options/options.h"

#include "reimagined/ui/mainmenuglass.h"
#include "reimagined/ui/themedraw.h"
#include "reimagined/ui/themepalette.h"
#include "reimagined/ui/themestyle.h"
#include "reimagined/zephyr/zdraw.h"

#include "mmgr.h"

#define MM_GLASS "ri_mainmenu_glass"

namespace {

const RiRGB kW = { 1.0f, 1.0f, 1.0f };
const RiRGB kK = { 0.0f, 0.0f, 0.0f };

void CardDraw ( Button *, bool, bool )
{
    if ( game && game->IsRunning () ) return;               // never over the game
    int W = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
    int H = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
    bool any = false;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    for ( int i = 0, n = EclGetNumButtons (); i < n; ++i ) {
        Button *b = EclGetButtonAtIndex ( i );
        if ( !b || strcmp ( b->name, MM_GLASS ) == 0 || strcmp ( b->name, "mainmenu_background" ) == 0 ) continue;
        if ( b->width <= 0 || b->height <= 0 || b->x < 0 || b->y < 0 ) continue;
        if ( b->y < 140 || b->y + b->height > H - 16 ) continue;       // logo above, version line below
        if ( b->width > W - 40 ) continue;                             // full-screen helper buttons
        if ( !any ) { x0 = b->x; y0 = b->y; x1 = b->x + b->width; y1 = b->y + b->height; any = true; continue; }
        if ( b->x < x0 ) x0 = b->x;
        if ( b->y < y0 ) y0 = b->y;
        if ( b->x + b->width > x1 ) x1 = b->x + b->width;
        if ( b->y + b->height > y1 ) y1 = b->y + b->height;
    }
    if ( !any ) return;
    const int pad = 22;
    int left = x0 - pad, top = y0 - pad, right = x1 + pad, bottom = y1 + pad;
    if ( left < 8 ) left = 8;
    if ( right > W - 8 ) right = W - 8;
    if ( top < 130 ) top = 130;
    if ( bottom > H - 14 ) bottom = H - 14;
    if ( right <= left || bottom <= top ) return;
    ZRect r = ZRectMake ( left, top, right - left, bottom - top );
    RiDrawGlow ( r.x, r.y, r.w, r.h, kK, 0.35f, 14 );
    ZGlass ( r, 14, 1.0f );
    ZOutlineRound ( r, 14, kW, 0.18f );
}

}

void RiMainMenuGlassCreate ()
{
    if ( !RiThemeGlassButtons () || EclGetButton ( (char *) MM_GLASS ) ) return;
    EclRegisterButton ( 0, 0, 1, 1, (char *) "", (char *) "", (char *) MM_GLASS );
    EclRegisterButtonCallbacks ( (char *) MM_GLASS, CardDraw, NULL, NULL, NULL );
    EclButtonSendToBack ( (char *) MM_GLASS );
}

void RiMainMenuGlassRemove ()
{
    if ( EclGetButton ( (char *) MM_GLASS ) ) EclRemoveButton ( (char *) MM_GLASS );
}
