/*

  ReImagined: reserved id ranges (task F0-3)

  Every ReImagined feature gets a fixed *slot*. The slot decides which
  numeric ids the feature may use for:

    - OIDs                (OID_*, polymorphic saved objects, incl. new scheduler events)
    - local screens       (SCREEN_* in interface/localinterface/localinterface.h)
    - remote screen types (GenericScreen::SCREEN_TYPE, interface/remoteinterface/remoteinterface.h)
    - notification types  (NotificationEvent::TYPE, world/scheduler/notificationevent.h)

  Vanilla Uplink only uses small numbers (OIDs < 100, local screens < 20,
  remote screen types < 40, notification types < 20), so all ranges below
  start well above them.

  Rules
  -----
  1. A feature only defines ids inside its own range, in its own header,
     e.g. in reimagined/notes/notes_ids.h:
         #define OID_RI_NOTEBOOK        ( RI_OID_FIRST(RI_SLOT_A5) + 0 )
         #define SCREEN_RI_NOTEPAD      ( RI_LOCALSCREEN_FIRST(RI_SLOT_A5) + 0 )
  2. Never renumber an id once it has shipped in a save file.
  3. Need a slot for something not listed? Take the next free one at the
     end of the table (append only) in the same PR that first uses it.
  4. The registries (objectregistry.h, screenregistry.h, ...) reject a
     duplicate id and warn about ids outside every reserved range.

  Eclipse button names are global strings too. Prefix every button a
  feature creates with "ri_<slot-name>_" (lower case), e.g. "ri_a5_note 3".

  */

#ifndef _included_reimagined_ids_h
#define _included_reimagined_ids_h


// === Feature slots ==========================================================
// Append only. Never reuse or reorder a slot.

#define RI_SLOT_CORE        0       // F0-x plumbing, tests, shared helpers
#define RI_SLOT_D1          1       // Localization
#define RI_SLOT_D2          2       // Data-driven modding API / mod loader
#define RI_SLOT_PLATFORM    3       // F0-2, A1 UI scaling, A2 text editing, A8 window behaviour
#define RI_SLOT_A3          4       // Save slots, Hardcore mode
#define RI_SLOT_A4          5       // Bounce routes and remembered passwords
#define RI_SLOT_A5          6       // Notepad and mission tracker
#define RI_SLOT_A6          7       // UI legibility
#define RI_SLOT_A7          8       // Task manager v2
#define RI_SLOT_AUDIO       9       // A9 music controls + D4 modern audio
#define RI_SLOT_A10         10      // Achievements and stats
#define RI_SLOT_A11         11      // Dead-weight software rework
#define RI_SLOT_A12         12      // Map improvements + D3 hi-res map
#define RI_SLOT_B1          13      // New server types
#define RI_SLOT_B2          14      // Security v2 systems / minigames
#define RI_SLOT_B3          15      // Story extension, second storyline, NG+
#define RI_SLOT_B4          16      // Random events and conspiracies
#define RI_SLOT_B5          17      // Reactive world
#define RI_SLOT_B6          18      // Mission template twists
#define RI_SLOT_B7          19      // Easter eggs and special servers
#define RI_SLOT_B8          20      // DNS mechanics
#define RI_SLOT_C1          21      // Defensive gameplay
#define RI_SLOT_C3          22      // Modern-fiction toolset
#define RI_SLOT_C3AI        23      // Script Daemon companion
#define RI_SLOT_C5          24      // One-off puzzle hacks
#define RI_SLOT_C6          25      // Difficulty and tutorial
#define RI_SLOT_MODS        26      // Ids handed out to data-driven mods by the D2 loader
#define RI_SLOT_CORRESP     27      // F-MAIL: contacts, scripted mail with replies, phone calls
#define RI_SLOT_HEAT        28      // F-HEAT: per-faction notoriety (reserved by the design spec, built with C1 or B5)
#define RI_SLOT_C7          29      // Ransomware, botnet, supply-chain implant (design/C7_CYBERCRIME.md)
#define RI_SLOT_C8          30      // Credential stuffing, crypto tumbler, zero-day exchange (design/C8_UNDERGROUND.md)
#define RI_SLOT_PENTEST     31      // White hat pentest contracts (design/PENTEST.md)
#define RI_SLOT_INDUSTRY    32      // Parody companies: industry news, contracts text
#define RI_SLOT_LEGIBILITY  33      // Batch 2: world digest, consequence receipts, threat radar
#define RI_SLOT_ECON        34      // Batch 4: line plans, the fixer, front companies, employer chains
#define RI_SLOT_RIVALS      35      // Batch 3: persistent named rival hackers
#define RI_SLOT_CHEATS     36      // Cheat / debug / test menu (off by default)
#define RI_SLOT_BUYBACK    37      // Selling destroyed-contract data back to its owner (docs/reimagined/BUYBACK.md)
#define RI_SLOT_WORLDECON  38      // Living economy: one tick for treasuries, contract budgets and money flows (docs/reimagined/WORLDECON.md)
#define RI_SLOT_ZEPHYR     39      // ZephyrOS desktop shell: dock, menu bar, window chrome (docs/reimagined/ZEPHYR.md)
//                          40..63  free, append here

