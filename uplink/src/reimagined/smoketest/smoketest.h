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

// Schedule the test steps on the Gci timer. Call after Init_Music, before
// Run_MainMenu. Does nothing if ReSmokeTest_Init returned false.
void ReSmokeTest_Start ();

#endif
