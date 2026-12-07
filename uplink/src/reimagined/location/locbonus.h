// ReImagined: starting-location bonuses (data/locbonus/*.json). The agent's gateway city gives a regional
// pay bonus plus one small perk. Nothing is saved: the city comes from the gateway's map position.
#ifndef _included_reimagined_locbonus_h
#define _included_reimagined_locbonus_h

#include <string>

// City of the player's gateway ("" before the location is picked).
std::string RiLocCity ();
// Multiplier for a stat key (difficulty knob, shop_software, shop_hardware, launder_fee); 1.0 = none.
float RiLocMult ( const char *key );
int   RiLocScaleI ( const char *key, int value );
// "Silicon Valley: +10% pay on tech hacks. Software costs 5% less." for a city, "" if it has none.
std::string RiLocBonusText ( const char *city );
// The same in parts, for the on-screen box on the map screen: "Moscow", "+10% pay on ...", "Traces 8% slower". False if none.
bool RiLocBonusParts ( const char *city, std::string &title, std::string &pay, std::string &perk );

#endif
