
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

// ReImagined: split out of worldmap_interface.cpp (pure move of the map drawing functions, no changes to them).

static float revelationColour = 1.0f;

// shared with worldmap_interface.cpp (CreateWorldMapInterface_Large)
extern bool largeMapReload;

void WorldMapInterface::DrawAllObjects ()
{
    LList <WorldMapInterfaceObject *> &locations = layout->GetLocations();
    LList <WorldMapInterfaceLabel *> &labels = layout->GetLabels();

    // Draw all labels

	int mapWidth = GetLargeMapWidth();
	int mapHeight = GetLargeMapHeight();
    for ( int i = 0; i < labels.Size (); ++i ) {

        WorldMapInterfaceLabel *object = labels.GetData (i);
        UplinkAssert (object);
        object->Draw ( (int) ( scrollX * mapWidth ),
                       (int) ( scrollY * mapHeight ),
                       zoom );

    }

    // Draw all location Dots

    for ( int il = 0; il < locations.Size (); ++il ) {

        WorldMapInterfaceObject *object = locations.GetData (il);
        UplinkAssert (object);
        object->Draw ( (int) ( scrollX * mapWidth ),
                       (int) ( scrollY * mapHeight ),
                       zoom );

    }

}

void WorldMapInterface::DrawWorldMapSmall ( Button *button, bool highlighted, bool clicked )
{

    // Draw the background bitmap

    imagebutton_draw ( button, highlighted, clicked );

    // Draw the players connection

    if ( !game->GetWorld ()->GetPlayer ()->IsConnected () ) {

        // Draw a dot to represent the player

        glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
        
        int playerX = game->GetWorld ()->GetPlayer ()->GetLocalHost ()->x;
        int playerY = game->GetWorld ()->GetPlayer ()->GetLocalHost ()->y;
        int scaledX = button->x + GetScaledX ( playerX, WORLDMAP_SMALL );
        int scaledY = button->y + GetScaledY ( playerY, WORLDMAP_SMALL );
        
        glBegin ( GL_QUADS );
            glVertex2i ( scaledX - 1, scaledY - 1 );    
            glVertex2i ( scaledX + 2, scaledY - 1 );
            glVertex2i ( scaledX + 2, scaledY + 2 );
            glVertex2i ( scaledX - 1, scaledY + 2 );
        glEnd ();

    }
    else {

        Connection *connection = game->GetWorld ()->GetPlayer ()->GetConnection ();
        // ReImagined (GW-10): Glasswire draws the route as a glowing line with moving packets
        bool riRouteDrawn = false;
        {
            int n = connection->vlocations.Size ();
            int *xy = new int [ n * 2 + 2 ];
            int traceFrom = -1;
            for ( int ri = 0; ri < n; ++ri ) {
                VLocation *vl = game->GetWorld ()->GetVLocation ( connection->vlocations.GetData (ri) );
                UplinkAssert ( vl );
                xy [ri*2] = button->x + GetScaledX ( vl->x, WORLDMAP_SMALL );
                xy [ri*2+1] = button->y + GetScaledY ( vl->y, WORLDMAP_SMALL );
                if ( traceFrom < 0 && connection->TraceInProgress () && connection->traceprogress == n - ri - 1 &&
                     game->GetWorld ()->GetPlayer ()->gateway.HasHUDUpgrade (HUDUPGRADE_MAPSHOWSTRACE) ) traceFrom = ri;
            }
            riRouteDrawn = RiGlassMapRoute ( xy, n, traceFrom, (float) ( EclGetAccurateTime () / 1400.0 ), 1 );
            delete [] xy;
        }
        if ( !riRouteDrawn ) {

        // Draw the lines

        glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
        glLineWidth ( 2.0 );        
        glLineStipple ( 1, stipplepattern );    
        glEnable ( GL_LINE_STIPPLE );

        glBegin ( GL_LINE_STRIP );

            for ( int li = 0; li < connection->vlocations.Size (); ++li ) {

                VLocation *vl = game->GetWorld ()->GetVLocation ( connection->vlocations.GetData (li) );
                UplinkAssert ( vl );
                glVertex2i ( button->x + GetScaledX ( vl->x, WORLDMAP_SMALL ), button->y + GetScaledY ( vl->y, WORLDMAP_SMALL ) );

                if ( connection->TraceInProgress () &&
                     connection->traceprogress == (connection->vlocations.Size () - li - 1) &&
                     game->GetWorld ()->GetPlayer ()->gateway.HasHUDUpgrade (HUDUPGRADE_MAPSHOWSTRACE) ) {
                    glColor4f ( 1.0f, 0.0f, 0.0f, 1.0f );
                    glVertex2i ( button->x + GetScaledX ( vl->x, WORLDMAP_SMALL ), button->y + GetScaledY ( vl->y, WORLDMAP_SMALL ) );                        
                }

            }

        glEnd ();

        glLineWidth ( 1.0 );
        glDisable ( GL_LINE_STIPPLE );
        }   // ReImagined (GW-10)
        glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );

        // Draw the dots

        glBegin ( GL_QUADS );

            for ( int di = 0; di < connection->vlocations.Size (); ++di ) {

                VLocation *vl = game->GetWorld ()->GetVLocation ( connection->vlocations.GetData (di) );
                UplinkAssert ( vl );

                int x = button->x + GetScaledX ( vl->x, WORLDMAP_SMALL );
                int y = button->y + GetScaledY ( vl->y, WORLDMAP_SMALL );

                glVertex2i ( x - 1, y - 1 );
                glVertex2i ( x + 2, y - 1 );
                glVertex2i ( x + 2, y + 2 );
                glVertex2i ( x - 1, y + 2 );

                if ( connection->traceprogress == (connection->vlocations.Size () - di - 1) &&
                     game->GetWorld ()->GetPlayer ()->gateway.HasHUDUpgrade (HUDUPGRADE_MAPSHOWSTRACE) )
                    glColor4f ( 1.0f, 0.0f, 0.0f, 1.0f );

            }

        glEnd ();

    }

    //
    // Draw red circles over computers infected with Revelation
    //

    glBegin ( GL_QUADS );

        for ( int i = 0; i < game->GetWorld ()->plotgenerator.infected.Size (); ++i ) {

            char *ip = game->GetWorld ()->plotgenerator.infected.GetData (i);
            UplinkAssert (ip);

            VLocation *vl = game->GetWorld ()->GetVLocation (ip);
            UplinkAssert (vl);
        
            int x = button->x + GetScaledX ( vl->x, WORLDMAP_SMALL );
            int y = button->y + GetScaledY ( vl->y, WORLDMAP_SMALL );

            glColor4f ( revelationColour, 0.0f, 0.0f, 1.0f );
            glVertex2i ( x - 3, y - 3 );
            glVertex2i ( x + 4, y - 3 );
            glVertex2i ( x + 4, y + 4 );
            glVertex2i ( x - 3, y + 4 );

            revelationColour -= 0.09f;
            if ( revelationColour < 0.0f ) revelationColour = 1.0f;

        }

    glEnd ();

    if ( highlighted || clicked ) {

        RiPalColour ( RI_PAL_EDGE, 1.0f, 0.4f, 0.4f, 0.8f );   // ReImagined (GW-12): palette edge
        border_draw ( button );

    }
	else {

		RiPalColour ( RI_PAL_EDGE, 1.0f, 81 / 255.0f, 138 / 255.0f, 215 / 255.0f );   // ReImagined (GW-12): palette edge
		border_draw ( button );

	}

}

