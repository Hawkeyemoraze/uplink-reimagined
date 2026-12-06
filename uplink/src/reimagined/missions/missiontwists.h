// ReImagined (B6): mission twists. Timed contracts, multi-stage chains and
// investigation contracts, tracked while they live and saved in the
// extension chunk ("B6.missions"). See docs/reimagined/MISSIONS.md.

#ifndef _included_reimagined_missiontwists_h
#define _included_reimagined_missiontwists_h

#include <string>
#include <vector>

class Mission;
class Person;
class Company;
struct RiMissionChainDef;

// True if this profile gets B6 content (twists, chains, investigation
// contracts). Profiles created before B6 keep the vanilla contract mix.
bool RiMissionTwistsEnabled ();

// Starts tracking a contract the registry made (for events and time limits).
void RiMissionTrack ( Mission *mission, const char *id, unsigned flags );

// Gives a contract a time limit that starts when the player accepts it:
// rewrites its description and details and scales its payment.
void RiMissionMakeTimed ( Mission *mission, const char *id, int hours, double paymentscale );

// Posts the first stage of a multi-stage chain on the BBS. NULL if no stage
// could be generated this time.
Mission *RiMissionStartChain ( const RiMissionChainDef &def, Company *employer, double paymentscale );

// Multiplies a contract's payment (rounded to whole hundreds) and updates the
// payment line in its details.
void RiMissionScalePayment ( Mission *mission, double scale );

// Sets a mission description, cut to SIZE_MISSION_DESCRIPTION on a character boundary.
void RiMissionSetDescription ( Mission *mission, const char *text );

// Prefixes a mission description (keeps it within SIZE_MISSION_DESCRIPTION).
void RiMissionPrefixDescription ( Mission *mission, const char *prefix );

// Appends a paragraph to the BBS details and to the full details.
void RiMissionAddNote ( Mission *mission, const char *bbsnote, const char *fullnote );

// ---- called by the game ------------------------------------------------------

void RiMissionsUpdate ();                                       // Player::Update
void RiMissionsOnCompleted ( Mission *mission, Person *person ); // MissionGenerator::MissionCompleted
void RiMissionsOnFailed ( Mission *mission, Person *person );    // MissionGenerator::MissionFailed

// Contracts on the BBS react to their employer's state (cash crunch: fee cut or withdrawn; breach, takeover or
// boom: fee raised). Once per game hour from RiMissionsUpdate; 'force' runs it now (bot, tests). Returns the
// number of contracts changed. Accepted contracts keep their terms.
int  RiMissionsReactBoard ( bool force );
bool RiMissionIsTracked ( Mission *mission );                     // tracked and unchanged since it was posted
bool RiMissionIsRevised ( const Mission *mission );             // "REVISED:" or "RAISED:" in the description
// "employer|id|what|oldpay->newpay|why", newest last (not saved).
const std::vector<std::string> &RiMissionBoardLog ();

// For tests and the dump: number of tracked contracts / running chains.
int RiMissionTrackedCount ();
int RiMissionChainCount ();

#endif
