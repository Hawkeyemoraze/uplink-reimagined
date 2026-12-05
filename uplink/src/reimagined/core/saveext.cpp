// ReImagined: save-file extension chunk (task F0-3). See saveext.h.

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <vector>

#include "reimagined/core/saveext.h"


static const char RI_CHUNK_MAGIC [4] = { 'R', 'I', 'X', 'C' };
static const char RI_CHUNK_END   [4] = { 'R', 'I', 'X', 'E' };

static std::vector<RiSaveExtension> &Extensions ()
{
    static std::vector<RiSaveExtension> list;     // function-local: safe during static init
    return list;
}

static RiSaveExtLoadStats s_lastStats = { 0, 0, 0, 0 };


// ============================================================================
// Registration

static bool ValidTag ( const char *tag )
{

    if ( !tag ) return false;
    size_t len = strlen ( tag );
    if ( len == 0 || len > RI_SAVEEXT_MAX_TAG ) return false;
    for ( size_t i = 0; i < len; ++i )
        if ( tag[i] < 0x21 || tag[i] > 0x7e ) return false;
    return true;

}

bool RiRegisterSaveExtension ( const RiSaveExtension &ext )
{

    if ( !ValidTag ( ext.tag ) ) {
        RiRegistryReportProblem ( "saveext", "invalid tag '%s' (1..%d printable ASCII chars, no spaces)",
                                  ext.tag ? ext.tag : "(null)", RI_SAVEEXT_MAX_TAG );
        return false;
    }
    if ( ext.version < 1 || !ext.save || !ext.load ) {
        RiRegistryReportProblem ( "saveext", "'%s' needs version >= 1 and save/load functions", ext.tag );
        return false;
    }
    if ( RiFindSaveExtension ( ext.tag ) ) {
        RiRegistryReportProblem ( "saveext", "duplicate tag '%s', second registration ignored", ext.tag );
        return false;
    }

    Extensions ().push_back ( ext );
    return true;

}

int RiSaveExtensionCount ()
{
    return (int) Extensions ().size ();
}

const RiSaveExtension *RiGetSaveExtension ( int index )
{
    if ( index < 0 || index >= RiSaveExtensionCount () ) return NULL;
    return &Extensions ()[index];
}

const RiSaveExtension *RiFindSaveExtension ( const char *tag )
{

    if ( !tag ) return NULL;
    std::vector<RiSaveExtension> &list = Extensions ();
    for ( size_t i = 0; i < list.size (); ++i )
        if ( strcmp ( list[i].tag, tag ) == 0 )
            return &list[i];
    return NULL;

}

const RiSaveExtLoadStats &RiSaveExtLastLoadStats ()
{
    return s_lastStats;
}


// ============================================================================
// Reset

void RiSaveExtResetAll ()
{

    std::vector<RiSaveExtension> &list = Extensions ();
    for ( size_t i = 0; i < list.size (); ++i )
        if ( list[i].reset ) list[i].reset ();

}


// ============================================================================
// Writing

static bool WriteInt32 ( FILE *file, int32_t value )
{
    return fwrite ( &value, sizeof ( value ), 1, file ) == 1;
}

static bool ReadInt32 ( FILE *file, int32_t *value )
{
    return fread ( value, sizeof ( *value ), 1, file ) == 1;
}

