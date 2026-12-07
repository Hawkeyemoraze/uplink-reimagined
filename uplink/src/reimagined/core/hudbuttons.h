/*

  ReImagined: HUD button registry (task F0-3)

  Features that want a button in the bottom toolbar (next to Hardware,
  Memory, Status, Finances, New Mail and the upgrade buttons) register one
  here instead of editing hud_interface.cpp. Registered buttons are laid
  out left to right after the visible upgrade buttons, sorted by `order`,
  and are created/removed every frame according to `visible`.

      static bool Notes_Visible () { return true; }

      static const RiHudButton kNotesButton = {
          "ri_a5_notes",                    // Eclipse button name (prefix ri_<slot>_)
          "Notes", "Show your notes",       // caption, tooltip
          "hud/notes.tif", "hud/notes_h.tif", "hud/notes_c.tif",   // or NULLs for a text button
          SCREEN_RI_NOTEPAD,                // local screen toggled on click (0: none)
          NULL,                             // custom click callback (overrides the toggle)
          Notes_Visible,                    // NULL = always visible
          50                                // order
      };
      RI_REGISTER_HUD_BUTTON ( kNotesButton );

  The button is highlighted like the vanilla toolbar buttons while its
  screen is open.

  */

#ifndef _included_reimagined_hudbuttons_h
#define _included_reimagined_hudbuttons_h

#include "reimagined/core/registrar.h"

class Button;

struct RiHudButton
{
    const char *name;
    const char *caption;
    const char *tooltip;
    const char *image;              // all three or none
    const char *image_h;
    const char *image_c;
    int         screencode;
    void      (*callback) ( Button *button );
    bool      (*visible)  ();
    int         order;
};

bool               RiRegisterHudButton ( const RiHudButton &button );
int                RiHudButtonCount    ();
const RiHudButton *RiGetHudButton      ( int index );          // sorted by order
const RiHudButton *RiFindHudButton     ( const char *name );

// Name of the registered button that toggles this local screen, or NULL.
const char *RiHudButtonForScreen ( int screencode );

// Called by HUDInterface::Update every frame while the HUD is visible.
// firstX/y: where the first extension button goes; buttons are 24x24, 27 px apart.
void RiHudUpdateButtons ( int firstX, int y );

// Buttons with an order from RI_HUD_OPS_FIRST up to (not including) RI_HUD_OPS_END are not put on the
// toolbar: they appear in the "Ops" menu, one toolbar button that opens a list above it. Lower orders
// (Save, Redial, Notes) and higher ones (world speed) stay on the bar. The Script Daemon is pinned.
#define RI_HUD_OPS_FIRST  35
#define RI_HUD_OPS_END    90

bool RiHudButtonInOps ( const RiHudButton &button );
bool RiHudOpsIsOpen   ();
void RiHudOpsClose    ();
void RiHudOpsOpen     ();                      // opens the menu on the next frame (the toolbar button does the same)
// Called for every left mouse press (name of the button under the cursor, or NULL): closes the menu,
// and the Tools (software) menu on a press on any other button.
void RiHudOpsMouseDown ( const char *buttonName );
// Runs a registered button's action as if it was clicked (works for buttons inside the Ops menu).
bool RiHudActivate ( const char *name );

// Right edge of the bottom toolbar as of the last update (the mail row stops here).
int RiHudButtonsRight ();

struct RiHudButtonRegistrar
{
    RiHudButtonRegistrar ( const RiHudButton &button ) { RiRegisterHudButton ( button ); }
};

#define RI_REGISTER_HUD_BUTTON(button) \
    static RiHudButtonRegistrar RI_UNIQUE_NAME(ri_hud_) ( button )

#endif
