// ReImagined (ZephyrOS, phase 1b): hi-res app icons. See zicons.h.

#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>
#include <GL/glu.h>

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F           // OpenGL 1.2; the Windows SDK headers stop at 1.1
#endif

#include <stdio.h>
#include <string.h>

#include <map>
#include <string>

#include "image.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "options/options.h"

#include "reimagined/zephyr/zicons.h"

#include "mmgr.h"

namespace {

struct IconTex
{
    GLuint tex;
    bool   missing;             // looked for it and found nothing: do not look again
};

std::map<std::string, IconTex> &Cache ()
{
    static std::map<std::string, IconTex> cache;
    return cache;
}

// "<theme>/zephyr/<name>.tif", else the GlassWire copy (ZephyrOS art ships with GlassWire).
bool FindArt ( const char *name, char *rel, int size )
{
    if ( !app || !app->GetOptions () ) return false;
    const char *themes [2] = { app->GetOptions ()->GetThemeName (), "glasswire" };
    for ( int i = 0; i < 2; ++i ) {
        if ( !themes [i] || !themes [i][0] ) continue;
        snprintf ( rel, size, "%s/zephyr/%s.tif", themes [i], name );
        char ondisk [512];
        snprintf ( ondisk, sizeof ( ondisk ), "%s%s", app->path, rel );
        if ( DoesFileExist ( ondisk ) ) return true;
    }
    return false;
}

IconTex *Load ( const char *name )
{
    std::map<std::string, IconTex> &cache = Cache ();
    std::map<std::string, IconTex>::iterator it = cache.find ( name );
    if ( it != cache.end () ) {
        if ( it->second.missing ) return NULL;
        if ( glIsTexture ( it->second.tex ) ) return &it->second;
        cache.erase ( it );                         // the GL context was recreated: upload again
    }

    IconTex entry = { 0, true };
    char rel [256];
    if ( FindArt ( name, rel, sizeof ( rel ) ) ) {
        Image image;
        image.LoadTIF ( RsArchiveFileOpen ( rel ) );
        if ( image.pixels && image.PixelWidth () >= 16 && image.PixelHeight () >= 16 ) {
            glPushAttrib ( GL_TEXTURE_BIT );
            glGenTextures ( 1, &entry.tex );
            glBindTexture ( GL_TEXTURE_2D, entry.tex );
            glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
            glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
            glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR );
            glTexParameteri ( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
            // libtiff hands back premultiplied RGBA, bottom row first
            gluBuild2DMipmaps ( GL_TEXTURE_2D, GL_RGBA, image.PixelWidth (), image.PixelHeight (),
                                GL_RGBA, GL_UNSIGNED_BYTE, image.pixels );
            glPopAttrib ();
            entry.missing = false;
        }
    }

    cache [name] = entry;
    return entry.missing ? NULL : &cache [name];
}

}

bool ZIconHasArt ( const char *name )
{
    return name && Load ( name ) != NULL;
}

bool ZIconDrawArt ( const char *name, const ZRect &r, float alpha )
{
    if ( !name || r.w <= 0 || r.h <= 0 ) return false;
    IconTex *t = Load ( name );
    if ( !t ) return false;

    glPushAttrib ( GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_TEXTURE_BIT );
    glEnable ( GL_TEXTURE_2D );
    glBindTexture ( GL_TEXTURE_2D, t->tex );
    glTexEnvi ( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
    glEnable ( GL_BLEND );
    glBlendFunc ( GL_ONE, GL_ONE_MINUS_SRC_ALPHA );     // premultiplied alpha
    glColor4f ( alpha, alpha, alpha, alpha );
    glBegin ( GL_QUADS );
        glTexCoord2f ( 0.0f, 1.0f ); glVertex2i ( r.x,       r.y );
        glTexCoord2f ( 1.0f, 1.0f ); glVertex2i ( r.x + r.w, r.y );
        glTexCoord2f ( 1.0f, 0.0f ); glVertex2i ( r.x + r.w, r.y + r.h );
        glTexCoord2f ( 0.0f, 0.0f ); glVertex2i ( r.x,       r.y + r.h );
    glEnd ();
    glPopAttrib ();
    return true;
}

void ZIconsReset ()
{
    std::map<std::string, IconTex> &cache = Cache ();
    for ( std::map<std::string, IconTex>::iterator it = cache.begin (); it != cache.end (); ++it )
        if ( !it->second.missing && glIsTexture ( it->second.tex ) ) glDeleteTextures ( 1, &it->second.tex );
    cache.clear ();
}
