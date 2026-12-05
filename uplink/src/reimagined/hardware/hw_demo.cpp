// ReImagined (Batch 6, 6.3): demo script for the gateway and its hardware (see smoketest/demo.h).
//
//   RI_DEMO=gateway tools/ci/smoke-linux.sh build/linux/bin build/smoke demo

#include "interface/localinterface/localinterface.h"

#include "reimagined/smoketest/demo.h"

namespace {

const RiDemoStep kSteps [] = {
    { SCREEN_HW,      NULL, 1, "hardware" },     // the gateway's hardware list: CPU, modem, power, add-ons
    { SCREEN_MEMORY,  NULL, 1, "memory" },       // memory banks and the files in them
    { SCREEN_STATUS,  NULL, 1, "status" },       // rating, balance, connection status
};

const RiDemoScript kScript = { "gateway", "the gateway hardware list, memory view and status screen", NULL, NULL, kSteps, 3 };
RI_REGISTER_DEMO ( kScript );

} // namespace
