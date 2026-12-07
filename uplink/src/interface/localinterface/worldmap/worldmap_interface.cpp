
#ifdef WIN32
#include <windows.h> 
#endif

#include <GL/gl.h>

#include <GL/glu.h>

#include <math.h>

#include "gucci.h"
#include "vanbakel.h"
#include "soundgarden.h"
#include "redshirt.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/serialise.h"
#include "app/opengl.h"
#include "app/opengl_interface.h"

#include "game/game.h"
#include "game/data/data.h"

#include "world/world.h"

#include "interface/interface.h"
#include "interface/localinterface/localinterface.h"
#include "interface/localinterface/hud_interface.h"
#include "interface/localinterface/worldmap/worldmap_layout.h"
#include "interface/localinterface/worldmap/worldmap_interface.h"
#include "interface/localinterface/worldmap/rectangle.h"
#include "interface/localinterface/phonedialler.h"
#include "interface/remoteinterface/remoteinterface.h"

#include "world/player.h"
#include "world/computer/computer.h"

#include "options/options.h"

#include "reimagined/routes/routes_game.h"   // ReImagined: A4
#include "reimagined/routes/routes.h"        // ReImagined: A12 route overlay
#include "reimagined/bounce/bounce_game.h"   // ReImagined: bounce knowledge check
#include "reimagined/worldmap/worldmap_hd.h"  // ReImagined: D3 hi-res map
#include "reimagined/ui/themedraw.h"   // ReImagined (GW-10)
#include "reimagined/ui/themepalette.h"   // ReImagined (GW-12)
#include "reimagined/localization/localization.h"	// ReImagined (D1-bulk)
#include "mmgr.h"


static int stippleindex = 0;
static int STIPPLE []  = { 0x1111,        //        0001000100010001
                           0x1111,        //        0001000100010001
                           0x2222,        //        0010001000100010
                           0x2222,        //        0010001000100010
                           0x4444,        //        0100010001000100
                           0x4444,        //        0100010001000100
                           0x8888,        //        1000100010001000
                           0x8888 };      //        1000100010001000

static int lastupdateaccess = 0;
static int lastupdate = 0;
static int scrollupdate = 0;

static float revelationColour = 1.0f;

int WorldMapInterface::stipplepattern = STIPPLE [0];

float WorldMapInterface::scrollX = 0.0f;
float WorldMapInterface::scrollY = 0.0f;
float WorldMapInterface::zoom = 1.0f;

#define MAXZOOM 8.0f      // ReImagined (A12): was 4, hi-res maps (D3) hold the extra detail

// ReImagined (D3): which large map texture is uploaded; reloaded when the file name changes
static char largeMapLoaded [128] = "";
bool largeMapReload = false;     // ReImagined: not static, worldmap_draw.cpp reads it

// ReImagined (A12): route overlay and drag-to-pan state
bool WorldMapInterface::showroutes = true;
bool WorldMapInterface::dragging = false;
int  WorldMapInterface::dragX = 0;
int  WorldMapInterface::dragY = 0;


void WorldMapInterface::CycleStipplePattern ()
{

    ++stippleindex;
    if ( stippleindex > 7 ) stippleindex = 0;

    stipplepattern = STIPPLE [stippleindex];

}

void WorldMapInterface::FullScreenClick ( Button *button )
{

	game->GetInterface ()->GetLocalInterface ()->RunScreen ( SCREEN_NONE );
	CreateWorldMapInterface ( WORLDMAP_LARGE );

}

void WorldMapInterface::LocationClick ( Button *button )
{

    if ( !game->GetWorld ()->GetPlayer ()->GetConnection ()->Connected () ) {
        
        char ip [SIZE_VLOCATION_IP];

		if ( strncmp ( button->name, "worldmaptempcon", sizeof("worldmaptempcon") - 1 ) == 0 ) {
			strncpy ( ip, button->caption, SIZE_VLOCATION_IP );
			ip [ SIZE_VLOCATION_IP - 1 ] = '\0';
		}
		else {
			//int index;
			//sscanf ( button->name, "worldmap %s %d", ip, &index );
			sscanf ( button->name, "worldmap %s", ip );
		}

        game->GetWorld ()->GetPlayer ()->GetConnection ()->AddOrRemoveVLocation ( ip );
        //game->GetWorld ()->GetPlayer ()->GetConnection ()->AddVLocation ( ip );

        SgPlaySound ( RsArchiveFileOpen ("sounds/addlink.wav"), "sounds/addlink.wav", false );

    }
    else {

        EclRegisterCaptionChange ( "worldmap_texthelp", UT("localint.worldmap.you_cannot_modify_an_existing", "You cannot modify an existing connection. Disconnect first.") );

    }

}

void WorldMapInterface::ConnectClick ( Button *button )
{

    if ( game->GetWorld ()->GetPlayer ()->IsConnected () ) {

        // Disconnect

		bool mapmaximised = (IsVisibleWorldMapInterface () == WORLDMAP_LARGE);

        game->GetWorld ()->GetPlayer ()->GetConnection ()->Disconnect ();
        game->GetWorld ()->GetPlayer ()->GetConnection ()->Reset ();

        game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();
        game->GetInterface ()->GetRemoteInterface ()->RunScreen ( 1 );        

        if ( mapmaximised ) {
			// Re-build the large map 
			// as it is now covered by the new remote interface
			RemoveWorldMapInterface ();
			CreateWorldMapInterface ( WORLDMAP_LARGE );
		}

    }
    else {

        if ( IsVisibleWorldMapInterface () == WORLDMAP_LARGE ) {

            // ReImagined (bounce): every bounce must be known well enough, and online
            {
                std::string bounceerr;
                if ( !RiBounceCheckPlayerRoute ( bounceerr ) ) {
                    EclRegisterCaptionChange ( "worldmap_texthelp", (char *) bounceerr.c_str () );
                    create_msgbox ( (char *) UT("reimagined.bounce.title", "Bounce route"), (char *) bounceerr.c_str () );
                    return;
                }
            }

            // Connect

            CreateWorldMapInterface ( WORLDMAP_SMALL );

			PhoneDialler *pd = new PhoneDialler ();
            pd->DialNumber ( 100, 100, game->GetWorld ()->GetPlayer ()->GetConnection ()->GetTarget (), 3 );    

        }

    }

}

void WorldMapInterface::AfterPhoneDialler ( char *ip, char *info )
{

    game->GetWorld ()->GetPlayer ()->GetConnection ()->Connect ();
    game->GetInterface ()->GetRemoteInterface ()->RunNewLocation ();

}

