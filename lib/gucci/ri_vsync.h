// ReImagined: UPLINK_NOVSYNC=1 turns vertical sync off (every present path), so the frame-time tools can measure
// what drawing really costs instead of the display's refresh interval. Never set for normal play.
#ifndef RI_VSYNC_H
#define RI_VSYNC_H

#include <stdlib.h>

static inline bool RiNoVsync ()
{
    static int v = -1;
    if ( v < 0 ) {
        const char *e = getenv ( "UPLINK_NOVSYNC" );
        v = ( e && *e && *e != '0' ) ? 1 : 0;
    }
    return v == 1;
}

#endif