class FrameRate {
public:
  FrameRate(unsigned desiredFrameRate /* Frames per second */)
    : frameDuration( 1000 / desiredFrameRate ),
      lastFrame(0)
  {
  }

  void drawingNow() {
    lastFrame = (int) EclGetAccurateTime();
  };

  bool shouldDrawNow() {
    return EclGetAccurateTime() - lastFrame  > frameDuration;
  }

private:
  unsigned lastFrame;
  unsigned frameDuration;
};

void WorldMapInterface::DrawWorldMapLarge ( Button *button, bool highlighted, bool clicked )
{
#ifdef LIMIT_FRAMERATE
  static FrameRate frameRate(10); /* 1 times a second */

  if (!frameRate.shouldDrawNow()) 
    return;

  frameRate.drawingNow();
#endif 

    UplinkAssert ( button );

	glPushAttrib ( GL_ALL_ATTRIB_BITS );

    //
    // Draw the background image
    //

    /* Draw the image */
	glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );
	glEnable ( GL_TEXTURE_2D );      
	Image *image = button->image_standard;	    
    UplinkAssert (image);

	// uncommented, load texture only once.

	static GLuint texId = 0;

	if ( texId != 0 && largeMapReload ) {		// ReImagined (D3)
		glDeleteTextures ( 1, &texId );
		texId = 0;
	}
	largeMapReload = false;

	if (texId == 0) {
		glGenTextures ( 1, &texId );
		glBindTexture ( GL_TEXTURE_2D, texId );
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		
		// Better speed at the price of lesser image quality ???
		//glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		//image->Scale ( image->Width() * 2, image->Height() * 2 );
		
		glTexImage2D ( GL_TEXTURE_2D, 0, GL_RGB, image->PixelWidth(), image->PixelHeight(), 0, GL_RGB, GL_UNSIGNED_BYTE, image->GetRGBPixels() );   // ReImagined (GW-9): hi-res art
	}

	glBindTexture ( GL_TEXTURE_2D, texId );

	// Removed in favor of the upper code.

	//glBindTexture ( GL_TEXTURE_2D, 1 );
	//glTexImage2D ( GL_TEXTURE_2D, 0, GL_RGB, image->PixelWidth(), image->PixelHeight(), 0, GL_RGB, GL_UNSIGNED_BYTE, image->GetRGBPixels() );   // ReImagined (GW-9): hi-res art

	// ** used to be here **

    float windowW = 1.0f / zoom;
    float windowH = 1.0f / zoom;

	glBegin(GL_QUADS);
		glTexCoord2f(scrollX, 1.0f - scrollY);                       glVertex2i(button->x, button->y);
		glTexCoord2f(scrollX + windowW, 1.0f - scrollY); 	        glVertex2i(button->x + button->width, button->y);
		glTexCoord2f(scrollX + windowW, 1.0f - (scrollY + windowH)); glVertex2i(button->x + button->width, button->y + button->height);
		glTexCoord2f(scrollX, 1.0f - (scrollY + windowH));           glVertex2i(button->x, button->y + button->height);
	glEnd ();

    glDisable ( GL_TEXTURE_2D );

    //
    // Gimme a border
    //

	RiPalColour ( RI_PAL_EDGE, 1.0f, 81 / 255.0f, 138 / 255.0f, 215 / 255.0f );   // ReImagined (GW-12): palette edge
	border_draw ( button );

    //
    // Clipping

	int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
	glScissor ( button->x, screenheight - (button->y + button->height), button->width, button->height );	
	glEnable ( GL_SCISSOR_TEST );

    //
    // Draw the text labels, dots etc
    //

    WorldMapInterface *wmi = (WorldMapInterface *) &(game->GetInterface ()->GetLocalInterface ()->GetHUD ()->wmi);
    UplinkAssert (wmi);

    wmi->DrawAllObjects ();

    //
    // Draw red circles over computers infected with Revelation
    //

    glBegin ( GL_QUADS );

        for ( int j = 0; j < game->GetWorld ()->plotgenerator.infected.Size (); ++j ) {

            char *ip = game->GetWorld ()->plotgenerator.infected.GetData (j);
            UplinkAssert (ip);

            VLocation *vl = game->GetWorld ()->GetVLocation (ip);
            UplinkAssert (vl);
        
            int x = button->x + GetScaledX ( vl->x, WORLDMAP_LARGE );
            int y = button->y + GetScaledY ( vl->y, WORLDMAP_LARGE );

            glColor4f ( revelationColour, 0.0f, 0.0f, 1.0f );
            glVertex2i ( x - 6, y - 6 );
            glVertex2i ( x + 7, y - 7 );
            glVertex2i ( x + 7, y + 7 );
            glVertex2i ( x - 6, y + 7 );

            revelationColour -= 0.09f;
            if ( revelationColour < 0.0f ) 
                revelationColour = 1.0f;

        }

    glEnd ();

    // ReImagined (A12): saved routes and the last route as thin lines under the live route
    if ( showroutes ) DrawRouteOverlay ( button );

    //
    // Draw connecting lines over the players connection
    //

    Connection *connection = game->GetWorld ()->GetPlayer ()->GetConnection ();
    // ReImagined (GW-10): Glasswire draws the route as a glowing line with moving packets
    bool riRouteDrawn = false;
    {
        int n = connection->vlocations.Size ();
        int *xy = new int [ n * 2 + 2 ];
        int traceFrom = -1;
        for ( int ri = 0; ri < n; ++ri ) {
            VLocation *vl = game->GetWorld ()->GetVLocation ( connection->vlocations.GetData (ri) );
            UplinkAssert ( vl );
            xy [ri*2] = button->x + GetScaledX ( vl->x, WORLDMAP_LARGE );
            xy [ri*2+1] = button->y + GetScaledY ( vl->y, WORLDMAP_LARGE );
            if ( traceFrom < 0 && connection->TraceInProgress () && connection->traceprogress == n - ri - 1 &&
                 game->GetWorld ()->GetPlayer ()->gateway.HasHUDUpgrade (HUDUPGRADE_MAPSHOWSTRACE) ) traceFrom = ri;
        }
        riRouteDrawn = RiGlassMapRoute ( xy, n, traceFrom, (float) ( EclGetAccurateTime () / 1400.0 ), 2 );
        delete [] xy;
    }
    if ( !riRouteDrawn ) {

    glLineWidth ( 2.0 );
    glColor4f ( 1.0f, 1.0f, 1.0f, 1.0f );

    glLineStipple ( 2, stipplepattern );
    glEnable ( GL_LINE_STIPPLE );

    glBegin ( GL_LINE_STRIP );

        for ( int i = 0; i < connection->vlocations.Size (); ++i ) {

            VLocation *vl = game->GetWorld ()->GetVLocation ( connection->vlocations.GetData (i) );
            UplinkAssert ( vl );

            int xpos = button->x + GetScaledX ( vl->x, WORLDMAP_LARGE );
            int ypos = button->y + GetScaledY ( vl->y, WORLDMAP_LARGE );

            glVertex2i ( xpos, ypos );

            if ( connection->TraceInProgress () &&
                 connection->traceprogress == (connection->vlocations.Size () - i - 1) &&
                 game->GetWorld ()->GetPlayer ()->gateway.HasHUDUpgrade (HUDUPGRADE_MAPSHOWSTRACE) ) {
                glColor4f ( 1.0f, 0.0f, 0.0f, 1.0f );
                glVertex2i ( xpos, ypos );                
            }

        }

    glEnd ();


	glLineWidth ( 1.0 );
    glDisable ( GL_LINE_STIPPLE );
    }   // ReImagined (GW-10)
    glDisable ( GL_SCISSOR_TEST );

  	glPopAttrib ();

}

