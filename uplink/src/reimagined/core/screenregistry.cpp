// ReImagined: local- and remote-screen factories (task F0-3). See screenregistry.h.

#include <stddef.h>

#include <vector>

#include "reimagined/core/ids.h"
#include "reimagined/core/screenregistry.h"

template <class Factory>
struct RiScreenEntry
{
    int         key;
    Factory     factory;
    const char *name;
};

template <class Factory>
static const RiScreenEntry<Factory> *FindEntry ( std::vector< RiScreenEntry<Factory> > &list, int key )
{
    for ( size_t i = 0; i < list.size (); ++i )
        if ( list[i].key == key ) return &list[i];
    return NULL;
}

template <class Factory>
static bool AddEntry ( std::vector< RiScreenEntry<Factory> > &list, const char *registry, RiIdKind kind,
                       int key, Factory factory, const char *name )
{

    if ( !name ) name = "?";
    if ( !factory ) {
        RiRegistryReportProblem ( registry, "%d (%s) has no factory", key, name );
        return false;
    }
    if ( RiSlotForId ( kind, key ) < 0 ) {
        RiRegistryReportProblem ( registry, "%d (%s) is outside every reserved range (see reimagined/core/ids.h)", key, name );
        return false;
    }
    const RiScreenEntry<Factory> *existing = FindEntry ( list, key );
    if ( existing ) {
        RiRegistryReportProblem ( registry, "%d registered twice (%s and %s)", key, existing->name, name );
        return false;
    }

    RiScreenEntry<Factory> entry = { key, factory, name };
    list.push_back ( entry );
    return true;

}

static std::vector< RiScreenEntry<RiLocalScreenFactory> > &LocalScreens ()
{
    static std::vector< RiScreenEntry<RiLocalScreenFactory> > list;
    return list;
}

static std::vector< RiScreenEntry<RiRemoteScreenFactory> > &RemoteByOID ()
{
    static std::vector< RiScreenEntry<RiRemoteScreenFactory> > list;
    return list;
}

static std::vector< RiScreenEntry<RiRemoteScreenFactory> > &RemoteByType ()
{
    static std::vector< RiScreenEntry<RiRemoteScreenFactory> > list;
    return list;
}


// --- Local ------------------------------------------------------------------

bool RiRegisterLocalScreen ( int screencode, RiLocalScreenFactory factory, const char *name )
{
    return AddEntry ( LocalScreens (), "localscreens", RI_ID_LOCALSCREEN, screencode, factory, name );
}

bool RiHasLocalScreen ( int screencode )
{
    return FindEntry ( LocalScreens (), screencode ) != NULL;
}

LocalInterfaceScreen *RiCreateLocalScreen ( int screencode, int index )
{
    const RiScreenEntry<RiLocalScreenFactory> *entry = FindEntry ( LocalScreens (), screencode );
    return entry ? entry->factory ( index ) : NULL;
}


// --- Remote -----------------------------------------------------------------

bool RiRegisterRemoteScreenByOID ( int oid, RiRemoteScreenFactory factory, const char *name )
{
    return AddEntry ( RemoteByOID (), "remotescreens(oid)", RI_ID_OID, oid, factory, name );
}

bool RiRegisterRemoteScreenByType ( int screentype, RiRemoteScreenFactory factory, const char *name )
{
    return AddEntry ( RemoteByType (), "remotescreens(type)", RI_ID_REMOTESCREEN, screentype, factory, name );
}

bool RiHasRemoteScreenByOID ( int oid )
{
    return FindEntry ( RemoteByOID (), oid ) != NULL;
}

bool RiHasRemoteScreenByType ( int screentype )
{
    return FindEntry ( RemoteByType (), screentype ) != NULL;
}

RemoteInterfaceScreen *RiCreateRemoteScreenByOID ( int oid )
{
    const RiScreenEntry<RiRemoteScreenFactory> *entry = FindEntry ( RemoteByOID (), oid );
    return entry ? entry->factory () : NULL;
}

RemoteInterfaceScreen *RiCreateRemoteScreenByType ( int screentype )
{
    const RiScreenEntry<RiRemoteScreenFactory> *entry = FindEntry ( RemoteByType (), screentype );
    return entry ? entry->factory () : NULL;
}