void WorldMapInterface::ConnectMouseMove ( Button *button )
{

    if ( game->GetWorld ()->GetPlayer ()->IsConnected () || 
         IsVisibleWorldMapInterface () == WORLDMAP_LARGE ) {

        if ( game->GetWorld ()->GetPlayer ()->IsConnected () )
            button->SetTooltip ( UT("localint.worldmap.break_the_connection_to_your", "Break the connection to your current remote host") );

        else
            button->SetTooltip ( UT("localint.worldmap.establish_the_connection_to_your", "Establish the connection to your current remote host") );    

        button_highlight ( button );

    }

}

void WorldMapInterface::ConnectMouseDown ( Button *button )
{

    if ( game->GetWorld ()->GetPlayer ()->IsConnected () ||
         IsVisibleWorldMapInterface () == WORLDMAP_LARGE ) {

        button_click ( button );

    }

}

void WorldMapInterface::ConnectDraw ( Button *button, bool highlighted, bool clicked )
{

    if ( game->GetWorld ()->GetPlayer ()->IsConnected () || 
         IsVisibleWorldMapInterface () == WORLDMAP_LARGE ) {
                
        if ( game->GetWorld ()->GetPlayer ()->IsConnected () )
            button->SetCaption ( UT("localint.worldmap.disconnect", "Disconnect") );
    
        else
            button->SetCaption ( UT("localint.worldmap.connect", "Connect") );
        
        button_draw ( button, highlighted, clicked );

    }
    else {

        clear_draw ( button->x, button->y, button->width, button->height );

    }

}

void WorldMapInterface::CancelClick ( Button *button )
{

	// Close the screen if a connection is set up to somewhere else
	//

    if ( game->GetWorld ()->GetPlayer ()->IsConnected () )
		
		CloseClick ( NULL );


	//
	// Close the screen if we are at home without any half set up connection

	if ( strcmp ( game->GetWorld ()->GetPlayer ()->GetRemoteHost ()->ip, IP_LOCALHOST ) == 0 &&
		 strcmp ( game->GetWorld ()->GetPlayer ()->GetConnection ()->GetTarget (), IP_LOCALHOST ) == 0 ) 
	
		 CloseClick ( NULL );


	//
    // Cancel any "half set up" connections

	if ( ! game->GetWorld ()->GetPlayer ()->IsConnected () )
		game->GetWorld ()->GetPlayer ()->GetConnection ()->Reset ();
 
}

void WorldMapInterface::CloseClick ( Button *button )
{

    CreateWorldMapInterface ( WORLDMAP_SMALL );
    SgPlaySound ( RsArchiveFileOpen ("sounds/close.wav"), "sounds/close.wav", false );

}

void WorldMapInterface::SaveConnectionClick ( Button *button )
{
    
    WorldMapInterface *wmi = &(game->GetInterface ()->GetLocalInterface ()->GetHUD ()->wmi);
    UplinkAssert (wmi);
    wmi->SaveCurrentConnection ();
    EclRegisterCaptionChange ( "worldmap_texthelp", UT("localint.worldmap.connection_saved", "Connection saved") );

}

void WorldMapInterface::LoadConnectionClick ( Button *button )
{

    WorldMapInterface *wmi = &(game->GetInterface ()->GetLocalInterface ()->GetHUD ()->wmi);
    UplinkAssert (wmi);
    wmi->LoadConnection ();

}

// ReImagined: DrawAllObjects, DrawWorldMapSmall/Large, DrawLocation and DrawRouteOverlay are in worldmap_draw.cpp.

void WorldMapInterface::CreateWorldMapInterface ( int SIZE ) 
{

    if ( IsVisibleWorldMapInterface () != SIZE ) {
        
        RemoveWorldMapInterface ();

        if      ( SIZE == WORLDMAP_SMALL )    CreateWorldMapInterface_Small ();
        else if ( SIZE == WORLDMAP_LARGE )    CreateWorldMapInterface_Large ();
        else    UplinkWarning ( "Unrecognised Map size" );

    }

}

// ReImagined (A12) -------------------------------------------------------------------

void WorldMapInterface::OverlayClick ( Button *button )
{
    showroutes = !showroutes;
    EclDirtyButton ( "worldmap_largemap" );
}

// Mouse wheel zoom (towards the cursor) and drag to pan, polled each update.
void WorldMapInterface::UpdateMapInput ()
{
    Button *map = EclGetButton ( "worldmap_largemap" );
    if ( !map ) { dragging = false; return; }

    int mx = get_mouseX (), my = get_mouseY ();
    bool inside = mx >= map->x && my >= map->y && mx < map->x + map->width && my < map->y + map->height;

    int wheel = GciTakeMouseWheel ();
    if ( wheel != 0 && inside )
        SetZoom ( zoom * ( wheel > 0 ? 1.25f : 0.8f ) * ( abs ( wheel ) > 1 ? ( wheel > 0 ? 1.25f : 0.8f ) : 1.0f ),
                  (float) ( mx - map->x ) / (float) map->width, (float) ( my - map->y ) / (float) map->height );

    bool held = GciMouseButtonHeld ( GCI_LEFT_BUTTON ) || GciMouseButtonHeld ( GCI_MIDDLE_BUTTON );
    if ( !held ) { dragging = false; return; }

    if ( !dragging ) {
        // start only on the bare map, not on a dot or control
        if ( inside && EclIsHighlighted ( "worldmap_largemap" ) ) { dragging = true; dragX = mx; dragY = my; }
        return;
    }

    int dx = mx - dragX, dy = my - dragY;
    if ( dx != 0 || dy != 0 ) {
        ScrollX ( -dx / ( zoom * (float) map->width ) );
        ScrollY ( -dy / ( zoom * (float) map->height ) );
        dragX = mx; dragY = my;
    }
}

void WorldMapInterface::CreateWorldMapInterface_Small ()
{

    int screenw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
    int screenh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );

    int fullsizeX = (int) ( screenw * PANELSIZE );
    int fullsizeY = (int) ( 100.0 * ( fullsizeX / 188.0 ) );

    EclRegisterButton ( screenw - fullsizeX - 3, 3, fullsizeX, fullsizeY, "", UT("localint.worldmap.global_communications_tip", "Global Communications"), "worldmap_smallmap" );                
	{	// ReImagined (D3): optional hi-res texture from a mod
		char mapfile [128];
		RiMapTextureName ( game->GetWorldMapType () == Game::defconworldmap ? "worldmapsmall_defcon.tif" : "worldmapsmall.tif", mapfile, sizeof ( mapfile ) );
		button_assignbitmap ( "worldmap_smallmap", mapfile );
	}
    EclGetButton ( "worldmap_smallmap" )->image_standard->Scale ( fullsizeX, fullsizeY );                
    //EclGetButton ( "worldmap_smallmap" )->image_standard->ScaleToOpenGL ();                
    EclRegisterButtonCallbacks ( "worldmap_smallmap", DrawWorldMapSmall, FullScreenClick, button_click, button_highlight );

    EclRegisterButton ( screenw - fullsizeX - 3, fullsizeY + 4, fullsizeX, 15, "", "", "worldmap_connect" );
    EclRegisterButtonCallbacks ( "worldmap_connect", ConnectDraw, ConnectClick, ConnectMouseDown, ConnectMouseMove );

    EclRegisterButton ( screenw - 3, 0, 3, 3, "", UT("localint.worldmap.global_communications_tip", "Global Communications"), "worldmap_toprightclick" );
    EclRegisterButtonCallbacks ( "worldmap_toprightclick", NULL, FullScreenClick, button_click, button_highlight );

}

