// ReImagined (Batch 4): economy save payloads, see econstate.h.

#include "reimagined/economy/econstate.h"
#include "reimagined/core/saveio.h"

static void WBool ( FILE *f, bool b ) { RiWriteInt ( f, b ? 1 : 0 ); }
static bool RBool ( FILE *f, bool &b ) { int32_t v; if ( !RiReadInt ( f, v ) ) return false; b = v != 0; return true; }
static bool RI32  ( FILE *f, int &v ) { int32_t x; if ( !RiReadInt ( f, x ) ) return false; v = x; return true; }
static bool RI64  ( FILE *f, int64_t &v ) { return RiReadI64 ( f, v ); }
static bool RStr  ( FILE *f, std::string &s ) { return RiReadStr ( f, s, 4096 ); }

static void WList ( FILE *f, const std::vector<std::string> &l )
{
    RiWriteInt ( f, (int32_t) l.size () );
    for ( size_t i = 0; i < l.size (); ++i ) RiWriteStr ( f, l [i] );
}

static bool RList ( FILE *f, std::vector<std::string> &l )
{
    int32_t n;
    if ( !RiReadCount ( f, n, 1000 ) ) return false;
    l.clear ();
    for ( int i = 0; i < n; ++i ) { std::string s; if ( !RStr ( f, s ) ) return false; l.push_back ( s ); }
    return true;
}

// ---- bills --------------------------------------------------------------------------------------

void RiEconBillState::Save ( FILE *f ) const
{
    RiWriteInt ( f, plan );
    RiWriteInt ( f, uplinks );
    RiWriteInt ( f, weekPlan );
    RiWriteInt ( f, weekUplinks );
    RiWriteI64 ( f, nextBillHour );
    RiWriteInt ( f, billAmount );
    RiWriteI64 ( f, billDueHour );
    RiWriteInt ( f, lastBill );
    RiWriteInt ( f, degraded );
    RiWriteI64 ( f, paidTotal );
    RiWriteInt ( f, arrears );
}

bool RiEconBillState::Load ( FILE *f, int )
{
    RiEconBillState s;
    if ( !RI32 ( f, s.plan ) || !RI32 ( f, s.uplinks ) || !RI32 ( f, s.weekPlan ) || !RI32 ( f, s.weekUplinks ) || !RI64 ( f, s.nextBillHour ) || !RI32 ( f, s.billAmount ) ||
         !RI64 ( f, s.billDueHour ) || !RI32 ( f, s.lastBill ) || !RI32 ( f, s.degraded ) || !RI64 ( f, s.paidTotal ) || !RI32 ( f, s.arrears ) ) return false;
    if ( s.plan < 0 || s.uplinks < 0 || s.billAmount < 0 || s.arrears < 0 ) return false;
    *this = s;
    return true;
}

// ---- fixer --------------------------------------------------------------------------------------

void RiFixerState::Clear ()
{
    introduced = false;
    jobsDone = jobsFailed = declined = 0;
    nextOfferHour = 0;
    offerId.clear (); offerEmployer.clear ();
    offerExpires = 0;
    offerTier = 0;
    jobDesc.clear (); jobEmployer.clear ();
    jobDirtyPermille = 0;
    jobTier = 0;
    earned = 0;
    cutsPaid = 0;
}

void RiFixerState::Save ( FILE *f ) const
{
    WBool ( f, introduced );
    RiWriteInt ( f, jobsDone ); RiWriteInt ( f, jobsFailed ); RiWriteInt ( f, declined );
    RiWriteI64 ( f, nextOfferHour );
    RiWriteStr ( f, offerId ); RiWriteStr ( f, offerEmployer );
    RiWriteI64 ( f, offerExpires );
    RiWriteInt ( f, offerTier );
    RiWriteStr ( f, jobDesc ); RiWriteStr ( f, jobEmployer );
    RiWriteInt ( f, jobDirtyPermille );
    RiWriteInt ( f, jobTier );
    RiWriteI64 ( f, earned );
    RiWriteI64 ( f, cutsPaid );
}

