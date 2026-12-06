# Living economy (backbone)

One simulation sits over the stock market (B5, `MARKET.md`) and the money the player moves. It is the
backbone the mission generator and the rival AI read from. Code: `uplink/src/reimagined/worldecon/`.
Pure rules (`worldecon.*`, no game dependency) are covered by `tests/reimagined/test_worldecon.cpp`
(`ri_worldecon_tests`); the game side is `worldecon_game.*`; the smoke mode is `worldecon`.

## The loop

The market already keeps each company's `runway` (months of cash). The economy treats it as the
company's **treasury**: `cash = runway x monthly burn`, burn = `16,000 x Company::size` a month.
One number, so the market, news, lifestyle and contracts can never disagree about a company's money.

```
player spends (bills, broker fees) --> treasuries of the sector --> weekly contract budget --> contracts
         ^                                                                                       |
         |                 payouts (contract, ransom, buy-back) shrink the treasury  <-----------+
         +--- distress, lifestyle change, news, hiring weight, pay factor follow the treasury ---+
```

| Flow | Hook | Effect |
|---|---|---|
| line bills | `econ_game.cpp` bill collection | credited to Tech companies by size |
| broker fees | `trading_game.cpp` share trade | credited to Finance companies by size |
| contract pay | `RiMarketOnMissionCompleted` | taken from the employer's treasury (no cap, already paid) |
| ransom (C7) | `c7game.cpp`, `extortgame.cpp` | victim pays at most what `Authorise` allows |
| stolen data sold to a rival | `extortgame.cpp` | the rival must afford it |
| data buy-back | `buyback_game.cpp` | the victim must afford it |

`Authorise` pays at most 50% of the cash above one month's burn, never below that floor, so a company can
be bled but a payout cannot bankrupt it in one go. Protected (plot) companies and companies the market does
not list pay in full, as before. A refused or cut amount is counted in `refused`.

## Contract availability

- **Weekly budget** per company: `1,500 x size x clamp(runway / 12, 0..1.6) x lifestyle` (expanding 1.4,
  stable 1.0, defensive 0.8, ruthless 1.1, investigated 0.6, distressed 0.4, administration 0).
  Unspent budget carries over once (at most 2x).
- **Hiring weight** (`RiMarket::hiringHook`): a company that spent its budget posts almost nothing
  (factor 0.1) until the next weekly refill; a company with a full budget is 1.0 to 1.3.
- **Pay factor** (`contracts.cpp`): cash crunch x0.8, tight x0.92, flush 1.0, very rich x1.15, on top of the
  market's own offer multiplier. Each posted contract escrows its pay from the budget.

## News and events

Daily check: a company entering a **cash crunch** (< 2.5 months) or recovering makes a news story; a sector
where more than half the companies are flush (**boom**) or a third are in a crunch (**slump**) makes one too.
Stress levels: flush >= 5 months, tight 2.5 to 5, crunch < 2.5.

## API (for the mission generator and rival AI rebuilds)

Pure, `worldecon.h`, via `RiWorldEconGet ()`: `Cash`, `MonthlyBurn`, `ContractBudget`, `WeeklyBudgetCap`,
`HiringFactor`, `PayFactor`, `Stress`, `Account`, `Totals` (player in / out per flow), `TotalCash`, `StressCounts`,
`PollEvents`; writes `PlayerSpent`, `Authorise`, `CanPay`, `Record`, `EscrowContract`.
Game side, `worldecon_game.h`: `RiWorldEconTick`, `RiWorldEconPlayerSpent`, `RiWorldEconAuthorise`,
`RiWorldEconContractPaid`, `RiWorldEconPayFactor`, `RiWorldEconEscrow`. A rival AI pays through `Authorise`
and spends through `PlayerSpent`-style calls so its money obeys the same treasury rules.

The tick is the hourly notification `RI_NOTIFY_WORLDECON_TICK`: it runs the market, then the economy.

## Save

Extension block `WE.state` v1: last hour, flow totals, per-company budget / paid / received / stress / contracts,
sector mood. Treasuries themselves live in the market's block (`B5.market`). Golden fixture:
`tests/reimagined/fixtures/saveblocks/WE.state.v1.rixc`.

## Bot control and automated testing

Everything above can be driven and observed through the bot (`BOT.md`), so a scripted run can play the economy:

| Command | Effect |
|---|---|
| `econ summary` | hour, index, mood, treasury total, stress counts, money in / out per flow |
| `econ list [n]`, `econ company <name>` | price, lifestyle, runway, cash, budget, hiring, pay factor, stress, rating |
| `econ contracts [n]` | the Uplink board: employer, type, pay, that employer's budget and hiring factor |
| `econ news [n]` | newest news headlines (newest first) with type and company |
| `econ step <hours>` | runs the real world forward (10-minute steps, all notifications) |
| `econ pay <company> <amount> contract\|ransom\|buyback\|other` | a company pays the player through `Authorise` |
| `econ spend <amount> bill\|fee\|spend [company]` | the player spends; the money reaches treasuries |
| `stock quote\|max <company>`, `stock buy\|sell <company> <qty>`, `stock portfolio` | trade through the real broker code |

Scenarios:

- Smoke mode `worldecon` (`tools/ci/smoke-linux.sh build/linux/bin build/smoke worldecon`, and
  `tools\playtest.bat -Modes worldecon` on Windows; also in the `standard` and `full` suites): economy comes up,
  trading and fees, three game days, payouts and refusals, crunch news, the bot commands, save / log out / load.
- `tools\bot\scenarios\economy.ps1 -Dir C:\temp\bot` drives a running, logged-in game through the same checks with
  the bot only.
- The balance playtest (`playtest`) prints an economy line per run (treasury, money in and out, crunches).
