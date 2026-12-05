// ReImagined (P7, polish bundle): engine-free helpers. Unit tested in ri_p7_tests.
//
//   * Changelog data: data/changelog/*.json
//       { "format": 1, "entries": [ { "id": 3, "version": "0.9", "date": "2026-12-05", "lines": [ "..." ] } ] }
//     "id" is a whole number that grows with every release; the main menu offers "What's new" when the
//     newest id is above the one the profile last saw. Files merge by id (later layers replace earlier ones).
//   * Text search used by the Manual and Notes screens (case-insensitive substring, every word must match).

#ifndef _included_reimagined_polish_h
#define _included_reimagined_polish_h

#include <string>
#include <vector>

#include "reimagined/notes/notes.h"
#include "reimagined/tutorial/manualdata.h"

class RiJson;

struct RiChangelogEntry
{
    int id;
    std::string version, date;
    std::vector<std::string> lines;
};

struct RiChangelog
{
    std::vector<RiChangelogEntry> entries;      // newest (highest id) first once Sort () has run
    void Sort ();
    int  NewestId () const;
};

void RiChangelogMergeFile ( const RiJson &root, const std::string &source, RiChangelog &log, std::vector<std::string> &warnings );

// Entries with id > lastSeen, newest first, at most 'limit' (0 = no limit).
std::vector<const RiChangelogEntry *> RiChangelogSince ( const RiChangelog &log, int lastSeen, size_t limit );

// True when 'query' is empty, or every whitespace-separated word of it occurs in 'text' (case-insensitive).
bool RiTextMatches ( const std::string &text, const std::string &query );

// Manual topics (indexes into data.topics) whose title or text contain every word of 'query', sorted by title.
std::vector<int> RiManualSearch ( const RiManualData &data, const std::string &query );

// Notebook lines matching 'query' (against "<page title>\n<line>"), in page order.
struct RiNoteHit { int page; int item; };
std::vector<RiNoteHit> RiNotesSearch ( const std::vector<RiNotePage> &pages, const std::string &query );

#endif