bool RiFixerState::Load ( FILE *f, int )
{
    RiFixerState s;
    if ( !RBool ( f, s.introduced ) || !RI32 ( f, s.jobsDone ) || !RI32 ( f, s.jobsFailed ) || !RI32 ( f, s.declined ) ||
         !RI64 ( f, s.nextOfferHour ) || !RStr ( f, s.offerId ) || !RStr ( f, s.offerEmployer ) || !RI64 ( f, s.offerExpires ) ||
         !RI32 ( f, s.offerTier ) || !RStr ( f, s.jobDesc ) || !RStr ( f, s.jobEmployer ) || !RI32 ( f, s.jobDirtyPermille ) ||
         !RI32 ( f, s.jobTier ) || !RI64 ( f, s.earned ) || !RI64 ( f, s.cutsPaid ) ) return false;
    *this = s;
    return true;
}

// ---- fronts -------------------------------------------------------------------------------------

int RiFrontsState::Find ( const std::string &company ) const
{
    for ( size_t i = 0; i < fronts.size (); ++i ) if ( fronts [i].company == company ) return (int) i;
    return -1;
}

void RiFrontsState::Save ( FILE *f ) const
{
    RiWriteI64 ( f, nextPayHour );
    RiWriteInt ( f, (int32_t) fronts.size () );
    for ( size_t i = 0; i < fronts.size (); ++i ) {
        const RiFront &x = fronts [i];
        RiWriteStr ( f, x.company );
        WBool ( f, x.shell );
        RiWriteInt ( f, x.stakeShares );
        RiWriteI64 ( f, x.boughtHour );
        RiWriteI64 ( f, x.incomeTotal );
        RiWriteInt ( f, x.lastWeekly );
        RiWriteI64 ( f, x.launderedToday );
        RiWriteI64 ( f, x.launderDay );
        RiWriteI64 ( f, x.launderedTotal );
    }
}

bool RiFrontsState::Load ( FILE *f, int )
{
    RiFrontsState s;
    int32_t n;
    if ( !RI64 ( f, s.nextPayHour ) || !RiReadCount ( f, n, 64 ) ) return false;
    for ( int i = 0; i < n; ++i ) {
        RiFront x;
        if ( !RStr ( f, x.company ) || !RBool ( f, x.shell ) || !RI32 ( f, x.stakeShares ) || !RI64 ( f, x.boughtHour ) ||
             !RI64 ( f, x.incomeTotal ) || !RI32 ( f, x.lastWeekly ) || !RI64 ( f, x.launderedToday ) ||
             !RI64 ( f, x.launderDay ) || !RI64 ( f, x.launderedTotal ) ) return false;
        s.fronts.push_back ( x );
    }
    *this = s;
    return true;
}

// ---- chains -------------------------------------------------------------------------------------

void RiChainsState::Save ( FILE *f ) const
{
    RiWriteInt ( f, run.state );
    RiWriteStr ( f, run.chainId ); RiWriteStr ( f, run.employer ); RiWriteStr ( f, run.rival );
    RiWriteInt ( f, run.stage );
    RiWriteI64 ( f, run.paid );
    RiWriteStr ( f, run.missionDesc ); RiWriteStr ( f, run.missionEmployer );
    RiWriteStr ( f, run.rivalDesc ); RiWriteStr ( f, run.rivalEmployer );
    RiWriteI64 ( f, run.startedHour );
    RiWriteInt ( f, run.pendingStage );
    WList ( f, done );
    WList ( f, outcomes );
    RiWriteI64 ( f, cooldownUntilHour );
    RiWriteI64 ( f, nextRollHour );
}

bool RiChainsState::Load ( FILE *f, int )
{
    RiChainsState s;
    if ( !RI32 ( f, s.run.state ) || !RStr ( f, s.run.chainId ) || !RStr ( f, s.run.employer ) || !RStr ( f, s.run.rival ) ||
         !RI32 ( f, s.run.stage ) || !RI64 ( f, s.run.paid ) || !RStr ( f, s.run.missionDesc ) || !RStr ( f, s.run.missionEmployer ) ||
         !RStr ( f, s.run.rivalDesc ) || !RStr ( f, s.run.rivalEmployer ) || !RI64 ( f, s.run.startedHour ) ||
         !RI32 ( f, s.run.pendingStage ) || !RList ( f, s.done ) || !RList ( f, s.outcomes ) ||
         !RI64 ( f, s.cooldownUntilHour ) || !RI64 ( f, s.nextRollHour ) ) return false;
    if ( s.run.state < RI_CHAIN_IDLE || s.run.state > RI_CHAIN_CHOICE ) return false;
    *this = s;
    return true;
}
