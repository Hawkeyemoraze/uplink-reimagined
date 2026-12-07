// ReImagined: F0-4 smoke-test harness.
//
// Drives the real game from inside the process so CI (and developers) get a
// fast "did I break it" signal. Inert unless the command line contains
// --smoketest=<mode>. Modes:
//
//   menu      boot to the login menu, check it rendered, save a screenshot, quit.
//   saveload  menu checks, then: new game -> register an agent through the real
//             registration script -> save (encrypted, real path) -> log out to
//             the menu -> load (real path) -> compare key world facts -> let
//             the loaded game run -> plain save/load twice and require the
//             2nd and 3rd plain saves to be byte-identical.
//
// Other flags:
//   --smoketest-out=<dir>    where screenshots and save dumps go (default: cwd)
//   --smoketest-timeout=<s>  watchdog; fail if not finished in time (default 120)
//
// Exit code: 0 on success, 1 on a failed check, 2 on watchdog timeout.
// Every line it prints starts with "[smoketest]" so CI logs are easy to grep.

#ifndef REIMAGINED_SMOKETEST_H
#define REIMAGINED_SMOKETEST_H

// Parse argv. Returns true if a smoke test was requested. Call after Init_Options.
bool ReSmokeTest_Init ( int argc, char **argv );

// ---- modes added by features ---------------------------------------------------
// A feature registers its own mode from its own file, so this harness is not edited
// again:  RI_REGISTER_SMOKE_MODE ( kMode );  with  --smoketest=<name>.
// The harness boots, makes a new game and registers the agent, then calls
// stage ( 0 ), stage ( 1 ), ... Each call returns the milliseconds to wait before the
// next stage, 0 when the feature is finished (the harness then runs the real save /
// log out / load round trip and calls afterLoad), or a negative number on failure
// with a message in 'error'. A stage may name a screenshot in 'shot'; it is taken
// (after a redraw) before the next stage.
#include <string>

struct RiSmokeMode
{
    const char *name;
    int  (*stage)     ( int stage, std::string &shot, std::string &error );
    bool (*afterLoad) ( std::string &error );                // may be NULL
    bool (*atMenu)    ( std::string &error );                // may be NULL: at the login menu, before the new game
    int  mailOnLoad;                                         // mails the load itself is expected to send (HW old-save refit); usually 0
    bool (*atRegistration) ( std::string &error );           // may be NULL: on the "Create your agent profile" screen, before Done
    // ReImagined: may be NULL (or left out): stages run at the login menu before the new game, like stage() but for the menu screens
    int  (*menuStage) ( int stage, std::string &shot, std::string &error );
};

void RiSmokeRegisterMode ( const RiSmokeMode &mode );
// Writes a "[smoketest] ..." line, for use inside a feature's stages.
void RiSmokeLog ( const char *fmt, ... );
// "" when this is not a smoke-test run, else the mode name ("builtin" for the harness's own modes). Lets a feature
// keep its pop-ups out of other modes' way.
const char *RiSmokeModeName ();
// Where screenshots and logs go (--smoketest-out).
const char *RiSmokeOutDir ();

struct RiSmokeModeRegistrar { RiSmokeModeRegistrar ( const RiSmokeMode &mode ) { RiSmokeRegisterMode ( mode ); } };
#define RI_REGISTER_SMOKE_MODE(mode)  static RiSmokeModeRegistrar ri_smoke_mode_registrar_ ( mode )

// Schedule the test steps on the Gci timer. Call after Init_Music, before
// Run_MainMenu. Does nothing if ReSmokeTest_Init returned false.
void ReSmokeTest_Start ();

#endif
