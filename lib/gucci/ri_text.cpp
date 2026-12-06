// ReImagined (render overhaul, step 2): text for the batching renderer.
//
// FTGL draws text with glDrawPixels/glBitmap, which the native renderer does not have. This
// draws the same glyphs from a glyph atlas instead: the same FreeType face, size (pointSize at
// 72 dpi, see RiTextCreateFont), load flags and render mode as FTGL's pixmap (smooth) and bitmap (1-bit) fonts, and
// the same pen arithmetic (advance + unfitted kerning, pixmap offsets floored), so text lands
// on the same pixels and GciTextWidth (still FTGL's BBox) keeps matching what is drawn.

#include <ft2build.h>
#include FT_FREETYPE_H

#include <math.h>
#include <string.h>
#include <stdio.h>
#include <set>
#include <map>
#include <vector>
#include <string>

#include "ri_render.h"

namespace {

const int PAGE = 1024;

struct Glyph {
    bool ok;
    int  atlas, ax, ay, w, h;
    int  left, top;
    float advance;
};

struct Font {
    std::vector<unsigned char> file;          // the font file, read once (archive temp files get reused)
    FT_Face face;
    bool smooth;
    bool kerning;
    std::map<unsigned int, Glyph> glyphs;     // by glyph index
};

struct Page { int id; int x, y, rowH; };

FT_Library lib = NULL;
std::vector<Page> pages;
std::set<Font *> fonts;

bool Place ( int w, int h, int &page, int &x, int &y )
{
    if ( w + 1 > PAGE || h + 1 > PAGE - 6 ) return false;
    if ( !pages.empty () ) {
        Page &p = pages.back ();
        if ( p.x + w + 1 > PAGE ) { p.y += p.rowH; p.x = 0; p.rowH = 0; }
        if ( p.y + h + 1 <= PAGE - 6 ) {
            page = p.id; x = p.x; y = p.y;
            p.x += w + 1;
            if ( h + 1 > p.rowH ) p.rowH = h + 1;
            return true;
        }
    }
    Page n;
    n.id = RiAtlasCreate ( PAGE, PAGE );
    if ( n.id < 0 ) return false;
    n.x = w + 1; n.y = 0; n.rowH = h + 1;
    pages.push_back ( n );
    page = n.id; x = 0; y = 0;
    return true;
}

const Glyph &GetGlyph ( Font *f, unsigned int index )
{
    std::map<unsigned int, Glyph>::iterator it = f->glyphs.find ( index );
    if ( it != f->glyphs.end () ) return it->second;
    Glyph &g = f->glyphs [index];
    memset ( &g, 0, sizeof ( g ) );
    g.atlas = -1;
    FT_Int32 flags = f->smooth ? ( FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP ) : FT_LOAD_DEFAULT;
    if ( FT_Load_Glyph ( f->face, index, flags ) != 0 ) return g;
    FT_GlyphSlot slot = f->face->glyph;
    g.ok = true;
    g.advance = slot->advance.x / 64.0f;
    if ( FT_Render_Glyph ( slot, f->smooth ? FT_RENDER_MODE_NORMAL : FT_RENDER_MODE_MONO ) != 0 ) return g;
    const FT_Bitmap &b = slot->bitmap;
    g.left = slot->bitmap_left;
    g.top = slot->bitmap_top;
    g.w = (int) b.width;
    g.h = (int) b.rows;
    if ( g.w <= 0 || g.h <= 0 ) return g;
    int page, x, y;
    if ( !Place ( g.w, g.h, page, x, y ) ) { g.w = g.h = 0; return g; }
    std::vector<unsigned char> rgba ( (size_t) g.w * g.h * 4, 255 );
    for ( int row = 0; row < g.h; ++row ) {
        const unsigned char *src = b.buffer + row * b.pitch;
        for ( int col = 0; col < g.w; ++col ) {
            unsigned char a;
            if ( b.pixel_mode == FT_PIXEL_MODE_MONO ) a = ( src [col >> 3] & ( 0x80 >> ( col & 7 ) ) ) ? 255 : 0;
            else a = src [col];
            rgba [ ( (size_t) row * g.w + col ) * 4 + 3 ] = a;
        }
    }
    RiAtlasUpload ( page, x, y, g.w, g.h, &rgba[0] );
    g.atlas = page; g.ax = x; g.ay = y;
    return g;
}

// Next code point of a UTF-8 string (FTGL reads char* text as UTF-8 the same way).
unsigned int NextCodePoint ( const unsigned char *&s )
{
    unsigned int c = *s;
    if ( !c ) return 0;
    ++s;
    if ( c < 0x80 ) return c;
    int extra = 0;
    if ( ( c & 0xE0 ) == 0xC0 ) { c &= 0x1F; extra = 1; }
    else if ( ( c & 0xF0 ) == 0xE0 ) { c &= 0x0F; extra = 2; }
    else if ( ( c & 0xF8 ) == 0xF0 ) { c &= 0x07; extra = 3; }
    else return 0xFFFD;
    while ( extra-- > 0 ) {
        if ( ( *s & 0xC0 ) != 0x80 ) return 0xFFFD;
        c = ( c << 6 ) | ( *s & 0x3F );
        ++s;
    }
    return c;
}

void DrawRun ( Font *f, int x, int y, const char *text, const float colour [4] )
{
    float rx, ry;
    if ( !RiRasterFor ( x, y, &rx, &ry ) ) return;     // GL drops text whose raster position is clipped
    const unsigned char *s = (const unsigned char *) text;
    unsigned int cp = NextCodePoint ( s );
    float pen = 0.0f;
    while ( cp ) {
        const unsigned char *peek = s;
        unsigned int next = NextCodePoint ( peek );
        unsigned int gi = FT_Get_Char_Index ( f->face, cp );
        const Glyph &g = GetGlyph ( f, gi );
        if ( g.ok ) {
            if ( g.atlas >= 0 && g.w > 0 ) {
                float x0, y0;
                if ( f->smooth ) {
                    // FTPixmapGlyph: raster + floor(pen + left), drawn up from bitmap_top - rows
                    x0 = rx + floorf ( pen + g.left );
                    y0 = ry - g.top;
                }
                else {
                    // FTBitmapGlyph through glBitmap: the window position is floored as a whole
                    float yUpBottom = floorf ( -ry + ( g.top - g.h ) );
                    x0 = floorf ( rx + pen + g.left );
                    y0 = -( yUpBottom + g.h );
                    // (ry is measured from the top; work in "minus y" so floor matches GL's y-up floor)
                }
                float inv = 1.0f / PAGE;
                RiEmitGlyphQuad ( g.atlas, x0, y0, x0 + g.w, y0 + g.h,
                                  g.ax * inv, g.ay * inv, ( g.ax + g.w ) * inv, ( g.ay + g.h ) * inv,
                                  colour, f->smooth, !f->smooth );
            }
            float kern = 0.0f;
            if ( f->kerning && gi && next ) {
                unsigned int gn = FT_Get_Char_Index ( f->face, next );
                FT_Vector k;
                if ( gn && FT_Get_Kerning ( f->face, gi, gn, FT_KERNING_UNFITTED, &k ) == 0 ) kern = k.x / 64.0f;
            }
            pen += kern + g.advance;
        }
        cp = next;
        s = peek;
    }
}

} // namespace

