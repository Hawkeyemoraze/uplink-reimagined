// MenuScreen.cpp: implementation of the MenuScreen class.
//
//////////////////////////////////////////////////////////////////////

#include "gucci.h"

#include "app/app.h"
#include "app/globals.h"
#include "app/serialise.h"

#include "world/computer/computerscreen/menuscreen.h"

#include "mmgr.h"


//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

MenuScreen::MenuScreen()
{

}

MenuScreen::~MenuScreen()
{
    
    DeleteLListData ( (LList <UplinkObject *> *) &options );

}

void MenuScreen::AddOption ( char *caption, char *tooltip, int nextpage, int security, int index )
{

	MenuScreenOption *mso = new MenuScreenOption ();
	mso->SetCaption ( caption );
	mso->SetTooltip ( tooltip );
	mso->SetNextPage ( nextpage );
	mso->SetSecurity ( security );

	if ( index == -1 )
		options.PutData ( mso );

	else
		options.PutDataAtIndex ( mso, index );

}

int MenuScreen::NumOptions  ()
{

	return options.Size ();

}

char *MenuScreen::GetCaption ( int index )
{

	UplinkAssert ( options.ValidIndex ( index ) );

	return (char *) options.GetData (index)->caption.c_str ();

}

char *MenuScreen::GetTooltip ( int index )
{

	UplinkAssert ( options.ValidIndex ( index ) );

	return (char *) options.GetData (index)->tooltip.c_str ();
	
}

int MenuScreen::GetNextPage ( int index )
{

	UplinkAssert ( options.ValidIndex ( index ) );

	return options.GetData (index)->nextpage;

}

int MenuScreen::GetSecurity ( int index )
{

	UplinkAssert ( options.ValidIndex ( index ) );

	return options.GetData (index)->security;

}

bool MenuScreen::Load ( FILE *file )
{

	LoadID ( file );

	if ( !ComputerScreen::Load ( file ) ) return false;

	if ( !LoadLList ( (LList <UplinkObject *> *) &options, file ) ) return false;

	LoadID_END ( file );

	return true;

}

void MenuScreen::Save ( FILE *file )
{

	SaveID ( file );

	ComputerScreen::Save ( file );

	SaveLList ( (LList <UplinkObject *> *) &options, file );

	SaveID_END ( file );

}

void MenuScreen::Print ()
{

	printf ( "MenuScreen : \n" );
	
	ComputerScreen::Print ();
	
	PrintLList ( (LList <UplinkObject *> *) &options );

}

char *MenuScreen::GetID ()
{

	return "SCR_MENU";

}

int MenuScreen::GetOBJECTID ()
{

	return OID_MENUSCREEN;

}



// ============================================================================



MenuScreenOption::MenuScreenOption ()
{

	caption.clear ();
	tooltip.clear ();
	nextpage = -1;
	security = 10;

}

MenuScreenOption::~MenuScreenOption ()
{
}

void MenuScreenOption::SetCaption ( char *newcaption )
{

	caption = newcaption ? newcaption : "";		// ReImagined: no length limit

}

void MenuScreenOption::SetTooltip ( char *newtooltip )
{

	tooltip = newtooltip ? newtooltip : "";		// ReImagined: no length limit

}

void MenuScreenOption::SetNextPage ( int newnextpage )
{

	nextpage = newnextpage;

}

void MenuScreenOption::SetSecurity ( int newsecurity )
{

	security = newsecurity;

}

bool MenuScreenOption::Load ( FILE *file )
{

	LoadID ( file );

	{	// ReImagined: dynamic read; same on-disk format as before
		char *loadedcaption = NULL;
		if ( !LoadDynamicStringPtr ( &loadedcaption, file ) ) return false;
		caption = loadedcaption ? loadedcaption : "";
		delete [] loadedcaption;
	}
	{
		char *loadedtooltip = NULL;
		if ( !LoadDynamicStringPtr ( &loadedtooltip, file ) ) return false;
		tooltip = loadedtooltip ? loadedtooltip : "";
		delete [] loadedtooltip;
	}

	if ( !FileReadData ( &nextpage, sizeof(nextpage), 1, file ) ) return false;
	if ( !FileReadData ( &security, sizeof(security), 1, file ) ) return false;

	LoadID_END ( file );

	return true;

}

void MenuScreenOption::Save ( FILE *file )
{

	SaveID ( file );

	SaveDynamicString ( (char *) caption.c_str (), file );
	SaveDynamicString ( (char *) tooltip.c_str (), file );		// ReImagined: same format as the sized variant

	fwrite ( &nextpage, sizeof(nextpage), 1, file );
	fwrite ( &security, sizeof(security), 1, file );

	SaveID_END ( file );

}

void MenuScreenOption::Print ()
{

	printf ( "MenuScreenOption : \n" );
	printf ( "\tNextPage = %d, Caption = %s\n", nextpage, caption );
	printf ( "\tTooltip = %s, security = %d\n", tooltip, security );

}

void MenuScreenOption::Update ()
{
}

char *MenuScreenOption::GetID ()
{

	return "MNUOPT";

}

int MenuScreenOption::GetOBJECTID ()
{

	return OID_MENUSCREENOPTION;

}

