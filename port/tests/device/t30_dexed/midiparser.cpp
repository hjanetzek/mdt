//
// midiparser.cpp
//
#include "midiparser.h"

CMIDIParser::CMIDIParser (TMessageHandler *pHandler, void *pParam)
:	m_pHandler (pHandler),
	m_pParam (pParam),
	m_ucStatus (0),
	m_nDataCount (0),
	m_nDataNeeded (0),
	m_bSysEx (FALSE),
	m_nMessages (0)
{
}

void CMIDIParser::Parse (const u8 *pBuffer, unsigned nLength)
{
	for (unsigned i = 0; i < nLength; i++)
	{
		u8 uchByte = pBuffer[i];

		if (uchByte >= 0xF8)		// realtime, may appear anywhere
		{
			continue;
		}

		if (uchByte & 0x80)		// status
		{
			m_bSysEx = uchByte == 0xF0;
			if (uchByte >= 0xF0)	// system common cancels running status
			{
				m_ucStatus = 0;

				continue;
			}

			m_ucStatus = uchByte;
			m_nDataCount = 0;
			m_nDataNeeded = (uchByte & 0xF0) == 0xC0 || (uchByte & 0xF0) == 0xD0 ? 1 : 2;

			continue;
		}

		if (m_bSysEx || m_ucStatus == 0)
		{
			continue;
		}

		m_Data[m_nDataCount++] = uchByte;
		if (m_nDataCount == m_nDataNeeded)
		{
			(*m_pHandler) (m_ucStatus, m_Data[0], m_nDataNeeded == 2 ? m_Data[1] : 0, m_pParam);
			m_nMessages++;
			m_nDataCount = 0;	// running status
		}
	}
}
