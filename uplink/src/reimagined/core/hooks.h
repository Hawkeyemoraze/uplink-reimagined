/*

  ReImagined: small engine hooks for features (added with the Script Daemon, C3-AI).

  Tick       called once per frame from Game::Update while the game is not
             paused, after the world and the interface have updated. For
             features that need to watch the game without being a task or a
             visible screen.

                 static void Daemon_Tick () { ... }
                 RI_REGISTER_TICK ( Daemon_Tick );

  Return key called from the keyboard handler before the remote screen sees
             Return. Return true to consume the key (for example: the mouse
             is over your prompt). Hooks run in registration order; the first
             that returns true wins.

                 static bool Daemon_Return () { ... }
                 RI_REGISTER_RETURN_KEY ( Daemon_Return );

  HUD update called once per frame while the in-game HUD is visible, also
             while the game is paused, right after the HUD toolbar buttons
             are laid out (ZephyrOS shell). Create or move your own HUD
             Eclipse buttons here.

                 static void Zos_HudUpdate () { ... }
                 RI_REGISTER_HUD_UPDATE ( Zos_HudUpdate );

  Player connect  called from Connection::Connect when the player opens a
             connection, after the trace set-up and before the access logs are
             written. Lower "order" runs first; equal orders keep registration
             order. Use a number in your feature's block (see docs/reimagined/
             EXTENDING.md) and never edit world/connection.cpp for this.

                 static void Foo_OnConnect ( Connection *c, Computer *target ) { ... }
                 RI_REGISTER_PLAYER_CONNECT ( Foo_OnConnect, 500 );

  */

#ifndef _included_reimagined_hooks_h
#define _included_reimagined_hooks_h

#include "reimagined/core/registrar.h"

typedef void (*RiTickFn) ();
typedef bool (*RiReturnKeyFn) ();
typedef void (*RiHudUpdateFn) ();

class Connection;
class Computer;
typedef void (*RiPlayerConnectFn) ( Connection *connection, Computer *target );

bool RiRegisterTick      ( RiTickFn fn, const char *name );
bool RiRegisterReturnKey ( RiReturnKeyFn fn, const char *name );
bool RiRegisterHudUpdate ( RiHudUpdateFn fn, const char *name );

bool RiRegisterPlayerConnect ( RiPlayerConnectFn fn, int order, const char *name );

int  RiTickCount ();
void RiRunPlayerConnect ( Connection *connection, Computer *target );   // Connection::Connect
void RiRunTicks ();                 // Game::Update
bool RiDispatchReturnKey ();        // app/opengl.cpp keyboard(); true = consumed
void RiRunHudUpdates ();            // RiHudUpdateButtons (reimagined/core/hudbuttons.cpp)

struct RiTickRegistrar      { RiTickRegistrar      ( RiTickFn fn, const char *name )      { RiRegisterTick ( fn, name ); } };
struct RiReturnKeyRegistrar { RiReturnKeyRegistrar ( RiReturnKeyFn fn, const char *name ) { RiRegisterReturnKey ( fn, name ); } };
struct RiHudUpdateRegistrar { RiHudUpdateRegistrar ( RiHudUpdateFn fn, const char *name ) { RiRegisterHudUpdate ( fn, name ); } };

struct RiPlayerConnectRegistrar { RiPlayerConnectRegistrar ( RiPlayerConnectFn fn, int order, const char *name ) { RiRegisterPlayerConnect ( fn, order, name ); } };

#define RI_REGISTER_PLAYER_CONNECT(fn, order) \
    static RiPlayerConnectRegistrar RI_UNIQUE_NAME(ri_pconn_) ( fn, order, #fn )

#define RI_REGISTER_TICK(fn) \
    static RiTickRegistrar RI_UNIQUE_NAME(ri_tick_) ( fn, #fn )

#define RI_REGISTER_RETURN_KEY(fn) \
    static RiReturnKeyRegistrar RI_UNIQUE_NAME(ri_retkey_) ( fn, #fn )

#define RI_REGISTER_HUD_UPDATE(fn) \
    static RiHudUpdateRegistrar RI_UNIQUE_NAME(ri_hudupd_) ( fn, #fn )

#endif
