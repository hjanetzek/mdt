//
// kernel.cpp
//
#include "kernel.h"
#include "crashlog.h"
#include <circle/util.h>
#include <Audio.h>
#include <synth_dexed.h>
#include <banks.h>
#include <stdio.h>

static const char FromKernel[] = "t30";

// the audio graph, constructed before main() as in an Arduino sketch
AudioInputI2S		i2s_in;
AudioSynthDexed		dexed (16, (unsigned) AUDIO_SAMPLE_RATE_EXACT);
AudioMixer4		mix_l;
AudioMixer4		mix_r;
AudioOutputI2S		i2s_out;
AudioConnection		c1 (dexed, 0, mix_l, 0);
AudioConnection		c2 (dexed, 0, mix_r, 0);
AudioConnection		c3 (mix_l, 0, i2s_out, 0);
AudioConnection		c4 (mix_r, 0, i2s_out, 1);

CKernel::CKernel (void)
:	CMultiCoreSupport (CMemorySystem::Get ()),
	m_Screen (m_Options.GetWidth (), m_Options.GetHeight ()),
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_I2CMaster (1),
	m_MIDISerial (&m_Interrupt, FALSE, 0),
	m_NetDebug (&m_Net),
	m_ZynADAC (&m_I2CMaster),
	m_AudioDevice (&m_Interrupt, &m_Net),
	m_MIDIParser (MIDIHandler, this),
	m_nMIDIBytes (0),
	m_nNotesOn (0),
	m_nNotesOff (0),
	m_LastMessage {0, 0, 0},
	m_nBank (0),
	m_bLatencyArmed (FALSE),
	m_nMIDITicks (0)
{
	m_ActLED.Blink (5);	// show we are alive
}

CKernel::~CKernel (void)
{
}

boolean CKernel::Initialize (void)
{
	boolean bOK = TRUE;

	m_NetDebug.StartWatchdog ();

	boolean bScreen = m_Screen.Initialize ();

	if (bOK)
	{
		bOK = m_Logger.Initialize (bScreen ? (CDevice *) &m_Screen : &m_NullDevice);
	}

	if (bOK)
	{
		bOK = m_Interrupt.Initialize ();
	}

	if (bOK)
	{
		bOK = m_Timer.Initialize ();
	}

	if (bOK)
	{
		bOK = m_Net.Initialize ();
	}

	if (bOK)
	{
		bOK = m_I2CMaster.Initialize ();
	}

	if (bOK)
	{
		bOK = m_MIDISerial.Initialize (31250);
	}

	if (bOK)
	{
		bOK = m_NetDebug.Initialize ();
	}

	if (bOK)
	{
		bOK = m_ZynADAC.Initialize ((unsigned) AUDIO_SAMPLE_RATE_EXACT);
	}

	return bOK;
}

TShutdownMode CKernel::Run (void)
{
	m_Logger.Write (FromKernel, LogNotice, "Compile time: " __DATE__ " " __TIME__);

	m_NetDebug.RegisterCommandHandler (CommandHandler, this);

	AudioMemory (32);

	LoadVoice (0, 0);
	mix_l.gain (0, 0.5f);
	mix_r.gain (0, 0.5f);

	if (!CMultiCoreSupport::Initialize ())
	{
		m_Logger.Write (FromKernel, LogPanic, "Cannot start secondary cores");
	}

	if (!m_AudioDevice.Start ())
	{
		m_Logger.Write (FromKernel, LogPanic, "Cannot start I2S");
	}

	m_Logger.Write (FromKernel, LogNotice, "Dexed running, DIN MIDI on UART0");

	unsigned nLastLog = m_Timer.GetUptime ();
	while (1)
	{
		m_NetDebug.Alive ();

		u8 Buffer[64];
		int nRead = m_MIDISerial.Read (Buffer, sizeof Buffer);
		if (nRead > 0)
		{
			m_nMIDITicks = audio_cycle_counter ();
			m_nMIDIBytes += nRead;
			m_MIDIParser.Parse (Buffer, nRead);
		}

		if (m_Timer.GetUptime () >= nLastLog + 10)
		{
			nLastLog = m_Timer.GetUptime ();
			m_Logger.Write (FromKernel, LogNotice,
					"blocks %u, underruns %u, cpu %.1f%% (max %.1f%%), notes %u, xrun %u, render max %u us, MIDI %u bytes",
					m_AudioDevice.GetBlocks (), m_AudioDevice.GetUnderruns (),
					AudioProcessorUsage (), AudioProcessorUsageMax (),
					dexed.getNumNotesPlaying (), dexed.getXRun (),
					dexed.getRenderTimeMax (), m_nMIDIBytes);
		}

		m_Scheduler.Yield ();
	}

	return ShutdownHalt;
}

void CKernel::Run (unsigned nCore)
{
	if (nCore == 1)
	{
		m_AudioDevice.AudioCoreRun ();
	}
	else if (nCore == 2)
	{
		CCrashLog::MonitorRun ();
	}
}

