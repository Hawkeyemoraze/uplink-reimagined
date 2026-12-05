#ifndef _included_reimagined_rivals_interface_h
#define _included_reimagined_rivals_interface_h
#include "interface/localinterface/localinterfacescreen.h"
class RivalsInterface : public LocalInterfaceScreen
{
public:
    void Create (); void Remove (); void Update (); bool IsVisible (); int ScreenID ();
};
#endif
