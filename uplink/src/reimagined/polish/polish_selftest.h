// ReImagined (P7): in-game checks of the polish bundle, run from the "features" smoke mode.
#ifndef _included_reimagined_polish_selftest_h
#define _included_reimagined_polish_selftest_h

#include <string>

// Changelog flow (news -> panel -> seen), 1x/2x speed persistence in the profile counters, and search
// over a synthetic manual and notebook. Leaves the profile as it found it (speed) or with the changelog read.
bool RiPolishSelfTest ( std::string &report );

#endif
