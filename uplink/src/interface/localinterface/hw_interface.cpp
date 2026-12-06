
#ifdef WIN32
#include <windows.h>
#endif

#include <strstream>

#include <GL/gl.h>

#include <GL/glu.h>

#include "eclipse.h"
#include "soundgarden.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/miscutils.h"
#include "app/opengl_interface.h"

#include "game/game.h"

#include "options/options.h"

#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/localinterface/hw_interface.h"
#include "interface/localinterface/hud_interface.h"
#include "interface/remoteinterface/remoteinterface.h"

#include "world/world.h"
#include "world/player.h"

#include "reimagined/localization/localization.h"	// ReImagined (D1-bulk)
#include "reimagined/hardware/hwgame.h"		// ReImagined (HW): modern hardware
#include "mmgr.h"


void HWInterface::TitleClick ( Button *button )
{

	game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE );

}

void HWInterface::ShowGatewayClick ( Button *button )
{

	game->GetInterface ()->GetLocalInterface ()->GetHUD ()->gw.Create ();

}

void HWInterface::MiniTitleDraw ( Button *button, bool highlighted, bool clicked )
{

	SetColour ( "TitleText" );
	GciDrawText ( button->x + 10, button->y + 10, button->caption, HELVETICA_18 );

}

void HWInterface::CreateHWInterface ()
{

	if ( !IsVisibleHWInterface () ) {

		int screenw = app->GetOptions ()->GetOptionValue ("graphics_screenwidth");
		int screenh = app->GetOptions ()->GetOptionValue ("graphics_screenheight");
		//int paneltop = SX(100) + 30;
		int paneltop = (int) ( 100.0 * ( (screenw * PANELSIZE) / 188.0 ) + 30 );
		int panelwidth = (int) ( screenw * PANELSIZE );

		EclRegisterButton ( screenw - panelwidth, paneltop + 3, panelwidth - 7, 15, UT("localint.hw.gateway", "GATEWAY"), UT("localint.hw.remove_the_gateway_screen_tip", "Remove the gateway screen"), "hw_title" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "hw_title", TitleClick );
		
		Gateway *gateway = &(game->GetWorld ()->GetPlayer ()->gateway);

		// Hardware installed

		EclRegisterButton ( screenw - panelwidth + 40, paneltop + 40, 80, 20, UT("localint.hw.hardware", "Hardware"), "", "hw_hardwaretitle" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallbacks ( "hw_hardwaretitle", MiniTitleDraw, NULL, NULL, NULL );

		EclRegisterButton ( screenw - panelwidth, paneltop + 70,  panelwidth - 10, 15, "", "", "hw_cpu" );
		EclRegisterButton ( screenw - panelwidth, paneltop + 85,  panelwidth - 10, 15, "", "", "hw_modem" );
		EclRegisterButton ( screenw - panelwidth, paneltop + 100, panelwidth - 10, 15, "", "", "hw_memory" );

		EclRegisterButtonCallbacks ( "hw_cpu",    text_draw, NULL, NULL, NULL );
		EclRegisterButtonCallbacks ( "hw_modem",  text_draw, NULL, NULL, NULL );
		EclRegisterButtonCallbacks ( "hw_memory", text_draw, NULL, NULL, NULL );

		// Total CPU speed

		char cpustats [64];
		UtFormat ( cpustats, sizeof ( cpustats ), UT("localint.hw.total_cpu_speed_ghz", "Total CPU speed: {1} Ghz"), UtArg ( (int) ( gateway->GetCPUSpeed () ) ) );		// ReImagined (D1-bulk)
		EclRegisterCaptionChange ( "hw_cpu",   (char *) RiHwCpuLine ( panelwidth - 14 ).c_str () );		// ReImagined: shorter form if the panel is narrow (was clipped mid-label)
	
		// Bandwidth

		char bandwidthstats [64];
		UplinkSnprintf ( bandwidthstats, sizeof ( bandwidthstats ), "Bandwidth: %d Gq/s", gateway->GetBandwidth () );
		EclRegisterCaptionChange ( "hw_modem", bandwidthstats );

		// Memory

		char memory [128];
		UtFormat ( memory, sizeof ( memory ), UT("reimagined.hw.panel_storage", "Storage: {1} Gq"), UtArg ( (int) ( gateway->memorysize ) ) );		// ReImagined (D1-bulk)
		EclRegisterCaptionChange ( "hw_memory", memory );

		// Hardware devices

		std::ostrstream hardware;	
		hardware << RiHwPartsText ().c_str ();		// ReImagined (HW): processors, graphics cards, RAM
		hardware << "DEVICES\n";
        LList <char *> *security = gateway->GetSecurity ();
        if ( security->Size () == 0 ) 
            hardware << "None";

        else
            for ( int i = 0; i < security->Size (); ++i ) 
                if ( security->ValidIndex (i) ) 
		            hardware << security->GetData (i) << "\n";
        hardware << '\x0';

		// ReImagined: on a short logical screen (960x540) the hardware lines need more room than SY(150) gives,
		// and the HUD upgrades were drawn on top of them. When they do not fit, close the gaps above the list
		// (35 pixels), start the HUD upgrades right below the last hardware line, and show their heading as a
		// plain line like DEVICES instead of a title.
		int hwLines = 1;
		for ( const char *hwc = hardware.str (); *hwc; ++hwc ) if ( *hwc == '\n' ) ++hwLines;
		hardware.rdbuf()->freeze( 0 );
		int hwListTop = paneltop + 130;
		int hudTop = paneltop + SY(150) + 95;
		bool hwCompact = ( hwListTop + hwLines * 15 + 5 > hudTop );
		if ( hwCompact ) {
			hwListTop -= 35;
			EclGetButton ( "hw_hardwaretitle" )->y -= 18;
			EclGetButton ( "hw_cpu" )->y -= 25;
			EclGetButton ( "hw_modem" )->y -= 25;
			EclGetButton ( "hw_memory" )->y -= 25;
			hudTop = hwListTop + hwLines * 15 + 5;
		}

		EclRegisterButton ( screenw - panelwidth, hwListTop, panelwidth - 10, hwCompact ? hwLines * 15 + 5 : SY(150) + 45, "", "", "hw_hardware" );		// ReImagined (HW): 45 taller for the power lines; the HUD upgrades below move down by as much
		EclRegisterButtonCallbacks ( "hw_hardware", text_draw, NULL, NULL, NULL );
		EclRegisterCaptionChange ( "hw_hardware", hardware.str (), 1000 );
		
		hardware.rdbuf()->freeze( 0 );
		//delete [] hardware.str ();
        delete security;

		// HUD Upgrades installed

		EclRegisterButton ( screenw - panelwidth + 20, hudTop, 80, hwCompact ? 1 : 20, hwCompact ? (char *) "" : UT("localint.hw.hud_upgrades", "HUD Upgrades"), "", "hw_hudupgradestitle" );		// ReImagined (D1-bulk)		// ReImagined (HW): moved down 45
		EclRegisterButtonCallbacks ( "hw_hudupgradestitle", MiniTitleDraw, NULL, NULL, NULL );

		EclRegisterButton ( screenw - panelwidth, hwCompact ? hudTop : hudTop + 20, panelwidth - 10, hwCompact ? 75 : 60, "", "", "hw_hudupgrades" );		// ReImagined (HW): moved down 45
		EclRegisterButtonCallbacks ( "hw_hudupgrades", text_draw, NULL, NULL, NULL );

		std::ostrstream hudupgrades;
		if ( hwCompact ) hudupgrades << "HUD UPGRADES\n";		// ReImagined: see hwCompact above

		if ( !(gateway->HasAnyHUDUpgrade ()) )								hudupgrades << "None\n";
		if ( gateway->HasHUDUpgrade ( HUDUPGRADE_MAPSHOWSTRACE ) )			hudupgrades << "Show trace on map\n";
		if ( gateway->HasHUDUpgrade ( HUDUPGRADE_CONNECTIONANALYSIS ) )		hudupgrades << "Connection analysis\n";
        if ( gateway->HasHUDUpgrade ( HUDUPGRADE_IRCCLIENT ) )              hudupgrades << "IRC Client\n";
        if ( gateway->HasHUDUpgrade ( HUDUPGRADE_LANVIEW ) )                hudupgrades << "LAN View\n";

		hudupgrades << '\x0';

		EclRegisterCaptionChange ( "hw_hudupgrades", hudupgrades.str () );

		hudupgrades.rdbuf()->freeze( 0 );
		//delete [] hudupgrades.str ();

		// View gateway

		//EclRegisterButton ( screenw - panelwidth, paneltop + SY(282), panelwidth - 7, 15, "View Gateway", "Show the layout of your gateway", "hw_showgateway" );
		EclRegisterButton ( screenw - panelwidth, paneltop + ( SY(300) - 15 - 3 ), panelwidth - 7, 15, "View Gateway", "Show the layout of your gateway", "hw_showgateway" );
		EclRegisterButtonCallback ( "hw_showgateway", ShowGatewayClick );

	}
	
}

void HWInterface::RemoveHWInterface ()
{

	if ( IsVisibleHWInterface () ) {

		EclRemoveButton ( "hw_title" );
		
		EclRemoveButton ( "hw_hardwaretitle" );
		
		EclRemoveButton ( "hw_cpu" );
		EclRemoveButton ( "hw_modem" );
		EclRemoveButton ( "hw_memory" );
		EclRemoveButton ( "hw_hardware" );

		EclRemoveButton ( "hw_hudupgradestitle" );
		EclRemoveButton ( "hw_hudupgrades" );

		EclRemoveButton ( "hw_showgateway" );

	}

}

bool HWInterface::IsVisibleHWInterface ()
{

	return ( EclGetButton ( "hw_title" ) != 0 );

}

void HWInterface::Create ()
{
	
	LocalInterfaceScreen::Create ();
	CreateHWInterface ();
	
}

void HWInterface::Update ()
{
}

void HWInterface::Remove ()
{

	LocalInterfaceScreen::Remove ();
	RemoveHWInterface ();	

}

bool HWInterface::IsVisible ()
{

	return IsVisibleHWInterface ();

}

int HWInterface::ScreenID ()
{

	return SCREEN_HW;

}

