// ReImagined: crash-safe file writes (Batch 6, 6.2).
//
// Every profile file the game rewrites at runtime (the live save, options, lifetime stats,
// custom difficulty, music prefs, ...) is written the same way:
//
//   1. write the new content to "<file>.tmp"          (the real file is untouched)
//   2. flush it to the disk                           (RiFlushToDisk / RiSyncPath)
//   3. rename it over the real file                   (RiReplaceFile, atomic)
//
// A power cut at any point leaves either the complete old file or the complete new file.
// A leftover "<file>.tmp" is never read as the data: RiNoteLeftoverTemp only logs it, and
// the next successful write replaces it.
//
// Header only API, implementation in atomicfile.cpp (no game dependencies, unit tested).

#ifndef _included_reimagined_atomicfile_h
#define _included_reimagined_atomicfile_h

#include <stdio.h>
#include <stddef.h>
#include <string>

// fflush + ask the OS to put the data on the disk (fsync / _commit). Call before fclose.
bool RiFlushToDisk ( FILE *file );

// Same for a file that is closed already (e.g. after RsEncryptFile rewrote it).
bool RiSyncPath ( const char *path );

// Renames 'tmp' over 'dst', replacing it in one step (also on Windows: MoveFileEx with
// REPLACE_EXISTING + WRITE_THROUGH). On failure 'dst' is left as it was ('tmp' stays for the caller).
bool RiReplaceFile ( const char *tmp, const char *dst );

// The temp name used for 'path': path + ".tmp".
std::string RiTempPathFor ( const std::string &path );

// Writes 'size' bytes to path.tmp, flushes, renames over 'path'. Returns false (and leaves
// 'path' untouched) on any failure.
bool RiAtomicWrite ( const std::string &path, const void *data, size_t size );
bool RiAtomicWriteText ( const std::string &path, const std::string &text );

// If a temp file exists (a crash or power cut during an earlier write) log that it is ignored.
// Returns true when a leftover was found. Neither file is touched. The one-argument form looks
// for "<path>.tmp"; the save game uses "<handle>.tmp" next to "<handle>.usr".
bool RiNoteLeftoverTemp ( const std::string &path );
bool RiNoteLeftoverTemp ( const std::string &tmpPath, const std::string &realPath );

#endif