void WorldMapInterface::DrawLocation ( Button *button, bool highlighted, bool clicked )
{

	if ( !button ) return;

    //
    // Am I visible?

    MapRectangle mapRect = GetLargeMapRect();
    MapRectangle buttonRect ( button->x - 2, button->y - 2, button->width + 4, button->height + 4 );
    if ( !mapRect.contains ( buttonRect ) )
        return;

    // Get some useful information about this location

    char ip [ SIZE_VLOCATION_IP ];

	if ( strncmp ( button->name, "worldmaptempcon", sizeof("worldmaptempcon") - 1 ) == 0 ) {
		strncpy ( ip, button->caption, SIZE_VLOCATION_IP );
		ip [ SIZE_VLOCATION_IP - 1 ] = '\0';
	}
	else {
	    //int index;
		//sscanf ( button->name, "worldmap %s %d", ip, &index );
		sscanf ( button->name, "worldmap %s", ip );
	}

    // If the player has an account, draw a surrounding box
    
	//int accesslevel = game->GetWorld ()->GetPlayer ()->HasAccount (ip);
    //if ( accesslevel != -1 ) {
	int accesslevel = button->userinfo;
    if ( accesslevel > 0 ) {
        
        int x = button->x - 2;
        int y = button->y - 2;
        int w = button->width + 3;
        int h = button->height + 3;
        
        if ( accesslevel > 1 ) {
            glLineStipple ( 1, stipplepattern );        
            glEnable ( GL_LINE_STIPPLE );
            x -= 1;
            y -= 1;
            w += 2;
            h += 2;
        }
                        
        glColor3f ( 1.0f, 1.0f, 1.0f );        

		glBegin ( GL_LINE_LOOP );
			glVertex2i ( x, y + h );
			glVertex2i ( x, y );
			glVertex2i ( x + w, y );
			glVertex2i ( x + w, y + h );
		glEnd ();

        glDisable ( GL_LINE_STIPPLE );

    }

    RiBounceDrawMark ( ip, button->x, button->y, button->width, button->height );	// ReImagined (bounce): cross on servers you cannot bounce through

    // If the player is highlighting this button, print some text in a box

    if ( clicked || highlighted ) {

        VLocation *vl = game->GetWorld ()->GetVLocation ( ip );
        UplinkAssert ( vl );
        Computer *comp = vl->GetComputer ();        

        Button *largemap = EclGetButton ( "worldmap_largemap" );
        UplinkAssert (largemap);

        int screenheight = app->GetOptions ()->GetOptionValue ( "graphics_screenheight" );
		int scissorX = largemap->x;
		int scissorY = screenheight - (largemap->y + largemap->height);
		int scissorW = largemap->width;
		int scissorH = largemap->height;
        glScissor ( scissorX, scissorY, scissorW, scissorH );    
        glEnable ( GL_SCISSOR_TEST );

		// Draw a box behind the text

		int x = button->x - 15;
		int y = button->y + 20;
		
		char msg[256];
		
		UtFormat ( msg, sizeof ( msg ), UT("localint.worldmap.owner", "Owner: {1}"), comp->companyname );
		int w1 = GciTextWidth(msg) + 10;

		UtFormat ( msg, sizeof ( msg ), UT("localint.worldmap.ip", "IP: {1}"), ip );
		int w2 = GciTextWidth(msg) + 10;

		int w = w1 > w2 ? w1 : w2;
		int h = 26;

		// Make sure the info box doesn't get clipped

		if ( x < 0 ) x = 0;
		if ( y < 0 ) y = 0;
		if ( x + w + 2 > largemap->x + largemap->width )  x = largemap->x + largemap->width - w - 2;
		if ( y + h + 2 > largemap->y + largemap->height ) y = largemap->y + largemap->height - h - 2;

		// Draw the box

		glBegin ( GL_QUADS );		
			glColor3ub ( 8, 20, 0 );		glVertex2i ( x, y + h );
			glColor3ub ( 8, 20, 124 );		glVertex2i ( x, y );
			glColor3ub ( 8, 20, 0 );		glVertex2i ( x + w, y );
			glColor3ub ( 8, 20, 124 );		glVertex2i ( x + w, y + h );
		glEnd ();

		RiPalColour ( RI_PAL_EDGE, 1.0f, 81 / 255.0f, 138 / 255.0f, 215 / 255.0f );   // ReImagined (GW-12): palette edge

		glBegin ( GL_LINE_LOOP );
			glVertex2i ( x, y + h );
			glVertex2i ( x, y );
			glVertex2i ( x + w, y );
			glVertex2i ( x + w, y + h );
		glEnd ();
		

		// Draw the text

        char line1 [64], line2 [128];
        UtFormat ( line1, sizeof ( line1 ), UT("localint.worldmap.ip", "IP: {1}"), ip );
        UtFormat ( line2, sizeof ( line2 ), UT("localint.worldmap.owner", "Owner: {1}"), comp->companyname );
        glColor3f ( 1.0f, 1.0f, 1.0f );
		GciDrawText ( x + 5, y + 10, line1 );
        GciDrawText ( x + 5, y + 20, line2 );

        glDisable ( GL_SCISSOR_TEST );

    }

}

