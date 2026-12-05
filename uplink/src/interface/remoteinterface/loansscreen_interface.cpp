
#include "eclipse.h"


#include "app/app.h"
#include "app/globals.h"
#include "app/serialise.h"
#include "app/opengl_interface.h"

#include "game/game.h"
#include "game/data/data.h"

#include "world/world.h"
#include "world/player.h"
#include "world/computer/computer.h"
#include "world/computer/bankcomputer.h"

#include "interface/interface.h"
#include "interface/remoteinterface/remoteinterface.h"
#include "interface/remoteinterface/loansscreen_interface.h"

#include "reimagined/localization/localization.h"	// ReImagined (D1-bulk)
#include "mmgr.h"



LoansScreenInterface::LoansScreenInterface ()
{
	
	account = NULL;
	loanchange = 0;

}

LoansScreenInterface::~LoansScreenInterface ()
{
}

bool LoansScreenInterface::EscapeKeyPressed ()
{

    CloseClick (NULL);
    return true;

}

void LoansScreenInterface::IncreaseLoanClick ( Button *button )
{

	LoansScreenInterface *thisint = (LoansScreenInterface *) GetInterfaceScreen ( SCREEN_LOANSSCREEN );
	UplinkAssert (thisint);

	Person *accountowner;
	if ( thisint->account && thisint->IsVisible () && ( accountowner = thisint->account->GetPerson () ) ) {
		
		// Make sure we don't take out too much

		int maxcredit = thisint->account->loan + accountowner->rating.creditrating * 100;

		if ( thisint->account->loan < maxcredit ) {

			thisint->loanchange += 100;
			if ( thisint->account->loan + thisint->loanchange > maxcredit ) 
				thisint->loanchange = maxcredit - thisint->account->loan;

			int newloan = thisint->account->loan + thisint->loanchange;
			int newbalance = thisint->account->balance + thisint->loanchange;

			// Update the balance

			char balance [16];
			UplinkSnprintf ( balance, sizeof ( balance ), "%d", newbalance );
			EclGetButton ( "loansscreen_balance" )->SetCaption ( balance );
		
			// Update the loan

			char loan [16];
			UplinkSnprintf ( loan, sizeof ( loan ), "%d", newloan );
			EclGetButton ( "loansscreen_loan" )->SetCaption ( loan );

			// Update the interest rate 

			char rate [16];
			if		( newloan <= SMALLLOAN_MAX ) {			UtFormat ( rate, sizeof ( rate ), UT("remote.loansscreen.apr", "({1}% apr)"), UtArg ( (int) ( int (100.0 * SMALLLOAN_INTEREST) ) ) );		// ReImagined (D1-bulk)
			} else if ( newloan <= MEDIUMLOAN_MAX ) {		UtFormat ( rate, sizeof ( rate ), UT("remote.loansscreen.apr", "({1}% apr)"), UtArg ( (int) ( int (100.0 * MEDIUMLOAN_INTEREST) ) ) );		// ReImagined (D1-bulk)
			} else if ( newloan <= LARGELOAN_MAX ) {		UtFormat ( rate, sizeof ( rate ), UT("remote.loansscreen.apr", "({1}% apr)"), UtArg ( (int) ( int (100.0 * LARGELOAN_INTEREST) ) ) );		// ReImagined (D1-bulk)
			} else {										UtFormat ( rate, sizeof ( rate ), UT("remote.loansscreen.apr", "({1}% apr)"), UtArg ( (int) ( int (100.0 * MAXLOAN_INTEREST) ) ) );		// ReImagined (D1-bulk)
			}

			EclGetButton ( "loansscreen_loanrate" )->SetCaption ( rate );

		}

	}

}

