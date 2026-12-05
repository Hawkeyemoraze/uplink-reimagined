// ReImagined (C7): ids in the C7 slot (reimagined/core/ids.h).
#ifndef _included_c7_ids_h
#define _included_c7_ids_h

#include "reimagined/core/ids.h"
#include "reimagined/missions/missionregistry.h"

#define RI_NOTIFY_C7_TICK   ( RI_NOTIFYTYPE_FIRST(RI_SLOT_C7) + 0 )     // hourly: ransom cases, daily botnet/implant work


// Mission TYPE for the incident-response contract (reimagined/missions/missionregistry.h ranges).
#define MISSION_RI_C7_IR    ( RI_MISSIONTYPE_FIRST(RI_SLOT_C7) + 0 )

#endif