void WorldMapInterface::ZoomInClick ( Button *button )
{

    WorldMapInterface *thisint = (WorldMapInterface *) &(game->GetInterface ()->GetLocalInterface ()->GetHUD ()->wmi);
    UplinkAssert (thisint);
    thisint->ChangeZoom ( 0.1f );
}

void WorldMapInterface::ZoomOutClick ( Button *button )
{
    WorldMapInterface *thisint = (WorldMapInterface *) &(game->GetInterface ()->GetLocalInterface ()->GetHUD ()->wmi);
    UplinkAssert (thisint);
    thisint->ChangeZoom ( -0.1f );
}

void WorldMapInterface::ZoomButtonClick ( Button *button )
{
    WorldMapInterface *thisint = (WorldMapInterface *) &(game->GetInterface ()->GetLocalInterface ()->GetHUD ()->wmi);
    UplinkAssert (thisint);

    float fractionX = (float) (get_mouseX() - button->x) / (float) button->width;

    thisint->SetZoom( 1.0f + fractionX * (MAXZOOM - 1.0f) );
}

void WorldMapInterface::ZoomButtonDraw ( Button *button, bool highlighted, bool clicked )
{

    clear_draw ( button->x, button->y, button->width, button->height );

    // 
    // Zoom bar

    RiPalColour ( RI_PAL_EDGE, 1.0f, 81 / 255.0f, 138 / 255.0f, 215 / 255.0f );   // ReImagined (GW-12): palette edge

    glBegin ( GL_TRIANGLES );
        glVertex2i ( button->x, button->y + 5 );    
        glVertex2i ( button->x + button->width, button->y + 5 );
        glVertex2i ( button->x + button->width, button->y + 10 );
    glEnd ();
    
    WorldMapInterface *thisint = (WorldMapInterface *) &(game->GetInterface ()->GetLocalInterface ()->GetHUD ()->wmi);
    UplinkAssert (thisint);

    //
    // Slider
    
    glColor3f ( 0.0f, 0.0f, 0.7f );
    float sliderX = 2 + (button->width-4) * (thisint->zoom - 1.0f) / (MAXZOOM - 1.0f);
    
    glBegin ( GL_QUADS );
        glVertex2f ( button->x + sliderX - 1, (float) button->y );    
        glVertex2f ( button->x + sliderX + 1, (float) button->y );
        glVertex2f ( button->x + sliderX + 1, (float) ( button->y + button->height ) );
        glVertex2f ( button->x + sliderX - 1, (float) ( button->y + button->height ) );
    glEnd ();

}

// ReImagined (GW-10): on wide screens the map was taller than the screen and its button
// row (Cancel, Connect, Close, zoom) fell off the bottom. Cap the height so the row and
// the HUD stay visible, and centre the narrower map.
static int RiLargeMapWidthCapped ()
{
    int screenw = app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" );
    int screenh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
    int w = screenw - 23 * 2;
    int maxh = screenh - 50 - 150;
    if ( maxh > 0 && 316.0 * ( w / 595.0 ) > maxh ) w = (int) ( maxh * 595.0 / 316.0 );
    return w;
}

int RiWorldMapLargeX1 () { int x = ( app->GetOptions ()->GetOptionValue ( "graphics_screenwidth" ) - RiLargeMapWidthCapped () ) / 2; return x > 23 ? x : 23; }   // ReImagined (GW-10): for worldmap_layout.cpp

int WorldMapInterface::GetLargeMapX1()
{
    return RiWorldMapLargeX1 ();    // ReImagined (GW-10): was 23
}

int WorldMapInterface::GetLargeMapY1()
{
    return 50;
}

int WorldMapInterface::GetLargeMapWidth()
{
    return RiLargeMapWidthCapped ();    // ReImagined (GW-10): was screenw - GetLargeMapX1() * 2
}

int WorldMapInterface::GetLargeMapHeight()
{
    int screenh = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
    return (int) ( 316.0 * ( GetLargeMapWidth() / 595.0 ) );
}

MapRectangle WorldMapInterface::GetLargeMapRect() 
{
    return MapRectangle(GetLargeMapX1(), GetLargeMapY1(), GetLargeMapWidth(), GetLargeMapHeight());
}

void WorldMapInterface::RemoveTempConnectionButton()
{

	Button *button = NULL;
	int numtempconbutton = 0;

	do {

		char name [128];
		UplinkSnprintf ( name, sizeof ( name ), "worldmaptempcon %d", numtempconbutton );
		button = EclGetButton ( name );

		if ( button )
			EclRemoveButton ( name );

		numtempconbutton++;

	} while ( button );

}