void LoansScreenInterface::DecreaseLoanClick ( Button *button )
{

	LoansScreenInterface *thisint = (LoansScreenInterface *) GetInterfaceScreen ( SCREEN_LOANSSCREEN );
	UplinkAssert (thisint);

	Person *accountowner;
	if ( thisint->account && thisint->IsVisible () && ( accountowner = thisint->account->GetPerson () ) ) {
		
		thisint->loanchange -= 100;
		if ( thisint->account->loan + thisint->loanchange < 0 ) thisint->loanchange = thisint->account->loan * -1;

		int newloan = thisint->account->loan + thisint->loanchange;
		int newbalance = thisint->account->balance + thisint->loanchange;

		// Update the balance

		char balance [16];
		UplinkSnprintf ( balance, sizeof ( balance ), "%d", newbalance );
		EclGetButton ( "loansscreen_balance" )->SetCaption ( balance );
	
		// Update the loan

		char loan [16];
		UplinkSnprintf ( loan, sizeof ( loan ), "%d", newloan );
		EclGetButton ( "loansscreen_loan" )->SetCaption ( loan );

		// Update the interest rate 

		char rate [16];
		if		( newloan <= SMALLLOAN_MAX ) {			UtFormat ( rate, sizeof ( rate ), UT("remote.loansscreen.apr", "({1}% apr)"), UtArg ( (int) ( int (100.0 * SMALLLOAN_INTEREST) ) ) );		// ReImagined (D1-bulk)
		} else if ( newloan <= MEDIUMLOAN_MAX ) {		UtFormat ( rate, sizeof ( rate ), UT("remote.loansscreen.apr", "({1}% apr)"), UtArg ( (int) ( int (100.0 * MEDIUMLOAN_INTEREST) ) ) );		// ReImagined (D1-bulk)
		} else if ( newloan <= LARGELOAN_MAX ) {		UtFormat ( rate, sizeof ( rate ), UT("remote.loansscreen.apr", "({1}% apr)"), UtArg ( (int) ( int (100.0 * LARGELOAN_INTEREST) ) ) );		// ReImagined (D1-bulk)
		} else {										UtFormat ( rate, sizeof ( rate ), UT("remote.loansscreen.apr", "({1}% apr)"), UtArg ( (int) ( int (100.0 * MAXLOAN_INTEREST) ) ) );		// ReImagined (D1-bulk)
		}

		EclGetButton ( "loansscreen_loanrate" )->SetCaption ( rate );
		
	}

}

void LoansScreenInterface::CloseClick ( Button *button )
{

	// Update the account if changed

	LoansScreenInterface *thisint = (LoansScreenInterface *) GetInterfaceScreen ( SCREEN_LOANSSCREEN );
	UplinkAssert (thisint);

	Person *accountowner;
	if ( thisint->account && thisint->loanchange != 0 && ( accountowner = thisint->account->GetPerson () ) ) {

		thisint->account->loan += thisint->loanchange;
		thisint->account->balance += thisint->loanchange;

        int creditchange = thisint->loanchange / 100;
        accountowner->rating.ChangeCreditRating ( creditchange *-1 );

	}

	// Go to the next page

	int nextpage = thisint->GetComputerScreen ()->nextpage;
	if ( nextpage != -1 ) 
        game->GetInterface ()->GetRemoteInterface ()->RunScreen ( nextpage, thisint->GetComputerScreen ()->GetComputer () );

}

void LoansScreenInterface::Create ()
{

	if ( cs ) Create ( cs );
	else printf ( "LoansScreenInterface::Create, tried to create when GenericScreen==NULL\n" );

}

