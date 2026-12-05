# Shared frameworks

> **TL;DR** Spec for five shared subsystems (conditions, correspondence, story beats and others). Each is built in the first feature PR that needs it; the table lists id, folder, id slot and users. Built ones are documented in `docs/reimagined/` (see `STORY.md`).

Contents: [F-COND: conditions](#f-cond-conditions) · [F-MAIL: correspondence (mail, contacts, phone calls)](#f-mail-correspondence-mail-contacts-phone-calls) · [F-BEATS: story beats](#f-beats-story-beats) · [F-HEAT: heat (notoriety)](#f-heat-heat-notoriety) · [F-DIFF: difficulty knobs](#f-diff-difficulty-knobs)

Five small subsystems that C1, B3, C5, C6, B4/B5 and the Script Daemon would otherwise each build
their own way. Each one is built inside the **first** feature PR that needs it, in its own folder,
with its own unit tests, and documented in `docs/reimagined/<NAME>.md` when it lands.

| Id | Framework | Folder | Slot (append to `ids.h`) | First user | Also used by |
|---|---|---|---|---|---|
| F-COND | Conditions: one predicate language for "has the player done X" | `reimagined/cond/` | none (no saved ids) | B3 or C6, whichever starts first | C1, C5, A10, B4, Script Daemon |
| F-MAIL | Correspondence: scripted mail with replies, contacts, phone calls with choices | `reimagined/corresp/` | `RI_SLOT_CORRESP 27` | B3 | C1 warnings, C5 hints, C6 tutorial, B4 mysteries, Script Daemon |
| F-BEATS | Story beats: data-driven scenes on the vanilla scheduler | `reimagined/story/` | uses B3's slot | B3 | B4 conspiracies, C5 placement, B7 follow-ups |
| F-HEAT | Heat: per-faction notoriety with decay | `reimagined/heat/` | `RI_SLOT_HEAT 28` | C1 (or B5 if B5 lands first) | B5, C6, C3 |
| F-DIFF | Difficulty knobs: one place to read multipliers | `reimagined/difficulty/` | uses C6's slot | C6 (knobs part) | every feature that tunes time, money or aggression |

---

## F-COND: conditions

### Why
B3 (story triggers), C6 (tutorial "wait until" steps), C5 (puzzle placement), A10 (achievements
beyond plain counters), C1 (threat triggers) and B4 (event preconditions) all need to ask questions
like "is the player connected to X", "does server Y still hold file Z" or "is person P in jail".
Without a shared form, each writes its own JSON keys and its own C++ checks.

### Data form
A condition is a JSON value, written the same way in every data file:

```json
{ "all": [
    { "connected_to": "Meridian Telecom Call Records" },
    { "not": { "file_on": { "server": "ARC Central Mainframe", "title": "Revelation_Core" } } },
    { "any": [ { "flag": "b3.lattice.met" }, { "stat": "c3.se_wins", "min": 3 } ] }
] }
```

| Key | Fields | True when |
|---|---|---|
| `all` / `any` / `not` | list / list / condition | combinators |
| `flag` | name, optional `value` (default true) | story flag set (F-BEATS store; also writable by C1, C5) |
| `stat` | key, `min`, optional `max` | lifetime counter (`RiStatGet`) in range |
| `agent_stat` | key, `min` | per-agent counter (new: `RiAgentStatAdd`, saved in `CORE.agentstats` block; use when lifetime is wrong, e.g. "this agent hacked 5 banks") |
| `connected_to` | server name or `ip` | player's connection target matches |
| `route_through` | server name or ip | address is a bounce node of the current connection |
| `logged_in` | server, optional `security_max` | player has a code for it in `Agent::codes` at that level |
| `file_on` | `server`, `title` (or `prefix`) | databank holds the file |
| `file_on_gateway` | `title` | the player's gateway databank holds it |
| `log_on` | `server`, `from_ip` (`"player"` = player's gateway or route), `contains` | matching log still present |
| `record` | `server`, `name`, `field`, `equals` / `contains` | record field value |
| `person` | `name` (or `role` from F-BEATS cast), `status`: `alive`/`jailed`/`dead` | `Person::GetStatus` |
| `money` | `min` / `max` | player balance |
| `rating` | `uplink_min`, `neuromancer_min` / `max` | player rating |
| `software` | name, `version_min` | on the gateway |
| `hardware` | name or `type` + `value_min` | installed |
| `running` | software name | task manager has it running |
| `screen_open` | local screen id name (`"map"`, `"email"`, `"ri_a5_notepad"`) | open now |
| `remote_screen` | screen type name or `server`+`index` | player is looking at it |
| `mail_received` | `from`, `subject_contains` | in the player's inbox |
| `mission` | `id` (F-BEATS mission id) + `state`: `offered`/`accepted`/`done`/`failed` | |
| `date_after` | game date or `"+3d"` relative to a beat | |
| `loyalty` | `arc` / `arunmor` / `none` / `lattice` | vanilla `playerloyalty` plus B3 branch |
| `heat` | `faction`, `min` | F-HEAT |
| `difficulty` | `min` / `max` preset name | F-DIFF |

Unknown keys make the whole condition false and log a `DATA :` warning once per file.

### C++ API (`reimagined/cond/cond.h`)
```cpp
struct RiCond;                                   // parsed tree, owned by the caller's def
RiCond *RiCondParse  ( const RiJson &v, const char *where );   // never NULL: bad input = "false"
bool    RiCondEval   ( const RiCond *c, const RiCondContext *ctx = NULL );
void    RiCondFree   ( RiCond *c );
// Extension point: a feature adds its own predicate without touching cond.cpp
typedef bool (*RiCondFn) ( const RiJson &args, const RiCondContext *ctx );
#define RI_REGISTER_COND(key, fn)  /* static registrar, like the tool registry */
```
`RiCondContext` carries an optional "current beat time" (for `date_after: "+3d"`) and a cast
lookup (role to person name). Evaluation reads world state only; it never changes it.
Cost: conditions are polled at most every 2 real seconds by their owner (story engine, tutorial),
never per frame.

### Tests
`ri_cond_tests`: parse every key; bad JSON gives false and a warning; combinators; a fake
world accessor interface (`RiCondWorld`) so tests run without a `Game` object.

---

## F-MAIL: correspondence (mail, contacts, phone calls)

### Why
Vanilla mail is one-way: `Message::Send()` to the player, and plot code that reacts to the
player's sent mail with `strstr ( msg->GetBody (), SpecialMissionDescription (...) )` inside
`PlotGenerator::PlayerCompletedMission` and similar. C3's Social Engineer already sends its own
"<company> staff" mails, and B8 added phone outcomes (`reimagined/world/phonerules.h`). B3 needs
contacts who answer, C1 needs warnings from informants, C5 hints, the C6 tutorial a mentor who
replies, and the Script Daemon a voice. Build it once.

### Pieces
1. **Contacts** (`data/contacts/*.json`): a named sender with an address, a phone number, a
   portrait index (vanilla `photoindex`) and a voice index. Contacts are created lazily as
   `Person` objects the first time they are used (so old saves gain them), flagged
   `istargetable = false`.

```json
{ "format": 1, "contacts": [
  { "id": "lattice.wren", "name": "Wren", "address": "wren@lattice.net",
    "phone": "auto", "photo": 7, "voice": 2, "answers_calls": { "flag": "b3.lattice.met" } } ] }
```

2. **Scripted mail** (`RiMail`): a template with `{tokens}` (same token set as D2-b person
   records plus `{player}`, `{cast:role}`, `{server:name:ip}`, `{money:N}`), attachments
   (`{ "file": { "title", "size", "encrypted" } }` or a software name), links and codes
   (`"give_link": "Server Name"`, `"give_code": { "server", "account" }`), sent now or after a
   delay (scheduled as a `RiMailEvent`, OID in the CORRESP slot).

3. **Replies**: a contact can define `expects`: what it does when the player **sends it mail**
   (vanilla Send Mail screen; hook in `Message::Send` when `to` matches a contact address, one
   line `ReImagined (CORRESP):`). Each expectation has a condition on the outgoing mail:
   `attachment_title`, `attachment_from_server`, `body_contains`, plus any F-COND condition, and
   an action list (F-BEATS actions). Unmatched mail gets the contact's `default_reply` after a
   short delay, so the player always hears back.

4. **Phone calls with choices**: a new local screen `SCREEN_RI_CORRESP_PHONE` (CORRESP slot,
   local screen +0). The player dials a contact from the contact list (HUD button
   `ri_corresp_contacts`, toggles a list of known contacts with **Mail** and **Call**), or a contact
   calls the player (screen pops up with a ring sound from the existing `sounds.dat` phone
   samples). A call is a small dialogue tree:

```json
{ "id": "wren.first_call", "lines": [
  { "id": "a", "say": "You got my message. Do you want in or not?",
    "choices": [ { "text": "I'm in.",          "next": "b", "actions": [ { "set_flag": "b3.lattice.joined" } ] },
                 { "text": "Not interested.",  "end": true, "actions": [ { "set_flag": "b3.lattice.refused" } ] } ] },
  { "id": "b", "say": "Good. Check your mail in an hour.", "end": true } ] }
```
   Dead or jailed people use `RiPhoneOutcomeForStatus` (B8) before any dialogue starts, so story
   characters who are arrested stop answering, consistent with B8.

5. **Suspicion helper**: C3's per-company suspicion (`serules.cpp`) stays where it is; F-MAIL
   exposes `RiCorrespIsHostile(contact)` so a contact can stop answering after betrayal, the same
   idea applied to people.

### Files and hooks
* `reimagined/corresp/{contacts,mailtemplate,replies,phonecall,phone_interface,corresp_save}.{h,cpp}`
* Hook: `world/message.cpp` `Message::Send` (1 line) to offer outgoing mail to `RiCorrespOnPlayerMail`.
* Save: block `"CORRESP.state"` v1: contacts created, call history, pending replies, per-contact
  hostility. Scheduled mails live in the vanilla scheduler as `RiMailEvent` objects
  (`RI_REGISTER_UPLINK_OBJECT`).
* Strings: `reimagined.corresp.*` for UI (`contacts_title`, `call`, `mail`, `ringing`, `hang_up`,
  `no_contacts`). Mail and dialogue text comes from data with optional `key`.
* Stats: `corresp.calls_made`, `corresp.calls_received`, `corresp.replies`.

### Tests
`ri_corresp_tests`: token expansion, expectation matching on a fake outgoing mail, dialogue tree
walking, unmatched mail gives the default reply. Smoke mode `corresp`: a test contact mails the
player, the player's scripted reply triggers a scheduled answer, screenshot of the phone screen
mid-call.

---

## F-BEATS: story beats

### Why
`PlotGenerator` is a 4,970-line hard-coded Act/Scene machine and a single-owner hotspot.
B3 needs dozens of new scenes; B4 wants conspiracies that unfold over days; C5 wants to place
puzzles when a story step starts. A data-driven beat engine keeps all new story content out of
`plotgenerator.cpp`.

### Model
* A **storyline** (`data/story/<id>.json`) has a **cast** (roles filled from generated people or
  fixed contacts at the moment the storyline starts), **flags**, **missions** and **beats**.
* A **beat** has `when` (an F-COND condition and/or `after`: another beat plus a delay), and
  `do`: an ordered list of actions. A beat runs once unless `"repeat": true`.
* Timing uses the vanilla scheduler: a beat with a delay is scheduled as a vanilla
  `RunPlotSceneEvent` with **act >= 100** (act = 100 + storyline index, scene = beat index).
  `PlotGenerator::Run_Scene`'s `default:` branch gets one line,
  `ReImagined (B3): if ( RiStoryRunScene ( newact, newscene ) ) break;`. This puts all timing in
  the vanilla save for free and needs no new event class. Beats with only conditions are polled
  every 2 real seconds by `RiStoryUpdate()`, called from one hook in `World::Update`.

### Actions (shared with F-MAIL replies and calls)
| Action | Fields |
|---|---|
| `mail` | template id or inline `{from, subject, body, attach, give_link, give_code}`, `delay` |
| `call` | dialogue id: the contact phones the player |
| `news` | `headline`, `body` (vanilla `News` object to `CompanyUplink`) |
| `mission` | story mission (below): post to the BBS or give directly by mail |
| `set_flag` / `clear_flag` | name, value |
| `stat` | lifetime counter to add (A10 achievements key off these) |
| `server` | create a server from a D2-b `data/servers` entry id **now** (lazy, works on old saves); idempotent |
| `file` | put a file on a server or remove one |
| `record` | set a record field (frame someone, clear a name) |
| `person` | `arrest` / `kill` / `release` a cast member (reuses `ConsequenceGenerator::Arrested` text) |
| `money` | pay or fine the player with a description |
| `rating` | change Uplink or Neuromancer score |
| `puzzle` | place a C5 puzzle on a server screen (see C5 spec) |
| `heat` | add F-HEAT to a faction |
| `ending` | trigger an ending id (B3 handles epilogue + NG+ offer) |
| `vanilla` | escape hatch: `{"act": 5, "scene": 6}` runs a vanilla scene |

### Story missions
Vanilla missions complete through `MissionGenerator::IsMissionComplete` by type, a hotspot owned
by D2-c/B6. Story missions avoid it: they are vanilla `Mission` objects with a unique description
(so the existing BBS, mission list and A5 per-mission notes work), and their completion is an
F-COND condition the story engine polls, or a reply expectation (F-MAIL) for "mail the file to
the contact". When the condition becomes true, the engine pays the player, removes the mission
from `Player::missions`, sends the "completed" mail and runs `on_done` actions. Failure:
`fail_when` condition or a deadline (`"deadline": "+5d"`).

### API
```cpp
void RiStoryInit ();                     // load data/story, after D2 data
void RiStoryNewGame ();                  // start storylines with "start": "new_game"
void RiStoryUpdate ();                   // poll, from World::Update (every 2 s real time)
bool RiStoryRunScene ( int act, int scene );   // scheduler entry, false if not ours
bool RiStoryFlag ( const char *name );   void RiStorySetFlag ( const char *name, int value );
void RiStoryStart ( const char *storyline );   // used by B3 branch choice and NG+
```
Save block `"B3.story"` v1: per storyline: started, cast, beat states (done/scheduled), mission
states, flags. Removing a storyline file from data leaves its state in the save, ignored.

### Tests
`ri_story_tests`: data validation (unknown beat references, cycles in `after`), beat ordering, a
mission completing from a condition, save/load of state. Smoke mode `story`:
`UPLINK_SMOKE_STORY=<storyline>:<beat>` jumps to a beat and screenshots the inbox and mission list.

---

## F-HEAT: heat (notoriety)

### Why
C1 needs "how angry is each enemy at the player"; B5 needs consequences that persist; C6 scales
aggression; C3's tap discovery and Social Engineer failures should feed it. B5 is not started,
so whichever of C1 or B5 lands first builds this, and the other uses it.

### Model
Heat is a number 0..100 per **faction key**:
* `feds`: law enforcement (existing arrest and fine machinery stays as it is; heat only adds C1
  pressure and B5 news tone).
* `corp:<company name>`: a company whose systems you hit.
* `agent:<agent name>`: a rival Uplink agent (from `World::people` with agent status).
* `faction:<id>`: story factions (`arc`, `arunmor`, `lattice`, `andromeda`).

Sources (`RiHeatAdd ( key, amount, reason )`) with defaults in `data/heat/base.json`:

| Event | Hook | Default |
|---|---|---|
| Hacked a system and the log that names your route was not removed within 1 game hour | `ConsequenceGenerator::ComputerHacked` (existing call site) | corp +8 |
| Traced by a system (trace completed) | `ConsequenceGenerator::CaughtHacking` | corp +15, feds +5 |
| Destroyed a computer's files | `NewsGenerator::ComputerDestroyed` call sites | corp +20 |
| Route Tap discovered with log | `reimagined/c3/taprules.cpp` discovery branch | corp +10 |
| Social Engineer failure | `serules.cpp` failure branch | corp +3 |
| Mission against a company completed | `ConsequenceGenerator::MissionCompleted` | corp +5 |
| Mission that harmed an agent (frame, remove user) | same | agent +25 |
| Story actions | F-BEATS `heat` | any |

Decay: each faction loses `decay_per_day` (default 2) per game day; `corp:` heat for a bankrupt
company (B5) drops to 0; `agent:` heat for a jailed or dead agent drops to 0.

API: `RiHeatGet(key)`, `RiHeatAdd(...)`, `RiHeatTop(n, out[])`, `RiHeatTotal()` (weighted sum used
as "notoriety" by C1 and C6). Save block `"HEAT.table"` v1. A daily sweep reuses the C1 or B4
daily event; until one exists, it piggybacks on `RiStoryUpdate` date checks.

UI: none of its own. C1's Gateway Monitor shows the top three threats as vague words
("rumours", "interest", "active hostility") rather than numbers, to keep the fiction.

---

## F-DIFF: difficulty knobs

### Why
Difficulty must touch trace speed, payments, cracking time and AI aggression in many features.
If every feature reads `RiDiff("trace_speed")` from day one, C6 only adds presets and UI later.

### API (`reimagined/difficulty/difficulty.h`)
```cpp
float RiDiff   ( const char *knob );          // 1.0 for unknown knobs and in "agent" (vanilla) preset
int   RiDiffI  ( const char *knob, int vanilla );   // vanilla * knob, rounded, min 1 where it matters
const char *RiDiffPreset ();                  // "story", "agent", "veteran", "elite", "custom"
```
Knob list, presets and UI are in C6_DIFFICULTY_TUTORIAL.md. Until C6's presets exist, every knob
is 1.0, so landing the API changes nothing. Values are latched per agent in the save block
`"C6.difficulty"`.