void WorldMapInterface::ProgramLayoutEngine()
{
    // Program the Map Layout Engine with the positions of the feature points
    // and the labels
    
    layout->Reset();
	RemoveTempConnectionButton();
    
    // Create all known links
    
    Player *player = game->GetWorld ()->GetPlayer ();
    LList <char *> &conn = player->connection.vlocations;
    LList <char *> &links = player->links;
	int numtempconbutton = 0;

	bool isWorldmapLarge = ( IsVisibleWorldMapInterface () == WORLDMAP_LARGE );

    // Add all links in the connection
    
    for ( int i = 0; i < conn.Size(); ++i) {

        VLocation *vl = game->GetWorld ()->GetVLocation ( conn.GetData (i) );
        UplinkAssert ( vl );
	
		// Removed to fix missing links in connection
        //if (vl->displayed) {

            float oldZoom = zoom;
            float oldScrollX = scrollX;
            float oldScrollY = scrollY;

            zoom = 1.0;
            scrollX = 0.0;
            scrollY = 0.0;

			bool notDisplayed = i != 0 && ( !vl->displayed || !player->HasLink ( vl->ip ) );

            layout->AddLocation ( GetScaledX ( vl->x, WORLDMAP_LARGE ) + GetLargeMapX1() - 3, 
		            		      GetScaledY ( vl->y, WORLDMAP_LARGE ) + GetLargeMapY1() - 3,
        			    	      vl->computer, vl->ip, notDisplayed );

            zoom = oldZoom;
            scrollX = oldScrollX;
            scrollY = oldScrollY;

			if ( notDisplayed ) {

				if ( isWorldmapLarge ) {

					MapRectangle mapRect = GetLargeMapRect();
					int x1 = mapRect.x1;
					int y1 = mapRect.y1;

					char name [128];
					char caption [128];
					char tooltip [128];
					UplinkSnprintf ( name, sizeof ( name ), "worldmaptempcon %d", numtempconbutton );
					UplinkStrncpy ( caption, vl->ip, sizeof ( caption ) );
					UtFormat ( tooltip, sizeof ( tooltip ), UT("localint.worldmap.connect_to_ip_address", "Connect to IP address {1}"), vl->ip );
					EclRegisterButton ( GetScaledX ( vl->x, WORLDMAP_LARGE ) + x1 - 3, GetScaledY ( vl->y, WORLDMAP_LARGE ) + y1 - 3, 7, 7, caption, tooltip, name );
					EclRegisterButtonCallbacks ( name, DrawLocation, LocationClick, button_click, button_highlight );
				}

				numtempconbutton++;

			}
            
        //}

    }
    
    // Add all the other known links

    for ( int j = 0; j < links.Size (); ++j ) {
                            
        VLocation *vl = game->GetWorld ()->GetVLocation ( links.GetData (j) );
        UplinkAssert ( vl );

        if ( !player->connection.LocationIncluded(vl->ip) && vl->displayed ) {

            float oldZoom = zoom;
            float oldScrollX = scrollX;
            float oldScrollY = scrollY;

            zoom = 1.0;
            scrollX = 0.0;
            scrollY = 0.0;

            layout->AddLocation ( GetScaledX ( vl->x, WORLDMAP_LARGE ) + GetLargeMapX1() - 3, 
                                  GetScaledY ( vl->y, WORLDMAP_LARGE ) + GetLargeMapY1() - 3,
                                  vl->computer, vl->ip );

            zoom = oldZoom;
            scrollX = oldScrollX;
            scrollY = oldScrollY;
            
        }

    }

	UpdateAccessLevel ();

}

void WorldMapInterface::ProgramLayoutEnginePartial()
{

    layout->ResetTemp();
	layout->DeleteLocationsTemp();
	RemoveTempConnectionButton();

    // Add all temporary links in the connection
    
    Player *player = game->GetWorld ()->GetPlayer ();
    LList <char *> &conn = player->connection.vlocations;
	int numtempconbutton = 0;

	bool isWorldmapLarge = ( IsVisibleWorldMapInterface () == WORLDMAP_LARGE );

    for ( int i = 0; i < conn.Size(); ++i) {

        VLocation *vl = game->GetWorld ()->GetVLocation ( conn.GetData (i) );
        UplinkAssert ( vl );
	
        if ( i != 0 && ( !vl->displayed || !player->HasLink ( vl->ip ) ) ) {

            float oldZoom = zoom;
            float oldScrollX = scrollX;
            float oldScrollY = scrollY;

            zoom = 1.0;
            scrollX = 0.0;
            scrollY = 0.0;

            layout->AddLocation ( GetScaledX ( vl->x, WORLDMAP_LARGE ) + GetLargeMapX1() - 3, 
		            		      GetScaledY ( vl->y, WORLDMAP_LARGE ) + GetLargeMapY1() - 3,
        			    	      vl->computer, vl->ip, true );

            zoom = oldZoom;
            scrollX = oldScrollX;
            scrollY = oldScrollY;


			if ( isWorldmapLarge ) {

				MapRectangle mapRect = GetLargeMapRect();
				int x1 = mapRect.x1;
				int y1 = mapRect.y1;

				char name [128];
				char caption [128];
				char tooltip [128];
				UplinkSnprintf ( name, sizeof ( name ), "worldmaptempcon %d", numtempconbutton );
				UplinkStrncpy ( caption, vl->ip, sizeof ( caption ) );
				UtFormat ( tooltip, sizeof ( tooltip ), UT("localint.worldmap.connect_to_ip_address", "Connect to IP address {1}"), vl->ip );
				EclRegisterButton ( GetScaledX ( vl->x, WORLDMAP_LARGE ) + x1 - 3, GetScaledY ( vl->y, WORLDMAP_LARGE ) + y1 - 3, 7, 7, caption, tooltip, name );
				EclRegisterButtonCallbacks ( name, DrawLocation, LocationClick, button_click, button_highlight );

			}

			numtempconbutton++;

		}

    }

	UpdateAccessLevel ();

}

void WorldMapInterface::SaveCurrentConnection ()
{

    DeleteLListData ( &savedconnection );
    savedconnection.Empty ();

    Connection *connection = &(game->GetWorld ()->GetPlayer ()->connection);

    for ( int i = 0; i < connection->GetSize (); ++i ) {

        char *thisip = connection->vlocations.GetData (i);
        UplinkAssert (thisip);

		size_t ipcopysize = SIZE_VLOCATION_IP;
        char *ipcopy = new char [ipcopysize];
        UplinkStrncpy ( ipcopy, thisip, ipcopysize );

        savedconnection.PutDataAtEnd (ipcopy);

    }

}

void WorldMapInterface::LoadConnection ()
{

    if ( game->GetWorld ()->GetPlayer ()->IsConnected () ) {

        EclRegisterCaptionChange ( "worldmap_texthelp", UT("localint.worldmap.you_cannot_modify_an_existing", "You cannot modify an existing connection. Disconnect first.") );

    }
    else {

		game->GetWorld ()->GetPlayer ()->connection.Reset ();

        for ( int i = 0; i < savedconnection.Size (); ++i ) {

            char *ip = savedconnection.GetData (i);
            UplinkAssert (ip);

			// Use a different solution for the missings servers in connection
		    //VLocation *vl = game->GetWorld ()->GetVLocation ( ip );
		    //UplinkAssert (vl);
			//vl->SetDisplayed (true);

            game->GetWorld ()->GetPlayer ()->connection.AddVLocation ( ip );

        }

    }

}

