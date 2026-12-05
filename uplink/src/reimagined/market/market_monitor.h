// ReImagined (B5): Market monitor. A local screen in the right-hand panel
// (toolbar button "Market"): the index and mood, the day's biggest movers,
// every listed company, and for one company its price history, behaviour,
// your standing with it and what that means for the contracts it posts.
// Design: docs/reimagined/MARKET.md

#ifndef _included_reimagined_market_monitor_h
#define _included_reimagined_market_monitor_h

#include <string>

#include "interface/localinterface/localinterfacescreen.h"

#include "reimagined/core/ids.h"

#define SCREEN_RI_MARKET    ( RI_LOCALSCREEN_FIRST(RI_SLOT_B5) + 0 )

class RiMarketMonitor : public LocalInterfaceScreen
{
public:
    RiMarketMonitor ();
    ~RiMarketMonitor ();

    void Create ();
    void Remove ();
    void Update ();
    bool IsVisible ();
    int  ScreenID ();
};

// ReImagined (Batch 6): shows one page for the RI_DEMO scripts (see smoketest/demo.h); buys demo positions on first use.
bool RiMarketMonitorDemoPage ( const char *page, std::string &error );

// Opens every page for every company and checks nothing is left behind.
bool RiMarketMonitorSelfTest ( std::string &report );

#endif
