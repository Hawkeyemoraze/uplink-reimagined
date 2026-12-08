// ReImagined (ZephyrOS): glass window behind remote screens. See remoteglass.h.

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

#include "reimagined/ui/remoteglass.h"
#include "reimagined/ui/themedraw.h"
#include "reimagined/ui/themepalette.h"
#include "reimagined/ui/themestyle.h"
#include "reimagined/ui/windowdrag.h"
#include "reimagined/zephyr/zdraw.h"

#include "mmgr.h"

#define RG_NAME "ri_remote_glass"

namespace {

const RiRGB kW = { 1.0f, 1.0f, 1.0f };
const RiRGB kK = { 0.0f, 0.0f, 0.0f };
const int kPad = 12;                       // glass around the buttons
const int kPadY = 18;                      // ReImagined: and above and below them (the window controls sit in the top strip)
const int kGap = 4;                        // and clear of the screen edge / menu bar strip

void CardDraw ( Button *, bool, bool )
{
    int x, y, w, h;
    if ( !WindowLayoutRemoteBox ( x, y, w, h ) ) return;
    int left = x - kPad, top = y - kPadY;
    if ( left < kGap ) left = kGap;
    if ( top < WindowLayoutReservedTop () + kGap ) top = WindowLayoutReservedTop () + kGap;
    ZRect r = ZRectMake ( left, top, ( x + w + kPad ) - left, ( y + h + kPadY ) - top );
    RiDrawGlow ( r.x, r.y, r.w, r.h, kK, 0.35f, 12 );
    ZGlass ( r, 12, 1.0f );
    ZOutlineRound ( r, 12, kW, 0.18f );
}

}

void RiRemoteGlassCreate ()
{
    if ( !RiThemeGlassButtons () || EclGetButton ( (char *) RG_NAME ) ) return;
    EclRegisterButton ( 0, 0, 1, 1, (char *) "", (char *) "", (char *) RG_NAME );
    EclRegisterButtonCallbacks ( (char *) RG_NAME, CardDraw, NULL, NULL, NULL );
    EclButtonSendToBack ( (char *) RG_NAME );
}

void RiRemoteGlassRemove ()
{
    if ( EclGetButton ( (char *) RG_NAME ) ) EclRemoveButton ( (char *) RG_NAME );
}

bool RiRemoteLockedColour ()
{
    if ( !RiThemeGlassButtons () ) return false;
    RiRGB d = RiPal ( RI_PAL_DIM );
    glColor4f ( d.r, d.g, d.b, 1.0f );
    return true;
}

bool RiRemoteGlassActive ()
{
    return EclGetButton ( (char *) RG_NAME ) != NULL;
}

int RiRemoteGlassMargin ()
{
    return RiThemeGlassButtons () ? kPad + kGap : 0;
}

int RiRemoteGlassMarginY ()
{
    return RiThemeGlassButtons () ? kPadY : 0;
}

bool RiRemoteGlassRect ( int &l, int &t, int &r, int &b )
{
    int x, y, w, h;
    if ( !RiRemoteGlassActive () || !WindowLayoutRemoteBox ( x, y, w, h ) ) return false;
    l = x - kPad; t = y - kPadY; r = x + w + kPad; b = y + h + kPadY;
    return true;
}
