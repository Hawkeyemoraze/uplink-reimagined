// ReImagined: ids reserved by the living market (B5) and random events (B4).

#ifndef _included_reimagined_market_ids_h
#define _included_reimagined_market_ids_h

#include "reimagined/core/ids.h"

// NotificationEvent types
#define RI_NOTIFY_B5_MARKETTICK     ( RI_NOTIFYTYPE_FIRST ( RI_SLOT_B5 ) + 0 )     // every game hour
#define RI_NOTIFY_B4_DAILYEVENTS    ( RI_NOTIFYTYPE_FIRST ( RI_SLOT_B4 ) + 0 )     // once a game day
#define SCREEN_RI_FCC_DATABASE      ( RI_REMOTESCREEN_FIRST ( RI_SLOT_B5 ) + 0 )   // hackable investigation caseload

// News::NEWSTYPE values (vanilla uses 0..6). data1 = company name where there is one.
#define RI_NEWS_MARKET              1700        // general market story
#define RI_NEWS_MARKET_COMPANY      1701        // story about one company
#define RI_NEWS_MARKET_FAILURE      1702        // administration / liquidation / rescue
#define RI_NEWS_WORLD_EVENT         1600        // B4 random event

#endif
