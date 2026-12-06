// ReImagined (C6 opening): data-driven starting backgrounds. No engine dependencies.
#ifndef _included_reimagined_openingrules_h
#define _included_reimagined_openingrules_h

#include <map>
#include <string>
#include <vector>

#include "reimagined/data/rijson.h"

struct RiOpeningTool
{
    RiOpeningTool () : version ( 1.0 ), size ( 1 ) {}
    std::string name, type;
    double version;
    int size;
};

// ReImagined: a perk is a small starting bonus, granted only on the Story preset.
struct RiOpeningPerk
{
    RiOpeningPerk () : money ( 0 ), ratingSteps ( 0 ) {}
    std::string id, title, tip;
    int money, ratingSteps;
    std::vector<RiOpeningTool> software;
    std::vector<std::string> links, flags;
    std::map<std::string, float> stats;         // knob -> multiplier
};

struct RiOpeningBackgroundDef
{
    std::string id, title, tip;
    RiOpeningTool tool;
    int money = 0;                      // ReImagined: owner pick 14B, extra starting credits
    std::map<std::string, float> stats; // knob -> multiplier, the background's % bonus (every difficulty)
    std::vector<RiOpeningPerk> perks;   // two, Story preset only
};

struct RiOpeningData
{
    std::vector<RiOpeningBackgroundDef> backgrounds;
    const RiOpeningBackgroundDef *Find ( const std::string &id ) const;
};

// Later layers replace a background by id; "remove": true deletes it. Bad rows are skipped.
void RiOpeningMerge ( const RiJson &root, const std::string &source, RiOpeningData &data, std::vector<std::string> &warnings );

#endif
