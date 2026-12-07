// ReImagined (GW-2): fonts chosen by the current theme. See themefonts.h.

#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include "reimagined/ui/themefonts.h"

namespace {

const char *const kSlotNames [RI_FONT_SLOT_COUNT] = { "small", "normal", "large", "mono", "display" };
const int kDefaultSizes [RI_FONT_SLOT_COUNT] = { 9, 11, 16, 11, 22 };

struct SlotFont {
    char file [200];
    int size;                   // 0 = default
};

SlotFont g_fonts [RI_FONT_SLOT_COUNT];

bool CaseEqual ( const char *a, const char *b )
{
    for ( ; *a && *b; ++a, ++b )
        if ( tolower ( (unsigned char) *a ) != tolower ( (unsigned char) *b ) ) return false;
    return *a == *b;
}

}

void RiThemeFontsReset ()
{
    memset ( g_fonts, 0, sizeof ( g_fonts ) );
}

bool RiThemeFontsParseLine ( const char *line )
{
    if ( !line ) return false;
    while ( *line == ' ' || *line == '\t' ) ++line;

    char keyword [16] = "", slotName [32] = "", file [256] = "";
    int size = 0;
    int fields = sscanf ( line, "%15s %31s %255s %d", keyword, slotName, file, &size );
    if ( fields < 1 || !CaseEqual ( keyword, "Font" ) ) return false;
    if ( fields < 3 ) return true;                              // a Font line, but incomplete

    int slot = -1;
    for ( int i = 0; i < RI_FONT_SLOT_COUNT; ++i )
        if ( CaseEqual ( slotName, kSlotNames [i] ) ) slot = i;
    if ( slot < 0 ) return true;

    // Keep the file inside the theme folder.
    if ( strstr ( file, ".." ) || file [0] == '/' || file [0] == '\\' || strchr ( file, ':' ) ) return true;
    if ( strlen ( file ) >= sizeof ( g_fonts [slot].file ) ) return true;

    snprintf ( g_fonts [slot].file, sizeof ( g_fonts [slot].file ), "%s", file );
    g_fonts [slot].size = ( fields >= 4 && size >= 6 && size <= 96 ) ? size : 0;
    return true;
}

const char *RiThemeFontFile ( int slot )
{
    if ( slot < 0 || slot >= RI_FONT_SLOT_COUNT || !g_fonts [slot].file [0] ) return NULL;
    return g_fonts [slot].file;
}

int RiThemeFontDefaultSize ( int slot )
{
    if ( slot < 0 || slot >= RI_FONT_SLOT_COUNT ) return 11;
    return kDefaultSizes [slot];
}

int RiThemeFontSize ( int slot )
{
    if ( slot < 0 || slot >= RI_FONT_SLOT_COUNT ) return 11;
    return g_fonts [slot].size ? g_fonts [slot].size : kDefaultSizes [slot];
}

const char *RiThemeFontSlotName ( int slot )
{
    if ( slot < 0 || slot >= RI_FONT_SLOT_COUNT ) return "";
    return kSlotNames [slot];
}
