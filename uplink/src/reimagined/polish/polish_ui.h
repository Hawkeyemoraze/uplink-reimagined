// ReImagined (P7, polish bundle): "What's new" screen on the main menu and the 1x/2x world speed toggle.
// Pure helpers are in polish.h. Both settings are profile-wide: they live in lifetime_stats.txt next to
// the other per-profile counters ("p7.changelog_seen", "p7.speed2x").

#ifndef _included_reimagined_polish_ui_h
#define _included_reimagined_polish_ui_h

#include "reimagined/polish/polish.h"

class Button;

// ---- changelog ------------------------------------------------------------------
const RiChangelog &RiChangelogGet ();               // loads data/changelog/*.json on first use
int  RiChangelogSeenId ();                          // newest entry the profile has read (0 = never)
bool RiChangelogHasNews ();                         // newest entry is above RiChangelogSeenId ()
void RiChangelogMarkSeen ();                        // everything currently in the file counts as read
// Main-menu button (named "ri_p7_news"), shown only while there is news. 'draw' is the menu's own text box draw.
void RiChangelogMenuCreate ( int x, int y, void (*draw) ( Button *, bool, bool ) );
void RiChangelogMenuRemove ();                      // also closes the panel
void RiChangelogPanelOpen ();                       // shows the entries since last seen and marks them seen
void RiChangelogPanelClose ();
bool RiChangelogPanelIsOpen ();

// ---- world speed ----------------------------------------------------------------
// 1 or 2: how many game seconds pass per real second at normal speed. Persisted per profile, default 1.
int  RiWorldSpeedFactor ();
void RiWorldSpeedSet ( int factor );
void RiWorldSpeedToggle ();

#endif
