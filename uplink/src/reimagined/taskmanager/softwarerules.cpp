// ReImagined (A11): see softwarerules.h

#include <string.h>

#include "reimagined/taskmanager/softwarerules.h"

float RiDictionaryHackerSpeed ( float version )
{
    if ( !( version >= 1.0f ) ) return 1.0f;           // also NaN
    int v = (int) ( version + 0.01f );
    if ( v >= 4 ) return 3.0f;
    if ( v == 3 ) return 2.0f;
    if ( v == 2 ) return 1.5f;
    return 1.0f;
}

float RiDictionaryHackerTicksPerWord ( float basetickssperword, float version )
{
    return basetickssperword / RiDictionaryHackerSpeed ( version );
}

static int RiVer ( float version ) { return version >= 1.0f ? (int) ( version + 0.01f ) : 1; }

float RiPasswordBreakerSpeed ( float version )
{
    int v = RiVer ( version );
    if ( v >= 4 ) return 4.0f;
    if ( v == 3 ) return 2.5f;
    if ( v == 2 ) return 1.6f;
    return 1.0f;
}
float RiLogModifierSpeed ( float version ) { return RiVer ( version ) >= 3 ? 2.0f : 1.0f; }
float RiLogUnDeleterSpeed ( float version ) { return RiVer ( version ) >= 2 ? 2.0f : 1.0f; }
float RiGatewayScanSpeed ( float version ) { return RiVer ( version ) >= 2 ? 2.0f : 1.0f; }
float RiFrameDiscoveryScale ( float v ) { return v >= 2.99f ? 0.6f : 1.0f; }

void RiSecurityToolLogText ( int kind, char *buffer, int buffersize )
{
    if ( !buffer || buffersize <= 0 ) return;

    const char *text = "Suspicious activity";
    if ( kind == RI_LOGKIND_DICTIONARY ) text = "Repeated failed login attempts (dictionary attack)";
    if ( kind == RI_LOGKIND_FIREWALL )   text = "Firewall disabled remotely";
    if ( kind == RI_LOGKIND_PROXY )      text = "Proxy disabled remotely";
    if ( kind == RI_LOGKIND_STUFFING )   text = "Repeated failed login attempts (leaked credentials)";

    strncpy ( buffer, text, (size_t) buffersize - 1 );
    buffer [buffersize - 1] = '\0';
}
