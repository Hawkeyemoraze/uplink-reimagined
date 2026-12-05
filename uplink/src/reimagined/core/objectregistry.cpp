// ReImagined: saved-object factory registry (task F0-3). See objectregistry.h.

#include <stddef.h>

#include <vector>

#include "reimagined/core/ids.h"
#include "reimagined/core/objectregistry.h"

struct RiObjectEntry
{
    int                   oid;
    RiUplinkObjectFactory factory;
    const char           *name;
};

static std::vector<RiObjectEntry> &Entries ()
{
    static std::vector<RiObjectEntry> list;
    return list;
}

static const RiObjectEntry *Find ( int oid )
{
    std::vector<RiObjectEntry> &list = Entries ();
    for ( size_t i = 0; i < list.size (); ++i )
        if ( list[i].oid == oid ) return &list[i];
    return NULL;
}

bool RiRegisterUplinkObject ( int oid, RiUplinkObjectFactory factory, const char *name )
{

    if ( !factory ) {
        RiRegistryReportProblem ( "objects", "OID %d (%s) has no factory", oid, name ? name : "?" );
        return false;
    }
    if ( RiSlotForId ( RI_ID_OID, oid ) < 0 ) {
        RiRegistryReportProblem ( "objects", "OID %d (%s) is outside every reserved range (see reimagined/core/ids.h)",
                                  oid, name ? name : "?" );
        return false;
    }
    const RiObjectEntry *existing = Find ( oid );
    if ( existing ) {
        RiRegistryReportProblem ( "objects", "OID %d registered twice (%s and %s)", oid, existing->name, name ? name : "?" );
        return false;
    }

    RiObjectEntry entry = { oid, factory, name ? name : "?" };
    Entries ().push_back ( entry );
    return true;

}

bool RiHasUplinkObject ( int oid )
{
    return Find ( oid ) != NULL;
}

UplinkObject *RiCreateUplinkObject ( int oid )
{
    const RiObjectEntry *entry = Find ( oid );
    return entry ? entry->factory () : NULL;
}

const char *RiUplinkObjectName ( int oid )
{
    const RiObjectEntry *entry = Find ( oid );
    return entry ? entry->name : NULL;
}
