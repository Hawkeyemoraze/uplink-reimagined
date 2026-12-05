// ReImagined (Batch 6, 6.3): demo / screenshot scripts. See demo.h.

#include "stdafx.h"

#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "app/app.h"
#include "game/game.h"
#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"

#include "reimagined/smoketest/demo.h"
#include "reimagined/smoketest/smoketest.h"

static std::vector<RiDemoScript> &Scripts ()
{
    static std::vector<RiDemoScript> list;      // function-local: safe during static init
    return list;
}

bool RiRegisterDemoScript ( const RiDemoScript &script )
{
    if ( !script.name || !*script.name || !script.steps || script.numSteps < 1 ) {
        fprintf ( stderr, "ReImagined demo: a script needs a name and at least one step\n" );
        return false;
    }
    for ( const char *c = script.name; *c; ++c )
        if ( !( ( *c >= 'a' && *c <= 'z' ) || ( *c >= '0' && *c <= '9' ) || *c == '-' || *c == '_' ) ) {
            fprintf ( stderr, "ReImagined demo: bad script name '%s' (lower case letters, digits, - and _)\n", script.name );
            return false;
        }
    if ( strcmp ( script.name, "all" ) == 0 || RiFindDemoScript ( script.name ) ) {
        fprintf ( stderr, "ReImagined demo: duplicate or reserved script name '%s'\n", script.name );
        return false;
    }
    Scripts ().push_back ( script );
    return true;
}

int RiDemoScriptCount () { return (int) Scripts ().size (); }

const RiDemoScript *RiGetDemoScript ( int index )
{
    if ( index < 0 || index >= RiDemoScriptCount () ) return NULL;
    return &Scripts ()[index];
}

const RiDemoScript *RiFindDemoScript ( const char *name )
{
    if ( !name ) return NULL;
    for ( size_t i = 0; i < Scripts ().size (); ++i )
        if ( strcmp ( Scripts ()[i].name, name ) == 0 ) return &Scripts ()[i];
    return NULL;
}

void RiDemoSelect ( const char *value, std::vector<std::string> &names, std::string &unknown )
{
    names.clear ();
    unknown.clear ();
    std::string v = value ? value : "";
    size_t start = 0;
    while ( start <= v.size () ) {
        size_t comma = v.find ( ',', start );
        std::string item = v.substr ( start, comma == std::string::npos ? std::string::npos : comma - start );
        while ( !item.empty () && ( item [0] == ' ' || item [0] == '\t' ) ) item.erase ( 0, 1 );
        while ( !item.empty () && ( item [item.size () - 1] == ' ' || item [item.size () - 1] == '\t' ) ) item.erase ( item.size () - 1 );
        if ( !item.empty () ) {
            if ( item == "all" ) {
                for ( int i = 0; i < RiDemoScriptCount (); ++i ) names.push_back ( RiGetDemoScript ( i )->name );
            }
            else if ( RiFindDemoScript ( item.c_str () ) ) names.push_back ( item );
            else unknown += ( unknown.empty () ? "" : ", " ) + item;
        }
        if ( comma == std::string::npos ) break;
        start = comma + 1;
    }
    if ( names.empty () && unknown.empty () )
        for ( int i = 0; i < RiDemoScriptCount (); ++i ) names.push_back ( RiGetDemoScript ( i )->name );
}


// ---- the smoke mode ----------------------------------------------------------------------------------------------

namespace {

struct Action { const RiDemoScript *script; int step; };      // step -1: prepare
std::vector<Action> g_program;

int Stage ( int stage, std::string &shot, std::string &error )
{
    if ( stage == 0 ) {
        const char *env = getenv ( "RI_DEMO" );
        std::vector<std::string> names;
        std::string unknown;
        RiDemoSelect ( env, names, unknown );
        if ( !unknown.empty () ) {
            std::string have;
            for ( int i = 0; i < RiDemoScriptCount (); ++i ) have += std::string ( i ? ", " : "" ) + RiGetDemoScript ( i )->name;
            error = "unknown RI_DEMO script(s): " + unknown + " (known: " + have + ")";
            return -1;
        }
        g_program.clear ();
        for ( size_t i = 0; i < names.size (); ++i ) {
            const RiDemoScript *s = RiFindDemoScript ( names [i].c_str () );
            RiSmokeLog ( "demo script %s: %s", s->name, s->description );
            Action a = { s, -1 };
            g_program.push_back ( a );
            for ( int k = 0; k < s->numSteps; ++k ) { a.step = k; g_program.push_back ( a ); }
        }
        if ( g_program.empty () ) { error = "no demo scripts are registered"; return -1; }
        RiSmokeLog ( "demo: %d script(s), %d action(s)", (int) names.size (), (int) g_program.size () );
    }

    LocalInterface *li = game->GetInterface ()->GetLocalInterface ();
    if ( (size_t) stage >= g_program.size () ) {         // the last step's screenshot was taken before this call
        li->RunScreen ( SCREEN_NONE );
        return 0;
    }

    const Action &a = g_program [(size_t) stage];
    if ( a.step < 0 ) {
        li->RunScreen ( SCREEN_NONE );
        if ( a.script->prepare && !a.script->prepare ( error ) ) { error = std::string ( a.script->name ) + " prepare: " + error; return -1; }
        return 300;
    }

    const RiDemoStep &step = a.script->steps [a.step];
    li->RunScreen ( step.screen );
    if ( a.script->showPage && !a.script->showPage ( step.screen, step.page, error ) ) {
        error = std::string ( a.script->name ) + " step " + std::to_string ( a.step ) + ": " + error;
        return -1;
    }
    char name [160];
    snprintf ( name, sizeof ( name ), "%s-%s.bmp", a.script->name, step.shot && *step.shot ? step.shot : std::to_string ( a.step ).c_str () );
    shot = name;
    RiSmokeLog ( "demo %s step %d: screen %d page %s -> %s", a.script->name, a.step, step.screen, step.page ? step.page : "-", name );
    int ms = step.seconds * 1000;
    return ms < 300 ? 300 : ms;
}

const RiSmokeMode kMode = { "demo", Stage, NULL, NULL, 0 };
RI_REGISTER_SMOKE_MODE ( kMode );

} // namespace