void *RiTextCreateFont ( const char *filename, int pointSize, bool smooth )
{
    if ( !filename || pointSize <= 0 ) return NULL;
    if ( !lib && FT_Init_FreeType ( &lib ) != 0 ) { lib = NULL; return NULL; }
    FILE *fp = fopen ( filename, "rb" );
    if ( !fp ) return NULL;
    Font *f = new Font;
    unsigned char buf [65536];
    size_t n;
    while ( ( n = fread ( buf, 1, sizeof ( buf ), fp ) ) > 0 ) f->file.insert ( f->file.end (), buf, buf + n );
    fclose ( fp );
    FT_Face face;
    if ( f->file.empty () || FT_New_Memory_Face ( lib, &f->file[0], (FT_Long) f->file.size (), 0, &face ) != 0 ) { delete f; return NULL; }
    FT_Select_Charmap ( face, FT_ENCODING_UNICODE );
    // FTGL's FaceSize(size, 96) hands FreeType the previous resolution, which is 0 on the first call,
    // and FreeType reads 0 as 72 dpi. Every Uplink font is sized once, so this is what FTGL draws.
    if ( FT_Set_Char_Size ( face, 0, (FT_F26Dot6) pointSize * 64, 0, 0 ) != 0 ) { FT_Done_Face ( face ); delete f; return NULL; }
    f->face = face;
    f->smooth = smooth;
    f->kerning = FT_HAS_KERNING ( face ) != 0;
    fonts.insert ( f );
    return f;
}

void RiTextDeleteFont ( void *font )
{
    Font *f = (Font *) font;
    if ( !f || !fonts.count ( f ) ) return;
    fonts.erase ( f );
    FT_Done_Face ( f->face );
    delete f;
}

void RiTextDraw ( void *font, int x, int y, const char *utf8, bool shadow )
{
    Font *f = (Font *) font;
    if ( !f || !utf8 || !*utf8 ) return;
    float colour [4];
    RiCurrentColour ( colour );
    if ( shadow ) {
        float dark [4] = { 0.0f, 0.0f, 0.0f, colour[3] * 0.65f };
        DrawRun ( f, x + 1, y + 1, utf8, dark );
    }
    DrawRun ( f, x, y, utf8, colour );
}

void RiTextShutdown ()
{
    // The atlas pages belong to the renderer that is going away: forget every placed glyph.
    pages.clear ();
    for ( std::set<Font *>::iterator i = fonts.begin (); i != fonts.end (); ++i ) (*i)->glyphs.clear ();
}
