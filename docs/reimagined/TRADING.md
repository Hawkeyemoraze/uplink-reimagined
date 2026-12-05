# Trading: shares, calls, puts and the regulator

Trading 2 adds the hackable FCC caseload, shorts, alerts, market impact, standing orders and
UPLX options; see [TRADING2.md](TRADING2.md). Its broker fee supersedes the no-fee note below.

Owner request (2026-12-05): let the player trade on the living market (`MARKET.md`): buy and sell
shares, buy call and put options, bet against a company and then crash it with a hack. Ordinary
trading profit is clean money. Profit the regulator ties to the player's own hacks becomes dirty
money (`UNDERGROUND.md`), with a fine and fed heat.

Code: `uplink/src/reimagined/market/trading.*` (rules, no engine dependencies),
`trading_game.*` (money, mails, hooks, save block), `trading_selftest.*`. Tuning:
`data/market/*.json`, object `trading`. Knob: `data/difficulty/trading.json`.
Unit tests: `ri_trading_tests`. Smoke: `features` (self test) and `pacing` (balance run).

## What the player can do

| Thing | How it works |
|---|---|
| **Shares** | As in the original game (and its Stock Market server screens), at live prices, no fee. The Stock screen can buy and sell too. |
| **Call option** | The right to the rise above a strike price. Pays `(price - strike) x shares` at expiry if the price is above the strike, otherwise nothing. |
| **Put option** | The mirror image: pays `(strike - price) x shares` if the price is below the strike. This is how to bet against a company. |
| **Strikes** | Five on offer: 20% and 10% below the current price, at the price, 10% and 20% above. |
| **Expiries** | 3, 7, 14 or 30 game days. Settled in cash automatically, with a mail. |
| **Selling back** | Any open option can be sold back before expiry for its current value less a 6% spread. |
| **Suspended companies** | Cannot be traded. Their options wait. If the company is liquidated, puts pay the full strike and calls nothing; if it is rescued they settle at the next price. |

The most a player can lose on an option is the premium paid.

## The Stock screen

Trading lives in the market monitor (`market_monitor.cpp`, toolbar button **Stock**):

* **Overview**: a *Your portfolio* row with the value of everything held. Click to open the portfolio.
* **Company page**: a *Trade* row under the price. Click to open the trade page.
* **Trade page**: balance, shares held, *Buy 10 / Buy 100 / Buy all you can*, *Sell 10 / Sell all*,
  then the option ticket. Click *Type*, *Strike*, *Expires in* and *Shares covered* to cycle them;
  the page shows the cost, the share price at which the option has paid for itself, and how much
  of the exposure limit is left. *Buy this option* places the order. A refused order says why.
* **Portfolio**: balance, value, profit taken so far, the regulator's view (findings on file, fines,
  trades under review, suspension), shares (click to trade) and options (click for details).
* **Position page**: strike, shares covered, time left, premium paid, what it would pay at today's
  price, and *Sell it back now*.

The in-game manual has two topics: *Trading shares and options* and *The trading regulator*
(`data/manual/trading.json`).

## Prices

An option costs what it is expected to pay, plus the desk's margin:

* The usual formula (Black-Scholes, no interest) with the company's own volatility. Companies
  that were just hit are jumpy for a few days and their options cost more.
* Prices in this market are pulled back toward fair value, so the spread of outcomes grows
  with `days ^ 0.35`, not the square root. Measured: a typical company moves 4.2% in 3 days,
  6.0% in 7, 7.7% in 14 and 9.3% in 30 in a quiet world.
* Puts carry an extra charge for the chance that somebody wrecks the company before expiry
  (0.22% a day, more for a company already under attack). Without it, buying cheap puts on
  everything was profitable in any world with a few hackers in it.
* A 12% margin on volatility.

`ri_trading_tests stats [destroyed systems a month]` buys every option on 30 companies for 20
simulated years and prints the return. Buying blind loses: at-the-money 3-day options return
-9% (calls) and -25% (puts) in a quiet world, and -4% and -15% with two destroyed systems a
month. Far out-of-the-money options are lottery tickets that nearly always lose. Long calls gain
a few percent in a rising market, like holding the shares.

