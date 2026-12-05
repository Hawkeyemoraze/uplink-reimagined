# Trading 2: FCC database, shorts, alerts and market orders

Extends [TRADING.md](TRADING.md). Rules remain engine-free in `trading.*`; money, heat,
mail, missions and news remain in `trading_game.cpp`. New values live under `trading` in
`data/market/*.json`; audit difficulty has the sibling `b5_fcc_audit` knob.

## Player-facing systems

* **Living FCC caseload.** Eight initial NPC files plus event-generated cases cover rivals,
  executives and brokers. Player and NPC files use open/review, finding and no-finding stages.
  NPC findings produce company news and small image/heat effects.
* **Hackable database.** `data/servers/fcc.json` defines a secure government server and
  `fcc_game.cpp` its searchable remote screen. It is ensured lazily, including in old profiles.
  Search `PLAYER` for your own files. Rows show subject, company, profit, stage and review day;
  details show evidence tier and tamper count, not an exact finding probability.
* **Tampering.** Delay adds 48 hours divided by the file's tamper count. Profit edits halve the
  recorded gain; evidence edits remove half a taint point. NPC files can be inflated. Deletion
  prevents that file's review but adds an independent missing-file audit. Default costs are
  100c for edits/delays, 500c for deletion and 3000c for fabrication, all tunable.
* **Audit trail.** Base detection is 8%, plus 6% per earlier tamper, minus 0.2 percentage
  points per Neuromancer rating. Difficulty multiplies the result. A missed deletion has an
  18% missing-file roll. Detection creates a maximum-taint player case, 12 fed heat and 6
  notoriety; a noticed deletion uses 18 and 10. Repeat findings lengthen suspension linearly.
  Daemon remarks cover close calls and detections.
* **Fabrication.** Unsupported cases start at 0.22 evidence. A company with a recent breach,
  scandal, attack or takeover supports 0.55 evidence. Framing is therefore more effective when
  it fits the victim's real market-adjacent history.

## Earnings, impact and orders

Company and trade pages show the next earnings day. Tipster messages and 4% of completed
missions grant legal previews; accuracy defaults to 70%. They refer to the ordinary earnings
calendar and never call a player-caused shock, so acting on one adds no hack taint. Wrong tips
and encounter rarity bound their value.

Share orders above 5% of estimated daily volume use
`fill = spot * (1 +/- min(0.08 * sqrt(qty/volume - 0.05), 0.12))`.
Estimated daily volume is 2% of the company's size. Sells at at least half maximum impact add
3 company heat. Share trades charge a 0.5% broker fee. Tickets show estimated fills and fees.

Watchlist mail covers a 5% daily move, an option entering the money and expiry within 24 hours.
Hourly orders include limit buys, limit sells, stop losses and option sell-back cash targets.
All alerts, flags and orders persist.

## Shorts, pumps and UPLX

Shorts reserve 50% opening notional as margin and charge 2c per 100 shares per day. Cover pays
margin plus price P/L minus fees. Exhausted margin or liquidation forces a cover. A short on
the victim is tainted exactly like a put; a short on a gainer is not.

`pump_stock` and `crash_stock` registry rows reuse theft and sabotage mechanics through mission
hooks. Completed pumps apply a player-caused positive shock. Shares/calls opened around a pump,
or held through one, use the existing gainer/taint machinery. The option ticket gives vague
none/possible/likely warnings, maximum loss and breakeven, never exact taint.

`@UPLX` is a synthetic composite underlying using the same option model and 0.006 base
volatility. Single-company shocks never taint it. A market-wide player event would need its own
shock record; no current player contract causes one.

## Analytics and mysteries

The portfolio reports realised P/L history, win rate, reviewed/finding counts, fines and current
company exposure. Phantom Trader grants one audit-free non-delete edit on the player's own file.
Dead Man's Portfolio grants ten residual shares, modestly extending its existing reward.

## Measured balance (2026-12-05, Windows/MSVC)

`ri_trading_tests tamper-stats`, 4,000 seeded independent 20,000c insider plays per row. Net
includes premiums, payouts, intrusion costs and fines; heat is the expected fed heat per play.

| Scenario | Audit detection | Net profit/play | Fed heat/play |
|---|---:|---:|---:|
| No tampering | 0.0% | 5,390c | 2.15 |
| Delete every file | 25.5% | 5,478c | 4.66 |
| Profit-only edits | 8.3% | 5,684c | 2.72 |
| Fabricate against rivals | 8.6% | 2,188c | 3.45 |

Defensive tampering modestly raises expected profit but adds a fat tail: detected deletion can
replace the edited case with maximum evidence, much larger heat and escalating suspensions.
Fabrication is intentionally an offensive cost, not a direct money-maker. The full-game pacing
harness also accepts `RI_PACING_TAMPER=all|profit|fabricate` and prints these fields.

`ri_trading_tests stats 0` and `stats 2` reproduce the original model outputs: quiet-world ATM
3-day calls/puts return -9%/-25%; with two destroyed systems monthly they return -4%/-15%.
The pricing equation and volatility inputs were not changed; only order quantity can add impact.
Blind ATM buying remains losing at every expiry in the quiet run.

## Save and validation

`B5.trading` is version 2. It adds NPC case metadata, shorts, watchlist, standing orders,
previews, analytics, alert flags and burner edits. The v1 reader retains its original layout and
initialises new state empty. Tests include a hand-written v1 fixture, complete v2 round-trip,
truncation rejection, impact, forced covers, both taint directions, NPC review, audits,
fabrication, alerts, orders and UPLX.

Screen flows are covered by `RiTradingSelfTest` and the market-monitor selftest. See the PR for
the exact platforms and smoke commands executed; do not infer Linux results from Windows tests.
