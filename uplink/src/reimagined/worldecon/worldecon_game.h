/*

  ReImagined: the living economy inside the game. Rules are in worldecon.h; design in
  docs/reimagined/WORLDECON.md. This file is the tick, the hooks other features call,
  the news, the save block and the bot commands (`econ`, `stock`).

  */

#ifndef _included_reimagined_worldecon_game_h
#define _included_reimagined_worldecon_game_h

#include <string>
#include "reimagined/worldecon/worldecon.h"

// Runs the market, then the economy, up to the current game hour. Hourly notification; safe any time.
void RiWorldEconTick ();

// The player spent money (bill, fee ...). 'company' may be NULL: the money goes to the sector.
void RiWorldEconPlayerSpent ( int flow, int credits, const char *company = NULL, int sector = -1 );

// A company is about to pay the player. Returns what it will pay (0 .. wanted).
int  RiWorldEconAuthorise ( const char *company, int wanted, int flow );

// A vanilla contract finished and was paid: take it from the employer's treasury.
void RiWorldEconContractPaid ( const char *company, int credits );

// Contract board: the pay factor for an employer (1 = unchanged) and committing its weekly budget.
double RiWorldEconPayFactor ( const char *company );
void   RiWorldEconEscrow ( const char *company, int credits );

// The bot commands, callable directly (smoke tests use them like the bot does): "econ ..." and "stock ...".
std::string RiWorldEconBot ( const char *command, const std::string &args );

// Registers hooks with the market. Idempotent; called by the tick and the save-reset.
void RiWorldEconInstall ();

#endif
