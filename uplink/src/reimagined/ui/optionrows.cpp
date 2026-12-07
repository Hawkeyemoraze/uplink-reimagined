// ReImagined: options screen rows. See optionrows.h.
#include "stdafx.h"

#include <string.h>
#include <string>

#include "app/globals.h"
#include "reimagined/localization/localization.h"
#include "reimagined/ui/optionrows.h"

#include "mmgr.h"

namespace {

struct Caption { const char *id; const char *english; };
const Caption kCaptions [] = {
    { "graphics_softwaremouse",         "Software mouse" },
    { "graphics_uiscale",               "Interface scale" },
    { "graphics_blur",                  "Glass blur" },
    { "graphics_buttonanimations",      "Button animations" },
    { "graphics_fasterbuttonanimations", "Faster animations" },
    { "graphics_defaultworldmap",       "Default world map" },
    { "graphics_dpiaware",              "High-DPI aware" },
    { "graphics_integerscale",          "Whole-number scaling" },
    { "graphics_sharpscale",            "Sharp scaling" },
    { "graphics_smoothtext",            "Smooth text" },
    { "graphics_textshadow",            "Text shadow" },
    { "graphics_textsize",              "Text size" },
    { "graphics_menuslide",             "Sliding menus" },
    { "graphics_safemode",              "Safe mode" },
    { "graphics_softwarerendering",     "Software rendering" },
    { "graphics_fullscreen",            "Fullscreen" },
    { "graphics_borderless",            "Borderless fullscreen" },
    { "graphics_d3d11",                 "Direct3D 11 renderer" },
};

}

void RiOptionCaption ( const char *optionName, char *out, int size )
{
    if ( size <= 0 ) return;
    std::string english;
    for ( size_t i = 0; i < sizeof ( kCaptions ) / sizeof ( kCaptions [0] ); ++i )
        if ( strcmp ( optionName, kCaptions [i].id ) == 0 ) { english = kCaptions [i].english; break; }
    if ( english.empty () ) {
        const char *us = strchr ( optionName, '_' );
        english = us ? us + 1 : optionName;
        for ( size_t i = 0; i < english.size (); ++i ) if ( english [i] == '_' ) english [i] = ' ';
        if ( !english.empty () && english [0] >= 'a' && english [0] <= 'z' ) english [0] = (char) ( english [0] - 'a' + 'A' );
    }
    std::string key = std::string ( "options.caption." ) + optionName;
    const char *t = UT ( key.c_str (), english.c_str () );
    UplinkStrncpy ( out, t, size );
}

RiOptionRowPos RiOptionRowAt ( int i, int n, int screenW, int screenH )
{
    const int rowH = 20, colW = 250, bottom = screenH - 90, top = 40;
    int maxRows = ( bottom - top ) / rowH;
    if ( maxRows < 4 ) maxRows = 4;
    int cols = n <= 0 ? 1 : ( n + maxRows - 1 ) / maxRows;
    int per = n <= 0 ? 1 : ( n + cols - 1 ) / cols;
    int col = per > 0 ? i / per : 0, row = per > 0 ? i % per : 0;
    RiOptionRowPos p;
    p.nameX = screenW - 210 - col * colW;
    p.valueX = p.nameX + 150;
    p.y = bottom - row * rowH;
    p.titleX = screenW - 210;
    p.titleY = bottom - 10 - per * rowH;
    return p;
}
