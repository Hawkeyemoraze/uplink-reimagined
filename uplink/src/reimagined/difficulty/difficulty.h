/*

  ReImagined: difficulty knobs (F-DIFF, docs/reimagined/design/FRAMEWORKS.md)

  One place to read the multipliers that difficulty presets change. Every
  feature that tunes time, money or aggression reads its knob here from day
  one, so C6 only has to add the presets and their screen.

      float aggression = RiDiff ( "c1_aggression" );      // 1.0 on the Agent (vanilla) preset

  Until C6 lands its presets every knob is 1.0, so calling this changes
  nothing. A knob can be overridden with RiDiffSet (tests, the smoke test,
  and later C6's "custom" preset).

  */

#ifndef _included_reimagined_difficulty_h
#define _included_reimagined_difficulty_h

#include <map>
#include <string>

float       RiDiff       ( const char *knob );                  // 1.0 for unknown knobs
int         RiDiffI      ( const char *knob, int vanilla );     // vanilla * knob, rounded, at least 1 when vanilla >= 1
int         RiDiffAdd    ( const char *knob );                  // an addend knob (0 on Agent), e.g. "security_level"
const char *RiDiffPreset ();                                    // "story", "agent", "veteran", "elite", "custom", or a mod's preset
int         RiDiffRankNow ();                                   // the preset's rank (story 0, agent 1, veteran 2, elite 3)

void        RiDiffSet    ( const char *knob, float value );     // override one knob
void        RiDiffAddScaleProvider ( float (*fn) ( const char *knob ) );    // ReImagined: extra per-knob multiplier (starting location); 1.0 = none
void        RiDiffReset  ();                                    // back to 1.0 everywhere, Agent preset
void        RiDiffSetTable ( const std::map<std::string, float> &table, const char *preset, int rank );   // C6: replace every knob

#endif
