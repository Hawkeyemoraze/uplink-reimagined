# Data buy-back (sell destroyed files back to the victim)

Rules: `uplink/src/reimagined/buyback/buybackrules.*` (pure, unit tested in `tests/reimagined/test_buyback.cpp`).
Game side: `buyback_game.cpp`. Save block `BUYBACK.lots` v1. Slot `RI_SLOT_BUYBACK` (37).

## Player flow
1. Complete a "destroy file" contract (single named file) while a copy of the file is still on your gateway.
   An old acquaintance mails you once with the idea. A lot is created per company and file.
2. Mail `recovery@<company>.net` (letters and digits of the company name). The first number in the body is your
   price (`8k` or `12,500` work); no number means "make me an offer".
3. The desk answers hours later: accept, counter (up to 3 rounds), or refuse.
4. On a deal, mail the file back as an attachment within 48 hours. Payment lands 6 to 30 hours later.
5. Lots expire after 14 days (the company rebuilds from backups).

## Risk
- Every contact and the hand-over can be a sting. Chance = 6% + 5% per victim heat tier + 3% per feds tier
  + 4% per round + 25% per 100% over the company's reserve; hand-over is 60% of that. Cap 70%.
- Sting: feds +25, victim +20, original employer +15 heat; nothing paid.
- Sale: feds +2, victim +6 heat; 30% chance the original employer finds out (+30 employer heat and an angry mail).
- Reserve = contract payment x 1.6 x valuation (C8/B5) x size factor. Tuning is in `RiBbTuning` (code defaults).
