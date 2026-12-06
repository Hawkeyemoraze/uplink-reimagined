// ReImagined (GW-3): drawing style switches chosen by the current theme.
//
// A theme's theme.txt may contain lines of the form
//
//     Style <key> <value>
//
// Known keys (all optional; anything else is kept but unused):
//
//     buttons   classic | glass     shape of buttons and text boxes
//     glow      0 | 1               soft glow around highlighted glass buttons
//     opacity   10..100             glass fill opacity in percent (default 70)
//     radius    0..12               GW-12: rounded corners on glass buttons and panels, px (default 0)
//     shine     0..100              GW-12: strength of the light line inside the top edge (default 100)
//     backdrop  glow | gradient     GW-12: screen background style (default glow)
//     dots      0 | 1               GW-12: faint dotted world map in the background (default 1)
//     routes    straight | arcs     GW-12: world map route style (default straight)
//     logo      blue | teal         GW-12: tint of the main menu logo (default blue)
//     pills     0..40               GW-13: buttons up to this many px tall are drawn as pills (default 0)
//
// The original theme has no Style lines, so every switch reads as "classic".

#ifndef RI_UI_THEMESTYLE_H
#define RI_UI_THEMESTYLE_H

// Forget every style switch (called before a theme.txt is read).
void RiThemeStyleReset ();

// Reads one theme.txt line. Returns true if it was a Style line (valid or not),
// so the caller does not also treat it as a colour.
bool RiThemeStyleParseLine ( const char *line );

// The value for a key, or NULL when the theme does not set it.
const char *RiThemeStyleGet ( const char *key );

// True when the key is set to this value (case-insensitive).
bool RiThemeStyleIs ( const char *key, const char *value );

// The value as a whole number, or fallback when unset or not a number.
int RiThemeStyleInt ( const char *key, int fallback );

// Shorthands for the switches the renderer checks.
bool RiThemeGlassButtons ();
bool RiThemeGlow ();
bool RiThemeBlur ();              // GW-8: Style blur 1 (needs glass); the graphics_blur option can still turn it off
float RiThemeGlassOpacity ();     // 0.1 .. 1.0
float RiThemeShine ();            // GW-12: 0.0 .. 1.0, top-edge highlight strength

#endif
