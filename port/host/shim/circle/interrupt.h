// circle/interrupt.h (Linux host build): no interrupt system
#ifndef _circle_interrupt_h
#define _circle_interrupt_h
class CInterruptSystem
{
public:
	static CInterruptSystem *Get (void)	{ return nullptr; }
};
#endif
