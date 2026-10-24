//
// midiparser.h
//
// Minimal MIDI byte stream parser (running status, realtime bytes,
// SysEx skipped). The full port uses the Arduino MIDI library instead.
//
#ifndef _midiparser_h
#define _midiparser_h

#include <circle/types.h>

class CMIDIParser
{
public:
	// called for every complete channel message (data2 is 0 for 2 byte messages)
	typedef void TMessageHandler (u8 ucStatus, u8 ucData1, u8 ucData2, void *pParam);

	CMIDIParser (TMessageHandler *pHandler, void *pParam);

	void Parse (const u8 *pBuffer, unsigned nLength);

	unsigned GetMessages (void) const	{ return m_nMessages; }

private:
	TMessageHandler *m_pHandler;
	void *m_pParam;

	u8 m_ucStatus;
	u8 m_Data[2];
	unsigned m_nDataCount;
	unsigned m_nDataNeeded;
	boolean m_bSysEx;
	unsigned m_nMessages;
};

#endif
