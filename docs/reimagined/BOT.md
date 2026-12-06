# Bot control mode

Lets a script or an assistant play and debug the game through text. It is off unless the
environment variable `UPLINK_BOT_DIR` names an existing folder. Use a throwaway profile too:

    $env:UPLINK_BOT_DIR  = "C:\temp\bot"
    $env:UPLINK_USER_DIR = "C:\temp\bot-profile"
    .\uplink.exe
    tools\bot\bot.ps1 -Dir C:\temp\bot state list

| Command | Effect |
|---|---|
| `state` | handle, date, balance, rating, mission and message counts |
| `list [text]` | buttons on screen as `name\|x,y,w,h\|caption\|tooltip`, optionally filtered |
| `click <name>` | click a button; fails if something covers it |
| `clickat x y` | click a position |
| `type <text>` | type into the field last clicked |
| `key enter\|esc\|tab\|backspace` | press a key |
| `shot` | save a screenshot in the user folder |
| `where`, `files`, `logs` | the connected computer, its files and its logs. `files` gives `row=` per line, the number of the `fileserverscreen_file <row>` button; free-space rows are listed as `free` |
| `software`, `run <title>` | programs you own; start one, then `click` its target |
| `missions`, `messages`, `links [text]`, `heat` | your missions, mail, known addresses and heat |
| `econ ...`, `stock ...` | the living economy: prices, treasuries, news, contracts, payouts, trading (`WORLDECON.md`) |
| `newagent [handle] [background=<id>] [city=<Name_With_Underscores>]`, `newagent cities` | from the login menu: new world, register and log in a fresh agent (what the playtest-all bot session uses). Refused while an agent is logged in |
| `job list\|take\|do <n>\|auto [count]\|stats` | plays paid contracts end to end (see *Paid jobs*) |
| `mission ...` | mission templates: `templates`, `twists`, `view <company>`, `gen <id\|chain:id> [company]`, `roll <n>`, `board`, `accept <n>`, `done <n> [text]`, `tracked` (`MISSIONS.md`) |

Rivals (`RIVALGOALS.md`): `rivals list|traces|hunts`, `rivals hit <company>`, `rivals goal <handle> earn|hit|shadow|frame [company]`,
`rivals step <days>`, `rivals follow <trace>`, `rivals scrub <trace>`, `rivals grudge <handle> <n>`. Scenario: `tools\bot\scenarios\rivals.ps1`.

Features add their own commands with `RiBotRegisterCommand` (`reimagined/bot/bot.h`).

## Playing

 Everything else is done with `list` and `click`: buy software and take jobs on their server screens, build a route on the world map (`click worldmap <ip>`, then `click worldmap_connect`), and set game speed with `click hud_speed 1`. Menus animate, so wait a second before listing a freshly opened one.

## Trace pursuit (`trace`)

| Command | Effect |
|---|---|
| `trace` | route hops (`hopN=ip\|ok or compromised\|clear or traced`), trace on/off and progress, seconds remaining, feds heat tier, gateway CPU, the last hop factor, the last target response and any lockout countdown |
| `trace begin` | start the trace on the live connection |
| `trace compromise <ip>` | mark a hop compromised (its trace step takes about a third of the time) |
| `trace respond tipoff\|reroute\|lockout` | force a target response |

Scripted run on Windows: `tools\playtest.bat -Modes pursuit` (also part of the standard and full suites).

## Paid jobs (`job`)

`job auto [count]` takes the best-paying playable contract from the Uplink BBS (it posts more if the board has none), builds a three-relay bounce route from the links the agent knows, connects, copies the file to the gateway (steal) or deletes it (destroy), clears the logs it left, disconnects, mails the employer and is paid. `job stats` gives `done`, `failed`, `earned`, `companies` and `last_error`. Only steal and destroy one named file are played; encrypted files need a Decrypter on the gateway and a full gateway memory fails the job (the reason is in `last_error`).

The macro skips the cracking tools, so a job costs no game time and no trace runs. It does use the real route and connection, file and log banks, mission check and payout. The timed session in `tools\bot\session.ps1` calls `job auto 2` every 15 s and the report shows jobs done, companies hacked and money. Scenario: `tools\bot\scenarios\jobs.ps1`. Why the bot earned $0 before: the timed session only sampled state and never played a job.