void WorldMapInterface::CreateWorldMapInterface_Large ()
{

	//Removed, wasn't heard when using mikmod
    //SgPlaySound ( RsArchiveFileOpen ("sounds/openworldmap.wav"), "sounds/openworldmap.wav", false );
        
    MapRectangle mapRect = GetLargeMapRect();
    
    int x1 = mapRect.x1;
    int y1 = mapRect.y1;
    int fullsizeX = mapRect.width;
    int fullsizeY = mapRect.height;
    
    WorldMapInterface *thisint = (WorldMapInterface *) &(game->GetInterface ()->GetLocalInterface ()->GetHUD ()->wmi);
    UplinkAssert (thisint);

    // Create the background bitmap
    
    int start = (int) EclGetAccurateTime();

    EclRegisterButton ( x1, y1, fullsizeX, fullsizeY, "", "", "worldmap_largemap" );                                                
	{	// ReImagined (D3): optional hi-res texture from a mod
		char mapfile [128];
		RiMapTextureName ( game->GetWorldMapType () == Game::defconworldmap ? "worldmaplarge_defcon.tif" : "worldmaplarge.tif", mapfile, sizeof ( mapfile ) );
		button_assignbitmap ( "worldmap_largemap", mapfile );
		if ( strcmp ( mapfile, largeMapLoaded ) != 0 ) {
			UplinkStrncpy ( largeMapLoaded, mapfile, sizeof ( largeMapLoaded ) );
			largeMapReload = true;
		}
	}
           
//    cout << "Large world map graphic created, " << EclGetAccurateTime() - start << " ms\n";
    start = (int) EclGetAccurateTime();
    
    //EclGetButton ( "worldmap_largemap" )->image_standard->SetAlpha ( 0.99 );
    EclRegisterButtonCallbacks ( "worldmap_largemap", DrawWorldMapLarge, NULL, NULL, button_highlight);                
    
    VLocation *vl = game->GetWorld ()->GetVLocation ( game->GetWorld ()->GetPlayer ()->localhost );
    UplinkAssert ( vl );
    //EclRegisterButton ( GetScaledX ( vl->x, WORLDMAP_LARGE ) + x1 - 3, GetScaledY ( vl->y, WORLDMAP_LARGE ) + y1 - 3, 7, 7, "Localhost", "Your physical location", "worldmap 127.0.0.1 0" );
    EclRegisterButton ( GetScaledX ( vl->x, WORLDMAP_LARGE ) + x1 - 3, GetScaledY ( vl->y, WORLDMAP_LARGE ) + y1 - 3, 7, 7, "Localhost", "Your physical location", "worldmap 127.0.0.1" );
    //EclRegisterButtonCallbacks ( "worldmap 127.0.0.1 0", DrawLocation, NULL, NULL, button_highlight );
    EclRegisterButtonCallbacks ( "worldmap 127.0.0.1", DrawLocation, NULL, NULL, button_highlight );

    // Create a text box for help messages

    //EclRegisterButton ( 120, y1 + fullsizeY + 3, 340, 25, "", "", "worldmap_texthelp" );
	EclRegisterButton ( x1 - 23 + 235, y1 + fullsizeY + 3, 340, 25, "", "", "worldmap_texthelp" );     // ReImagined (GW-10): follows the map
    EclRegisterButtonCallbacks ( "worldmap_texthelp", textbutton_draw, NULL, NULL, NULL );

    // Create the control buttons

    EclRegisterButton ( x1 - 23 + 20, y1 + fullsizeY + 5, 50, 15, UT("localint.worldmap.save", "Save"), UT("localint.worldmap.store_the_current_connection_set_tip", "Store the current connection settings"), "worldmap_saveconnection" );    // ReImagined (GW-10): follows the map
    EclRegisterButtonCallback ( "worldmap_saveconnection", SaveConnectionClick );

    EclRegisterButton ( x1 - 23 + 75, y1 + fullsizeY + 5, 50, 15, UT("localint.worldmap.load", "Load"), UT("localint.worldmap.load_previously_saved_connection_tip", "Load previously saved connection settings"), "worldmap_loadconnection" );    // ReImagined (GW-10): follows the map
    EclRegisterButtonCallback ( "worldmap_loadconnection", LoadConnectionClick );

    EclRegisterButton ( x1 - 23 + 150, y1 + fullsizeY + 5, 15, 15, "-", UT("localint.worldmap.zoom_out_tip", "Zoom out"), "worldmap_zoomout" );    // ReImagined (GW-10): follows the map
    EclRegisterButtonCallback ( "worldmap_zoomout", ZoomOutClick );

    EclRegisterButton ( x1 - 23 + 170, y1 + fullsizeY + 5, 50, 15, "---", UT("localint.worldmap.click_to_zoom_tip", "Click to zoom"), "worldmap_zoom" );    // ReImagined (GW-10): follows the map
    EclRegisterButtonCallbacks ( "worldmap_zoom", ZoomButtonDraw, ZoomButtonClick, button_click, button_highlight );

    EclRegisterButton ( x1 - 23 + 225, y1 + fullsizeY + 5, 15, 15, "+", UT("localint.worldmap.zoom_in_tip", "Zoom in"), "worldmap_zoomin" );    // ReImagined (GW-10): follows the map
    EclRegisterButtonCallback ( "worldmap_zoomin", ZoomInClick );

    EclRegisterButton ( x1 + fullsizeX - 322, y1 + fullsizeY + 5, 70, 15, UT("localint.worldmap.cancel", "Cancel"), UT("localint.worldmap.cancels_changes_made_to_your_tip", "Cancels changes made to your connection"), "worldmap_cancel" );    // ReImagined (GW-10): follows the map
    EclRegisterButtonCallback ( "worldmap_cancel", CancelClick );

    EclRegisterButton ( x1 + fullsizeX - 247, y1 + fullsizeY + 5, 70, 15, "", "", "worldmap_connect" );    // ReImagined (GW-10): follows the map
    EclRegisterButtonCallbacks ( "worldmap_connect", ConnectDraw, ConnectClick, ConnectMouseDown, ConnectMouseMove );
    
    EclRegisterButton ( x1 + fullsizeX - 172, y1 + fullsizeY + 6, 13, 13, "", UT("localint.worldmap.close_the_world_map_screen_tip", "Close the World Map screen"), "worldmap_close" );    // ReImagined (GW-10): follows the map
    button_assignbitmaps ( "worldmap_close", "close.tif", "close_h.tif", "close_c.tif" );
    EclRegisterButtonCallback ( "worldmap_close", CloseClick );

    RiRoutesWorldMapCreate ( x1, y1 );		// ReImagined: A4 named routes + redial
    RiBounceWorldMapCreate ( x1, y1, fullsizeX, fullsizeY );	// ReImagined: bounce info line + Plan
    EclRegisterButton ( x1 + 142, y1 + 10, 70, 15, UT("localint.worldmap.overlay", "Overlay"), UT("localint.worldmap.show_or_hide_your_saved_tip", "Show or hide your saved routes on the map"), "ri_a12_overlay" );		// ReImagined: A12
    EclRegisterButtonCallbacks ( "ri_a12_overlay", textbutton_draw, OverlayClick, button_click, button_highlight );
    
    // Create all known links
    
    LList <char *> *links = &(game->GetWorld ()->GetPlayer ()->links);                

    for ( int i = 0; i < links->Size (); ++i ) {
                            
        VLocation *vl = game->GetWorld ()->GetVLocation ( links->GetData (i) );
        UplinkAssert ( vl );

        if ( vl->displayed || 
             game->GetWorld ()->GetPlayer ()->connection.LocationIncluded (vl->ip) ) {

            char name [128];
            char caption [128];
            char tooltip [128];
            //UplinkSnprintf ( name, sizeof ( name ), "worldmap %s %d", vl->ip, i );
            UplinkSnprintf ( name, sizeof ( name ), "worldmap %s", vl->ip );
            UplinkStrncpy ( caption, vl->ip, sizeof ( caption ) );
            UtFormat ( tooltip, sizeof ( tooltip ), UT("localint.worldmap.connect_to_ip_address", "Connect to IP address {1}"), vl->ip );
            EclRegisterButton ( GetScaledX ( vl->x, WORLDMAP_LARGE ) + x1 - 3, GetScaledY ( vl->y, WORLDMAP_LARGE ) + y1 - 3, 7, 7, caption, tooltip, name );
            EclRegisterButtonCallbacks ( name, DrawLocation, LocationClick, button_click, button_highlight );

        }

    }
    
//    cout << "Large world map controls added, " << EclGetAccurateTime() - start << " ms\n";
    start = (int) EclGetAccurateTime();
    
    thisint->layout->FullLayoutLabels();
    
//    cout << "Large would map labels layed-out, " << EclGetAccurateTime() - start << " ms\n";

	// Bring all running tasks to the front

	UpdateAccessLevel ();

	SvbShowAllTasks ();
	
}

