/*

  ReImagined: save-file extension chunk (task F0-3)

  New saved data never goes into the middle of an existing Save()/Load().
  Instead a feature registers a *save extension*: a tagged, versioned block
  written into one chunk at the end of the save (inside Game::Save, after
  every vanilla field). Save files from SAV63 on carry this chunk.

  Chunk layout (all integers little-endian 32-bit, as written by fwrite on x86/x64):

      "RIXC"                      4 bytes magic
      int32   chunk format        currently 1
      repeat:
        int32   tag length        1..RI_SAVEEXT_MAX_TAG, 0 ends the chunk
        char    tag [length]      no terminator
        int32   block version     the feature's own version of its payload
        int32   payload size      bytes
        byte    payload [size]    whatever the feature's save() wrote
      "RIXE"                      4 bytes end magic

  Loading rules
    - Before a game is created or loaded, every extension's reset() runs, so
      a save without the block (older save, feature added later) gets defaults.
    - A block whose tag nobody registered is skipped (its size is known).
    - A block whose version is newer than the registered version is skipped
      and the feature keeps its defaults (a newer build wrote it).
    - load() gets the stored version and may read fewer bytes than were
      written; the reader always continues at the end of the block.
    - If load() fails or reads past its block, the feature is reset to
      defaults and the rest of the save still loads.

  Example (in reimagined/routes/routes.cpp):

      static void Routes_Save  ( FILE *file )                { ... fwrite / SaveLList ... }
      static bool Routes_Load  ( FILE *file, int version )   { ... FileReadData ... return true; }
      static void Routes_Reset ()                            { ... clear ... }

      RI_REGISTER_SAVE_EXTENSION ( "A4.routes", 1, Routes_Save, Routes_Load, Routes_Reset );

  Tags: "<slot>.<name>", ASCII, unique, never renamed once shipped.

  */

#ifndef _included_reimagined_saveext_h
#define _included_reimagined_saveext_h

#include <stdio.h>

#include "reimagined/core/registrar.h"


#define RI_SAVEEXT_MAX_TAG          63
#define RI_SAVEEXT_MAX_BLOCK        ( 64 * 1024 * 1024 )
#define RI_SAVEEXT_FORMAT           1


typedef void (*RiSaveExtSaveFn)  ( FILE *file );
typedef bool (*RiSaveExtLoadFn)  ( FILE *file, int version );
typedef void (*RiSaveExtResetFn) ();
typedef bool (*RiSaveExtShouldSaveFn) ();


struct RiSaveExtension
{
    const char           *tag;
    int                   version;      // version written by this build, >= 1
    RiSaveExtSaveFn       save;         // required
    RiSaveExtLoadFn       load;         // required
    RiSaveExtResetFn      reset;        // optional: restore defaults
    RiSaveExtShouldSaveFn shouldSave;   // optional: return false to omit the block
};


// Registration. Returns false (and reports a problem) on a duplicate or invalid tag.
bool RiRegisterSaveExtension ( const RiSaveExtension &ext );

int                    RiSaveExtensionCount ();
const RiSaveExtension *RiGetSaveExtension   ( int index );
const RiSaveExtension *RiFindSaveExtension  ( const char *tag );


// Called by the game. Not for feature code.

void RiSaveExtResetAll ();                          // new game / before loading
bool RiSaveExtWriteChunk ( FILE *file );            // inside Game::Save, SAV63+
bool RiSaveExtReadChunk  ( FILE *file );            // inside Game::Load, when the save is SAV63+

// Statistics from the last RiSaveExtReadChunk (for logs and tests).
struct RiSaveExtLoadStats
{
    int loaded;         // blocks handed to a registered extension
    int unknown;        // blocks skipped: tag not registered
    int tooNew;         // blocks skipped: stored version > registered version
    int failed;         // blocks whose load() failed or overran (feature reset)
};
const RiSaveExtLoadStats &RiSaveExtLastLoadStats ();


struct RiSaveExtRegistrar
{
    RiSaveExtRegistrar ( const char *tag, int version, RiSaveExtSaveFn save, RiSaveExtLoadFn load,
                         RiSaveExtResetFn reset = NULL, RiSaveExtShouldSaveFn shouldSave = NULL )
    {
        RiSaveExtension ext = { tag, version, save, load, reset, shouldSave };
        RiRegisterSaveExtension ( ext );
    }
};

#define RI_REGISTER_SAVE_EXTENSION(tag, version, save, load, reset) \
    static RiSaveExtRegistrar RI_UNIQUE_NAME(ri_saveext_) ( tag, version, save, load, reset )


#endif