void LoansScreenInterface::Create ( ComputerScreen *newcs )
{

	cs = newcs;

	// Look up the BankAccount object and store it
	Computer *comp = cs->GetComputer ();
	UplinkAssert (comp->GetOBJECTID () == OID_BANKCOMPUTER );
	BankComputer *bank = (BankComputer *) comp;

	// Look up the account number based on the log in name
	Record *rec = bank->recordbank.GetRecordFromName ( game->GetInterface ()->GetRemoteInterface ()->security_name );
	if ( !rec ) {
		account = NULL;
		return;
	}

	char *accno = rec->GetField ( RECORDBANK_ACCNO );
	if ( !accno ) {
		account = NULL;
		return;
	}

	// Now look up the account based on that account number
	account = bank->accounts.GetData ( accno );

	if ( !IsVisible () ) {

		EclRegisterButton ( 80, 60, 350, 25, GetComputerScreen ()->maintitle, "", "loansscreen_maintitle" );
		EclRegisterButtonCallbacks ( "loansscreen_maintitle", DrawMainTitle, NULL, NULL, NULL );
		EclRegisterButton ( 80, 80, 350, 20, GetComputerScreen ()->subtitle, "", "loansscreen_subtitle" );
		EclRegisterButtonCallbacks ( "loansscreen_subtitle", DrawSubTitle, NULL, NULL, NULL );

		// Account Name

		EclRegisterButton ( 70, 150, 100, 15, UT("remote.loansscreen.account_name", "Account Name"), UT("remote.loansscreen.shows_the_name_your_account_tip", "Shows the name your account is in"), "loansscreen_accountname_title" );		// ReImagined (D1-bulk)
		EclRegisterButton ( 190, 150, 100, 15, "Accessing...", "", "loansscreen_accountname" );
		EclRegisterButtonCallbacks ( "loansscreen_accountname", textbutton_draw, NULL, NULL, NULL );

		// Account number

		EclRegisterButton ( 70, 175, 100, 15, UT("remote.loansscreen.account_no", "Account No."), UT("remote.loansscreen.shows_your_account_number_tip", "Shows your account number"), "loansscreen_accountnumber_title" );		// ReImagined (D1-bulk)
		EclRegisterButton ( 190, 175, 100, 15, "Accessing...", "", "loansscreen_accountnumber" );
		EclRegisterButtonCallbacks ( "loansscreen_accountnumber", textbutton_draw, NULL, NULL, NULL );

		// Balance

		EclRegisterButton ( 70, 200, 100, 15, UT("remote.loansscreen.balance", "Balance"), UT("remote.loansscreen.shows_your_bank_balance_tip", "Shows your bank balance"), "loansscreen_balance_title" );		// ReImagined (D1-bulk)
		EclRegisterButton ( 190, 200, 100, 15, "Accessing...", "", "loansscreen_balance" );
		EclRegisterButtonCallbacks ( "loansscreen_balance", textbutton_draw, NULL, NULL, NULL );

		// Loan

		EclRegisterButton ( 70, 225, 100, 15, UT("remote.loansscreen.loan", "Loan"), UT("remote.loansscreen.shows_your_the_size_of_tip", "Shows your the size of your loan"), "loansscreen_loan_title" );		// ReImagined (D1-bulk)
		EclRegisterButton ( 190, 225, 100, 15, "Accessing...", "", "loansscreen_loan" );
		EclRegisterButtonCallbacks ( "loansscreen_loan", textbutton_draw, NULL, NULL, NULL );

		// Interest rate

		EclRegisterButton ( 300, 225, 80, 15, "", "", "loansscreen_loanrate" );
		EclRegisterButtonCallbacks ( "loansscreen_loanrate", textbutton_draw, NULL, NULL, NULL );


		if ( account ) {

			// Account name

			EclGetButton ( "loansscreen_accountname" )->SetCaption ( account->name );

			// Account number

			char accno [16];
			UplinkSnprintf ( accno, sizeof ( accno ), "%d", account->accountnumber );
			EclGetButton ( "loansscreen_accountnumber" )->SetCaption ( accno );

			// Update the balance

			char balance [16];
			UplinkSnprintf ( balance, sizeof ( balance ), "%d", account->balance );
			EclGetButton ( "loansscreen_balance" )->SetCaption ( balance );
		
			// Update the loan

			char loan [16];
			UplinkSnprintf ( loan, sizeof ( loan ), "%d", account->loan );
			EclGetButton ( "loansscreen_loan" )->SetCaption ( loan );

			// Update the interest rate 

			char rate [16];
			if		( account->loan <= SMALLLOAN_MAX ) {		UtFormat ( rate, sizeof ( rate ), UT("remote.loansscreen.apr", "({1}% apr)"), UtArg ( (int) ( int (100.0 * SMALLLOAN_INTEREST) ) ) );		// ReImagined (D1-bulk)
			} else if ( account->loan <= MEDIUMLOAN_MAX ) {		UtFormat ( rate, sizeof ( rate ), UT("remote.loansscreen.apr", "({1}% apr)"), UtArg ( (int) ( int (100.0 * MEDIUMLOAN_INTEREST) ) ) );		// ReImagined (D1-bulk)
			} else if ( account->loan <= LARGELOAN_MAX ) {		UtFormat ( rate, sizeof ( rate ), UT("remote.loansscreen.apr", "({1}% apr)"), UtArg ( (int) ( int (100.0 * LARGELOAN_INTEREST) ) ) );		// ReImagined (D1-bulk)
			} else {											UtFormat ( rate, sizeof ( rate ), UT("remote.loansscreen.apr", "({1}% apr)"), UtArg ( (int) ( int (100.0 * MAXLOAN_INTEREST) ) ) );		// ReImagined (D1-bulk)
			}

			EclGetButton ( "loansscreen_loanrate" )->SetCaption ( rate );

			loanchange = 0;

		}
		else {

			EclGetButton ( "loansscreen_accountname" )->SetCaption ( UT("remote.loansscreen.unknown", "Unknown") );		// ReImagined (D1-bulk)
			EclGetButton ( "loansscreen_accountnumber" )->SetCaption ( UT("remote.loansscreen.unknown", "Unknown") );		// ReImagined (D1-bulk)

		}

		// Increase loan button

		EclRegisterButton ( 150, 260, 100, 15, UT("remote.loansscreen.increase_loan", "Increase loan"), UT("remote.loansscreen.click_to_take_out_a_tip", "Click to take out a larger loan"), "loansscreen_increaseloan" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "loansscreen_increaseloan", IncreaseLoanClick );

		// Pay off loan button

		EclRegisterButton ( 150, 280, 100, 15, UT("remote.loansscreen.decrease_loan", "Decrease loan"), UT("remote.loansscreen.click_to_pay_off_some_tip", "Click to pay off some of the loan"), "loansscreen_decreaseloan" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "loansscreen_decreaseloan", DecreaseLoanClick );

		// Max available loan button

		char maxloan [32];
		Person *accountowner;
		if ( account && ( accountowner = account->GetPerson () ) ) {
			UtFormat ( maxloan, sizeof ( maxloan ), UT("remote.loansscreen.max_loan_c", "Max loan: {1}c"), UtArg ( (int) ( account->loan + accountowner->rating.creditrating * 100 ) ) );		// ReImagined (D1-bulk)
		}
		else {
			UplinkStrncpy ( maxloan, "Max loan: 0dc", sizeof ( maxloan ) );
		}

		EclRegisterButton ( 270, 260, 100, 15, maxloan, "", "loansscreen_maxloan" );
		EclRegisterButtonCallbacks ( "loansscreen_maxloan", textbutton_draw, NULL, NULL, NULL );
		
		// OK button

		EclRegisterButton ( 150, 340, 100, 15, UT("remote.loansscreen.ok", "OK"), UT("remote.loansscreen.return_to_the_account_management_tip", "Return to the account management screen"), "loansscreen_close" );		// ReImagined (D1-bulk)
		EclRegisterButtonCallback ( "loansscreen_close", CloseClick ); 


	}

}

