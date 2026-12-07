// ReImagined (D3): optional hi-res world map textures. See worldmap_hd.h.

#include <string.h>
#include <stdio.h>

// Declared here (as in redshirt.h) so the unit test can stub it without the whole library.
int RsArchiveFileLayer ( char *filename );

#include "reimagined/worldmap/worldmap_hd.h"

bool RiMapHdName ( const char *name, char *out, int outsize )
{
    if ( !name || !out || outsize < 8 ) return false;
    const char *dot = strrchr ( name, '.' );
    if ( !dot ) return false;
    int stem = (int) ( dot - name );
    if ( stem + 3 + (int) strlen ( dot ) + 1 > outsize ) return false;
    memcpy ( out, name, stem );
    snprintf ( out + stem, (size_t) ( outsize - stem ), "_hd%s", dot );
    return true;
}

bool RiMapTextureName ( const char *standard, char *out, int outsize )
{
    char hd [128];
    if ( RiMapHdName ( standard, hd, sizeof ( hd ) ) ) {
        char full [160];
        snprintf ( full, sizeof ( full ), "graphics/%s", hd );
        if ( RsArchiveFileLayer ( full ) != -1 ) {
            snprintf ( out, outsize, "%s", hd );
            return true;
        }
    }
    snprintf ( out, outsize, "%s", standard );
    return false;
}
