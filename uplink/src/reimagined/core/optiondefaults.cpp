// ReImagined: option defaults. See optiondefaults.h.
//
// The game's own options stay in Options::CreateDefaultOptions (options/options.cpp). Defaults that ReImagined features
// added used to be spelled out there, one line per feature, which made options.cpp the most edited original file.
// They live here now. Options are looked up by name, so the order of the lines does not matter.

#include "stdafx.h"

#include <string>
#include <vector>

#include "options/options.h"
#include "reimagined/core/optiondefaults.h"

namespace {

struct OptionDefault
{
    const char *name;
    int         value;
    const char *tooltip;
    bool        yesorno;
    bool        visible;
};

// Built-in ReImagined options (moved verbatim from options.cpp).
const OptionDefault kBuiltin [] = {
    { "game_hardcore", 0, "ReImagined: new agents are created in Hardcore mode (permadeath)", false, false },   // ReImagined: A3
    { "game_difficulty", 1, "ReImagined: difficulty of new agents (position in the list on the login screen, 1 = Agent)", false, false },   // ReImagined: C6
    { "game_story_delay_days", 0, "ReImagined: the main plot (Revelation) runs this many days later (0 to 365)", false, true },   // ReImagined: B3
    { "game_c5_classic_story", 1, "ReImagined: new agents get puzzle hacks in the ARC Infiltration and Darwin missions", true, true },   // ReImagined: C5
    { "game_cheat_menu", 0, "ReImagined: enable the cheat / debug menu (F1). An agent that uses it is flagged and earns no achievements", true, true },   // ReImagined: cheats
    { "game_world_digest", 1, "ReImagined: send a short daily mail about what changed in the world (new agents; each agent can switch it on the Threat Radar)", true, true },   // ReImagined: Batch 2 legibility
#ifdef WIN32
    { "graphics_d3d11", 1, "Draw with Direct3D 11: smooth with overlays, alt-tab and the volume pop-up. 0 = OpenGL. Needs a restart.", true, true },
#endif
    { "graphics_uiscale", 0, "Size of the interface in percent (200 = double size). 0 picks a readable size for your display.", false, true },
    { "graphics_integerscale", 0, "Only enlarge the interface by whole multiples, which keeps every pixel sharp", true, true },
    { "graphics_smoothtext", 1, "Draw text with smooth (antialiased) edges. 0 uses the original sharp pixel font.", true, true },
    { "graphics_textsize", 100, "Size of text in percent, 85 to 150. Above about 120 some text may not fit its box.", true, true },
    { "graphics_textshadow", 1, "Draw a soft shadow under text so it stays readable on see-through panels. 0 turns it off.", true, true },
    { "graphics_sharpscale", 1, "Draw an enlarged interface at full resolution so text and lines stay sharp. 0 enlarges the original-size picture.", true, true },
    { "graphics_blur", 1, "Blur what is behind see-through panels in themes that ask for it (frosted glass). 0 draws them more solid instead.", true, true },   // ReImagined (GW-8)
    { "graphics_dpiaware", 1, "Never make the interface smaller than the display scale of your system (when uiscale is 0)", true, true },
    { "graphics_menuslide", 0, "Options screens slide into place (the original animation)", true, true },
};

std::vector<OptionDefault> &Registered ()
{
    static std::vector<OptionDefault> list;
    return list;
}

void Apply ( Options *options, const OptionDefault &d )
{
    // Options takes char * for historical reasons; it copies what it is given.
    char *name = const_cast<char *> ( d.name );
    if ( !options->GetOption ( name ) )
        options->SetOptionValue ( name, d.value, const_cast<char *> ( d.tooltip ), d.yesorno, d.visible );
}

} // namespace

bool RiRegisterOptionDefault ( const char *name, int value, const char *tooltip, bool yesorno, bool visible )
{
    if ( !name || !*name ) return false;
    std::vector<OptionDefault> &list = Registered ();
    for ( size_t i = 0; i < list.size (); ++i )
        if ( strcmp ( list [i].name, name ) == 0 ) return false;
    OptionDefault d = { name, value, tooltip ? tooltip : "z", yesorno, visible };
    list.push_back ( d );
    return true;
}

void RiOptionsCreateDefaults ( Options *options )
{
    if ( !options ) return;
    for ( size_t i = 0; i < sizeof ( kBuiltin ) / sizeof ( kBuiltin [0] ); ++i ) Apply ( options, kBuiltin [i] );
    for ( size_t i = 0; i < Registered ().size (); ++i ) Apply ( options, Registered () [i] );
}
