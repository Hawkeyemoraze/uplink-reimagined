/*

  ReImagined: task-manager tool registry (task F0-3)

  TaskManager::RunSoftware ( name, version ) used to map software names to
  task classes with a strcmp chain. It now looks the name up here. The
  vanilla tools are registered at the top of interface/taskmanager/taskmanager.cpp;
  a new tool registers itself from its own .cpp file:

      // interface/taskmanager/dnslookup.cpp   (or reimagined/<feature>/...)
      RI_REGISTER_TOOL ( "DNS_Lookup", DNSLookup, RI_TOOL_NONE );

      // constructor arguments:
      RI_REGISTER_TOOL_EXPR ( "Proxy_Bypass", new SecurityBypass ( SECURITY_TYPE_PROXY ), RI_TOOL_FOLLOWMOUSE );

  The name is the software name as sold and stored in the gateway's memory
  banks (Data::title), e.g. the SOFTWARE_UPGRADES[] names in game/data/data.cpp.
  Names are compared exactly (case-sensitive), as before.

  */

#ifndef _included_reimagined_toolregistry_h
#define _included_reimagined_toolregistry_h

#include "reimagined/core/registrar.h"

class UplinkTask;

#define RI_TOOL_NONE            0
#define RI_TOOL_FOLLOWMOUSE     1       // task->SetFollowMouse ( true ) after creation

typedef UplinkTask *(*RiToolFactory) ();

struct RiToolInfo
{
    const char    *name;
    RiToolFactory  create;
    int            flags;
};

bool              RiRegisterTool ( const char *name, RiToolFactory factory, int flags );
const RiToolInfo *RiFindTool     ( const char *name );     // NULL when unknown
int               RiToolCount    ();
const RiToolInfo *RiGetTool      ( int index );

struct RiToolRegistrar
{
    RiToolRegistrar ( const char *name, RiToolFactory factory, int flags )
    {
        RiRegisterTool ( name, factory, flags );
    }
};

#define RI_REGISTER_TOOL_EXPR(name, expr, flags) \
    static RiToolRegistrar RI_UNIQUE_NAME(ri_tool_) ( name, []() -> UplinkTask * { return expr; }, flags )

#define RI_REGISTER_TOOL(name, Class, flags) \
    RI_REGISTER_TOOL_EXPR ( name, new Class (), flags )

#endif
