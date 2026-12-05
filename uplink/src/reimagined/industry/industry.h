// ReImagined (parody companies): industries.
//
// Every company in data/companies/*.json can name an "industry" (data/industries/*.json).
// The industry decides what the company's contracts are about, which stock market sector
// it trades in, how it talks in contract text and what satirical news it makes.
// Companies without an industry (story companies, random vanilla ones) behave as before.
//
// Nothing is saved: the industry of a company is read from the data files by name, so it
// also works for saves made before this feature existed.

#ifndef _included_reimagined_industry_h
#define _included_reimagined_industry_h

#include <string>

// Industry id of a company ("chips", "pharma", ...), "" if it has none.
const char *RiIndustryOf ( const char *companyname );

// Display name of the industry of a company ("Semiconductors"), "" if none.
const char *RiIndustryNameOf ( const char *companyname );

// One-line description of what the company does ("" if none).
const char *RiIndustryAboutOf ( const char *companyname );

// Market sector (RiSector in market.h) for a company, or -1 if its industry names none.
int RiIndustrySectorOf ( const char *companyname );

// What the company's computers hold that others want (the "assets" of its industry): the file
// name stems, in data order. Used by C7 extortion to name the valuable files on its machines.
int         RiIndustryAssetCount ( const char *companyname );
const char *RiIndustryAssetFile  ( const char *companyname, int index );

// Number of loaded industries / companies that have one, for tests and the dump.
int RiIndustryCount ();
int RiIndustryCompanyCount ();

// Every company with this industry id (data order).
int         RiIndustryMemberCount ( const char *industryid );
const char *RiIndustryMember ( const char *industryid, int index );

// A satirical news item for a company of this industry ({company}/{industry} filled in).
// False if the company has no industry or the industry has no news.
bool RiIndustryRandomNews ( const char *companyname, std::string &headline, std::string &body );

// Industry news waiting to be posted (scandal stages, aftermath of the player's jobs).
int  RiIndustryPendingNews ();

// Starts a scandal about this company now (first stage posted at once). For tests.
bool RiIndustryForceScandal ( const char *companyname );

// Self test used by the smoke tests: data consistent, flavour text builds. Fills 'report'.
bool RiIndustrySelfTest ( std::string &report );

#endif
