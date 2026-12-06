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

Features add their own commands with `RiBotRegisterCommand` (`reimagined/bot/bot.h`).