bool RiSaveExtWriteChunk ( FILE *file )
{

    if ( !file ) return false;

    bool ok = fwrite ( RI_CHUNK_MAGIC, sizeof ( RI_CHUNK_MAGIC ), 1, file ) == 1;
    ok = ok && WriteInt32 ( file, RI_SAVEEXT_FORMAT );

    std::vector<RiSaveExtension> &list = Extensions ();

    for ( size_t i = 0; ok && i < list.size (); ++i ) {

        const RiSaveExtension &ext = list[i];
        if ( ext.shouldSave && !ext.shouldSave () ) continue;

        int32_t taglen = (int32_t) strlen ( ext.tag );
        ok = ok && WriteInt32 ( file, taglen );
        ok = ok && fwrite ( ext.tag, (size_t) taglen, 1, file ) == 1;
        ok = ok && WriteInt32 ( file, ext.version );

        // Placeholder size, patched once the payload is written

        long sizepos = ftell ( file );
        ok = ok && sizepos >= 0 && WriteInt32 ( file, 0 );
        if ( !ok ) break;

        ext.save ( file );

        long endpos = ftell ( file );
        long size = endpos - ( sizepos + (long) sizeof ( int32_t ) );
        if ( endpos < 0 || size < 0 || size > RI_SAVEEXT_MAX_BLOCK ) {
            printf ( "ReImagined saveext: block '%s' has an invalid size (%ld)\n", ext.tag, size );
            ok = false;
            break;
        }

        ok = ok && fseek ( file, sizepos, SEEK_SET ) == 0;
        ok = ok && WriteInt32 ( file, (int32_t) size );
        ok = ok && fseek ( file, endpos, SEEK_SET ) == 0;

    }

    ok = ok && WriteInt32 ( file, 0 );
    ok = ok && fwrite ( RI_CHUNK_END, sizeof ( RI_CHUNK_END ), 1, file ) == 1;

    if ( !ok ) printf ( "ReImagined saveext: failed to write the extension chunk\n" );
    return ok;

}


// ============================================================================
// Reading

bool RiSaveExtReadChunk ( FILE *file )
{

    s_lastStats.loaded = s_lastStats.unknown = s_lastStats.tooNew = s_lastStats.failed = 0;

    if ( !file ) return false;

    char magic [4];
    if ( fread ( magic, sizeof ( magic ), 1, file ) != 1 || memcmp ( magic, RI_CHUNK_MAGIC, 4 ) != 0 ) {
        printf ( "ReImagined saveext: extension chunk missing or damaged\n" );
        return false;
    }

    int32_t format;
    if ( !ReadInt32 ( file, &format ) ) return false;
    if ( format < 1 || format > RI_SAVEEXT_FORMAT ) {
        printf ( "ReImagined saveext: extension chunk format %d is not supported (max %d)\n", (int) format, RI_SAVEEXT_FORMAT );
        return false;
    }

    while ( true ) {

        int32_t taglen;
        if ( !ReadInt32 ( file, &taglen ) ) return false;
        if ( taglen == 0 ) break;
        if ( taglen < 0 || taglen > RI_SAVEEXT_MAX_TAG ) {
            printf ( "ReImagined saveext: bad tag length %d\n", (int) taglen );
            return false;
        }

        char tag [RI_SAVEEXT_MAX_TAG + 1];
        if ( fread ( tag, (size_t) taglen, 1, file ) != 1 ) return false;
        tag [taglen] = '\0';

        int32_t version, size;
        if ( !ReadInt32 ( file, &version ) ) return false;
        if ( !ReadInt32 ( file, &size ) ) return false;
        if ( size < 0 || size > RI_SAVEEXT_MAX_BLOCK ) {
            printf ( "ReImagined saveext: block '%s' has a bad size %d\n", tag, (int) size );
            return false;
        }

        long start = ftell ( file );
        if ( start < 0 ) return false;
        long end = start + size;

        const RiSaveExtension *ext = RiFindSaveExtension ( tag );

        if ( !ext ) {
            printf ( "ReImagined saveext: skipping unknown block '%s' v%d (%d bytes)\n", tag, (int) version, (int) size );
            ++s_lastStats.unknown;
        }
        else if ( version > ext->version || version < 1 ) {
            printf ( "ReImagined saveext: skipping block '%s' v%d, this build reads up to v%d\n", tag, (int) version, ext->version );
            ++s_lastStats.tooNew;
        }
        else {
            bool loaded = ext->load ( file, (int) version );
            long pos = ftell ( file );
            if ( !loaded || pos < 0 || pos > end ) {
                printf ( "ReImagined saveext: block '%s' v%d failed to load, using defaults\n", tag, (int) version );
                if ( ext->reset ) ext->reset ();
                ++s_lastStats.failed;
            }
            else {
                ++s_lastStats.loaded;
            }
        }

        if ( fseek ( file, end, SEEK_SET ) != 0 ) return false;

    }

    if ( fread ( magic, sizeof ( magic ), 1, file ) != 1 || memcmp ( magic, RI_CHUNK_END, 4 ) != 0 ) {
        printf ( "ReImagined saveext: extension chunk end marker missing\n" );
        return false;
    }

    return true;

}
