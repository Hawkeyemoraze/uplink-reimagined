# Mod designs and cut content (B1, B2, B8)

All from <https://modlink.net/mods.php?modtype=dev&pageid=1>. modlink gives one-line
descriptions and a zip each; all are Windows-only and "no technical support" except VDPIN.
No licences are stated. The zips were **not** downloaded or read. Reimplement from scratch.

| Mod | Author | What the listing says | Our feature |
|---|---|---|---|
| FBI | neott | Adds an FBI database with new features, missions and tweaks. Author site `neott.uplinkcorp.com/fbi/fbi.html` (blocked to automated fetch). | B1 law-enforcement server |
| Central Medical Database | Rkiver | Restores the Central Medical Database removed before release; changes some bonus servers. | B1 medical DB |
| Uplink S01 | Stormchild | DNS lookup added to InterNIC with related missions; Global Criminal Database enhanced so dead or jailed people no longer answer phones; includes a TicTacToe game vs the computer. | B8 DNS + GCD; B1 DNS servers |
| VDPIN | Icepick | Lights-out style security puzzle for banks and the GCD. v1.1 adds tri-state lights on higher-level servers. | B2 Security v2 |
| Simply Uplink | Agito | QoL changes (e.g. file copier stays open after use). | A-batch inspiration |
| WolfIRC / uMP3 | WolfLord / DNA | Better IRC client; MP3 playback in game. | A9 / D4 context |

Forum remarks (Steam discussion): the old FBI mod and others "never made it to the last
patch" and are outdated. Onlink is the one actively developed mega-mod (public builds
since 2005). Another source for ideas, not examined.

## Design guidance for our versions

- **FBI server (B1).** Build on existing server types. Likely screens: login, wanted/case
  list, agent roster, case files tied to the world's people (GCD records), with missions
  that insert or remove records. Make security tougher than the GCD and make intrusion
  raise notoriety (hook for C1).
- **Central Medical Database (B1).** Re-enable the engine's `GenerateCentralMedicalDatabase`
  (referenced in WORK_ORDER W2-2); people get medical records that missions can read or alter.
  Check the dead/jailed interaction with B8.
- **DNS (B8, from S01).** InterNIC lookup tool (name to IP), missions that need it, and GCD
  rule: dead or incarcerated people don't answer phones. Mission generator is single-owner
  (`missiongenerator.cpp`).
- **VDPIN-style puzzle (B2).** A grid of lights where pressing one toggles neighbours;
  tri-state variant for higher security tiers. Implement as a data-driven Security v2 system
  (not password/cypher) so further minigames can be added through D2.

## TCRF: cut content in Uplink

Source: <https://tcrf.net/Uplink>. The page documents leftover **strings and a changelog
note only**, not servers, software, missions, graphics or a medical database:

- 12 cheat strings plus one to remove the cheats screen (`cheat_money`, `cheat_allsoftware`,
  `cheat_allhardware`, `cheat_alllinks`, `cheat_endgame`, `cheat_showlan`, ...); no known
  way to reach them in v1.55. Our debug/dev cheat UI could revive these names.
- Demo leftovers: usage-timer buy prompt; "highest rating reached, agent terminated" message.
- CD verification text asking for a code-card code (present even in digital copies).
- A plain-text "obituary" summary sequence (name, money, score, systems and people
  affected), replaced by the polished game-over screen. Possible basis for A10 lifetime stats.
- Anti-piracy message (`Game::WarezGameOver`, `NotificationEvent::WarezGameOver`) linked to a
  `WAREZRELEASE` build. Relevant to licence clause 2.1 (see README).
- `changes.txt` v1.34: multi-monitor support disabled.

Gap: the medical database design must come from the Central Medical Database mod or
from the code (`GenerateCentralMedicalDatabase`), not TCRF.
