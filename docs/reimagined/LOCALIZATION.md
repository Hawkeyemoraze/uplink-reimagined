# Localization (D1-core)

This is the mechanism only. Bulk conversion of existing strings is D1-bulk.
The login screen and part of the options screen are converted as a demo.

## In code

```cpp
#include "reimagined/localization/localization.h"

EclRegisterButton ( x, y, w, h, UT("mainmenu.login.newuser", "New User"),
                    UT("mainmenu.login.newuser_tip", "Create a new user's account"), "newgame_text" );

char msg [256];                       // values go in as {1}..{9}, so translators can reorder them
UtFormat ( msg, sizeof(msg), UT("mainmenu.login.retire_confirm",
           "Are you sure you want to remove '{1}' from the roster?"), agentname );
```

- `UT(key, english)` returns the translation, or the English text in the code. English needs no file.
- The returned pointer stays valid for the whole run, so it is safe to hand to Eclipse.
- Keys: lower case, `area.screen.item`, stable once shipped.
- Never `strcmp` a translated string and never use one as an id.
- Use `{1}` placeholders, not `%s`/`%d`. `{{` and `}}` give literal braces. `UtFormat` never splits a UTF-8 character.
- New player-visible strings must use `UT()` from now on.

## Locale files

`locales/<code>.json`, UTF-8, nested objects become dotted keys (see `locales/de.json`).
Keys starting with `_` are metadata or comments. `_meta` supports:

| key | meaning |
|---|---|
| `name` | display name shown in the language button |
| `fallback` | locale to use for keys missing here (default: the code without its region, `pt-BR` then `pt`, then English) |
| `font` | font file (inside the archives or next to the exe) for scripts the default font lacks |

Search order: `<userpath>locales/`, `<apppath>locales/`, then the `.dat` archives (so patches and mods can ship locales).

## Choosing the locale

1. `!locale <code>` on the command line (not saved).
2. `locale.cfg` in the user folder (one line, written by the in-game switch).
3. English.

`UtSetLocale(code)` switches at runtime (Options screen has a Language button once a locale file exists).
Screens already on screen keep their old text until rebuilt. If the new locale names a different font, fonts are reloaded.
`qps` is a built-in pseudo-locale (accented letters, +30% length, `[brackets]`) to find untranslated and clipped text:
run with `!locale qps` (always available when selected explicitly, listed in TESTGAME/debug builds).

## Text path

Gucci treats all text as UTF-8 (`lib/gucci/gucci_utf8.*`). Bytes that are not valid UTF-8 are read as Windows-1252, so
old 8-bit text and saves still render. Typed non-ASCII characters are stored as UTF-8, backspace and word wrap work per character.

## D1-bulk tooling

`tools/i18n/convert_ut.py convert <area> <files>` wraps plain string literals in button captions, tooltips and
caption changes in `UT("<area>.<file>.<slug>", "text")` (keeps CRLF and Latin-1, skips `%` formats and any text
that also appears elsewhere in the file). `tools/i18n/convert_ut.py extract <dir>` prints every `UT` key with its English
text as JSON: a ready translation template (`locales/<code>.json` takes the same keys as nested objects).
Converted so far: `interface/remoteinterface/` (`remote`, 277 strings), `mainmenu/` (area `mainmenu`), then `interface/localinterface/` (`localint`) and
`interface/taskmanager/` (`taskmgr`). Strings with `%s`/`%d` formats still need `UtFormat` by hand.

D1-bulk part 2 (generator text): `tools/i18n/convert_streams.py <area> <files>` wraps the text the
generators stream into briefings and mails (`out << "text"`, `SetWhySoMuchMoney/SetHowSecure/SetSubject/SetBody`,
`MissionNotCompleted/MissionFailed` replies, `UplinkStrncpy ( description, "text" )`). Same English text, same
key. `world/generator/missiongenerator.cpp` is converted (area `missions.gen`, 374 strings). These are
sentence fragments in the original word order; a translation keeps the order. "END" (the briefing terminator)
and strings used as keys stay English. Generated missions keep the language they were created in. The `missions` smoke mode
also passes under the `qps` pseudo-locale.

The same tool converted the world's own text: `world/generator/newsgenerator.cpp` (area `world.news`),
`consequencegenerator.cpp` (`world.conseq`) and the mails written by `world/scheduler/*` (`world.events`).
Left in English on purpose (button ids such as BBmessage/HWsale/SWsale stay English; displayed text and saved log text go through UtFormat): the events' debug descriptions (`GetShortString/GetLongString`), conviction text
written into criminal records (other code searches it), `"Unlisted"` in `company.cpp` (compared as a key),
and plot text (`runplotsceneevent.cpp`, `plotgenerator.cpp`), which belongs to the story work.

## Text that comes from data files

Names and prose that live in JSON go through `UT` with a key built from the entry's id, the JSON
text being the English fallback (a mod's own words stay when no locale entry exists):

| Data | Key |
|---|---|
| economy line plan name | `reimagined.econ.plan.<plan id>` |
| fixer tier name, offer pitch | `reimagined.econ.tier.<n>`, `reimagined.econ.offer.<id>.pitch` |
| employer chain mails | `reimagined.econ.chain.<id>.intro`, `.stage<n>.brief`, `.praise<n>`, `.loyal`, `.betray`, `.rival`, `.rival_pitch` |
| rival personality and mail | `rivals.data.<id>.personality`, `.tip`, `.warning`, `.taunt`, `.offer` |
| changelog, achievements, perks, titles, backgrounds | see `POLISH.md`, `ACHIEVEMENTS.md` and the code that shows them |

Not translated on purpose: shell company names (they are saved as company names), debug and heat log
lines, and the original tutorial (`tutorial.cpp`), which the C6 tutorial replaces.

## Known limits (for D1-bulk)

- Fixed `char[]` buffers (`SIZE_MISSION_DESCRIPTION 128` ...) are byte sizes; non-Latin text needs up to 2 to 3 times more.
- Strings used as keys (software names in `RunSoftware`, company names, mission completion text) need ids first.
- Generated text (emails, news) saved in a profile stays in the language it was created in.
- The bundled font has no Cyrillic/CJK glyphs; supply one with `_meta.font`.

## Tests

`ctest --test-dir build/linux` runs `tests/localization` (UTF-8 helpers, JSON reader, lookup/fallback/switching, formatting, pseudo-locale).
