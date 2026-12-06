// ReImagined (D2-c/B6 + living economy): how an employer looks to the mission
// generator. Reads the market (lifestyle, runway, breach / scandal / takeover news)
// and the living economy (weekly contract budget, stress, sector mood), so that
// data rows can say "ruthless companies post this twice as often" (see missiondata.h).

#ifndef _included_reimagined_missionreact_h
#define _included_reimagined_missionreact_h

#include "reimagined/missions/missiondata.h"

class Company;

// The employer's current state. A company the market does not list gets the neutral view
// (flush, stable, steady sector, no news).
RiMissionWorldView RiMissionViewOf ( Company *employer );
RiMissionWorldView RiMissionViewOfName ( const char *name );

// One line, for the bot and logs: "stress=crunch life=ruthless sector=slump state=breach budget=1200 runway=2.1".
std::string RiMissionViewText ( const RiMissionWorldView &view );

#endif