## Limits

* **Exposure per company**: `shares x price` over all open options on one company may not
  exceed 20,000c plus 6,000c per Uplink rating level (116,000c at the top rating). This is what
  keeps one hack from paying for the whole late game.
* At most 16 open option positions.

## The regulator (Financial Conduct Commission)

The regulator compares the date a position was opened with the dates the player hurt a company
(every market shock caused by the player, whether or not the player was identified as the
attacker: the Commission looks at trades, not at logs).

1. **Taint.** When the player's hack hits company X, these positions are marked: puts on X,
   and calls and shares in the companies that gain from it (the employer who ordered it and
   X's rivals, at 60% weight). The mark depends on how long before the hack the position
   was opened: within a day 1.0, three days 0.7, a week 0.4, a month 0.15, older 0.05. A
   position opened in the 12 hours *after* the hack, while the price is still falling,
   counts as 1.0. Later than that it is trading on public news, which is legal.
2. **File.** When a marked position is closed or expires with a profit of 1,000c or more,
   the regulator opens a file. Smaller gains are ignored.
3. **Review**, one to three game days later. Chance of a finding:
   `mark x (35% + 45% x profit / 40,000) x (1 + 25% per earlier finding) x (1 + the company's suspicion of you / 200) x knob`,
   at most 95%.
4. **Finding.** A fine of 30% of the gain (plus 15 points per earlier finding, at most 75%;
   scaled by the Fines knob), the rest of the gain is booked as dirty money (`RiDirtyIncome`),
   fed heat +4 to +20 by size, notoriety +3, the company's suspicion +10, a letter, and a
   news story for gains of 5,000c or more. The third finding on file suspends the account for
   14 days: positions can be closed, not opened. One finding is forgotten per 30 clean days.
5. **No finding.** The money stays clean.

The Script Daemon remarks when a hack marks open options, when a file is opened, and on the
outcome.

Knob `b5_regulator` multiplies the chance: Story 0.7, Agent 1.0, Veteran 1.2, Elite 1.4.

## Balance

`RI_PACING_INSIDER=3 RI_PACING_MONTHS=12 RI_PACING_RATING=<0..16> tools/ci/smoke-linux.sh build/linux/bin build/smoke pacing`
plays the most profitable line there is, over and over: the largest 3-day at-the-money put the
desk allows, a destroyed system six hours later, sold twelve hours after that.

| Uplink rating | Profit a play before the regulator | Findings | Kept after fines (a month) | Of that clean |
|---|---|---|---|---|
| 0 (limit 20,000c) | 5,500c | 72% | 5,600c | 3,000c |
| 8 (limit 68,000c) | 19,700c | 80% | 15,300c | 7,000c |
| 16 (limit 116,000c) | 34,400c | 90% | 20,800c | 5,300c |

So one well-prepared play is worth about what a contract of that level pays, a first offence
is caught four to five times in ten, and a player who does it every fortnight ends up with
fed heat at the maximum, most of the money fined or dirty, and the account suspended for
part of the year. Smaller hacks pay in proportion: a noticed break-in moves a price 2 to 6%,
wiped files 8 to 15%, a destroyed system 25 to 45%.

Opening the position a week ahead cuts the chance of a finding to 40% of the above, at the
price of a dearer option and a week for the market to move against it.

## Save data

Block `B5.trading` v1: open options, dated share lots, open regulator files, the player's
hacks of the last 12 hours, findings on file, suspension date, totals. Shares themselves stay
in the original `Player::shares` table; a save opened without this feature keeps them.
Shares bought before this feature have no date and are never questioned.

## Files touched outside `reimagined/`

`world/player.cpp`: `Player::TradeShares` reports each trade to the trading book (three
marked lines).

## Delivery

1. PR 1: rules, tests, game side, save block, pacing run, this document.
2. PR 2: trading on the Stock screen (shares, option ticket, portfolio), manual topics.
