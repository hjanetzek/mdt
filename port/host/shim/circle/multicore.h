//
// circle/multicore.h - threads are "cores" (Linux host build): each thread
// of the host program gets the number of the core it stands for
//
#ifndef _circle_multicore_h
#define _circle_multicore_h

#include <circle/types.h>

class CMultiCoreSupport
{
public:
	static unsigned ThisCore (void);
	static void SetThisCore (unsigned nCore);	// host build only
};

#endif