#define RI_SLOT_COUNT       64


// === Range sizes ============================================================

#define RI_OID_BASE                 1000
#define RI_OID_PER_SLOT             100     // slot N: 1000 + N*100 .. +99

#define RI_LOCALSCREEN_BASE         100
#define RI_LOCALSCREEN_PER_SLOT     10      // slot N: 100 + N*10 .. +9

#define RI_REMOTESCREEN_BASE        100
#define RI_REMOTESCREEN_PER_SLOT    20      // slot N: 100 + N*20 .. +19

#define RI_NOTIFYTYPE_BASE          100
#define RI_NOTIFYTYPE_PER_SLOT      20      // slot N: 100 + N*20 .. +19


#define RI_OID_FIRST(slot)              ( RI_OID_BASE          + (slot) * RI_OID_PER_SLOT )
#define RI_OID_LAST(slot)               ( RI_OID_FIRST(slot)          + RI_OID_PER_SLOT - 1 )

#define RI_LOCALSCREEN_FIRST(slot)      ( RI_LOCALSCREEN_BASE  + (slot) * RI_LOCALSCREEN_PER_SLOT )
#define RI_LOCALSCREEN_LAST(slot)       ( RI_LOCALSCREEN_FIRST(slot)  + RI_LOCALSCREEN_PER_SLOT - 1 )

#define RI_REMOTESCREEN_FIRST(slot)     ( RI_REMOTESCREEN_BASE + (slot) * RI_REMOTESCREEN_PER_SLOT )
#define RI_REMOTESCREEN_LAST(slot)      ( RI_REMOTESCREEN_FIRST(slot) + RI_REMOTESCREEN_PER_SLOT - 1 )

#define RI_NOTIFYTYPE_FIRST(slot)       ( RI_NOTIFYTYPE_BASE   + (slot) * RI_NOTIFYTYPE_PER_SLOT )
#define RI_NOTIFYTYPE_LAST(slot)        ( RI_NOTIFYTYPE_FIRST(slot)   + RI_NOTIFYTYPE_PER_SLOT - 1 )


// === Helpers ================================================================

enum RiIdKind {
    RI_ID_OID = 0,
    RI_ID_LOCALSCREEN,
    RI_ID_REMOTESCREEN,
    RI_ID_NOTIFYTYPE
};

// Returns the slot owning this id, or -1 if the id is not in any reserved range
// (for example a vanilla id).
int RiSlotForId ( RiIdKind kind, int id );

// Short slot name ("A5", "CORE", ...) for log messages; "?" when unknown.
const char *RiSlotName ( int slot );


#endif
