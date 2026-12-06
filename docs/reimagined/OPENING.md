# Opening day (C6)

Code: `uplink/src/reimagined/opening/`. Chain data: `data/story/opening.json`; backgrounds:
`data/opening/*.json`; achievements: `data/achievements/c6opening.json`.

## Entry and pacing

A new agent who answers **Yes** to the existing interactive-tutorial question sets the story flag
`c6.opening_opted_in`. Three game minutes later, Uplink mails the agent and posts the first opening
contract on the real Uplink BBS. **Later**, **Classic tutorial**, and old agents without the flag get the
ordinary sandbox and no opening contracts. The tutorial's chapter/skip behavior is unchanged.

The four contracts pay **2,000c total**, deliberately below the roughly 3,000c+ from three ordinary early
contracts. There are no deadlines. Each mission's completion is a condition over current world state, not
a delta captured when the mission begins.

| Contract | Pay | Teaches | Completion state |
|---|---:|---|---|
| A quiet connection | 300c | Read/accept a BBS contract; trace an IP; connect through a route | Connected to Training Range Gate through both named relays |
| Keys and copies | 400c | Password Breaker (or supplied training login); File Copier | Logged in to the gate and `Training note` is on the gateway |
| Moving money | 500c | Bank account transfer and the Finances screen | `c6.bank_transfers >= 1`, incremented by any successful player transfer |
| Your first real job | 800c | A real low-security company hack; buying the first upgrade | `Day one client list` on the gateway and `c6.upgrades_bought >= 1` |

The last target is a generated, non-plot internal-services company system with no security component above
level 2. It is not a Training Range system, so its normal monitor/trace behavior applies. Story, Agent,
Veteran and Elite are not special-cased: the generated world and all connection, cracking and trace systems
continue to read the active difficulty's knobs, including `trace_speed`.

## Failure safety and saves

The first three jobs reuse `c6_training_gate` and the two relays. They are created lazily and linked when
needed. The gate displays `trainee / training`, so a missing Password Breaker cannot block progress.
Already copied files, previous transfers and previous purchases satisfy their respective conditions.

Every accepted opening mission has a `server_exists` fail condition. If a mod removed a required server (or
no real target can be selected), the mission fails normally, sends a specific cancellation mail, and no
later beat is issued. The player is returned to the sandbox rather than left with an impossible chain.

Mission/beat/target state uses the existing `B3.story` extension block. The selected background and its
one-time application flag use **`C6.opening` v1**. Neither changes vanilla `Save()/Load()` layouts. An old
save without `C6.opening` has no background. A save taken with a contract accepted resumes in that same
contract with its target variables intact.

## Backgrounds

The **Background** control is on the registration screen ("Create your agent profile"), a full-width row under the
password boxes (y 230). **None** is the default. A second row at y 255 is kept free for the starting-location choice.
The choice is latched when **Done** is pressed (`RiOpeningApplyBackground`), not on the title screen.
The chosen background is also shown on Agent Status. Mods can add, replace or remove definitions under
`data/opening/`; invalid rows are skipped with `DATA :` warnings.

Seven backgrounds, each defined in `data/opening/base.json` (tool, money, `stats`, `perks`) with its own
storyline `data/story/bg_<id>.json` (contact, backstory mail, a dialogue call, three missions, reactive beats).

| Background | Tool | Money | % bonus (knob x) | Perks (Story preset only) | Stocks |
|---|---|---:|---|---|---|
| Thief | File_Copier v1 | 1,000 | `trace_speed` 0.90 (traces 10% slower) | Quiet Hands, Fence Contact (+1,500c) | none |
| Breaker | Password_Breaker v1 | 1,000 | `crack_time` 0.85 | Quick Study (Breaker v2), Skeleton Key (crack x0.90, Firewall Bypass) | none |
| Con artist | Social_Engineer v1 | 1,000 | `c3_suspicion_decay` 1.20 | Smooth Talker, Mark Sheet (+800c) | 1 company x 5 |
| Ex-sysadmin | Log_Deleter v1 | 800 | `c7_discovery` 0.85 | Insider Knowledge, Clean Exit (Trace Tracker v1) | 1 x 10 |
| Fence | File_Copier v1 | 2,500 | `c8_market_price` 0.85 | Black Market, Shady Credit (+2,000c) | none |
| Ex-broker | Social_Engineer v1 | 2,000 | `b5_fcc_audit` 0.80 | Market Sense, Old Contacts (+1,000c) | 3 x 25 |
| Hacktivist | Password_Breaker v1 | 500 | `rating_gain` 1.15 | Cause (+1,200c), Mask (trace x0.90) | 1 x 15 |

- The % bonus is a multiplier on a difficulty knob. `RiDiff` multiplies it in through
  `RiDiffSetScaleProvider`, so it reaches every place that knob is used, on all presets. Perk `stats` stack on top.
- Perks apply once, on registration, only on the Story preset. They set `c6.perks_on` and `c6.perk.<id>`.
- Applying a background sets `c6.bg.<id>`, which starts its storyline. Dialogue choices set `c6.bg.<id>.<choice>`.
  Later beats branch on those flags, on heat (`feds`) and on money, and the third mission offer differs by choice.
- Starting shares come from the story action `grant_shares` (`{count, shares}`): free shares in tradeable,
  unprotected, non-bank companies. It runs a few game minutes in, once the market is seeded.
- A mod adds a background by id in `data/opening/` and a `data/story/bg_<id>.json`. No save changes: the
  `C6.opening` block is unchanged, everything else lives in story flags and the existing story block.
- Mission targets are random low-security internal (later mainframe) systems, as for opening day; a missing
  target fails the mission normally.

## Stats and achievements

New lifetime counters: `c6.opening_completed`, `c6.opening_real_hack`, `c6.bank_transfers`,
`c6.upgrades_bought`, `c6.backgrounds_chosen`, and `c6.background_<id>` for each selected background.
Achievements: `c6.day_one`, `c6.prepared`, `c6.first_real_job`.

## Verification

```bash
cmake -S tests/reimagined -B build/tests-reimagined
cmake --build build/tests-reimagined --target ri_opening_tests ri_story_tests ri_c6b_tests
ctest --test-dir build/tests-reimagined --output-on-failure -R 'ri_(opening|story|c6b)_tests'
tools/ci/smoke-linux.sh build/linux/bin build/smoke opening tutorial saveload
```

`opening` chooses Thief through the real login control, verifies Agent difficulty, accepts the actual BBS
offer, performs a routed connection, file copies and a real bank transfer, records a purchase, and checks
payment/state progression plus save/load. `ri_story_tests` validates all shipped opening data and performs
an exact mid-chain `B3.story` save/load round trip. The existing `tutorial` mode still covers declining and
skipping the rest of the tutorial without starting the chain.
