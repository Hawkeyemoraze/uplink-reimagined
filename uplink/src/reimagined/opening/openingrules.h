// ReImagined (C6 opening): data-driven starting backgrounds. No engine dependencies.
#ifndef _included_reimagined_openingrules_h
#define _included_reimagined_openingrules_h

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

struct RiOpeningBackgroundDef
{
    std::string id, title, tip;
    RiOpeningTool tool;
    int money = 0;                      // ReImagined: owner pick 14B, extra starting credits
};

struct RiOpeningData
{
    std::vector<RiOpeningBackgroundDef> backgrounds;
    const RiOpeningBackgroundDef *Find ( const std::string &id ) const;
};

// Later layers replace a background by id; "remove": true deletes it. Bad rows are skipped.
void RiOpeningMerge ( const RiJson &root, const std::string &source, RiOpeningData &data, std::vector<std::string> &warnings );

#endif
