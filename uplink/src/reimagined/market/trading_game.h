/* ReImagined: engine integration for trading. Rules are in trading.h. */
#ifndef _included_reimagined_trading_game_h
#define _included_reimagined_trading_game_h

#include "reimagined/market/trading.h"

int RiTradeShares ( const char *company, int qty );
int RiTradeSharesOwned ( const char *company );
int RiTradeMaxSharesAffordable ( const char *company );
double RiTradeShareFill ( const char *company, int qty ); // signed qty, includes impact
int RiTradeShareFee ( const char *company, int qty );

int RiTradeQuoteOption ( const char *company, int kind, int strikeSlot, int expirySlot, int qty, int *cost, double *strike = NULL );
int RiTradeBuyOption ( const char *company, int kind, int strikeSlot, int expirySlot, int qty, int *cost = NULL );
int RiTradeCloseOption ( int id, int *payout = NULL );
int RiTradeOptionRoom ( const char *company );

int RiTradeOpenShort ( const char *company, int qty, int *margin = NULL );
int RiTradeCoverShort ( int id, int *payout = NULL );
int RiTradeToggleWatch ( const char *company );
int RiTradeAddShareOrder ( const char *company, int kind, int qty, double target );
int RiTradeAddOptionTarget ( int optionId, double target );
int RiTradeTamper ( int caseId, int action, int amount );
int RiTradeFabricate ( const char *subject, const char *company, int profit );
bool RiTradeFccAccessible ();
void RiTradeEnsureFccServer ();
void RiTradeGrantEarningsPreview ( const char *company = NULL );
void RiTradeGrantBurnerEdit ();
void RiTradeGrantHauntedPortfolio ( const char *company );

const char *RiTradeResultText ( int result );
int RiTradeRatingLevel ();
void RiTradingOnShareTrade ( const char *company, int qty, int price );
void RiTradingTick ();

#endif