void CKernel::LoadVoice (unsigned nBank, unsigned nVoice)
{
	uint8_t Decoded[156];

	AudioNoInterrupts ();
	dexed.decodeVoice (Decoded, progmem_bank[nBank % 10][nVoice % 32]);
	dexed.loadVoiceParameters (Decoded);
	AudioInterrupts ();

	char Name[11];
	memcpy (Name, &progmem_bank[nBank % 10][nVoice % 32][118], 10);
	Name[10] = '\0';
	m_Logger.Write (FromKernel, LogNotice, "Voice %u/%u: %s", nBank % 10, nVoice % 32, Name);
}

void CKernel::MIDIHandler (u8 ucStatus, u8 ucData1, u8 ucData2, void *pParam)
{
	CKernel *pThis = static_cast<CKernel *> (pParam);

	pThis->m_LastMessage[0] = ucStatus;
	pThis->m_LastMessage[1] = ucData1;
	pThis->m_LastMessage[2] = ucData2;

	switch (ucStatus & 0xF0)	// omni
	{
	case 0x90:
		if (ucData2 > 0)
		{
			pThis->m_nNotesOn++;
			if (pThis->m_bLatencyArmed)
			{
				pThis->m_bLatencyArmed = FALSE;
				pThis->m_AudioDevice.SetOnsetReference (pThis->m_nMIDITicks);
			}
			AudioNoInterrupts ();
			dexed.keydown (ucData1, ucData2);
			AudioInterrupts ();
			break;
		}
		// fall through

	case 0x80:
		pThis->m_nNotesOff++;
		AudioNoInterrupts ();
		dexed.keyup (ucData1);
		AudioInterrupts ();
		break;

	case 0xB0:
		AudioNoInterrupts ();
		switch (ucData1)
		{
		case 0:		pThis->m_nBank = ucData2;			break;
		case 1:		dexed.setModWheel (ucData2);			break;
		case 2:		dexed.setBreathController (ucData2);		break;
		case 4:		dexed.setFootController (ucData2);		break;
		case 64:	dexed.setSustain (ucData2 >= 64);		break;
		case 120:	dexed.panic ();					break;
		case 123:	dexed.notesOff ();				break;
		}
		AudioInterrupts ();
		break;

	case 0xC0:
		pThis->LoadVoice (pThis->m_nBank, ucData1);
		break;

	case 0xD0:
		AudioNoInterrupts ();
		dexed.setAftertouch (ucData1);
		AudioInterrupts ();
		break;

	case 0xE0:
		AudioNoInterrupts ();
		dexed.setPitchbend (ucData1, ucData2);
		AudioInterrupts ();
		break;
	}
}

boolean CKernel::CommandHandler (const char *pCommand, CString *pReply, void *pParam)
{
	CKernel *pThis = static_cast<CKernel *> (pParam);

	if (pThis->m_AudioDevice.HandleCommand (pCommand, pReply))
	{
		return TRUE;
	}

	char Cmd[32];
	int nArg1 = 0, nArg2 = 0;
	int nArgs = sscanf (pCommand, "%31s %d %d", Cmd, &nArg1, &nArg2);
	if (nArgs < 1)
	{
		return FALSE;
	}

	if (strcmp (Cmd, "midistats") == 0)
	{
		pReply->Format ("bytes=%u messages=%u noteson=%u notesoff=%u last=%02X %02X %02X playing=%u",
				pThis->m_nMIDIBytes, pThis->m_MIDIParser.GetMessages (),
				pThis->m_nNotesOn, pThis->m_nNotesOff,
				pThis->m_LastMessage[0], pThis->m_LastMessage[1], pThis->m_LastMessage[2],
				dexed.getNumNotesPlaying ());
	}
	else if (strcmp (Cmd, "dexedstats") == 0)
	{
		pReply->Format ("xrun=%u rendermax=%u playing=%u",
				dexed.getXRun (), dexed.getRenderTimeMax (), dexed.getNumNotesPlaying ());
		dexed.resetRenderTimeMax ();
	}
	else if (strcmp (Cmd, "voice") == 0 && nArgs >= 3)
	{
		pThis->LoadVoice (nArg1, nArg2);
		*pReply = "ok";
	}
	else if (strcmp (Cmd, "latencyarm") == 0)	// the next note-on is the reference
	{
		pThis->m_bLatencyArmed = TRUE;
		*pReply = "ok";
	}
	else if (strcmp (Cmd, "init") == 0)	// neutral test voice: one sine operator
	{
		// Synth_Dexed's init voice has transpose 48 (+2 octaves) and
		// detune 0 (max. flat), make it concert pitch
		AudioNoInterrupts ();
		dexed.loadInitVoice ();
		for (unsigned nOP = 0; nOP < 6; nOP++)
		{
			dexed.setVoiceDataElement (nOP * 21 + 20, 7);	// osc detune centered
		}
		dexed.setVoiceDataElement (144, 24);			// transpose: C3 = middle C
		AudioInterrupts ();
		*pReply = "ok";
	}
	else if (strcmp (Cmd, "note") == 0 && nArgs >= 3)	// inject without MIDI
	{
		MIDIHandler (0x90, nArg1, nArg2, pThis);
		*pReply = "ok";
	}
	else if (strcmp (Cmd, "dacvol") == 0 && nArgs >= 2)
	{
		*pReply = pThis->m_ZynADAC.SetDACVolume (nArg1 * 2) ? "ok" : "error";
	}
	else
	{
		return FALSE;
	}

	return TRUE;
}