void WorldMapInterface::CloseWorldMapInterface_Large ()
{

	if ( IsVisibleWorldMapInterface () == WORLDMAP_LARGE ) {

		CreateWorldMapInterface ( WORLDMAP_SMALL );

	}

}

void WorldMapInterface::RemoveWorldMapInterface ()
{

    int mapsize = IsVisibleWorldMapInterface ();

    if ( mapsize != WORLDMAP_NONE ) {

        if ( mapsize == WORLDMAP_SMALL ) {

            EclRemoveButton ( "worldmap_smallmap" );
            EclRemoveButton ( "worldmap_connect" );
            EclRemoveButton ( "worldmap_toprightclick" );

        }
        else if ( mapsize == WORLDMAP_LARGE ) {

            EclRemoveButton ( "worldmap_largemap" );

            EclRemoveButton ( "worldmap_saveconnection" );
            EclRemoveButton ( "worldmap_loadconnection" );
            RiRoutesWorldMapRemove ();		// ReImagined: A4
            RiBounceWorldMapRemove ();		// ReImagined: bounce info line + Plan
            EclRemoveButton ( "ri_a12_overlay" );	// ReImagined: A12
            dragging = false;

            EclRemoveButton ( "worldmap_zoomout" );
            EclRemoveButton ( "worldmap_zoom" );
            EclRemoveButton ( "worldmap_zoomin" );

            EclRemoveButton ( "worldmap_connect" );
            EclRemoveButton ( "worldmap_cancel" );
            EclRemoveButton ( "worldmap_close" );
 
            EclRemoveButton ( "worldmap_scrollleft" );
            EclRemoveButton ( "worldmap_scrollright" );
            EclRemoveButton ( "worldmap_scrollup" );
            EclRemoveButton ( "worldmap_scrolldown" );

            LList <char *> *links = &(game->GetWorld ()->GetPlayer ()->links);                

            for ( int i = 0; i < links->Size (); ++i ) {

                VLocation *vl = game->GetWorld ()->GetVLocation ( links->GetData (i) );
                    
                char name [128];
                //UplinkSnprintf ( name, sizeof ( name ), "worldmap %s %d", vl->ip, i );
                UplinkSnprintf ( name, sizeof ( name ), "worldmap %s", vl->ip );
                EclRemoveButton ( name );

            }
			RemoveTempConnectionButton();

            EclRemoveButton ( "worldmap_texthelp" );
            //EclRemoveButton ( "worldmap 127.0.0.1 0" );
            EclRemoveButton ( "worldmap 127.0.0.1" );

			// Crash me!!!
			//char * nullPtr = NULL; *nullPtr = '\0';

        }

    }
    
}

int WorldMapInterface::IsVisibleWorldMapInterface ()
{

    if ( EclGetButton ( "worldmap_smallmap" ) != 0 )
        return WORLDMAP_SMALL;

    else if ( EclGetButton ( "worldmap_largemap" ) != 0 )
        return WORLDMAP_LARGE;

    else
        return WORLDMAP_NONE;

}


int WorldMapInterface::GetScaledX ( int x, int SIZE )
{

    UplinkAssert ( x >= 0 && x < VIRTUAL_WIDTH );

    switch ( SIZE ) {

        case WORLDMAP_SMALL:
            return (int) ( ( (float) x / (float) VIRTUAL_WIDTH ) * EclGetButton ( "worldmap_smallmap" )->width );

        case WORLDMAP_LARGE:
            float fullSize = ( (float) x / (float) VIRTUAL_WIDTH ) * GetLargeMapWidth();
            return (int) ( ( fullSize * zoom ) - ( scrollX * GetLargeMapWidth() * zoom ) );
            break;

    }

    return -1;

}


int WorldMapInterface::GetScaledY ( int y, int SIZE )
{

    UplinkAssert ( y >= 0 && y < VIRTUAL_HEIGHT );

    switch ( SIZE ) {

        case WORLDMAP_SMALL:
            return (int) ( ( (float) y / (float) VIRTUAL_HEIGHT ) * EclGetButton ( "worldmap_smallmap" )->height );

        case WORLDMAP_LARGE:
            float fullsize = ( (float) y / (float) VIRTUAL_HEIGHT ) * GetLargeMapHeight();
            return (int) ( ( fullsize * zoom ) - ( scrollY * GetLargeMapHeight() * zoom ) );
            break;

    }

    return -1;

}

WorldMapInterface::WorldMapInterface ()
    : layout (NULL), nbmissions(0), nbmessages(0), nbcolored(0)
{
}

WorldMapInterface::~WorldMapInterface ()
{

    if ( layout ) delete layout;

}

void WorldMapInterface::Create ()
{

    Create ( WORLDMAP_LARGE );

}

void WorldMapInterface::Create ( int SIZE )
{
//    cout << "Creating Worldmap Interface\n";
    
    layout = new WorldMapLayout(GetLargeMapRect());
    ProgramLayoutEngine();
    
    CreateWorldMapInterface ( SIZE );

}

