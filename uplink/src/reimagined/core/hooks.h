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

  */

#ifndef _included_reimagined_hooks_h
#define _included_reimagined_hooks_h

#include "reimagined/core/registrar.h"

typedef void (*RiTickFn) ();
typedef bool (*RiReturnKeyFn) ();
typedef void (*RiHudUpdateFn) ();

bool RiRegisterTick      ( RiTickFn fn, const char *name );
bool RiRegisterReturnKey ( RiReturnKeyFn fn, const char *name );
bool RiRegisterHudUpdate ( RiHudUpdateFn fn, const char *name );

int  RiTickCount ();
void RiRunTicks ();                 // Game::Update
bool RiDispatchReturnKey ();        // app/opengl.cpp keyboard(); true = consumed
void RiRunHudUpdates ();            // RiHudUpdateButtons (reimagined/core/hudbuttons.cpp)

struct RiTickRegistrar      { RiTickRegistrar      ( RiTickFn fn, const char *name )      { RiRegisterTick ( fn, name ); } };
struct RiReturnKeyRegistrar { RiReturnKeyRegistrar ( RiReturnKeyFn fn, const char *name ) { RiRegisterReturnKey ( fn, name ); } };
struct RiHudUpdateRegistrar { RiHudUpdateRegistrar ( RiHudUpdateFn fn, const char *name ) { RiRegisterHudUpdate ( fn, name ); } };

#define RI_REGISTER_TICK(fn) \
    static RiTickRegistrar RI_UNIQUE_NAME(ri_tick_) ( fn, #fn )

#define RI_REGISTER_RETURN_KEY(fn) \
    static RiReturnKeyRegistrar RI_UNIQUE_NAME(ri_retkey_) ( fn, #fn )

#define RI_REGISTER_HUD_UPDATE(fn) \
    static RiHudUpdateRegistrar RI_UNIQUE_NAME(ri_hudupd_) ( fn, #fn )

#endif
