// ReImagined: defaults for options a feature adds.
//
// Add an option from your own file, never in options/options.cpp:
//
//     RI_REGISTER_OPTION_DEFAULT ( "game_myfeature", 1, "ReImagined: what it does", true, true );
//
// The strings must be literals (they are kept, not copied). The default is only set when the options file does not
// already hold the option, exactly like the original lines in Options::CreateDefaultOptions, which calls
// RiOptionsCreateDefaults at its end.

#ifndef REIMAGINED_OPTIONDEFAULTS_H
#define REIMAGINED_OPTIONDEFAULTS_H

#include "reimagined/core/registrar.h"

class Options;

bool RiRegisterOptionDefault ( const char *name, int value, const char *tooltip, bool yesorno, bool visible );
void RiOptionsCreateDefaults ( Options *options );     // Options::CreateDefaultOptions

struct RiOptionDefaultRegistrar
{
    RiOptionDefaultRegistrar ( const char *name, int value, const char *tooltip, bool yesorno, bool visible )
    { RiRegisterOptionDefault ( name, value, tooltip, yesorno, visible ); }
};

#define RI_REGISTER_OPTION_DEFAULT(name, value, tooltip, yesorno, visible) \
    static RiOptionDefaultRegistrar RI_UNIQUE_NAME(ri_optdef_) ( name, value, tooltip, yesorno, visible )

#endif
