/*

  ReImagined: local- and remote-screen factories (task F0-3)

  LocalInterface::RunScreen and RemoteInterface::RunScreen keep their
  vanilla switch statements; any screen code they don't know is created
  through these registries, so a new screen never edits localinterface.cpp
  or remoteinterface.cpp.

  Local screens (your gateway's right-hand panel). Code from your reserved
  RI_LOCALSCREEN range. The factory gets the screen index and may return
  NULL to refuse (the local interface then closes, like an invalid email):

      #define SCREEN_RI_NOTEPAD  ( RI_LOCALSCREEN_FIRST(RI_SLOT_A5) + 0 )
      RI_REGISTER_LOCAL_SCREEN ( SCREEN_RI_NOTEPAD, NotepadInterface );

  Its ScreenID() must return the same code. Extension local screens are not
  reopened when a save is loaded (the core save stores SCREEN_NONE for
  them), so a save stays loadable by a build without that feature.

  Remote screens (the computer you're connected to) are chosen by the
  ComputerScreen's OBJECTID, or, for a GenericScreen, by its SCREEN_TYPE:

      // A new ComputerScreen subclass with its own data (and its own OID):
      RI_REGISTER_REMOTE_SCREEN_OID  ( OID_RI_LIGHTSOUTSCREEN, LightsOutScreenInterface );

      // A GenericScreen with a new SCREEN_TYPE from your RI_REMOTESCREEN range:
      #define SCREEN_RI_DNSSCREEN ( RI_REMOTESCREEN_FIRST(RI_SLOT_B1) + 0 )
      RI_REGISTER_REMOTE_SCREEN_TYPE ( SCREEN_RI_DNSSCREEN, DNSScreenInterface );

  */

#ifndef _included_reimagined_screenregistry_h
#define _included_reimagined_screenregistry_h

#include "reimagined/core/registrar.h"

class LocalInterfaceScreen;
class RemoteInterfaceScreen;

typedef LocalInterfaceScreen  *(*RiLocalScreenFactory)  ( int index );
typedef RemoteInterfaceScreen *(*RiRemoteScreenFactory) ();


// --- Local screens ----------------------------------------------------------

bool                  RiRegisterLocalScreen ( int screencode, RiLocalScreenFactory factory, const char *name );
bool                  RiHasLocalScreen      ( int screencode );
LocalInterfaceScreen *RiCreateLocalScreen   ( int screencode, int index );     // NULL: unknown or refused


// --- Remote screens ---------------------------------------------------------

bool                   RiRegisterRemoteScreenByOID  ( int oid,        RiRemoteScreenFactory factory, const char *name );
bool                   RiRegisterRemoteScreenByType ( int screentype, RiRemoteScreenFactory factory, const char *name );
bool                   RiHasRemoteScreenByOID       ( int oid );
bool                   RiHasRemoteScreenByType      ( int screentype );
RemoteInterfaceScreen *RiCreateRemoteScreenByOID    ( int oid );           // NULL when unknown
RemoteInterfaceScreen *RiCreateRemoteScreenByType   ( int screentype );    // NULL when unknown


struct RiLocalScreenRegistrar
{
    RiLocalScreenRegistrar ( int code, RiLocalScreenFactory factory, const char *name )
    {   RiRegisterLocalScreen ( code, factory, name );   }
};

struct RiRemoteScreenRegistrar
{
    RiRemoteScreenRegistrar ( bool byOID, int key, RiRemoteScreenFactory factory, const char *name )
    {
        if ( byOID ) RiRegisterRemoteScreenByOID  ( key, factory, name );
        else         RiRegisterRemoteScreenByType ( key, factory, name );
    }
};

// Factory receives the screen index; use this form to validate it or return NULL.
#define RI_REGISTER_LOCAL_SCREEN_FN(code, fn) \
    static RiLocalScreenRegistrar RI_UNIQUE_NAME(ri_lscreen_) ( code, fn, #fn )

#define RI_REGISTER_LOCAL_SCREEN(code, Class) \
    static RiLocalScreenRegistrar RI_UNIQUE_NAME(ri_lscreen_) ( code, []( int ) -> LocalInterfaceScreen * { return new Class (); }, #Class )

#define RI_REGISTER_REMOTE_SCREEN_OID(oid, Class) \
    static RiRemoteScreenRegistrar RI_UNIQUE_NAME(ri_rscreen_) ( true, oid, []() -> RemoteInterfaceScreen * { return new Class (); }, #Class )

#define RI_REGISTER_REMOTE_SCREEN_TYPE(type, Class) \
    static RiRemoteScreenRegistrar RI_UNIQUE_NAME(ri_rscreen_) ( false, type, []() -> RemoteInterfaceScreen * { return new Class (); }, #Class )

#endif
