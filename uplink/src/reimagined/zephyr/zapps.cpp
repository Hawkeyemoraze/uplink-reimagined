// ReImagined (ZephyrOS, phase 1): app registry. See zapps.h.

#include <string.h>

#include <algorithm>
#include <vector>

#include "reimagined/zephyr/zapps.h"
#include "reimagined/zephyr/zlayout.h"

ZMenuEntry ZMenuItem ( const std::string &label, void (*run) ( int ), int arg )
{
    ZMenuEntry e;
    e.label = label;
    e.run = run;
    e.arg = arg;
    return e;
}

static std::vector<ZApp> &Apps ()
{
    static std::vector<ZApp> list;
    return list;
}

static bool OrderLess ( const ZApp &a, const ZApp &b )
{
    if ( a.order != b.order ) return a.order < b.order;
    return strcmp ( a.id, b.id ) < 0;
}

bool ZRegisterApp ( const ZApp &app )
{
    if ( !app.id || !app.id[0] ) {
        RiRegistryReportProblem ( "zephyr", "app without an id" );
        return false;
    }
    if ( !app.name || !app.name[0] || !app.nameKey || !app.nameKey[0] ) {
        RiRegistryReportProblem ( "zephyr", "app '%s' needs a name and a UT key", app.id );
        return false;
    }
    if ( app.icon < 0 || app.icon >= ZOS_ICON_COUNT ) {
        RiRegistryReportProblem ( "zephyr", "app '%s' has an unknown icon %d", app.id, app.icon );
        return false;
    }
    if ( app.accent > 0xFFFFFFu ) {
        RiRegistryReportProblem ( "zephyr", "app '%s' accent is not 0xRRGGBB", app.id );
        return false;
    }
    if ( ZFindApp ( app.id ) ) {
        RiRegistryReportProblem ( "zephyr", "app '%s' registered twice", app.id );
        return false;
    }
    if ( (int) Apps ().size () >= ZOS_DOCK_MAX ) {
        RiRegistryReportProblem ( "zephyr", "app '%s': the dock is full (%d apps)", app.id, ZOS_DOCK_MAX );
        return false;
    }

    std::vector<ZApp> &list = Apps ();
    list.push_back ( app );
    std::stable_sort ( list.begin (), list.end (), OrderLess );
    return true;
}

int ZAppCount ()
{
    return (int) Apps ().size ();
}

const ZApp *ZGetApp ( int index )
{
    if ( index < 0 || index >= (int) Apps ().size () ) return NULL;
    return &Apps () [index];
}

const ZApp *ZFindApp ( const char *id )
{
    if ( !id ) return NULL;
    std::vector<ZApp> &list = Apps ();
    for ( size_t i = 0; i < list.size (); ++i )
        if ( strcmp ( list[i].id, id ) == 0 ) return &list[i];
    return NULL;
}
