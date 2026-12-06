// ReImagined (C1): the three defensive tools. Rules: reimagined/defense/defenserules.h,
// engine: reimagined/defense/defense_game.h, doc: docs/reimagined/DEFENSE.md.
//
//   Counter_Trace   run during an attack: V1 learns the attacker's kind, V2 their
//                   name, V3 the address of a rival agent's gateway
//   Traffic_Filter  while it runs, a flood costs less bandwidth
//   Gateway_Scan    finds corrupted programs and removes planted files
//
// Each is one small status bar under the top toolbar; click it to close the tool.

#ifdef WIN32
#include <windows.h>
#endif

#include <stdio.h>
#include <string.h>

#include <string>

#include "eclipse.h"
#include "vanbakel.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"

#include "game/game.h"

#include "interface/taskmanager/uplinktask.h"

#include "reimagined/core/toolregistry.h"
#include "reimagined/localization/localization.h"
#include "reimagined/defense/defense_game.h"
#include "reimagined/taskmanager/softwarerules.h"		// ReImagined: V2 scan speed

#include "mmgr.h"

namespace {

class DefenseTool : public UplinkTask
{
protected:
    std::string status;
    int         slot;           // which row the bar sits in

    void BarName ( char *out, size_t size ) { UplinkSnprintf ( out, size, "ri_c1_tool %d", SvbLookupPID ( this ) ); }

    void SetStatus ( const std::string &text )
    {
        if ( text == status ) return;
        status = text;
        char name [48];
        BarName ( name, sizeof ( name ) );
        Button *b = EclGetButton ( name );
        if ( b ) b->SetCaption ( (char *) status.c_str () );
    }

    static void CloseClick ( Button *button )
    {
        int pid = -1;
        if ( sscanf ( button->name, "ri_c1_tool %d", &pid ) == 1 ) SvbRemoveTask ( pid );
    }

public:
    DefenseTool ( int row ) : UplinkTask (), slot ( row ) {}

    virtual const char *Tooltip () = 0;

    void Initialise () {}
    void SetTarget ( UplinkObject *, char *, int ) {}
    void MoveTo ( int, int, int ) {}

    void CreateInterface ()
    {
        if ( IsInterfaceVisible () ) return;
        char name [48];
        BarName ( name, sizeof ( name ) );
        EclRegisterButton ( 330, 20 + slot * 17, 230, 15, (char *) status.c_str (), (char *) Tooltip (), name );
        EclRegisterButtonCallbacks ( name, textbutton_draw, CloseClick, button_click, button_highlight );
    }

    void RemoveInterface ()
    {
        char name [48];
        BarName ( name, sizeof ( name ) );
        EclRemoveButton ( name );
    }

    void ShowInterface ()
    {
        if ( !IsInterfaceVisible () ) CreateInterface ();
        char name [48];
        BarName ( name, sizeof ( name ) );
        EclButtonBringToFront ( name );
    }

    bool IsInterfaceVisible ()
    {
        char name [48];
        BarName ( name, sizeof ( name ) );
        return EclGetButton ( name ) != NULL;
    }
};

// ---- Counter_Trace ------------------------------------------------------------------

class CounterTrace : public DefenseTool
{
public:
    CounterTrace () : DefenseTool ( 0 ) { status = UT ( "reimagined.c1.tool_countertrace_idle", "Counter Trace: nothing to trace" ); }

    const char *Tooltip () { return UT ( "reimagined.c1.tool_countertrace_tip", "Traces whoever is attacking your gateway. Click to close" ); }

    void Tick ( int n )
    {
        if ( !game || !game->IsRunning () ) return;
        int level = RiDefenseCounterTrace ( version, n / 400.0 );
        if ( level < 0 )
            SetStatus ( UT ( "reimagined.c1.tool_countertrace_idle", "Counter Trace: nothing to trace" ) );
        else if ( level >= RiDefCounterTraceLevel ( version ) ) {
            char text [160];
            UtFormat ( text, sizeof ( text ), UT ( "reimagined.c1.tool_countertrace_done", "Counter Trace: {1}" ), RiDefenseAttackerLabel ().c_str () );
            SetStatus ( text );
        }
        else {
            char text [160];
            UtFormat ( text, sizeof ( text ), UT ( "reimagined.c1.tool_countertrace_working", "Counter Trace: tracing... {1}%" ),
                       UtArg ( (int) ( RiDefStateGet ().threat.traceProgress * 100.0 ) ) );
            SetStatus ( text );
        }
    }
};

// ---- Traffic_Filter -----------------------------------------------------------------

class TrafficFilter : public DefenseTool
{
public:
    TrafficFilter () : DefenseTool ( 1 ) { status = UT ( "reimagined.c1.tool_trafficfilter_idle", "Traffic Filter: standing by" ); }

    const char *Tooltip () { return UT ( "reimagined.c1.tool_trafficfilter_tip", "Filters junk traffic during a flood. Click to close" ); }

    void Tick ( int )
    {
        if ( !game || !game->IsRunning () ) return;
        RiDefenseNoteFilterRunning ( version );
        if ( RiDefStateGet ().floodUntil >= 0 )
            SetStatus ( UT ( "reimagined.c1.tool_trafficfilter_active", "Traffic Filter: filtering a flood" ) );
        else
            SetStatus ( UT ( "reimagined.c1.tool_trafficfilter_idle", "Traffic Filter: standing by" ) );
    }
};

// ---- Gateway_Scan -------------------------------------------------------------------

class GatewayScan : public DefenseTool
{
    double progress;
    bool   done;

public:
    GatewayScan () : DefenseTool ( 2 ), progress ( 0.0 ), done ( false ) { status = UT ( "reimagined.c1.tool_gatewayscan_working", "Gateway Scan: scanning..." ); }

    const char *Tooltip () { return UT ( "reimagined.c1.tool_gatewayscan_tip", "Scans your memory banks for damage and planted files. Click to close" ); }

    void Tick ( int n )
    {
        if ( done || !game || !game->IsRunning () ) return;
        progress += n * RiGatewayScanSpeed ( version ) / 300.0;		// ReImagined: V2 scans twice as fast
        if ( progress < 1.0 ) {
            char text [160];
            UtFormat ( text, sizeof ( text ), UT ( "reimagined.c1.tool_gatewayscan_progress", "Gateway Scan: scanning... {1}%" ), UtArg ( (int) ( progress * 100.0 ) ) );
            SetStatus ( text );
            return;
        }
        done = true;
        int found = RiDefenseGatewayScan ();
        if ( version >= 1.99f && RiDefenseFrameStanding () ) {		// ReImagined: V2 also warns about a standing frame
            SetStatus ( UT ( "reimagined.c1.tool_gatewayscan_frame", "Gateway Scan: a planted record stands in your name at the GCD. Remove it." ) );
            return;
        }
        if ( found == 0 )
            SetStatus ( UT ( "reimagined.c1.tool_gatewayscan_clean", "Gateway Scan: clean" ) );
        else {
            char text [160];
            UtFormat ( text, sizeof ( text ), UT ( "reimagined.c1.tool_gatewayscan_found", "Gateway Scan: {1} problem(s), see the Gateway Monitor" ), UtArg ( found ) );
            SetStatus ( text );
        }
    }
};

}

RI_REGISTER_TOOL ( "Counter_Trace",  CounterTrace,  RI_TOOL_NONE );
RI_REGISTER_TOOL ( "Traffic_Filter", TrafficFilter, RI_TOOL_NONE );
RI_REGISTER_TOOL ( "Gateway_Scan",   GatewayScan,   RI_TOOL_NONE );
