// TraceTracker.cpp: implementation of the TraceTracker class.
//
//////////////////////////////////////////////////////////////////////


#ifdef WIN32
#include <windows.h>
#endif

#include <GL/gl.h>

#include <GL/glu.h> /*_glu_extention_library_*/

#include "eclipse.h"
#include "gucci.h" 
#include "vanbakel.h"
#include "soundgarden.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/opengl_interface.h"

#include "options/options.h"

#include "game/game.h"

#include "interface/taskmanager/tracetracker.h"

#include "world/world.h"
#include "world/player.h"
#include "world/vlocation.h"
#include "world/computer/computer.h"

#include "reimagined/localization/localization.h"	// ReImagined (D1-bulk)
#include "reimagined/polish/polish_ui.h"	// ReImagined: P7 world speed
#include "reimagined/pursuit/pursuit_game.h"	// ReImagined: V5 pursuit readout
#include "mmgr.h"


//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////


void TraceTracker::CloseClick ( Button *button )
{

	int pid;
	char bname [64];
	sscanf ( button->name, "%s %d", bname, &pid );

	SvbRemoveTask ( pid );

}

void TraceTracker::TraceDraw ( Button *button, bool highlighted, bool clicked )
{

    UplinkAssert (button);

    //
    // Get the task
    //

	int pid;
	char bname [64];
	sscanf ( button->name, "%s %d", bname, &pid );
    TraceTracker *thistask = (TraceTracker *) SvbGetTask (pid);
    UplinkAssert (thistask);

    //
    // Work out the brightness
    //

    float brightness = 0.0;
       
    if ( game->GetWorld ()->GetPlayer ()->connection.TraceInProgress () ) {

        if ( thistask->beepdelay < 100 )
            brightness = 0.8f;

        else {
            int timeoflastbeep = thistask->nextbeep - thistask->beepdelay;
            int timepassedsincelastbeep = (int) ( EclGetAccurateTime () - timeoflastbeep );
            brightness = 0.7f * (((float) timepassedsincelastbeep) / (float) thistask->beepdelay);
        }

    }
    else
        brightness = 0.0f;

    //
	// Draw the button
    //

	int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	glScissor ( button->x, screenheight - (button->y + button->height), button->width, button->height );	
	glEnable ( GL_SCISSOR_TEST );
	
	glBegin ( GL_QUADS );

		glColor4f ( brightness, brightness, 0.7f, 0.5f );
		glVertex2i ( button->x, button->y + button->height );

		glColor4f ( brightness, brightness, 0.4f, 0.5f );
		glVertex2i ( button->x, button->y );

		glColor4f ( brightness, brightness, 0.7f, 0.5f );
		glVertex2i ( button->x + button->width, button->y );

		glColor4f ( brightness, brightness, 0.4f, 0.5f );
		glVertex2i ( button->x + button->width, button->y + button->height );

	glEnd ();

	//
    // Draw the text
    //

	int xpos = (button->x + button->width  / 2) - ( GciTextWidth ( button->caption ) / 2 );
	int ypos = (button->y + button->height / 2) + 2;

	if ( highlighted || clicked )	glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
	else							glColor4f ( 1.0f, 1.0f, 1.0f, ALPHA );    
    GciDrawText ( xpos, ypos, button->caption );

	glDisable ( GL_SCISSOR_TEST );

}

void TraceTracker::AudioDraw ( Button *button, bool highlighted, bool clicked )
{

	int pid;
	char bname [64];
	sscanf ( button->name, "%s %d", bname, &pid );
    TraceTracker *thistask = (TraceTracker *) SvbGetTask (pid);
    UplinkAssert (thistask);

    if ( thistask->audioon )
        imagebutton_draw ( button, false, false );

    else
        imagebutton_draw ( button, true, true );

}

void TraceTracker::AudioClick ( Button *button )
{

	int pid;
	char bname [64];
	sscanf ( button->name, "%s %d", bname, &pid );
    TraceTracker *thistask = (TraceTracker *) SvbGetTask (pid);
    UplinkAssert (thistask);

    thistask->audioon = !thistask->audioon;

    char audioname [64];
    UplinkSnprintf ( audioname, sizeof ( audioname ), "tracetracker_audio %d", pid );

    if ( thistask->audioon )
        button_assignbitmaps ( audioname, "software/audioon.tif", "software/audioon_h.tif", "software/audioon_c.tif" );

    else
        button_assignbitmaps ( audioname, "software/audiooff.tif", "software/audiooff_h.tif", "software/audiooff_c.tif" );

}

TraceTracker::TraceTracker() : UplinkTask ()
{

    x = 0;
    y = 0;
    traceprogress = -1;
    traceestimate = -1;
    nextbeep = -1;
    beepdelay = -1;
    audioon = true;
	lastupdate = 0;
    
}