void WorldMapInterface::ScrollX ( float x )
{

    // background

    float windowW = 1.0f / zoom;
    float windowH = 1.0f / zoom;

    scrollX += x;
    if ( scrollX < 0.0f ) scrollX = 0.0f;
    if ( scrollX + windowW > 1.0f ) scrollX = 1.0f - windowW;
    EclDirtyButton ( "worldmap_largemap" );

    MapRectangle mapRect = GetLargeMapRect();
    
    int x1 = mapRect.x1;
    int y1 = mapRect.y1;

    // Buttons

    LList <char *> *links = &(game->GetWorld ()->GetPlayer ()->links);                

    for ( int i = 0; i < links->Size (); ++i ) {
                            
        VLocation *vl = game->GetWorld ()->GetVLocation ( links->GetData (i) );
        UplinkAssert ( vl );
        char name [128];
        //UplinkSnprintf ( name, sizeof ( name ), "worldmap %s %d", vl->ip, i );
        UplinkSnprintf ( name, sizeof ( name ), "worldmap %s", vl->ip );

        Button *button = EclGetButton ( name );
        if ( button ) {
            button->x = GetScaledX ( vl->x, WORLDMAP_LARGE ) + x1 - 3;
            button->y = GetScaledY ( vl->y, WORLDMAP_LARGE ) + y1 - 3;            
        }
        
    }

	// Buttons added from missing connection links

	Button *button = NULL;
	int numtempconbutton = 0;

	do {

		char name [128];
		UplinkSnprintf ( name, sizeof ( name ), "worldmaptempcon %d", numtempconbutton );
		button = EclGetButton ( name );

		if ( button ) {
	        VLocation *vl = game->GetWorld ()->GetVLocation ( button->caption );
			if ( vl ) {
				button->x = GetScaledX ( vl->x, WORLDMAP_LARGE ) + x1 - 3;
				button->y = GetScaledY ( vl->y, WORLDMAP_LARGE ) + y1 - 3;
			}
        }

		numtempconbutton++;

	} while ( button );

}

void WorldMapInterface::ScrollY ( float y )
{

    // background

    float windowW = 1.0f / zoom;
    float windowH = 1.0f / zoom;

    scrollY += y;
    if ( scrollY < 0.0f ) scrollY = 0.0f;
    if ( scrollY + windowH > 1.0f ) scrollY = 1.0f - windowH;
    EclDirtyButton ( "worldmap_largemap" );

    MapRectangle mapRect = GetLargeMapRect();
    
    int x1 = mapRect.x1;
    int y1 = mapRect.y1;

    // Buttons

    LList <char *> *links = &(game->GetWorld ()->GetPlayer ()->links);                

    for ( int i = 0; i < links->Size (); ++i ) {
                            
        VLocation *vl = game->GetWorld ()->GetVLocation ( links->GetData (i) );
        UplinkAssert ( vl );
        char name [128];
        //UplinkSnprintf ( name, sizeof ( name ), "worldmap %s %d", vl->ip, i );
        UplinkSnprintf ( name, sizeof ( name ), "worldmap %s", vl->ip );

        Button *button = EclGetButton ( name );
        if ( button ) {
            button->x = GetScaledX ( vl->x, WORLDMAP_LARGE ) + x1 - 3;
            button->y = GetScaledY ( vl->y, WORLDMAP_LARGE ) + y1 - 3;
        }
        
    }

	// Buttons added from missing connection links

	Button *button = NULL;
	int numtempconbutton = 0;

	do {

		char name [128];
		UplinkSnprintf ( name, sizeof ( name ), "worldmaptempcon %d", numtempconbutton );
		button = EclGetButton ( name );

		if ( button ) {
	        VLocation *vl = game->GetWorld ()->GetVLocation ( button->caption );
			if ( vl ) {
				button->x = GetScaledX ( vl->x, WORLDMAP_LARGE ) + x1 - 3;
				button->y = GetScaledY ( vl->y, WORLDMAP_LARGE ) + y1 - 3;
			}
        }

		numtempconbutton++;

	} while ( button );

}

void WorldMapInterface::SetZoom ( float z, float anchorX, float anchorY )
{

    float oldWindowW = 1.0f / zoom;
    float oldWindowH = 1.0f / zoom;

    zoom = z;
    if ( zoom < 1.0f ) zoom = 1.0f;
    if ( zoom > MAXZOOM ) zoom = MAXZOOM;
    
    float windowW = 1.0f / zoom;
    float windowH = 1.0f / zoom;
    
    // ReImagined (A12): keep the point under the anchor (0..1 of the view) fixed
    scrollX += (float) ( oldWindowW - windowW ) * anchorX;
    scrollY += (float) ( oldWindowH - windowH ) * anchorY;

    if ( scrollX < 0.0f ) scrollX = 0.0f;
    if ( scrollX + windowW > 1.0f ) scrollX = 1.0f - windowW;
    if ( scrollY < 0.0f ) scrollY = 0.0f;
    if ( scrollY + windowH > 1.0f ) scrollY = 1.0f - windowH;
    
    EclDirtyButton ( "worldmap_largemap" );

    MapRectangle mapRect = GetLargeMapRect();
    
    int x1 = mapRect.x1;
    int y1 = mapRect.y1;

    // Buttons

    LList <char *> *links = &(game->GetWorld ()->GetPlayer ()->links);                

    for ( int i = 0; i < links->Size (); ++i ) {
                            
        VLocation *vl = game->GetWorld ()->GetVLocation ( links->GetData (i) );
        UplinkAssert ( vl );
        char name [128];
        //UplinkSnprintf ( name, sizeof ( name ), "worldmap %s %d", vl->ip, i );
        UplinkSnprintf ( name, sizeof ( name ), "worldmap %s", vl->ip );

        Button *button = EclGetButton ( name );
        if ( button ) {
            button->x = GetScaledX ( vl->x, WORLDMAP_LARGE ) + x1 - 3;
            button->y = GetScaledY ( vl->y, WORLDMAP_LARGE ) + y1 - 3;            
        }
        
    }

	// Buttons added from missing connection links

	Button *button = NULL;
	int numtempconbutton = 0;

	do {

		char name [128];
		UplinkSnprintf ( name, sizeof ( name ), "worldmaptempcon %d", numtempconbutton );
		button = EclGetButton ( name );

		if ( button ) {
	        VLocation *vl = game->GetWorld ()->GetVLocation ( button->caption );
			if ( vl ) {
				button->x = GetScaledX ( vl->x, WORLDMAP_LARGE ) + x1 - 3;
				button->y = GetScaledY ( vl->y, WORLDMAP_LARGE ) + y1 - 3;
			}
        }

		numtempconbutton++;

	} while ( button );

    EclDirtyButton ( "worldmap_zoom" );
}

void WorldMapInterface::ChangeZoom ( float z )
{

    SetZoom ( zoom + z );

}

