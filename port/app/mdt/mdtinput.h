//
// mdtinput.h
//
// The Zynthian V4 encoders and switches as MicroDexed-touch's inputs:
//  - encoder 2 ("back", lower left)    -> MDT left encoder  (volume / back)
//  - encoder 4 ("select", lower right) -> MDT right encoder (navigate / select)
//  - S1..S4 -> shortcuts: main menu, voice select, pattern editor, song
// The MCP23017 is sampled at 1 kHz on the timer core; pin changes call the
// sketch's attachInterrupt() handlers there, like ISRs on the Teensy.
//
#ifndef _mdtinput_h
#define _mdtinput_h

#include "zynmcp.h"
#include <Arduino.h>
#include <circle/types.h>

class CMDTInput
{
public:
	CMDTInput (CZynMCP23017 *pMCP);

	boolean Initialize (void);	// installs the Arduino pin handler

	static void Poll (void *pParam);	// arduino_timer_set_poll()

	unsigned GetReadErrors (void) const	{ return m_nReadErrors; }
	u16 GetState (void) const		{ return m_usState; }	// raw MCP inputs

	// hands a pending S1..S4 press or "goto" to MDT's virtual input
	// (virtual_input.h); from the sketch's loop context (core 0)
	// (without virtual input in MDT: its circle_take_shortcut() hook takes it)
	static void DeliverShortcut (void);
	// a shortcut from elsewhere (1..4, or 1000 + LCDML menu id)
	static void PostShortcut (int nShortcut);
	// the pending shortcut, 0 if none
	static int TakeShortcut (void);

	// test automation (control port, core 0): simulated input on the MCP
	// inputs, played back by the sampling loop
	//   "enc l|r <steps>"      detents, negative = the other direction
	//   "push l|r [long]"      encoder push (long: 1.5 s)
	//   "s <1..4>"             S1..S4
	// returns FALSE on a syntax error or a full queue
	//   "goto <id>"            jump to an LCDML menu id (UI.cpp menu table)
	boolean Inject (const char *pCommand);

private:
	void Update (void);
	int FindPin (uint8_t ucPin) const;

	static void PinMode (uint8_t pin, uint8_t mode)	{}
	static void DigitalWrite (uint8_t pin, uint8_t val) {}
	static uint8_t DigitalRead (uint8_t pin);
	static void AttachInterrupt (uint8_t pin, void (*function) (void), int mode);

private:
	CZynMCP23017 *m_pMCP;

	volatile u16 m_usState;		// MCP inputs, 1 = high (released)
	boolean m_bValid;
	unsigned m_nReadErrors;

	struct TPin
	{
		uint8_t ucTeensyPin;	// as in MicroDexed-touch config.h
		unsigned nBit;		// MCP23017 input
		void (*volatile pHandler) (void);
	};
	static const unsigned NumPins = 6;
	TPin m_Pins[NumPins];

	boolean AddFrame (u16 usLowMask, unsigned nPolls);

	// injected input: inputs held low for a number of polls
	struct TFrame { u16 usLowMask; u16 usPolls; };
	static const unsigned FrameQueueSize = 1024;	// power of 2
	TFrame m_Frames[FrameQueueSize];
	volatile unsigned m_nFrameHead;
	volatile unsigned m_nFrameTail;
	unsigned m_nFramePollsLeft;

	// injected encoder turns: quadrature transitions from the current state
	struct TEncoderInject
	{
		volatile int nPending;		// transitions, sign = direction
		boolean bActive;		// override of A/B in effect
		unsigned nAB;			// overriding A/B state (bit 1 = A)
		unsigned nWait;			// polls until the next transition
	};
	TEncoderInject m_EncInject[2];		// MDT left, right
	void UpdateEncoderInject (unsigned nIndex, const CZynMCP23017::TEncoder &Enc, u16 *pState);

	unsigned m_nLowCount[4];	// S1..S4 debouncing (polls)
	unsigned m_nHighCount[4];

	static volatile int s_nShortcut;
	static CMDTInput *s_pThis;
};

#endif