TraceTracker::~TraceTracker()
{

}

void TraceTracker::Initialise ()
{
}

void TraceTracker::MoveTo ( int x, int y, int time_ms )
{
	
	if ( IsInterfaceVisible () ) {

		int pid = SvbLookupPID ( this );

		char displayname [64];
		char closename [64];
		char audioname [64];

		UplinkSnprintf ( displayname, sizeof ( displayname ), "tracetracker_display %d", pid );
		UplinkSnprintf ( closename, sizeof ( closename ), "tracetracker_close %d", pid );
        UplinkSnprintf ( audioname, sizeof ( audioname ), "tracetracker_audio %d", pid );

		EclRegisterMovement ( displayname, x, y, time_ms );
		EclRegisterMovement ( closename, x + 100, y, time_ms );
        EclRegisterMovement ( audioname, x - 20, y, time_ms );

	}

}

void TraceTracker::Tick ( int n )
{

	if ( IsInterfaceVisible () ) {

		int pid = SvbLookupPID ( this );
		char displayname [64];
		UplinkSnprintf ( displayname, sizeof ( displayname ), "tracetracker_display %d", pid );

		Button *button = EclGetButton ( displayname );
		UplinkAssert ( button );

        Connection *connection = game->GetWorld ()->GetPlayer ()->GetConnection ();

        //
        // Calculate our best guess for the trace time
        //

        if ( connection->TraceInProgress () && 
             connection->traceprogress != traceprogress ) {

            int timeremaining = game->GetWorld ()->GetPlayer ()->TimeRemaining ();

            traceestimate = (int) ( EclGetAccurateTime () + timeremaining * 1000 / RiWorldSpeedFactor () );		// ReImagined: P7, trace time is game time; at 2x it passes in half the real time
            traceprogress = connection->traceprogress;

        }

        //
        // deal with the bleeping
        //

        if ( connection->TraceInProgress () ) {

            if ( EclGetAccurateTime () >= nextbeep ) {

                if ( audioon )
                    SgPlaySound ( RsArchiveFileOpen ( "sounds/tracebleep.wav" ), "sounds/tracebleep.wav" );
                
                int timeremaining = (int) ( traceestimate - EclGetAccurateTime () );
                beepdelay = (int) ( (float) timeremaining / 20.0 );
                nextbeep = (int) ( EclGetAccurateTime () + beepdelay );

            }

		    char displayname [64];
		    UplinkSnprintf ( displayname, sizeof ( displayname ), "tracetracker_display %d", pid );
		    EclDirtyButton ( displayname );

        }

		if ( connection->Traced () ) {

			button->SetCaption ( UT("taskmgr.tracetracker.traced", "Traced") );		// ReImagined (D1-bulk)

		}
		else if ( connection->TraceInProgress () &&
				  connection->traceprogress > 0 ) {
			
			int timesincelastupdate = (int) ( EclGetAccurateTime () - lastupdate );

			if ( timesincelastupdate >= 500 ) {

				if ( version == 1.0 ) {

					if ( connection->traceprogress >= connection->GetSize () - 2 ) 
						button->SetCaption ( UT("taskmgr.tracetracker.trace_imminent", "Trace Imminent") );
					
					else
						button->SetCaption ( UT("taskmgr.tracetracker.in_progress", "In progress") );

				}
				else if ( version == 2.0 ) {

					int percent = (int) ( 100 * (float) connection->traceprogress / (float) (connection->GetSize () - 1) );
					char caption [128];
					UtFormat ( caption, sizeof ( caption ), UT("taskmgr.tracetracker.trace", "Trace: {1}%"), UtArg ( (int) ( percent ) ) );
					button->SetCaption ( caption );		

				}
				else if ( version == 3.0 ) {

					int timeremaining = game->GetWorld ()->GetPlayer ()->TimeRemaining ();

					char caption [128];
					UtFormat ( caption, sizeof ( caption ), UT("taskmgr.tracetracker.trace_secs", "Trace: {1} secs"), UtArg ( (int) ( timeremaining ) ) );
					button->SetCaption ( caption );		
					
				}
				else if ( version >= 4.0 ) {		// ReImagined: V5 adds compromised hops and the target response

					int timeremaining = game->GetWorld ()->GetPlayer ()->TimeRemaining ();

					int accuratetimeremaining = (int) ( (traceestimate - EclGetAccurateTime ()) / 1000 );
					if ( accuratetimeremaining < 0 ) accuratetimeremaining = 0;
					char caption [128];
					UtFormat ( caption, sizeof ( caption ), UT("taskmgr.tracetracker.trace_s", "Trace: {1}s ({2})"), UtArg ( (int) ( timeremaining ) ), UtArg ( (int) ( accuratetimeremaining ) ) );
					if ( version >= 5.0 ) {		// ReImagined: V5
						int comp = 0;
						for ( int h = 0; h < connection->vlocations.Size (); ++h )
							if ( RiPursuitIsCompromised ( connection->vlocations.GetData ( h ) ) ) ++comp;
						char extra [64];
						UplinkSnprintf ( extra, sizeof ( extra ), " C%d%s", comp, RiPursuitLastResponse () != 0 ? " R!" : "" );
						UplinkStrncat ( caption, sizeof ( caption ), extra );
					}
					button->SetCaption ( caption );

				}
				else {

					printf ( "TraceTracker WARNING : Unrecognised version number\n ");

				}

				lastupdate = (int) EclGetAccurateTime ();

			}


		}
		else if ( connection->TraceInProgress () &&
				  connection->traceprogress == 0 ) {

			button->SetCaption ( UT("taskmgr.tracetracker.trace_begun", "Trace begun") );			

		}
		else {

			button->SetCaption ( UT("taskmgr.tracetracker.no_traces", "No Traces") );

		}

	}

}
	
