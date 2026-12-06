// ReImagined: tick and Return-key hooks. See hooks.h.

#include <stddef.h>

#include <vector>

#include "reimagined/core/hooks.h"

static std::vector<RiTickFn> &Ticks ()
{
    static std::vector<RiTickFn> list;
    return list;
}

static std::vector<RiReturnKeyFn> &ReturnKeys ()
{
    static std::vector<RiReturnKeyFn> list;
    return list;
}

static std::vector<RiHudUpdateFn> &HudUpdates ()
{
    static std::vector<RiHudUpdateFn> list;
    return list;
}

bool RiRegisterTick ( RiTickFn fn, const char *name )
{
    if ( !fn ) {
        RiRegistryReportProblem ( "hooks", "tick '%s' has no function", name ? name : "(null)" );
        return false;
    }
    for ( size_t i = 0; i < Ticks ().size (); ++i )
        if ( Ticks () [i] == fn ) {
            RiRegistryReportProblem ( "hooks", "tick '%s' registered twice", name ? name : "(null)" );
            return false;
        }
    Ticks ().push_back ( fn );
    return true;
}

bool RiRegisterReturnKey ( RiReturnKeyFn fn, const char *name )
{
    if ( !fn ) {
        RiRegistryReportProblem ( "hooks", "return-key hook '%s' has no function", name ? name : "(null)" );
        return false;
    }
    for ( size_t i = 0; i < ReturnKeys ().size (); ++i )
        if ( ReturnKeys () [i] == fn ) {
            RiRegistryReportProblem ( "hooks", "return-key hook '%s' registered twice", name ? name : "(null)" );
            return false;
        }
    ReturnKeys ().push_back ( fn );
    return true;
}

bool RiRegisterHudUpdate ( RiHudUpdateFn fn, const char *name )
{
    if ( !fn ) {
        RiRegistryReportProblem ( "hooks", "HUD update '%s' has no function", name ? name : "(null)" );
        return false;
    }
    for ( size_t i = 0; i < HudUpdates ().size (); ++i )
        if ( HudUpdates () [i] == fn ) {
            RiRegistryReportProblem ( "hooks", "HUD update '%s' registered twice", name ? name : "(null)" );
            return false;
        }
    HudUpdates ().push_back ( fn );
    return true;
}

void RiRunHudUpdates ()
{
    std::vector<RiHudUpdateFn> &list = HudUpdates ();
    for ( size_t i = 0; i < list.size (); ++i ) list [i] ();
}

int RiTickCount () { return (int) Ticks ().size (); }

void RiRunTicks ()
{
    std::vector<RiTickFn> &list = Ticks ();
    for ( size_t i = 0; i < list.size (); ++i ) list [i] ();
}

bool RiDispatchReturnKey ()
{
    std::vector<RiReturnKeyFn> &list = ReturnKeys ();
    for ( size_t i = 0; i < list.size (); ++i )
        if ( list [i] () ) return true;
    return false;
}
