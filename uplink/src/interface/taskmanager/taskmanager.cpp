
#include "app/app.h"
#include "app/globals.h"
#include "app/opengl.h"

#include "game/game.h"

#include "world/world.h"
#include "world/player.h"
#include "world/computer/securitysystem.h"

// === Include all Task objects here ==========================================

#include "interface/taskmanager/passwordbreaker.h"
#include "interface/taskmanager/dictionaryhacker.h"
#include "interface/taskmanager/tracetracker.h"
#include "interface/taskmanager/filecopier.h"
#include "interface/taskmanager/filedeleter.h"
#include "interface/taskmanager/defrag.h"
#include "interface/taskmanager/logdeleter.h"
#include "interface/taskmanager/logundeleter.h"
#include "interface/taskmanager/logmodifier.h"
#include "interface/taskmanager/decrypter.h"
#include "interface/taskmanager/iplookup.h"
#include "interface/taskmanager/gatewaynuke.h"
#include "interface/taskmanager/motionsensor.h"
#include "interface/taskmanager/proxydisable.h"
#include "interface/taskmanager/firewalldisable.h"
#include "interface/taskmanager/securitybypass.h"
#include "interface/taskmanager/ipprobe.h"
#include "interface/taskmanager/revelation.h"
#include "interface/taskmanager/tutorial.h"
#include "interface/taskmanager/decypher.h"
#include "interface/taskmanager/voiceanalyser.h"
#include "interface/taskmanager/revelationtracker.h"
#include "interface/taskmanager/uplinkagentlist.h"
#include "interface/taskmanager/faith.h"
#include "interface/taskmanager/lanscan.h"
#include "interface/taskmanager/lanprobe.h"
#include "interface/taskmanager/lanspoof.h"
#include "interface/taskmanager/lanforce.h"

// ============================================================================


#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "interface/taskmanager/taskmanager.h"

#include "reimagined/core/toolregistry.h"		// ReImagined: F0-3 tool registry

#include "mmgr.h"


// ReImagined: vanilla tools, formerly the strcmp chain in RunSoftware.
// New tools register from their own .cpp with RI_REGISTER_TOOL.