void TraceTracker::CreateInterface ()
{

	if ( !IsInterfaceVisible () ) {

		int pid = SvbLookupPID ( this );

		char displayname [64];
		char closename [64];
        char audioname [64];
		
		UplinkSnprintf ( displayname, sizeof ( displayname ), "tracetracker_display %d", pid );
		UplinkSnprintf ( closename, sizeof ( closename ), "tracetracker_close %d", pid );
        UplinkSnprintf ( audioname, sizeof ( audioname ), "tracetracker_audio %d", pid );

		EclRegisterButton ( 25, 300, 100, 13, UT("taskmgr.tracetracker.trace_tracker", "Trace Tracker"), UT("taskmgr.tracetracker.trace_tracker", "Trace Tracker"), displayname );
		EclRegisterButtonCallbacks ( displayname, TraceDraw, NULL, NULL, NULL );

		EclRegisterButton ( 125, 300, 13, 13, "", UT("taskmgr.tracetracker.close_the_tracetracker_tip", "Close the TraceTracker"), closename );		
		button_assignbitmaps ( closename, "close.tif", "close_h.tif", "close_c.tif" );
		EclRegisterButtonCallback ( closename, CloseClick );
		
        EclRegisterButton ( 5, 300, 20, 13, "", UT("taskmgr.tracetracker.toggle_audio_beeps_tip", "Toggle audio beeps"), audioname );		// ReImagined (D1-bulk)
        button_assignbitmaps ( audioname, "software/audioon.tif", "software/audioon_h.tif", "software/audioon_c.tif" );
        EclRegisterButtonCallbacks ( audioname, AudioDraw, AudioClick, button_click, button_highlight );
        
        int screenW = app->GetOptions ()->GetOptionValue( "graphics_screenwidth" );
        int screenH = app->GetOptions ()->GetOptionValue( "graphics_screenheight" );

		MoveTo ( screenW - 115, screenH - 15, 500 );

	}

}

void TraceTracker::RemoveInterface ()
{

	if ( IsInterfaceVisible () ) {

		int pid = SvbLookupPID ( this );

		char displayname [64];
		char closename [64];
        char audioname [64];
		
		UplinkSnprintf ( displayname, sizeof ( displayname ), "tracetracker_display %d", pid );
		UplinkSnprintf ( closename, sizeof ( closename ), "tracetracker_close %d", pid );
        UplinkSnprintf ( audioname, sizeof ( audioname ), "tracetracker_audio %d", pid );

		EclRemoveButton ( displayname );		
		EclRemoveButton ( closename );
        EclRemoveButton ( audioname );

	}

}

void TraceTracker::ShowInterface ()
{

	if ( !IsInterfaceVisible () ) CreateInterface ();

	int pid = SvbLookupPID ( this );

	char displayname [64];
	char closename [64];
    char audioname [64];
	
	UplinkSnprintf ( displayname, sizeof ( displayname ), "tracetracker_display %d", pid );
	UplinkSnprintf ( closename, sizeof ( closename ), "tracetracker_close %d", pid );
    UplinkSnprintf ( audioname, sizeof ( audioname ), "tracetracker_audio %d", pid );

	EclButtonBringToFront ( displayname );		
	EclButtonBringToFront ( closename );
    EclButtonBringToFront ( audioname );

}

bool TraceTracker::IsInterfaceVisible ()
{

	int pid = SvbLookupPID ( this );
	char displayname [64];		
	UplinkSnprintf ( displayname, sizeof ( displayname ), "tracetracker_display %d", pid );

	return ( EclGetButton ( displayname ) != NULL );

}
