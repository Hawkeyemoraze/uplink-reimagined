// ReImagined (Batch 6, 6.3): demo scripts for the market monitor (see smoketest/demo.h).
//
//   RI_DEMO=trade,portfolio,market tools/ci/smoke-linux.sh build/linux/bin build/smoke demo
//
// trade      the trade page with the option ticket
// portfolio  the portfolio and one option position (the demo buys a few positions first)
// market     overview, list of companies and one company's detail page

#include <string>

#include "interface/localinterface/localinterface.h"

#include "reimagined/market/market_monitor.h"
#include "reimagined/smoketest/demo.h"

namespace {

bool ShowPage ( int /*screen*/, const char *page, std::string &error )
{
    return RiMarketMonitorDemoPage ( page ? page : "overview", error );
}

const RiDemoStep kTrade [] = {
    { SCREEN_RI_MARKET, "trade", 1, "ticket" },
};
const RiDemoStep kPortfolio [] = {
    { SCREEN_RI_MARKET, "portfolio", 1, "portfolio" },
    { SCREEN_RI_MARKET, "position", 1, "position" },
};
const RiDemoStep kMarket [] = {
    { SCREEN_RI_MARKET, "overview", 1, "overview" },
    { SCREEN_RI_MARKET, "list",     1, "list" },
    { SCREEN_RI_MARKET, "detail",   1, "detail" },
};

const RiDemoScript kTradeScript     = { "trade",     "the trade ticket: buy and sell rows and the option ticket", NULL, ShowPage, kTrade, 1 };
const RiDemoScript kPortfolioScript = { "portfolio", "the portfolio and an option position",                      NULL, ShowPage, kPortfolio, 2 };
const RiDemoScript kMarketScript    = { "market",    "market overview, company list and a company's detail page", NULL, ShowPage, kMarket, 3 };

RI_REGISTER_DEMO ( kTradeScript );
RI_REGISTER_DEMO ( kPortfolioScript );
RI_REGISTER_DEMO ( kMarketScript );

} // namespace
