// ReImagined: time trial launch mode (docs/reimagined/TIMETRIAL.md).
#ifndef REIMAGINED_TIMETRIAL_H
#define REIMAGINED_TIMETRIAL_H
void RiTimeTrial_Init ( int argc, char **argv );    // parse --timetrial[=<relays>] and --seed=<n>
void RiTimeTrial_Start ();                          // after the bot: starts the setup when --timetrial was given
#endif
