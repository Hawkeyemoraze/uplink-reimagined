// ReImagined: shared registry helpers (task F0-3). See registrar.h.

#include <stdarg.h>
#include <stdio.h>

#include "reimagined/core/registrar.h"

static int s_problems = 0;

int RiRegistryProblemCount ()
{
    return s_problems;
}

void RiRegistryReportProblem ( const char *registry, const char *fmt, ... )
{

    ++s_problems;

    char buffer [512];
    va_list args;
    va_start ( args, fmt );
    vsnprintf ( buffer, sizeof ( buffer ), fmt, args );
    va_end ( args );

    printf ( "ReImagined registry warning [%s]: %s\n", registry, buffer );

}
