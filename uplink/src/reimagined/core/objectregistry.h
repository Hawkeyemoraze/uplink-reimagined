/*

  ReImagined: saved-object factory registry (task F0-3)

  CreateUplinkObject() in app/serialise.cpp rebuilds polymorphic objects
  (LList/BTree/DArray contents, scheduler events, computer screens...) from
  their OBJECTID. Vanilla ids stay in its switch; any id it doesn't know is
  looked up here, so a new saved class never edits serialise.h/.cpp.

  Use an OID from your feature's reserved range (reimagined/core/ids.h):

      #define OID_RI_ROUTE   ( RI_OID_FIRST(RI_SLOT_A4) + 0 )

      class SavedRoute : public UplinkObject { ... int GetOBJECTID () { return OID_RI_ROUTE; } ... };

      RI_REGISTER_UPLINK_OBJECT ( OID_RI_ROUTE, SavedRoute );

  Objects saved with these ids inside *core* structures (e.g. a new
  ComputerScreen subclass added to a Computer) need the feature's code to
  load. Keep feature-only state in a save extension (saveext.h) instead,
  where an unknown block is simply skipped.

  */

#ifndef _included_reimagined_objectregistry_h
#define _included_reimagined_objectregistry_h

#include "reimagined/core/registrar.h"

class UplinkObject;

typedef UplinkObject *(*RiUplinkObjectFactory) ();

bool          RiRegisterUplinkObject ( int oid, RiUplinkObjectFactory factory, const char *name );
bool          RiHasUplinkObject      ( int oid );
UplinkObject *RiCreateUplinkObject   ( int oid );          // NULL when not registered
const char   *RiUplinkObjectName     ( int oid );          // NULL when not registered

struct RiUplinkObjectRegistrar
{
    RiUplinkObjectRegistrar ( int oid, RiUplinkObjectFactory factory, const char *name )
    {
        RiRegisterUplinkObject ( oid, factory, name );
    }
};

#define RI_REGISTER_UPLINK_OBJECT(oid, Class) \
    static RiUplinkObjectRegistrar RI_UNIQUE_NAME(ri_oid_) ( oid, []() -> UplinkObject * { return new Class (); }, #Class )

#endif
