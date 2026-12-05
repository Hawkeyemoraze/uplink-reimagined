// ReImagined (P7): see polish_selftest.h.

#include "stdafx.h"

#include <stdio.h>

#include "eclipse.h"

#include "reimagined/polish/polish_selftest.h"
#include "reimagined/polish/polish_ui.h"
#include "reimagined/polish/polish.h"
#include "reimagined/stats/lifestats.h"

#include "mmgr.h"

static bool Fail ( std::string &report, const char *what ) { report = what; return false; }

bool RiPolishSelfTest ( std::string &report )
{
    // --- changelog ---
    const RiChangelog &log = RiChangelogGet ();
    if ( log.entries.empty () ) return Fail ( report, "data/changelog has no entries" );
    for ( size_t i = 1; i < log.entries.size (); ++i )
        if ( log.entries [i - 1].id <= log.entries [i].id ) return Fail ( report, "changelog is not newest first" );
    RiStatAdd ( "p7.changelog_seen", -RiStatGet ( "p7.changelog_seen" ) );          // as a profile that never looked
    if ( !RiChangelogHasNews () ) return Fail ( report, "an unread changelog is not news" );
    RiChangelogMenuCreate ( 20, 20, NULL );
    if ( !EclGetButton ( (char *) "ri_p7_news" ) ) return Fail ( report, "no What's new button on the menu while there is news" );
    RiChangelogPanelOpen ();
    if ( !RiChangelogPanelIsOpen () || !EclGetButton ( (char *) "ri_p7_row 0" ) ) return Fail ( report, "the What's new panel shows no text" );
    if ( RiChangelogHasNews () || RiChangelogSeenId () != log.NewestId () ) return Fail ( report, "opening What's new did not mark it seen" );
    if ( EclGetButton ( (char *) "ri_p7_news" ) ) return Fail ( report, "the What's new button stayed after it was read" );
    RiChangelogMenuRemove ();
    if ( RiChangelogPanelIsOpen () || EclGetButton ( (char *) "ri_p7_row 0" ) ) return Fail ( report, "the What's new panel did not close" );
    RiChangelogMenuCreate ( 20, 20, NULL );
    if ( EclGetButton ( (char *) "ri_p7_news" ) ) return Fail ( report, "What's new is offered with nothing new" );

    // --- world speed ---
    int before = RiWorldSpeedFactor ();
    RiWorldSpeedSet ( 2 );
    if ( RiWorldSpeedFactor () != 2 || RiStatGet ( "p7.speed2x" ) != 1 ) return Fail ( report, "2x speed was not stored in the profile" );
    RiWorldSpeedToggle ();
    if ( RiWorldSpeedFactor () != 1 || RiStatGet ( "p7.speed2x" ) != 0 ) return Fail ( report, "toggling back to 1x was not stored" );
    RiWorldSpeedSet ( before );

    // --- search on a synthetic corpus ---
    RiManualData md;
    const char *titles [] = { "Alpha Cracker", "Beta Scanner", "Gamma" };
    const char *text [] = { "breaks passwords", "finds open ports", "mentions the Cracker too" };
    for ( int i = 0; i < 3; ++i ) {
        RiManualTopic t; t.id = std::string ( "t" ) + (char) ( '0' + i ); t.category = "system"; t.title = titles [i];
        t.lines.push_back ( text [i] );
        md.topics.push_back ( t );
    }
    if ( RiManualSearch ( md, "cracker" ).size () != 2 || RiManualSearch ( md, "PORTS open" ).size () != 1 ||
         RiManualSearch ( md, "" ).size () != 3 || !RiManualSearch ( md, "zebra" ).empty () )
        return Fail ( report, "manual search gave the wrong topics on a synthetic manual" );
    std::vector<RiNotePage> book ( 2 );
    book [0].title = "General";   RiNoteItem a = { "buy a modem", false }, b = { "call Dana", true };
    book [0].items.push_back ( a ); book [0].items.push_back ( b );
    book [1].title = "Bank job";  RiNoteItem c = { "Modem upgrade first", false };
    book [1].items.push_back ( c );
    std::vector<RiNoteHit> hits = RiNotesSearch ( book, "modem" );
    if ( hits.size () != 2 || hits [1].page != 1 || RiNotesSearch ( book, "bank" ).size () != 1 || RiNotesSearch ( book, "dana call" ).size () != 1 )
        return Fail ( report, "notes search gave the wrong lines on a synthetic notebook" );

    report = "changelog news -> panel -> read, 2x speed stored and restored, manual and notes search on a synthetic corpus";
    return true;
}
