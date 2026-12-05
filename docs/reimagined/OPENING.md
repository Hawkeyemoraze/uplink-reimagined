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

The agent-creation screen has a cycling **Background** control beside Difficulty. **None** is the default.
The chosen background is also shown on Agent Status. Mods can add, replace or remove definitions under
`data/opening/`; invalid rows are skipped with `DATA :` warnings.

| Choice | One starting tool | Version |
|---|---|---:|
| Thief | File_Copier | 1 |
| Breaker | Password_Breaker | 1 |
| Con artist | Social_Engineer | 1 |

A background grants no money, rating, extra hardware or additional software. If the gateway already has the
named program, no duplicate is added. Application is idempotent across repeated registration calls and loads.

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
