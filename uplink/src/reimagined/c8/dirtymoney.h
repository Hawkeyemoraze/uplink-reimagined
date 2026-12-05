/*

  ReImagined (C8): dirty money, shared with C7 (ransomware, botnet, supply chain).

  Money the feds could follow. Call RiDirtyIncome AFTER the credits are in the
  player's account:

      game->GetWorld ()->GetPlayer ()->ChangeBalance ( ransom, "..." );
      RiDirtyIncome ( ransom, "ransom" );

  The ledger (save block "C8.dirty") adds feds heat on receipt and every game
  day while the money is unlaundered; the Crypto_Tumbler launders it. Contract
  payments for criminal jobs are added here automatically (data/c8/base.json,
  "dirty.missions"). See docs/reimagined/design/C8_UNDERGROUND.md section 1.

  */

#ifndef _included_reimagined_dirtymoney_h
#define _included_reimagined_dirtymoney_h

#include "reimagined/c8/c8rules.h"

void RiDirtyIncome ( int credits, const char *source );
int  RiDirtyBalance ();                         // unlaundered credits (not counting batches in the tumbler)

// For the tumbler and tests.
RiDirtyLedger &RiDirtyGetLedger ();
void           RiDirtyDaily ();                 // the daily heat step (also run by the daily notification)
void           RiDirtyHourly ();                // tumbler batches settle

// C7 extortion: marked ransom money. A feature may register a function that multiplies the lead
// chance of the batches settling this hour (1.0 = no change). NULL removes it.
typedef float (*RiDirtyLeadBoostFn) ();
void           RiDirtySetLeadBoost ( RiDirtyLeadBoostFn fn );

#endif
