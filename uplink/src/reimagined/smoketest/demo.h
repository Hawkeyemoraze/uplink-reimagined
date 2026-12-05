// ReImagined (Batch 6, 6.3): demo / screenshot scripts.
//
//   RI_DEMO=<script>[,<script>...]  tools/ci/smoke-linux.sh build/linux/bin build/smoke demo
//   (no RI_DEMO, or RI_DEMO=all: every script)
//
// The "demo" smoke mode boots, makes a new game, registers the agent, and then plays each named
// script: a small data-driven list of steps { screen, page, seconds, shot }. A step opens the local
// screen through the real interface (LocalInterface::RunScreen, as the toolbar does), lets the
// script's showPage hook pick a page inside it, waits 'seconds', and saves a screenshot named
// "<script>-<shot>.bmp" in the smoke output folder (build/smoke/demo/, converted to PNG by the
// smoke script). The run ends with the harness's real save / log out / load round trip.
//
// A feature adds its own script from its own file, with no edit to the harness:
//
//   static const RiDemoStep kSteps [] = {
//       { SCREEN_RI_MARKET, "trade", 1, "ticket" },       // screen id, page text for showPage, seconds, shot name
//   };
//   static bool Show ( int screen, const char *page, std::string &error ) { return MyShowPage ( page, error ); }
//   static const RiDemoScript kScript = { "my-demo", "what it shows", NULL, Show, kSteps, 1 };
//   RI_REGISTER_DEMO ( kScript );
//
// Docs: docs/reimagined/SMOKE_TESTS.md ("Demo mode").

#ifndef REIMAGINED_SMOKE_DEMO_H
#define REIMAGINED_SMOKE_DEMO_H

#include <string>
#include <vector>

struct RiDemoStep
{
    int         screen;     // a LocalInterface screen id (SCREEN_*); SCREEN_NONE shows no screen
    const char *page;       // handed to showPage; may be NULL
    int         seconds;    // wait before the screenshot (>= 0; at least 0.3 s is always given)
    const char *shot;       // suffix of the file name: "<script>-<shot>.bmp"
};

struct RiDemoScript
{
    const char *name;           // lower case, no spaces: the RI_DEMO value
    const char *description;    // one line, shown by RI_DEMO=list
    bool (*prepare)  ( std::string &error );                                    // optional: once, before the first step (money, files, ...)
    bool (*showPage) ( int screen, const char *page, std::string &error );      // optional: after the screen opened, choose the page
    const RiDemoStep *steps;
    int         numSteps;
};

// Registration. A duplicate or invalid script is reported and ignored.
bool RiRegisterDemoScript ( const RiDemoScript &script );
int  RiDemoScriptCount ();
const RiDemoScript *RiGetDemoScript ( int index );
const RiDemoScript *RiFindDemoScript ( const char *name );

// Splits an RI_DEMO value ("a,b", "all", "") into script names; unknown names go to 'unknown'.
void RiDemoSelect ( const char *value, std::vector<std::string> &names, std::string &unknown );

struct RiDemoRegistrar { RiDemoRegistrar ( const RiDemoScript &script ) { RiRegisterDemoScript ( script ); } };
#define RI_REGISTER_DEMO(script)  static RiDemoRegistrar ri_demo_registrar_ ## script ( script )

#endif
