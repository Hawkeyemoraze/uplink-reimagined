# Modding Uplink ReImagined

> **TL;DR** Mods are folders under `mods/` with a `mod.json`; they can replace any game file and add software, hardware, gateways, companies, servers, LANs, missions and security via JSON in `data/`. Start with *Where mods go* and *mod.json*, then only the data type you need. *The example mod* is the quickest template. Developers adding a content type: *For developers*.

Contents: [Where mods go](#where-mods-go) · [mod.json](#modjson) · [Data files](#data-files) · [World content (D2-b)](#world-content-d2-b) · [Missions (D2-c)](#missions-d2-c) · [Saves](#saves) · [The example mod](#the-example-mod) · [For developers: adding a new content type (D2-c, ...)](#for-developers-adding-a-new-content-type-d2-c-) · [Hi-res world map (D3)](#hi-res-world-map-d3) · [World map controls (A12)](#world-map-controls-a12)

Status: **D2-b**. Mods can replace any game file (graphics, sounds, music, fonts,
text data) and add or change **software**, **hardware** and **gateway locations**
through JSON data files (D2-a). They can also define **companies**, **servers**,
**LANs**, **records for every person** in the world and the size of a new world
(D2-b). Gateway models and LAN layouts in the original text formats
(`data/gateways/*.txt`, `data/lans/*.txt`) also work from mods. Later steps add
missions (D2-c) and security systems in the same format.

## Where mods go

| Folder | Who it is for |
|---|---|
| `%APPDATA%\UplinkReImagined\mods\` (Windows)<br>`~/.local/share/uplink-reimagined/mods/` (Linux) | **Players.** The game creates this folder on first start. |
| `<game folder>\mods\` | Mods bundled with an installation. Loaded for everyone. |
| the folder named by `UPLINK_MODS_DIR` | Testing and CI. |

If two places hold a mod with the same `id`, the later row wins, so a player can
override a bundled mod. To start without any mods, set the environment variable
`UPLINK_NO_MODS=1`.

A mod is **a folder or a `.zip` file** with `mod.json` at its top level:

```
mods/
  my-mod/
    mod.json
    data/software/my-mod.json
    data/hardware/my-mod.json
    data/gatewaylocations/my-mod.json
    graphics/...            (replace any game file by using its path)
  another-mod.zip           (same layout inside; Deflate or Store compression)
```

Mod files shadow the game's own files by path, and later mods shadow earlier
ones. That works for every file the game opens through its archive layer
(images, sounds, music, fonts, `data/*.txt`).

## mod.json

```json
{
    "format": 1,
    "id": "my-mod",
    "name": "My Mod",
    "version": "1.0",
    "author": "you",
    "description": "What it does.",
    "enabled": true,
    "priority": 0
}
```

| Field | Meaning |
|---|---|
| `id` | Required. 1 to 64 characters from `a-z 0-9 . _ -`. |
| `enabled` | `false` keeps the mod installed but not loaded. |
| `priority` | Load order. Higher numbers load later and win conflicts. Ties load in `id` order. |
| `format` | Manifest format, currently 1. |

## Data files

All data files are JSON. Two additions make hand-editing easier: `//` and
`/* */` comments, and a trailing comma before `]` or `}`. Text is UTF-8. It is
converted to the game's 8-bit Latin-1 text, so characters outside Latin-1 show as
`?` until the localization text path lands. Long text such as a description can
be a single string with `\n` or an **array of lines**.

Each kind of content has a folder under `data/`. The game reads every `*.json` in
that folder: first the base game's files, then each mod's in load order, and
inside one source in alphabetical order. Later files **patch** earlier ones:

* An entry with a new name is **added**. New items go at the end of the shop
  list, or right after another item with `"after": "Other_Name"`.
* An entry with an existing name **changes only the fields it gives**.
* `"remove": true` **removes** the entry (or a single version of it).
* `"replace": true` on an item drops its existing versions before applying yours.
* A file with the same path as a base file (for example
  `data/software/base.json`) **replaces that whole file**. Use this only for
  total conversions; patching keeps your mod compatible with other mods.

Errors in mod files never stop the game. A file that does not parse is skipped,
and a bad entry is skipped. Each problem is written to `debug.log` with the file,
the mod and the line, starting with `DATA :` or `MODS :`.

To see the final merged tables, start the game with
`UPLINK_DUMP_GAMEDATA=<file>`. It writes one line per row.

### Software: `data/software/*.json`

```json
{
    "format": 1,
    "software": [
        {
            "name": "Decrypter",
            "type": "cracker",
            "versions": [
                { "version": 1, "cost": 800, "size": 2,
                  "description": [ "DECRYPTER V1.0", "TYPE: software.Cracker", "", "Decrypts ..." ] }
            ]
        }
    ]
}
```

| Field | Meaning |
|---|---|
| `name` | Key. The task manager starts programs by this name, so a **new** program only does something when code registers a tool under that name (F0-3 tool registry). Changing costs, sizes, descriptions and versions of existing programs works with data alone. Max 63 characters. |
| `type` | `fileutil`, `hwdriver`, `security`, `cracker`, `bypasser`, `lantool`, `hudupgrade`, `other`, `none` (or the number). Required for new items. |
| `versions[]` | `version` (number), `cost`, `size` (memory, Gq), `description`. A new version needs `cost` and `description`. Versions are kept sorted by number. |

An item without `versions` may give `version`/`cost`/`size`/`description`
directly. That is one version.

### Hardware: `data/hardware/*.json`

```json
{
    "format": 1,
    "hardware": [
        { "name": "Kestrel K7 2790 Grey", "type": "cpu", "value": 233, "cost": 12500, "size": 0,
          "after": "Kestrel K7 2750",
          "spec": { "socket": "KS4", "cores": 8, "threads": 16, "ghz": 4.6, "ipc": 1.15 },
          "description": [ "Kestrel K7 2790 Grey", "", "..." ] }
    ]
}
```

| Field | Meaning |
|---|---|
| `type` | `cpu`, `gpu`, `ram`, `modem`, `memory`, `security`, `cooling`, `power`, `taskmgr` (or the number). `taskmgr` rows are Task Manager Scheduler tiers, `value` = tier (see TASKMANAGER.md). |
| `value` | CPU rating, GPU cracking power, GB of one RAM stick, modem speed (Gq/s), memory size (Gq), watts a `cooling` row removes or a `power` row delivers. |
| `spec` | CPUs: `socket`, `cores`, `threads`, `ghz`, `ipc`. RAM: `gen` (3, 4, 5) and `mts`. GPUs: `vram`. CPUs and GPUs: `watts` (draw at full load). Cooling: `upkeep` (credits a day). A CPU without a `spec` fits every gateway and counts as four cores. Rules, tool classes and gateway platforms are in `data/hwmodel/*.json`. See HARDWARE.md. |
| `legacy` | `true` hides the row from the shop; an installed one is replaced with the closest modern CPU. Used for the original `CPU ( n Ghz )` rows so old saves load. |

Hardware may also use `versions` like software. In that case `value` plays the part of `version`.

### Gateway locations: `data/gatewaylocations/*.json`

The cities offered when the player picks where their gateway is.

```json
{
    "format": 1,
    "locations": [
        { "city": "Berlin", "country": "Germany", "x": 302, "y": 66, "defcon_x": 318, "defcon_y": 70 }
    ]
}
```

`x`/`y` are coordinates on the standard world map. `defcon_x`/`defcon_y` are
coordinates on the alternative (DEFCON-style) map. If they are left out, the
standard coordinates are used. Entries are matched by `city`.

### Gateway models and LANs (existing text formats)

`data/gateways/<name>.txt` adds a gateway model. It needs the pictures
`gateway/<name>.tif` and `gateway/<name>_t.tif` in the same mod.
`data/lans/<name>.txt` adds a LAN layout. Both use the original Uplink text
formats.

### Security systems: `data/security/*.json`

Non-password puzzles (VDPIN lattice, progression lock) and where they appear.
Full format: [SECURITY_V2.md](SECURITY_V2.md).

## World content (D2-b)

These four folders only take part when a **new game** is created (a new agent).
Existing saves never change. Entries are keyed by `id` (companies by `name`) and
merge like the tables above: a later file with the same key replaces the fields
it gives (a whole field at a time: giving `screens` replaces all screens),
`"remove": true` deletes the entry, and `"enabled": false` keeps it but skips it.

Text fields accept a string or an array of lines. Most numbers can also be
`[min, max]` for a random number in that range.

### World settings: `data/world/*.json`

```json
{ "format": 1, "world": { "random_companies": 30, "random_banks": 7, "people": 50, "agents": 30, "missions": 20 } }
```

How many random companies, banks, people, agents and starting missions a new
world gets. Values merge key by key, so a mod can change just one.
`people` is at least 10 and `random_companies` at least 1.

### Companies: `data/companies/*.json`

```json
{
    "format": 1,
    "companies": [
        { "name": "Halcyon Archives", "type": "commercial", "size": 12, "growth": 5, "alignment": 10,
          "mission_target": true,
          "servers": [ "publicaccess", "internal", { "template": "terminal", "count": 2 }, { "template": "lan", "difficulty": 2 } ] }
    ]
}
```

| Field | Meaning |
|---|---|
| `name` | Key, and the company name in the game (max 63 characters). A name that already exists is skipped. |
| `type` | `commercial` (default), `industrial`, `financial`, `academic`, `government`, `unknown`. |
| `size`, `growth`, `alignment` | As for random companies. Left out: random like a random company. |
| `servers` | Left out: the vanilla set (public access server, internal services machine, central mainframe, LAN, access terminals, contact address). Given: only these templates: `publicaccess`, `internal`, `mainframe`, `bank`, `terminal`, `lan` (with optional `difficulty` 0 to 4), each a string or `{ "template": ..., "count": N }`. Add fixed servers with `data/servers/`. |
| `mission_target` | `false` keeps random missions away from the company, like Government and Uplink. |
| `industry` | Id from `data/industries/*.json` (below). Optional. Drives the company's contracts, news and market sector. |

The company gets a CEO and an administrator from the generated people, like
every other company.

### Industries: `data/industries/*.json`

The game's companies are parodies of well-known real ones (Novidia Graphics, Fizzer
Pharmaceuticals, Bitumen Petroleum, ...). Names are altered and all text is satire; none of
it is a claim about a real company. A company's `industry` decides what it does in the game.

```json
{ "format": 1, "industries": [
    { "id": "chips", "name": "Semiconductors", "sector": "technology",
      "bias":   { "stealfile": 2.5, "changedata": 0.6 },
      "assets": [ { "file": "GPU_DieLayouts", "text": "unreleased graphics chip die layouts" } ],
      "client": [ "Our rival has been bragging about their new chip again." ],
      "about":  "Designs very small, very hot things.",
      "news":   [ { "headline": "{company} chip runs hot", "body": "..." } ] } ] }
```

| Field | Meaning |
|---|---|
| `sector` | Market sector the company trades in: technology, finance, biotech, industrial, defence, media, energy, consumer. |
| `bias` | Weight multiplier per contract id (`data/missions/*.json`) when a company of this industry is the **employer**: a chipmaker posts more `stealfile`, a bank more `changeaccount`. Missing = 1. |
| `assets` | What the company's servers hold that rivals want. A steal/destroy contract against it is titled "Steal <text> from <company>" and the file gets the themed name. |
| `client` | Lines in the employer's voice added to its contracts. |
| `news` | Satirical news items; `{company}` and `{industry}` are filled in. |
| `scandals` | Multi-day stories about the company's (generated, fictional) chief executive: `[{ "shock": 0.5, "stages": [{ "headline", "body" }, ...] }]`. One stage every 2 to 5 days; early stages knock the share price, the last one recovers a little. Tokens: `{company}`, `{ceo}`, `{industry}`. |
| `aftermath` | Stories posted a day or two after the player completes a contract against the company, keyed by contract kind (`stealfile`, `destroyfile`, `changedata`, `finddata`, `removecomputer`, `changeaccount`, `frameuser`, `default`). `{asset}` is what was taken. |

A top-level `"common": { "scandals": [...], "aftermath": {...} }` holds stories any company can get.
About every third game day one company makes everyday satire, and about every eight days a scandal starts (two at most at once).
Stories still waiting are saved in the `IND.news` extension block.

Text is translatable: keys are `industry.<id>.client.<n>`, `.asset.<n>`, `.news.headline.<n>`, `.news.body.<n>`, `.name.0`, `.about.0`.
Nothing is saved: a company's industry is looked up by name in the data, so old saves work.
Code: `uplink/src/reimagined/industry/`. Other features ask `RiIndustryOf ( company )` / `RiIndustrySectorOf ( company )`.

### Servers: `data/servers/*.json`

A fixed server, built from screens. Servers are created after the vanilla fixed
servers and after the data companies, so `company` can name either.

```json
{
    "format": 1,
    "servers": [
        {
            "id": "halcyon-vault",
            "name": "Halcyon Archives Vault",
            "company": "Halcyon Archives",
            "x": 300, "y": 120,
            "trace_speed": 30,
            "trace_action": [ "disconnect", "warningmail" ],
            "security": [ { "type": "monitor", "level": 1 } ],
            "player_link": true,
            "accounts": [ { "name": "admin", "password": "complex", "security": 1 } ],
            "screens": [
                { "id": "welcome", "type": "message", "text": "Authorised staff only.", "button": "Log in", "next": "login" },
                { "id": "login", "type": "userid", "difficulty": 60, "next": "menu" },
                { "id": "menu", "type": "menu", "subtitle": "Main Menu", "options": [
                    { "caption": "File Server", "next": "files" },
                    { "caption": "View Logs", "next": "logs", "security": 1 } ] },
                { "id": "files", "type": "files", "next": "menu" },
                { "id": "logs",  "type": "logs",  "next": "menu" }
            ],
            "random_files": [ 3, 6 ]
        }
    ]
}
```

| Field | Meaning |
|---|---|
| `id` | Key. |
| `name` | The computer's name (unique, max 63 characters). Missions and other code find servers by name. |
| `company` | Owner; must exist. Default `Government`. |
| `ip` | Fixed IP. Left out (or already taken): random. |
| `x`, `y` | Position on the standard world map (594 x 315). Left out: random, on land. |
| `listed` | Shown in the InterNIC listing. Default `true`. |
| `title` | Default main title of every screen. Default: `name`. |
| `type` | `unknown` (default), `publicaccess`, `internal`, `mainframe`, `bank`, `personal`, `voicephone`, `lan`. Missions pick targets by type, so leave fixed servers at `unknown` unless they should be mission targets. |
| `trace_speed` | Seconds for a full trace; -1 never traces. Default 15. |
| `trace_action` | Any of `disconnect`, `warningmail`, `fine`, `legal`, `tactical`, `covert`. Default `disconnect`. |
| `targetable` | Can random events and missions pick it. Default `false`. |
| `externally_open` | Default `true`. |
| `security` | `[{ "type": "proxy" \| "firewall" \| "encryption" \| "monitor", "level": 1-5 }]`. |
| `player_link` | The new agent starts with a link to it. |
| `accounts` | `[{ "name", "password", "security", "fields" }]`. `password`: `random` (dictionary word, default), `complex` (needs the Password Breaker), `@name` (same as an earlier account) or the literal password. `security` 1 is admin; lower is more access. `fields`: extra record fields. |
| `screens` | See below. Screen *N* of the array is screen index *N*. |
| `records` | Fixed records: `[{ "Name": "...", "Field": "value", ... }]` (values may be generated, see below). |
| `files`, `random_files`, `databank_size` | `files`: `[{ "title", "size", "type": "data" \| "program", "encrypted", "compressed", "count" }]`; a file without `title` gets a random company file name. `random_files`: number of random files like a LAN has. The databank grows to fit. |
| `random_logs` | Number of old "Accessed File" logs from random IPs. |
| `person_records` | A record for people in the world, see below. |
| `computer_records` | A record for computers in the world, see below. |

#### Screens

Every screen has `type`, and may have `id` (used by `next` and the other page
fields; a number also works and means a screen index), `title` and `subtitle`.

| `type` | Fields |
|---|---|
| `message` | `text`, `button`, `next`, `mail_to_me` |
| `password` | `password` (as for accounts; `@admin` uses the admin account's), `difficulty`, `next` |
| `userid` | `difficulty`, `next` |
| `cypher` | `difficulty`, `next` |
| `highsecurity` | `systems: [{ "name", "page" }]`, `next` |
| `menu` | `options: [{ "caption", "tooltip", "next", "security" }]` (`security` default 10: anyone logged in) |
| `dialog` | `widgets: [{ "name", "type", "x", "y", "width", "height", "caption", "tooltip", "next", "script", "data1", "data2", "string1", "string2" }]`, `return_key`, `escape_key`. Widget types: `basic`, `caption`, `textbox`, `passwordbox`, `nextpage`, `image`, `imagebutton`, `scriptbutton`, `fieldvalue`. |
| `logs` | `target`: `access` (default) or `account` (bank), `next` |
| `links` | `links`: `local` (default), `all`, `player`; `next` |
| `bbs` | `next`, `contact` |
| `shares` | `shares`: `all` or `user`; `next`, `view` |
| `files`, `records`, `security`, `console`, `news`, `companyinfo`, `contact`, `swsales`, `hwsales`, `rankings`, `accounts`, `loans`, `voiceanalysis`, `voicephone`, `faith`, `nearestgateway`, `changegateway`, `codecard`, `radiotransmitter`, `sharesview`, `criminal`, `socialsecurity`, `academic` | `next`. These are the game's own screens; some only make sense on the server they were made for. |
| `generic` | `screen_type` (number) for screen types added by code (see `reimagined/core/ids.h`), `next` |

`difficulty` is the hacking difficulty (password breaker time); it varies by
15% like vanilla unless `"vary": false`. Vanilla values: internal services 45,
mainframe 80, Global Criminal Database 180.

#### Records for every person: `person_records`

```json
"person_records": {
    "who": "people",
    "chance": 40,
    "sort_by": "Name",
    "fields": {
        "Born": "{dob}",
        "Family seat": [ "Old Rectory", "Mill House", { "text": "Harbour Cottage", "weight": 3 } ],
        "Papers held": { "some_of": [ "Letters", "Deeds", "Diaries" ], "min": 1, "max": 2, "separator": ", " },
        "Notes": { "chance": 10, "value": "Owes {person} a favour", "else": "None" }
    },
    "player_fields": { "Born": "24 - 3 - 1989" }
}
```

Every person the world generates (at the start and later) gets one record on
this server. (The records screen lists a record's fields in alphabetical order,
whatever their order in the file.) `who`: `everyone`
(default), `people` (not Uplink agents) or `agents`. `chance`: percent of them
(default 100). The player always gets one unless `"player": false`, made from
`player_fields` if given.

#### Records for every computer: `computer_records`

```json
"computer_records": {
    "types": [ "publicaccess", "internal", "mainframe", "bank", "lan", "unknown" ],
    "listed_only": true,
    "chance": 100,
    "name": "{host}",
    "fields": { "Address": "{computerip}", "System": "{computer}", "Owner": "{owner}" }
}
```

When the new world is complete, every computer that matches gets one record
(the DNS root servers use this). `types` default: everything except personal
computers and phones (`unknown` covers access terminals and fixed servers).
`listed_only`: only computers shown in the InterNIC listing. `name` (default
`{host}`) is the record's Name. The player's own gateway is never included,
and computers created later in the game are not added.

Extra tokens here: `{computer}` (name), `{computerip}`, `{owner}` (its
company) and `{host}`, a stable host name: `www.`, `internal.`, `mainframe.`,
`bank.` or `lan.` + company + `.net`; `<name>.<company>.net` for other
company systems; `<name>.gov` for Government systems.

#### Generated values

Wherever a record value, file title or account field is expected:

| Form | Result |
|---|---|
| `"text with {tokens}"` | The text. Tokens: `{name}`, `{age}`, `{birthyear}`, `{dob}` (one random date per record), `{phone}`, `{ip}` (the person's), `{person}` (another random person), `{company}` (a random company), `{random:MIN:MAX}`, `{lb}` / `{rb}` for literal braces. |
| `[ a, b, ... ]` | One of them at random. An entry `{ "text": ..., "weight": N }` is N times as likely. |
| `{ "one_of": [ ... ] }` | Same as an array. |
| `{ "some_of": [ ... ], "min", "max", "separator", "none" }` | Several different entries (default separator: new line); `none` when none are picked. |
| `{ "chance": P, "value": a, "else": b }` | `a` with P percent, otherwise `b`. |
| `{ "number": [min, max] }` | A random number. |
| `{ "join": [ a, b ], "separator": "" }` | All of them, joined. |
| `{ "player": a, "other": b }` | `a` for the player's record, `b` for everyone else. |

### LANs: `data/lans/*.json`

```json
{
    "format": 1,
    "lans": [
        { "id": "halcyon-random-lan", "company": "Halcyon Archives", "difficulty": 1 },
        {
            "id": "halcyon-basement",
            "name": "Halcyon Basement Network",
            "company": "Halcyon Archives",
            "systems": [
                { "id": "router", "type": "router",     "x": 20,  "y": 150, "security": 1 },
                { "id": "hub",    "type": "hub",        "x": 140, "y": 150, "security": 1 },
                { "id": "main",   "type": "mainserver", "x": 260, "y": 200, "security": 2, "hide": "The key is 7731" }
            ],
            "links": [
                { "from": "router", "to": "hub", "from_x": 1.0, "from_y": 0.5, "to_x": 0.0, "to_y": 0.5 },
                { "from": "hub",    "to": "main", "from_x": 1.0, "from_y": 0.5, "to_x": 0.0, "to_y": 0.5 }
            ]
        }
    ]
}
```

Without `systems`, the LAN is a random cluster like every company's, with
`difficulty` 0 to 4 (random if left out). With `systems`, it is that layout
(the same building blocks as the `.txt` LAN files):

| Field | Meaning |
|---|---|
| `company` | Owner. If it does not exist, a commercial company with the vanilla server set is created. |
| `name`, `ip`, `x`, `y`, `listed` (default `false`), `trace_speed` (default 5), `trace_action` (default disconnect + legal), `security` (default proxy 5 + monitor 5), `accounts`, `files`, `random_files` (default about 10), `random_logs` | As for servers. |
| `systems[]` | `type`: `router` (put it first: it is the way in), `hub`, `terminal`, `mainserver`, `authentication`, `lock`, `isolationbridge`, `sessionkeyserver`, `radiotransmitter`, `radioreceiver`, `faxprinter`, `modem` (`phone`), `logserver`. `id`, `x`, `y`, `security`, `data` (up to three numbers, the `.txt` format's data1-3), `subnets` (ids of systems this one may reach), `hide` (text hidden in the system for the player to find). |
| `links[]` | `from`, `to` (system ids or indices), `from_x`/`from_y`/`to_x`/`to_y` (where on each box the line attaches, 0 to 1), `security`. |

### Checking a world

`UPLINK_DUMP_WORLD=<file>` writes one line per data company, server and LAN
when a new world is generated: whether it was created, its IP and how many
screens, records, files and logs it got. Problems are in `debug.log`, starting
with `DATA :`.

### Base game servers (B1)

The base game's own new servers are data too, one file per feature in
`uplink/content/data/servers/` and `data/companies/`. A mod can patch them by
`id` (for example make one easier) or remove them with `"remove": true`.

| File | Adds |
|---|---|
| `law-enforcement.json` | International Bureau of Investigation (government agency, not a mission target) and the **IBI Case Files Database**: high-security login (user ID + elliptic-curve cypher, difficulty 260), proxy/firewall/monitor 3, 8 s trace with legal action. A case file on every person and agent (status, case officer, associates, surveillance), an evidence file store. |
| `dns.json` | Global Name Registry (government, not a mission target) and two **DNS root servers** holding a host record (host name, address, system, owner) for computers in the world. **Root A**: public systems only, operator password (difficulty 90). **Root B**: user ID login (difficulty 200), proxy/firewall/monitor, 12 s trace, and it also knows unlisted systems such as LANs. |
| `telecom.json` | **Meridian Telecom**, a phone company with the normal company servers (it can be a mission target) and two special systems. **Subscriber Database**: user ID login (difficulty 100), a subscriber record for every person (phone number, address, plan, account status, handset), billing files. **Call Records**: high-security gate (user ID + cypher, difficulty 180), 10 s trace with legal action, call detail records per person (recent calls to other real people, last cell location and time, intercept warrant). C3 device tracking builds on these. |
| `secret.json` | **B7 hidden systems**, none listed in the InterNIC and none a starting link: **Night Owl Exchange** (214.171.9.4, an open hobby board; its posts give the Halcyon address and the operator password as a riddle, and it mails the player an odd welcome note), **HALCYON-7 Simulation Cluster** (17.88.141.7, operator word `lantern-nine`, proxy/firewall/monitor, scenario runs, operator notes, archive) and **Perihelion Cold Store** (93.5.220.18, admin only, sealed files). Clues: DNS Root Server B lists them (Root A does not), and Meridian Call Records has an "Unregistered line 0411" that names the Night Owl data line. Original content. |
| `easter.json` | **B7-2 easter eggs**, also unlisted (Root B knows them), also not mission targets: **Kettle and Cable Terminal Room** (206.58.3.19, a cafe pinboard that hints at the other two and at the back market's mailed address; the Night Owl board points at it), **Mabel, the Polite Program** (203.77.12.6, a chat program with riddling small talk, never traces) and **Pixel Palace Back Office** (190.12.88.5, manager code `uuddlrlrba`, high scores, "Cabinet 13"). Original content. |

**Adding your own hidden server (the B7 pattern).** Give the server `"listed": false` and no `player_link`; DNS Root Server B then records it automatically (Root A does not). Pick a fixed `ip`, then lay the trail with plain data: a record or board post on another server that names the address, and, if you want a puzzle, an operator word hidden as a riddle (`"password": "<word>"` on an account and a `password` screen using `@account`). Put the owning company in a `companies/*.json` row with `"mission_target": false`. `servers/easter.json` is a small worked example.
| `medical.json` | The **Central Medical Database** (content cut from the original game; its generator was never called), rebuilt as data at its original IP 432.543.12.544. User ID login (difficulty 120), proxy and monitor 1, 25 s trace with a fine. A medical record for every person: date of birth, blood type, allergies, history, prescriptions, physician. New agents start with a link to it. |


## Missions (D2-c)

`data/missions/*.json` decides which contracts appear on the Uplink BBS. Base file:
`uplink/content/data/missions/base.json` (it holds the vanilla `PROB_MISSION_*` tables).
A file has up to three lists, each merged by `id` with the usual rules (patch fields,
`"remove": true`). Per-rating tables are 17 numbers, Uplink rating 0 first; a single
number or a shorter list repeats its last value.

```json
{
    "format": 1,
    "missions": [
        { "id": "stealfile", "kind": "stealfile", "weight": [ 30, 40, 30, 15, 5 ], "payment_scale": 1.0 },
        { "id": "investigation", "kind": "trace_investigation", "weight": [ 0, 0, 0, 0, 5, 8, 10 ],
          "params": { "hops": [ 3, 6 ], "wipe": 0.25, "hours": [ 24, 72 ] } }
    ],
    "twists": [
        { "id": "timed", "kind": "timed", "chance": [ 0, 0, 8, 10, 12 ],
          "applies_to": [ "stealfile", "destroyfile" ], "hours": [ 12, 48 ], "payment_scale": 1.4 }
    ],
    "chains": [
        { "id": "takedown", "target": "internal", "stages": [ "steal_single", "destroy_all" ],
          "weight": [ 0, 0, 0, 5 ], "bonus": 0.25, "hours_per_stage": 0 }
    ]
}
```

| List | Field | Meaning |
|---|---|---|
| `missions` | `kind` | Generator in code (table below). Required for a new entry. |
| | `weight` | Relative chance per rating. All entries and chains compete together. |
| | `payment_scale` | Multiplies the generated payment (0 to 100). |
| | `hub` | `"legal"` or `"black_market"`: which contract hub posts it (default: the kind's; see `HUBS.md`). |
| | `params` | Kind settings, merged member by member. `"hours": [min, max]` gives any entry a time limit from acceptance. |
| | `enabled` | `false` keeps the row but never posts it. |
| | `when`, `react` | World-state conditions and weight reactions (list below). |
| `twists` | `kind` | `"timed"` (time limit) or `"premium"` (bonus pay). |
| | `group` | Twists of one group exclude each other, others stack (default: the kind). |
| | `when` | Only employers in this state can get the twist. |
| | `chance` | Percent per rating that a matching contract gets the twist. |
| | `applies_to` | Mission ids; leave out for every entry. |
| | `hours`, `payment_scale` | Time allowed after acceptance (1 to 720), pay multiplier. |
| `chains` | `stages` | 2 to 5 kinds, all against one target. Every kind must accept a shared target (column "target" below). |
| | `target` | `internal`, `mainframe`, `bank` or `any`. |
| | `bonus` | Paid after the last stage, as a fraction of (first stage pay x stages). |
| | `hours_per_stage` | Time limit for each stage, 0 = none. |

`when` (on missions, twists and chains) and `react` (missions and chains: `[ { "when": {...}, "weight": 2 } ]`) read the
employer's state: `stress` (`flush`/`tight`/`crunch`), `life` (`stable`, `expanding`, `defensive`, `ruthless`,
`distressed`, `investigated`), `sector` (`boom`/`slump`/`steady`), `state` (`breach`/`scandal`/`takeover`),
`budget_min`/`budget_max`, `runway_min`/`runway_max`. Details in `MISSIONS.md`.

Kinds in this build:

| Kind | Contract | Shared target |
|---|---|---|
| `stealfile`, `destroyfile`, `finddata`, `changedata` | vanilla mixes (single file or all files, record type chosen at random) | no |
| `change_academic`, `change_social`, `change_criminal` | one record type | no |
| `steal_single`, `destroy_single` | one file | internal |
| `steal_all`, `destroy_all` | all files | internal, mainframe, LAN |
| `find_financial` | find a bank record | bank |
| `changeaccount`, `frameuser`, `removeuser` | vanilla | no |
| `removecomputer` | destroy a mainframe | mainframe |
| `traceuser` | vanilla (never generated at random) | no |
| `trace_investigation` | B6: trace an intruder across several systems (`hops`, `wipe` params) | no |
| `dns_steal`, `dns_destroy` | B8: target given by host name only | no |
| `dns_redirect`, `dns_blackout` | B8: edit a host record on a DNS root server (`root_b`: chance of Root B, default 0.3) | no |

A row with an unknown kind is reported (`DATA :` in `debug.log`) and never posted. Twists,
chains and the investigation kind only appear in profiles created with B6 or later; older
profiles keep the vanilla contract mix (data weights still apply). Code-side guide for new
kinds and the market hooks: `docs/reimagined/MISSIONS.md`.

## Saves

* The **software shop** is rebuilt from the data every time a save loads, so
  software changes reach existing agents.
* The **hardware shop** is copied into a profile when it is created, so new or
  changed hardware items show up for **new agents**. Hardware stats (CPU speed
  and so on) are looked up by name while playing.
* **Gateway locations** are only used when the player picks a location.
* **Companies, servers, LANs, person records and world settings** are only used
  when a new world is generated. An existing agent keeps the world it was
  created with.
* Programs and hardware the player already owns stay in the save. If a mod that
  added them is removed, they keep working only as far as the game still knows
  their name.

## The example mod

`mods-examples/reimagined-example/` (next to the game exe; in the repo under
`uplink/content/`) adds a CPU, makes Defrag cheaper and adds Berlin as a gateway
location. Its world part adds a company (Halcyon Archives) with a chosen server
set, a fixed server built from screens with a record for some of the world's
people, a random LAN and a LAN with a fixed layout. It also shows the newer data files: a fixer job, a lower bill delay and fewer front companies (`data/economy/`), a "What's new" entry (`data/changelog/`), an achievement keyed to a lifetime stat (`data/achievements/`) and market tuning (`data/market/`). To try it, copy the folder into your user mods folder (or zip it), then
create a new agent.

### Newer data files

Besides the content types above, these folders are read from every mod and merged key by key (later files win):

| Folder | What a mod can do | Details |
|---|---|---|
| `data/economy/` | Bill timing, line plans, the fixer's offers (merge by `id`), front companies, employer chains | `ECONOMY.md` |
| `data/market/` | Market and trading tuning | `MARKET.md` |
| `data/changelog/` | Entries for the main menu's What's new list | `POLISH.md` |
| `data/achievements/` | Achievements keyed to lifetime stats, plus place counters | `ACHIEVEMENTS.md` |
| `data/contacts/` | Named contacts with phone dialogues and mail replies | `STORY.md` |
| `data/rivals/`, `data/endgame/`, `data/difficulty/`, `data/ngplus/`, `data/opening/` | Roster, titles, presets, perks, backgrounds | the matching `.md` |

Text in these files is English. The game looks it up in the locale file by id (for example
`reimagined.econ.offer.<id>.pitch`, `rivals.data.<id>.taunt`), so a locale file can translate a mod's
text and a mod without translations keeps its own words. `LOCALIZATION.md` lists the key patterns.

## For developers: adding a new content type (D2-c, ...)

1. Pick a folder, for example `data/companies/`, and write the base file
   `uplink/content/data/companies/base.json`. Generate it from the old tables, as
   was done for software (see the D2-a PR) so behaviour does not change.
2. Load it with `RiForEachDataFile ( "data/companies/", fn, context )`
   (`reimagined/data/gamedata.h`). It gives you parsed JSON in the right order
   and reports parse errors. Apply the same rules: a key per entry, then add,
   patch, `remove`, `replace`.
3. Skip and warn on bad entries. Never assert on mod data.
4. Document the format in this file.

World content (D2-b) lives in `reimagined/world/worlddata.cpp`. The generator
hooks are one line each in `WorldGenerator::GenerateSpecifics`, `GenerateAll`,
`GenerateRandomWorld`, `GetRandomCompany` and `RecordGenerator::GenerateRecords`
(+ `_Player`). New server types (B1) should be data in `uplink/content/data/servers/`
wherever the screens above are enough; a server that needs a new screen
registers it with the F0-3 screen registry and uses it as `"type": "generic"`.

## Hi-res world map (D3)

The game never ships a hi-res map (the UplinkHD map has no redistribution terms).
To use one, put your own TIFF files in a mod's `graphics/` folder:

    mods/hd-map/mod.json
    mods/hd-map/graphics/worldmaplarge_hd.tif     large map (what zooming samples)
    mods/hd-map/graphics/worldmapsmall_hd.tif     optional, small HUD map
    (DEFCON-style maps: worldmaplarge_defcon_hd.tif, worldmapsmall_defcon_hd.tif)

Any pixel size works: server positions are logical map coordinates, so old saves
stay valid. A missing `_hd` file falls back to the original map. Replacing
`worldmaplarge.tif` itself in a mod also still works. Generator masks only matter
for new profiles.

## World map controls (A12)

Mouse wheel zooms towards the cursor (up to 8x), dragging the bare map with the
left or middle button pans, and the old edge scrolling and +/- buttons still work.
The "Overlay" button toggles faint coloured lines for every saved route (A4) and an
amber line for the last route, drawn under the live white route.

## Panel layout anchors (layout system)

`data/layout/*.json` decides how the buttons of a sidebar panel follow it when the player resizes it
(drag a corner grip or an edge). Each rule names a button, or a name prefix ending in `*`; later rules
win, so a mod can override the base file with its own.

```json
{ "format": 1, "layout": { "anchors": [
    { "button": "memory*", "v": "top" },
    { "button": "hw_hardware", "h": "stretch", "v": "stretch" }
] } }
```

- `h` (across): `auto`, `left`, `right`, `stretch`, `center`, `scale`.
- `v` (down): `auto`, `top`, `bottom`, `stretch`, `center`, `scale`.
- `auto` across: buttons near an edge keep their size and follow it; the middle stretches.
- `auto` down: tall parts (40 px or more: lists, text areas, scroll bars) take the extra height and
  everything below them moves down, so rows of text keep their spacing. A panel with no tall part puts
  the extra space into its largest empty gap. `stretch` makes a button take part in that even when short.
