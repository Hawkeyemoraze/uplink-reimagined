// ReImagined (GW-9): hi-res theme images. See themeimage.h.

#include <stdio.h>
#include <string.h>

#include "gucci.h"
#include "image.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"

#include "reimagined/ui/themeimage.h"

#include "mmgr.h"

bool RiHiResName ( const char *name, int density, char *out, int outsize )
{
    if ( !name || !out || density < 2 || density > 9 ) return false;
    const char *dot = strrchr ( name, '.' );
    const char *slash = strrchr ( name, '/' );
    if ( !dot || ( slash && dot < slash ) ) return false;
    int stem = (int) ( dot - name );
    int need = stem + 3 + (int) strlen ( dot ) + 1;
    if ( need > outsize ) return false;
    memcpy ( out, name, stem );
    snprintf ( out + stem, outsize - stem, "@%dx%s", density, dot );
    return true;
}

void RiLoadThemeTIF ( Image *image, const char *fullfilename )
{
    if ( !image || !fullfilename ) return;

    int k = GciGetRenderScale ();
    bool themed = strncmp ( fullfilename, "graphics/", 9 ) != 0;

    if ( k > 1 && themed && app ) {
        int order [8], n = 0;
        order [n++] = k;
        for ( int d = k + 1; d <= 4; ++d ) order [n++] = d;
        for ( int d = k - 1; d >= 2; --d ) order [n++] = d;

        for ( int i = 0; i < n; ++i ) {
            char hires [256];
            if ( !RiHiResName ( fullfilename, order [i], hires, sizeof ( hires ) ) ) continue;
            char ondisk [512];
            snprintf ( ondisk, sizeof ( ondisk ), "%s%s", app->path, hires );
            if ( !DoesFileExist ( ondisk ) ) continue;
            image->LoadTIF ( RsArchiveFileOpen ( hires ) );
            image->SetDensity ( order [i] );
            return;
        }
    }

    image->LoadTIF ( RsArchiveFileOpen ( (char *) fullfilename ) );
}
