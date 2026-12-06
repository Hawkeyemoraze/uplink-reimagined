// ReImagined: UPLINK_NO_DIALOGS=1 (set by CI, smoke tests, bot and playtest runs) turns the modal Windows error boxes
// into log lines, so a failed assert or startup error ends the process with a non-zero exit code instead of hanging
// the run until somebody clicks OK (a Windows CI job hung for an hour this way).
#ifndef _included_ri_nodialogs_h
#define _included_ri_nodialogs_h

#include <stdlib.h>

inline bool RiNoDialogs ()
{
    const char *e = getenv ( "UPLINK_NO_DIALOGS" );
    return e && *e && *e != '0';
}

#endif
