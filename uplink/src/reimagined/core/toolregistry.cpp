// ReImagined: task-manager tool registry (task F0-3). See toolregistry.h.

#include <stddef.h>
#include <string.h>

#include <vector>

#include "reimagined/core/toolregistry.h"

static std::vector<RiToolInfo> &Tools ()
{
    static std::vector<RiToolInfo> list;
    return list;
}

bool RiRegisterTool ( const char *name, RiToolFactory factory, int flags )
{

    if ( !name || !name[0] || !factory ) {
        RiRegistryReportProblem ( "tools", "tool '%s' needs a name and a factory", name ? name : "(null)" );
        return false;
    }
    if ( RiFindTool ( name ) ) {
        RiRegistryReportProblem ( "tools", "tool '%s' registered twice, second registration ignored", name );
        return false;
    }

    RiToolInfo info = { name, factory, flags };
    Tools ().push_back ( info );
    return true;

}

const RiToolInfo *RiFindTool ( const char *name )
{

    if ( !name ) return NULL;
    std::vector<RiToolInfo> &list = Tools ();
    for ( size_t i = 0; i < list.size (); ++i )
        if ( strcmp ( list[i].name, name ) == 0 ) return &list[i];
    return NULL;

}

int RiToolCount ()
{
    return (int) Tools ().size ();
}

const RiToolInfo *RiGetTool ( int index )
{
    if ( index < 0 || index >= RiToolCount () ) return NULL;
    return &Tools ()[index];
}
