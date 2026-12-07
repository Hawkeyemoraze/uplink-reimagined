// ReImagined: the player-connect hooks that used to be spelled out inside Connection::Connect.
// Orders are the original call order (10, 20, ...). New features register their own hook with
// RI_REGISTER_PLAYER_CONNECT in their own file instead of adding a line here. See hooks.h.

#include "stdafx.h"

#include "reimagined/core/hooks.h"

#include "reimagined/routes/routes_game.h"
#include "reimagined/security/securityv2.h"
#include "reimagined/puzzles/c5game.h"
#include "reimagined/c8/stuffing.h"
#include "reimagined/c7/extortgame.h"
#include "reimagined/bounce/bounce_game.h"
#include "reimagined/pursuit/pursuit_game.h"

static void Conn_Pursuit ( Connection *, Computer * )          { RiPursuitOnConnect (); }                  // fresh pursuit state
static void Conn_Routes ( Connection *c, Computer * )          { RiRoutesOnPlayerConnect ( c ); }          // A4 remember the last route
static void Conn_SecurityV2 ( Connection *, Computer *t )      { RiSecurityV2OnPlayerConnect ( t ); }      // B2 place Security v2 systems on first visit
static void Conn_C5 ( Connection *, Computer *t )              { RiC5OnPlayerConnect ( t ); }              // C5 place/restore one-off puzzle hacks
static void Conn_C8 ( Connection *, Computer *t )              { RiC8OnPlayerConnect ( t ); }              // C8 place user DBs on first visit
static void Conn_Extortion ( Connection *, Computer *t )       { RiExtOnPlayerConnect ( t ); }             // C7 extortion, valuable and recon files on first visit
static void Conn_Bounce ( Connection *c, Computer * )          { RiBounceOnPlayerConnect ( c ); }          // bounce routing, anonymizer for this connection

RI_REGISTER_PLAYER_CONNECT ( Conn_Pursuit,    10 );
RI_REGISTER_PLAYER_CONNECT ( Conn_Routes,     20 );
RI_REGISTER_PLAYER_CONNECT ( Conn_SecurityV2, 30 );
RI_REGISTER_PLAYER_CONNECT ( Conn_C5,         40 );
RI_REGISTER_PLAYER_CONNECT ( Conn_C8,         50 );
RI_REGISTER_PLAYER_CONNECT ( Conn_Extortion,  60 );
RI_REGISTER_PLAYER_CONNECT ( Conn_Bounce,     70 );