RI_REGISTER_TOOL      ( "Password_Breaker",   PasswordBreaker,    RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "Dictionary_Hacker",  DictionaryHacker,   RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "Trace_Tracker",      TraceTracker,       RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "File_Copier",        FileCopier,         RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL      ( "File_Deleter",       FileDeleter,        RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL      ( "Defrag",             Defrag,             RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "Log_Deleter",        LogDeleter,         RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL      ( "Log_UnDeleter",      LogUnDeleter,       RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL      ( "Log_Modifier",       LogModifier,        RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL      ( "Decrypter",          Decrypter,          RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL      ( "IP_Lookup",          IPLookup,           RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "Gateway_Nuke",       GatewayNuke,        RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "Motion_Sensor",      MotionSensor,       RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "Proxy_Disable",      ProxyDisable,       RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "Firewall_Disable",   FirewallDisable,    RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "IP_Probe",           IPProbe,            RI_TOOL_NONE );
RI_REGISTER_TOOL_EXPR ( "Proxy_Bypass",       new SecurityBypass ( SECURITY_TYPE_PROXY ),      RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL_EXPR ( "Firewall_Bypass",    new SecurityBypass ( SECURITY_TYPE_FIREWALL ),   RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL_EXPR ( "Encryption_Bypass",  new SecurityBypass ( SECURITY_TYPE_ENCRYPTION ), RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL_EXPR ( "Monitor_Bypass",     new SecurityBypass ( SECURITY_TYPE_MONITOR ),    RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL      ( "Revelation",         Revelation,         RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "Tutorial",           Tutorial,           RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "Decypher",           Decypher,           RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL      ( "Voice_Analyser",     VoiceAnalyser,      RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "Revelation_Tracker", RevelationTracker,  RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL      ( "Uplink_Agent_List",  UplinkAgentList,    RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "Faith",              Faith,              RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "LAN_Scan",           LanScan,            RI_TOOL_NONE );
RI_REGISTER_TOOL      ( "LAN_Probe",          LanProbe,           RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL      ( "LAN_Spoof",          LanSpoof,           RI_TOOL_FOLLOWMOUSE );
RI_REGISTER_TOOL      ( "LAN_Force",          LanForce,           RI_TOOL_FOLLOWMOUSE );


TaskManager::TaskManager ()
{
	
	SvbReset ();

	targetprogram = -1;
	targetprogramreason = 0;
	lasttargetprogram = -1;
	programtarget = NULL;
	lastcycle = 0;

}

TaskManager::~TaskManager ()
{
}


void TaskManager::RunSoftware ( char *name, float version )
{

	// ReImagined: the strcmp chain that was here is now the tool registry
	// (reimagined/core/toolregistry.h). Vanilla tools are registered above.

	const RiToolInfo *tool = RiFindTool ( name );

	if ( !tool ) {
		printf ( "Task Manager warning : Called RunSoftware, name not recognised '%s'\n", name );
		return;
	}

	UplinkTask *task = tool->create ();
	UplinkAssert ( task );
	if ( tool->flags & RI_TOOL_FOLLOWMOUSE ) task->SetFollowMouse ( true );

	// Run the new task

	task->SetVersion ( version );
	int pid = SvbRegisterTask ( name, task );
	SetTargetProgram ( pid );

}


void TaskManager::SetProgramTarget ( UplinkObject *newprogramtarget, char *targetstring, int targetint )
{

	programtarget = newprogramtarget;

	if ( programtarget && (targetprogram != -1) ) {

		// Link the program to the target
		UplinkTask *task = (UplinkTask *) SvbGetTask ( targetprogram );

		if ( task )
			task->SetTarget ( programtarget, targetstring, targetint );

		targetprogramreason = 1;
		lasttargetprogram = targetprogram;
		targetprogram = -1;
		programtarget = NULL;

	}

}

void TaskManager::SetTargetProgram ( int newtargetprogram )
{

	if ( newtargetprogram != -1 )
		targetprogramreason = 0;
	lasttargetprogram = targetprogram;
	targetprogram = newtargetprogram;

}

bool TaskManager::IsTargetProgramLast ( int newtargetprogram )
{

	return ( targetprogramreason != 0 && targetprogram == -1 && newtargetprogram == lasttargetprogram );

}

UplinkTask *TaskManager::GetTargetProgram ()
{

	if ( targetprogram != -1 ) {
		UplinkTask *task = (UplinkTask *) SvbGetTask ( targetprogram );
		return task;
	}
	else 
        return NULL;

}

char *TaskManager::GetTargetProgramName ()
{
    
    if ( targetprogram != -1 ) {
        
        TaskWrapper *tw = SvbGetTaskWrapper ( targetprogram );
        UplinkAssert (tw);

        return tw->name;

    }
    else 
        return NULL;

}

bool TaskManager::Load ( FILE *file )
{
	
	LoadID ( file );
	LoadID_END ( file );

	return true;

}

void TaskManager::Save ( FILE *file )
{

	SaveID ( file );
	SaveID_END ( file );

}

void TaskManager::Print ()
{

	printf ( "Task Manager \n" );

}

void TaskManager::Update ()
{

	int numcyclespersecond = 10;

	//
	// Cycle a few times a second
	//

	int timesincelastcycle = (int) ( EclGetAccurateTime () - lastcycle );

	if ( timesincelastcycle >= 1000 / numcyclespersecond ) {

		int cpuspeed = game->GetWorld ()->GetPlayer ()->gateway.GetCPUSpeed ();
		cpuspeed /= numcyclespersecond;
		
		SvbCycle ( cpuspeed );

		lastcycle = (int) EclGetAccurateTime ();

	}
	
	//
	// Move the current software app to the mouse position
	//

	UplinkTask *task = GetTargetProgram ();
	if ( task && task->followmouse )
		task->MoveTo ( get_mouseX () + 3, get_mouseY (), 0 );

}

char *TaskManager::GetID ()
{

	return "TASKMAN";

}