void WorldMapInterface::CheckLinksChanged()
{
	World *world = game->GetWorld ();
	Player *player = world->GetPlayer();
    LList <char *> &links = player->links;
	Connection *connection = &player->connection;
	LList <Mission *> &missions = player->missions;
	LList <Message *> &messages = player->messages;
    
	// Count the number of links that should be displayed

	int count = connection->GetSize ();
	int newnbcolored = 0;

    for ( int i = 0; i < links.Size (); ++i ) {
        char *link = links.GetData (i);
        UplinkAssert (link);

        VLocation *vl = world->GetVLocation (link);
        UplinkAssert (vl);

		if ( !connection->LocationIncluded (link) )
            if ( vl->displayed ) 
		        ++count;

		if ( vl->colored )
			++newnbcolored;
    }

	int countTemp = 0;

	for ( int j = 1; j < connection->vlocations.Size (); ++j ) {
		char *link = connection->vlocations.GetData ( j );
		UplinkAssert ( link );
		VLocation *vl = world->GetVLocation ( link );
		UplinkAssert ( vl );
		
		if ( !vl->displayed || !player->HasLink ( link ) ) 
			++countTemp;
	}


    // Program Layout Engine if the num links has changed

	int newnbmissions = missions.Size();
	int newnbmessages = messages.Size();

	int layoutCountTemp = layout->GetCountLocationTemp();

	if ( ( layout->GetLocations().Size() - layoutCountTemp ) != ( count - countTemp ) ) {
        ProgramLayoutEngine();
	}
	else {
		if ( layoutCountTemp != countTemp )
			ProgramLayoutEnginePartial();
		if ( nbmissions != newnbmissions || nbmessages != newnbmessages || nbcolored != newnbcolored )
			layout->CheckIPs();
	}

	nbmissions = newnbmissions;
	nbmessages = newnbmessages;
	nbcolored = newnbcolored;

}

void WorldMapInterface::UpdateAccessLevel ()
{

    // Buttons

    LList <char *> *links = &(game->GetWorld ()->GetPlayer ()->links);                

    for ( int i = 0; i < links->Size (); ++i ) {
                            
        VLocation *vl = game->GetWorld ()->GetVLocation ( links->GetData (i) );
        UplinkAssert ( vl );
        char name [128];
        //UplinkSnprintf ( name, sizeof ( name ), "worldmap %s %d", vl->ip, i );
        UplinkSnprintf ( name, sizeof ( name ), "worldmap %s", vl->ip );

        Button *button = EclGetButton ( name );
        if ( button ) {
			button->userinfo = game->GetWorld ()->GetPlayer ()->HasAccount ( vl->ip );
        }
        
    }

	// Buttons added from missing connection links

	Button *button = NULL;
	int numtempconbutton = 0;

	do {

		char name [128];
		UplinkSnprintf ( name, sizeof ( name ), "worldmaptempcon %d", numtempconbutton );
		button = EclGetButton ( name );

		if ( button ) {
	        VLocation *vl = game->GetWorld ()->GetVLocation ( button->caption );
			if ( vl ) {
				button->userinfo = game->GetWorld ()->GetPlayer ()->HasAccount ( vl->ip );
			}
        }

		numtempconbutton++;

	} while ( button );

	lastupdateaccess = (int) EclGetAccurateTime ();

}

void WorldMapInterface::Update ()
{

    CheckLinksChanged();
    layout->PartialLayoutLabels();

    if ( IsVisible () ) {

        int timesincelastupdate = (int) ( EclGetAccurateTime () - lastupdate );

        // Update the small map

        if ( timesincelastupdate > 100 ) {
            
            if ( EclGetButton ( "worldmap_smallmap" ) ) {
                EclDirtyButton ( "worldmap_smallmap" );    
                EclDirtyButton ( "worldmap_connect" );
				CycleStipplePattern ();
                lastupdate = (int) EclGetAccurateTime ();
            }

		}

		// Update the large map

		if ( timesincelastupdate > 200 ) {

            if ( EclGetButton ( "worldmap_largemap" ) ) {
                EclDirtyButton ( "worldmap_largemap" );
				CycleStipplePattern ();
                lastupdate = (int) EclGetAccurateTime ();
            }

        }

		// Update access

		int timesincelastupdateaccess = (int) ( EclGetAccurateTime () - lastupdateaccess );

		if ( timesincelastupdateaccess >= 5000 ) {

			if ( EclGetButton ( "worldmap_largemap" ) ) {
				UpdateAccessLevel ();
				lastupdateaccess = (int) EclGetAccurateTime ();
			}

		}

        UpdateMapInput ();		// ReImagined (A12): wheel zoom + drag pan
        RiBounceWorldMapUpdate ();	// ReImagined (bounce): info line, unusable marks

        // Update scrolling

        int timesincelastscroll = (int) ( EclGetAccurateTime() - scrollupdate );

        if ( timesincelastscroll > 20 && !dragging ) {

            Button *worldmap = EclGetButton ( "worldmap_largemap" );
            if ( !worldmap ) return;

            int mouseX = get_mouseX() - worldmap->x;
            int mouseY = get_mouseY() - worldmap->y;
            
            if ( mouseX < 0 || mouseY < 0 || mouseX > worldmap->width || mouseY > worldmap->height )
                return;

            int dX = (int) ( mouseX - ( worldmap->width / 2.0 ) );
            int dY = (int) ( mouseY - ( worldmap->height / 2.0 ) );

	    int scrollThresholdX = (int) ( worldmap->width * 0.42 );
	    int scrollThresholdY = (int) ( worldmap->height * 0.40 );

            if ( dX > scrollThresholdX ) ScrollX ( (dX - scrollThresholdX) / 3500.0f );
            if ( dX < -scrollThresholdX ) ScrollX ( (dX + scrollThresholdX) / 3500.0f );

            if ( dY > scrollThresholdY ) ScrollY ( (dY - scrollThresholdY) / 3500.0f );
            if ( dY < -scrollThresholdY ) ScrollY ( (dY + scrollThresholdY) / 3500.0f );

            scrollupdate = (int) EclGetAccurateTime ();

        }

    }

}

void WorldMapInterface::Remove ()
{

    RemoveWorldMapInterface ();

}

bool WorldMapInterface::IsVisible ()
{

    return ( IsVisibleWorldMapInterface () != 0 );

}

int WorldMapInterface::ScreenID ()
{

    return SCREEN_MAP;

}

bool WorldMapInterface::Load ( FILE *file )
{

	if ( strcmp( game->GetLoadedSavefileVer(), "SAV57" ) >= 0 ) {
	
		LoadID ( file );

		if ( !LoadLList ( &savedconnection, file ) ) return false;

		LoadID_END ( file );

	}

	return true;

}

void WorldMapInterface::Save ( FILE *file )
{

	SaveID ( file );
	
	SaveLList ( &savedconnection, file );

	SaveID_END ( file );

}

void WorldMapInterface::Print ()
{

	PrintLList ( &savedconnection );

}
	
char *WorldMapInterface::GetID ()
{
	
	return "WRLDMAPI";

}