static void OverlayLine ( const std::vector<std::string> &ips, int ox, int oy )
{
    // GetScaledX/Y assert on out of range positions, so check first
    glBegin ( GL_LINE_STRIP );
    for ( size_t i = 0; i < ips.size (); ++i ) {
        VLocation *vl = game->GetWorld ()->GetVLocation ( (char *) ips [i].c_str () );
        if ( !vl || vl->x < 0 || vl->x >= VIRTUAL_WIDTH || vl->y < 0 || vl->y >= VIRTUAL_HEIGHT ) continue;
        glVertex2i ( ox + WorldMapInterface::ScaledX ( vl->x ), oy + WorldMapInterface::ScaledY ( vl->y ) );
    }
    glEnd ();
}

void WorldMapInterface::DrawRouteOverlay ( Button *button )
{
    static const float colours [6][3] = { {0.3f,0.9f,0.9f}, {0.9f,0.6f,0.2f}, {0.6f,0.9f,0.3f},
                                          {0.9f,0.4f,0.8f}, {0.5f,0.6f,1.0f}, {0.9f,0.9f,0.4f} };

    glEnable ( GL_BLEND );
    glBlendFunc ( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    glLineWidth ( 1.0f );

    // Saved named routes, one colour each, faint
    for ( int r = 0; r < RiRouteCount (); ++r ) {
        const RiRoute *route = RiRouteAt ( r );
        if ( !route ) continue;
        const float *c = colours [r % 6];
        glColor4f ( c [0], c [1], c [2], 0.45f );
        OverlayLine ( route->ips, button->x, button->y );
    }

    // Last route, amber, a little stronger
    const std::vector<std::string> &last = RiRouteLast ();
    if ( last.size () > 1 ) {
        glColor4f ( 1.0f, 0.75f, 0.1f, 0.7f );
        glLineWidth ( 2.0f );
        OverlayLine ( last, button->x, button->y );
        glLineWidth ( 1.0f );
    }

    glDisable ( GL_BLEND );
}

