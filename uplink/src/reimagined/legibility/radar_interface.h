// ReImagined (Batch 2, legibility): the Threat Radar. A local screen in the right-hand panel
// (toolbar button "Radar"): one row per active threat with its reason, severity (colour),
// estimated time to consequence where the underlying system knows it, and a click that opens
// the screen where the player can act on it. Rules and rows: legibility_game.h.
// Design: docs/reimagined/LEGIBILITY.md

#ifndef _included_radar_interface_h
#define _included_radar_interface_h

#include <string>
#include <vector>

#include "interface/localinterface/localinterfacescreen.h"

#include "reimagined/legibility/legibility_ids.h"
#include "reimagined/legibility/legrules.h"

class RiRadarScreen : public LocalInterfaceScreen
{
public:
    RiRadarScreen ();
    ~RiRadarScreen ();

    void Create ();
    void Remove ();
    void Update ();
    bool IsVisible ();
    int  ScreenID ();
};

// Smoke screenshot: opens the radar on a made-up busy world (on), then back to the real state (off).
void RiRadarSmokeShowcase ( bool on );

// Self test: shows these rows (not the real state), checks the buttons, clicks every row, closes it.
bool RiRadarScreenSelfTest ( const std::vector<RiRadarRow> &rows, std::string &report );

#endif