void LoansScreenInterface::Remove ()
{
	
	if ( IsVisible () ) {

		EclRemoveButton ( "loansscreen_maintitle" );
		EclRemoveButton ( "loansscreen_subtitle" );

		EclRemoveButton ( "loansscreen_accountname_title" );
		EclRemoveButton ( "loansscreen_accountname" );

		EclRemoveButton ( "loansscreen_accountnumber_title" );
		EclRemoveButton ( "loansscreen_accountnumber" );

		EclRemoveButton ( "loansscreen_balance_title" );
		EclRemoveButton ( "loansscreen_balance" );

		EclRemoveButton ( "loansscreen_loan_title" );
		EclRemoveButton ( "loansscreen_loan" );
		EclRemoveButton ( "loansscreen_loanrate" );

		EclRemoveButton ( "loansscreen_increaseloan" );
		EclRemoveButton ( "loansscreen_decreaseloan" );
		EclRemoveButton ( "loansscreen_maxloan" );

		EclRemoveButton ( "loansscreen_close" );

	}

}

void LoansScreenInterface::Update ()
{
}

bool LoansScreenInterface::IsVisible ()
{
	
	return ( EclGetButton ( "loansscreen_maintitle" ) != NULL );

}

int LoansScreenInterface::ScreenID ()
{

	return SCREEN_LOANSSCREEN;

}


GenericScreen *LoansScreenInterface::GetComputerScreen ()
{

	return (GenericScreen *) cs;

}

