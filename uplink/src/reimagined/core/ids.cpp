// ReImagined: reserved id ranges (task F0-3). See ids.h.

#include "reimagined/core/ids.h"

int RiSlotForId ( RiIdKind kind, int id )
{

    int base, per;

    switch ( kind ) {
        case RI_ID_OID:             base = RI_OID_BASE;           per = RI_OID_PER_SLOT;           break;
        case RI_ID_LOCALSCREEN:     base = RI_LOCALSCREEN_BASE;   per = RI_LOCALSCREEN_PER_SLOT;   break;
        case RI_ID_REMOTESCREEN:    base = RI_REMOTESCREEN_BASE;  per = RI_REMOTESCREEN_PER_SLOT;  break;
        case RI_ID_NOTIFYTYPE:      base = RI_NOTIFYTYPE_BASE;    per = RI_NOTIFYTYPE_PER_SLOT;    break;
        default:                    return -1;
    }

    if ( id < base ) return -1;
    int slot = ( id - base ) / per;
    if ( slot >= RI_SLOT_COUNT ) return -1;
    return slot;

}

const char *RiSlotName ( int slot )
{

    static const char *names [] = {
        "CORE", "D1", "D2", "PLATFORM", "A3", "A4", "A5", "A6", "A7", "AUDIO",
        "A10", "A11", "A12", "B1", "B2", "B3", "B4", "B5", "B6", "B7",
        "B8", "C1", "C3", "C3AI", "C5", "C6", "MODS"
    };

    if ( slot >= 0 && slot < (int) ( sizeof ( names ) / sizeof ( names[0] ) ) )
        return names [slot];
    if ( slot >= 0 && slot < RI_SLOT_COUNT )
        return "FREE";
    return "?";

}
