//
// kernel.cpp
//
#include "kernel.h"
#include "mykontrol.h"
#include <tftpfileserver/tftpfatfsfileserver.h>
#include <fatfs/ff.h>
#include "crashlog.h"
#include <Arduino.h>
#include <TeensyTimerTool.h>
#include <Wire.h>
#include <USBHost_t36.h>
#include <Audio.h>		// AudioStream::parallel_* (control command "audiothreads")
#ifdef LXR_DRUMS
#include "lxr_drums/lxrdrums.h"
#endif
#ifdef SYNTH_PLUGINS
#include "plugins/plugins.h"
AUDIO_PARTS_CHECK (AudioPluginSlot);	// its voice part methods override AudioStream's
#endif
#include "synth_dexed.h"
AUDIO_PARTS_CHECK (AudioSynthDexed);	// its voice part methods too (Dexed's voices)
#include "engines.h"
void mixer_command (const char *args, char *reply, size_t size);	// UI.cpp: the mixer page (test aid)
#include <circle/new.h>
#include <circle/util.h>
#include <stdio.h>

static const char FromKernel[] = "mdt";

// Generate an event on this core every 1024 counter ticks (about 19 us at
// 54 MHz): waiting cores sleep with wfe (WaitForEvent ()) instead of
// spinning, and wake at the latest on the next tick (interrupts and sev
// wake them earlier). CNTKCTL_EL1: EVNTEN (bit 2), EVNTI (bits 7:4) = 9,
// i.e. the 0 to 1 transitions of counter bit 9.
static void EnableEventStream (void)
{
	u64 nValue;
	asm volatile ("mrs %0, cntkctl_el1" : "=r" (nValue));
	nValue &= ~(0xFUL << 4 | 1UL << 3);
	nValue |= 9UL << 4 | 1UL << 2;
	asm volatile ("msr cntkctl_el1, %0" : : "r" (nValue));
	asm volatile ("isb");
}

CKernel *CKernel::s_pThis = nullptr;

CKernel::CKernel (void)
:	CMultiCoreSupport (CMemorySystem::Get ()),
	m_Screen (m_Options.GetWidth (), m_Options.GetHeight ()),
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_USBHCI (&m_Interrupt, &m_Timer, TRUE),	// plug and play
	m_I2CMaster (1),
	m_NetDebug (&m_Net),
	m_ZynADAC (&m_I2CMaster),
	m_AudioDevice (&m_Interrupt, &m_Net),
	m_SPI (CZynScreen::ClockHz, 0, 0, 0),
	m_ZynScreen (&m_SPI),
	m_Display (&m_ZynScreen),
	m_ZynTouch (&m_SPI, CZynScreen::ClockHz),
	m_Touch (&m_ZynTouch, &m_Display),
	m_USBMIDI (&m_USBHCI),
	m_pScreenshotSocket (nullptr),
	m_MCP (&m_I2CMaster),
	m_Input (&m_MCP),
	m_pEMMC (nullptr)
{
	s_pThis = this;

	m_Touch.SetCalibration (m_Options.GetAppOptionString ("touchcal"));

	m_ActLED.Blink (5);	// show we are alive
}

CKernel::~CKernel (void)
{
}

boolean CKernel::Initialize (void)
{
	boolean bOK = TRUE;

	m_nBootTicks[BootKernel] = CTimer::GetClockTicks ();
	EnableEventStream ();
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
		bOK = m_Net.Initialize (FALSE);	// CNetDebug waits (bounded)
	}

	if (bOK)
	{
		bOK = m_NetDebug.Initialize ();	// reports a crash of the previous boot
	}

	if (bOK)
	{
		// the Maschine Jam adapter; left out after a crash, so
		// it cannot prevent booting (and reporting the crash)
		if (!m_NetDebug.PreviousBootCrashed ())
		{
			m_Jam.Initialize ();
		}
		bOK = m_USBHCI.Initialize ();
	}

	if (bOK)
	{
		bOK = m_I2CMaster.Initialize ();
	}


	if (bOK)
	{
		bOK = m_ZynADAC.Initialize ((unsigned) AUDIO_SAMPLE_RATE_EXACT);
	}

	if (bOK)
	{
		bOK = m_SPI.Initialize ();
	}

	if (bOK)
	{
		Wire.setI2CMaster (&m_I2CMaster);	// one master for the sketch and the board

		if (!m_Input.Initialize ())
		{
			m_Logger.Write (FromKernel, LogWarning, "No encoders and switches");
		}
	}

	if (bOK)
	{
		bOK = m_ZynScreen.Initialize ();
	}

	if (   bOK
	    && m_Options.GetAppOptionDecimal ("sdcard", 0) == 1)
	{
		m_pEMMC = new CEMMCDevice (&m_Interrupt, &m_Timer, &m_ActLED);
		if (!m_pEMMC->Initialize ())
		{
			m_Logger.Write (FromKernel, LogWarning, "SD card not available");
		}
	}

	return bOK;
}

TShutdownMode CKernel::Run (void)
{
	m_Logger.Write (FromKernel, LogNotice, "Compile time: " __DATE__ " " __TIME__);

	m_NetDebug.RegisterCommandHandler (CommandHandler, this);
	m_NetDebug.RegisterShutdownHandler (ShutdownHandler, this);
	arduino_set_idle_handler (IdleHandler);

	m_CPUThrottle.SetSpeed (CPUSpeedMaximum);

	if (!CMultiCoreSupport::Initialize ())
	{
		m_Logger.Write (FromKernel, LogPanic, "Cannot start secondary cores");
	}

	// the I2S output runs from the start, as on the Teensy
	if (!m_AudioDevice.Start ())
	{
		m_Logger.Write (FromKernel, LogPanic, "Cannot start I2S");
	}

	m_Logger.Write (FromKernel, LogNotice, "setup()");
	m_nBootTicks[BootSetup] = CTimer::GetClockTicks ();
	setup ();

	// SD card updates over the network (tools/sd-install.sh): TFTP writes
	// to the card, the control port renames (sdmv) and deletes (sdrm)
	FATFS *pFileSystem;
	DWORD nFreeClusters;
	if (   m_Options.GetAppOptionDecimal ("sdupdate", 0) == 1
	    && f_getfree ("SD:", &nFreeClusters, &pFileSystem) == FR_OK)
	{
		new CTFTPFatFsFileServer (&m_Net, pFileSystem);
		m_Logger.Write (FromKernel, LogNotice, "SD update (TFTP) enabled");
	}

	m_nBootTicks[BootLoop] = CTimer::GetClockTicks ();
	m_Logger.Write (FromKernel, LogNotice, "loop() at %u ms", m_nBootTicks[BootLoop] / 1000);

	while (1)
	{
		loop ();
		CMDTInput::DeliverShortcut ();
		m_USBMIDI.Process ();
		m_Jam.Process ();
		yield ();
		WaitForEvent ();	// sleep until an interrupt or the next event stream tick
	}

	return ShutdownHalt;
}

void CKernel::Run (unsigned nCore)
{
	EnableEventStream ();

	switch (nCore)
	{
	case 1:
		m_AudioDevice.AudioCoreRun ();
		break;

	case 2:
		CCrashLog::MonitorRun (4000, DisplayCorePoll, this);
		break;

	case 3:
		arduino_timer_run ();
		break;
	}
}

void CKernel::DisplayCorePoll (void *pParam)
{
	CKernel *pThis = static_cast<CKernel *> (pParam);

	pThis->m_Touch.Update ();
	pThis->m_Display.Update ();
}

void CKernel::IdleHandler (void)
{
	s_pThis->m_NetDebug.Alive ();
	s_pThis->m_USBMIDI.Process ();
}

// before a requested reboot: a My Kontrol keyboard returns to its own behaviour
void CKernel::ShutdownHandler (void *pParam)
{
	mykontrol_bye ();
}

boolean CKernel::CommandHandler (const char *pCommand, CString *pReply, void *pParam)
{
	CKernel *pThis = static_cast<CKernel *> (pParam);

	if (pThis->m_AudioDevice.HandleCommand (pCommand, pReply))	// stats, capture, ...
	{
		return TRUE;
	}

#ifdef LXR_DRUMS
	// test aid: the LXR Drums (triggers, parameters, kits)
	if (strncmp (pCommand, "lxr", 3) == 0 && (pCommand[3] == '\0' || pCommand[3] == ' '))
	{
		char Text[200];
		lxrdrums_command (pCommand + 3, Text, sizeof Text);
		*pReply = Text;

		return TRUE;
	}
#endif

	// multi-core rendering: [N] threads (1: off; the helpers: the cores that
	// poll, the timer service on core 3), the partition and its use
	if (strncmp (pCommand, "audiothreads", 12) == 0 && (pCommand[12] == '\0' || pCommand[12] == ' '))
	{
		unsigned nThreads;
		if (sscanf (pCommand + 12, " %u", &nThreads) == 1)
		{
			AudioNoInterrupts ();
			AudioStream::parallel_set (nThreads);
			AudioInterrupts ();
		}
		// the overlap needs bursts (update_all (true)); Circle renders
		// block by block, so it stays unused here
		const char *pOverlap = strstr (pCommand + 12, "overlap");
		unsigned nOverlap;
		if (pOverlap && sscanf (pOverlap + 7, " %u", &nOverlap) == 1)
		{
			AudioNoInterrupts ();
			AudioStream::parallel_overlap_set (nOverlap != 0);
			AudioInterrupts ();
		}
		// KEY VALUE: VALUE after the word KEY (a whole word), or nullptr
		auto Arg = [pCommand] (const char *pKey) -> const char *
		{
			const size_t nKey = strlen (pKey);
			for (const char *p = pCommand + 12; (p = strstr (p, pKey)) != nullptr; p += nKey)
			{
				if (p[-1] == ' ' && p[nKey] == ' ')
				{
					return p + nKey + 1;
				}
			}
			return nullptr;
		};
		// a threshold in us, or "auto"
		auto Threshold = [] (const char *pValue, unsigned *pUs)
		{
			if (strncmp (pValue, "auto", 4) == 0 && (pValue[4] == '\0' || pValue[4] == ' '))
			{
				*pUs = AudioStream::PARALLEL_AUTO;
				return true;
			}
			return sscanf (pValue, "%u", pUs) == 1;
		};
		const char *pGate = Arg ("gate");
		unsigned nGate;
		if (pGate && sscanf (pGate, "%u", &nGate) == 1)
		{
			AudioNoInterrupts ();
			AudioStream::parallel_gate_set (nGate);
			AudioInterrupts ();
		}
		const char *pSplit = Arg ("split");
		unsigned nSplit;
		if (pSplit && Threshold (pSplit, &nSplit))
		{
			AudioNoInterrupts ();
			AudioStream::parallel_split_set (nSplit);
			AudioInterrupts ();
		}
		const char *pItem = Arg ("item");
		unsigned nItem;
		if (pItem && Threshold (pItem, &nItem))
		{
			AudioNoInterrupts ();
			AudioStream::parallel_item_set (nItem);
			AudioInterrupts ();
		}
		// auto: item minimum = K x hand-off (K with one decimal, "2.5")
		const char *pItemK = Arg ("itemk");
		unsigned nWhole, nTenth = 0;
		if (pItemK && sscanf (pItemK, "%u", &nWhole) == 1)
		{
			const char *pDot = pItemK;
			while (*pDot >= '0' && *pDot <= '9') pDot++;
			if (*pDot == '.' && pDot[1] >= '0' && pDot[1] <= '9') nTenth = pDot[1] - '0';
			AudioNoInterrupts ();
			AudioStream::parallel_item_factor_set (nWhole * 10 + nTenth);
			AudioInterrupts ();
		}
		const char *pMust = Arg ("must");	// auto: a task above US splits regardless
		unsigned nMust;
		if (pMust && Threshold (pMust, &nMust))
		{
			AudioNoInterrupts ();
			AudioStream::parallel_must_set (nMust);
			AudioInterrupts ();
		}
		// test aid: a slower hand-off, US [all] (all: every item, else the
		// voice items)
		const char *pDelay = Arg ("handoff_delay");
		unsigned nDelay;
		if (pDelay && sscanf (pDelay, "%u", &nDelay) == 1)
		{
			const char *pAll = pDelay;
			while (*pAll >= '0' && *pAll <= '9') pAll++;
			const bool bAll = strncmp (pAll, " all", 4) == 0 && (pAll[4] == '\0' || pAll[4] == ' ');
			AudioNoInterrupts ();
			AudioStream::parallel_handoff_delay_set (nDelay, bAll);
			AudioInterrupts ();
		}
		const char *pDiag = Arg ("diag");
		unsigned nDiag;
		if (pDiag && sscanf (pDiag, "%u", &nDiag) == 1)
		{
			AudioNoInterrupts ();
			AudioStream::parallel_diagnostics_set (nDiag != 0);
			AudioInterrupts ();
		}
		const u64 nBlocks = AudioStream::parallel_blocks ? AudioStream::parallel_blocks : 1;
		const u64 nOverlapBlocks = AudioStream::parallel_overlap_blocks ? AudioStream::parallel_overlap_blocks : 1;
		const u64 nHz = audio_cycle_counter_hz ();
		// counter ticks to ns, the mean of COUNT
		auto Mean = [nHz] (u64 nTicks, u32 nCount)
			{ return (unsigned) (nTicks / (nCount ? nCount : 1) * 1000000000ULL / nHz); };
		CString SplitText, ItemText, MustText;
		if (AudioStream::parallel_must () == AudioStream::PARALLEL_AUTO) MustText = "auto";
		else MustText.Format ("%u", AudioStream::parallel_must ());
		if (AudioStream::parallel_split () == AudioStream::PARALLEL_AUTO) SplitText = "auto";
		else SplitText.Format ("%u", AudioStream::parallel_split ());
		if (AudioStream::parallel_item () == AudioStream::PARALLEL_AUTO) ItemText = "auto";
		else ItemText.Format ("%u", AudioStream::parallel_item ());
		CString Text;
		Text.Format ("threads=%u tasks=%u items=%u serial=%u blocks=%u helped=%u phase_ns=%u tail_ns=%u"
			     " overlap=%u overlap_blocks=%u overlap_ns=%u gate_us=%u gated=%u gate_opened=%u fp=0x%x fp_set=%u"
			     " split_us=%s item_us=%s itemk=%u.%u handoff_ns=%u handoff_cold_hot_ns=%u/%u handoff_n=%u item_min_ns=%u"
			     " decided=%u/%u flips=%u probes=%u musts=%u refs=%u must_us=%s handoff_delay_us=%u handoff_all=%u"
			     " split_tasks=%u split_items=%u split_blocks=%u joins_helper=%u joins_audio=%u joins_late=%u"
			     " split_task_ns=%u/%u split_ideal_ns=%u/%u whole_task_ns=%u/%u timed=%u/%u",
			     AudioStream::parallel_threads (), (unsigned) AudioStream::parallel_tasks,
			     (unsigned) AudioStream::parallel_items, (unsigned) AudioStream::parallel_serial,
			     (unsigned) AudioStream::parallel_blocks, (unsigned) AudioStream::parallel_helped,
			     (unsigned) (AudioStream::parallel_phase_ticks / nBlocks * 1000000000ULL / nHz),
			     (unsigned) (AudioStream::parallel_tail_ticks / nBlocks * 1000000000ULL / nHz),
			     AudioStream::parallel_overlap () ? 1u : 0u, (unsigned) AudioStream::parallel_overlap_blocks,
			     (unsigned) (AudioStream::parallel_overlap_ticks / nOverlapBlocks * 1000000000ULL / nHz),
			     AudioStream::parallel_gate (), (unsigned) AudioStream::parallel_gated,
			     (unsigned) AudioStream::parallel_gate_opened,
			     (unsigned) AudioStream::parallel_fp_mode, (unsigned) AudioStream::parallel_fp_sets,
			     (const char *) SplitText, (const char *) ItemText,
			     AudioStream::parallel_item_factor () / 10, AudioStream::parallel_item_factor () % 10,
			     AudioStream::parallel_handoff_ns (2), AudioStream::parallel_handoff_ns (0),
			     AudioStream::parallel_handoff_ns (1), AudioStream::parallel_handoff_samples (2),
			     AudioStream::parallel_item_min_ns (),
			     (unsigned) AudioStream::parallel_split_decided[0], (unsigned) AudioStream::parallel_split_decided[1],
			     (unsigned) AudioStream::parallel_split_flips, (unsigned) AudioStream::parallel_split_probes,
			     (unsigned) AudioStream::parallel_split_musts, (unsigned) AudioStream::parallel_split_refs,
			     (const char *) MustText,
			     AudioStream::parallel_handoff_delay (), AudioStream::parallel_handoff_delay_all () ? 1u : 0u,
			     (unsigned) AudioStream::parallel_split_tasks, (unsigned) AudioStream::parallel_split_items,
			     (unsigned) AudioStream::parallel_split_blocks, (unsigned) AudioStream::parallel_joins_helper,
			     (unsigned) AudioStream::parallel_joins_audio, (unsigned) AudioStream::parallel_joins_late,
			     Mean (AudioStream::parallel_split_wall_ticks[0], AudioStream::parallel_split_timed[0]),
			     Mean (AudioStream::parallel_split_wall_ticks[1], AudioStream::parallel_split_timed[1]),
			     Mean (AudioStream::parallel_split_ideal_ticks[0], AudioStream::parallel_split_timed[0]),
			     Mean (AudioStream::parallel_split_ideal_ticks[1], AudioStream::parallel_split_timed[1]),
			     Mean (AudioStream::parallel_whole_wall_ticks[0], AudioStream::parallel_whole_timed[0]),
			     Mean (AudioStream::parallel_whole_wall_ticks[1], AudioStream::parallel_whole_timed[1]),
			     (unsigned) (AudioStream::parallel_split_timed[0] + AudioStream::parallel_whole_timed[0]),
			     (unsigned) (AudioStream::parallel_split_timed[1] + AudioStream::parallel_whole_timed[1]));
		if (strstr (pCommand + 12, " parts"))
		{
			// each split task's last measured costs
			static char Parts[512];
			AudioNoInterrupts ();
			AudioStream::parallel_split_describe (Parts, sizeof Parts);
			AudioInterrupts ();
			Text.Append (Parts);
		}
		*pReply = Text;

		return TRUE;
	}

	// test aid: the engine table (engines.h)
	if (strncmp (pCommand, "engines", 7) == 0 && (pCommand[7] == '\0' || pCommand[7] == ' '))
	{
		char Text[400];
		engines_command (pCommand + 7, Text, sizeof Text);
		*pReply = Text;

		return TRUE;
	}

	// test aid: a Dexed instance's voice parts and notes (engines.h)
	if (strncmp (pCommand, "dexed", 5) == 0 && (pCommand[5] == '\0' || pCommand[5] == ' '))
	{
		char Text[200];
		dexed_command (pCommand + 5, Text, sizeof Text);
		*pReply = Text;

		return TRUE;
	}

	// test aid: the mixer page's strips (UI.cpp)
	if (strncmp (pCommand, "mixer", 5) == 0 && (pCommand[5] == '\0' || pCommand[5] == ' '))
	{
		char Text[600];
		mixer_command (pCommand + 5, Text, sizeof Text);
		*pReply = Text;

		return TRUE;
	}

#ifdef SYNTH_PLUGINS
	// test aid: the synth plugin slots (select, parameters, notes, output)
	if (strncmp (pCommand, "plugin", 6) == 0 && (pCommand[6] == '\0' || pCommand[6] == ' '))
	{
		char Text[400];
		plugins_command (pCommand + 6, Text, sizeof Text);
		*pReply = Text;

		return TRUE;
	}
#endif

	// test aid: a USB MIDI event packet (4 hex bytes, e.g. "midiin 09 9C 24 64",
	// note-on channel 13) into the sketch's first unconnected USB MIDIDevice,
	// as if a USB MIDI device had sent it (not into a connected one: the My
	// Kontrol filter would move the notes to its channel)
	if (strncmp (pCommand, "midiin ", 7) == 0)
	{
		unsigned b[4];
		MIDIDeviceBase *pDevice;
		for (unsigned i = 0; (pDevice = MIDIDeviceBase::get (i)) && *pDevice; i++)
		{
		}
		if (   pDevice
		    && sscanf (pCommand + 7, "%x %x %x %x", &b[0], &b[1], &b[2], &b[3]) == 4
		    && pDevice->rxPacket (b[0] | b[1] << 8 | b[2] << 16 | b[3] << 24))
		{
			*pReply = "ok";
		}
		else
		{
			*pReply = "error";
		}

		return TRUE;
	}

	if (strncmp (pCommand, "inject ", 7) == 0)
	{
		unsigned x, y, nMs = 150;
		if (sscanf (pCommand + 7, "touch %u %u %u", &x, &y, &nMs) >= 2)
		{
			pThis->m_Touch.Inject (x, y, nMs);
			*pReply = "ok";
		}
		else
		{
			*pReply = pThis->m_Input.Inject (pCommand + 7) ? "ok" : "error";
		}

		return TRUE;
	}

	// boot times, ms since power-on (the system timer starts then; not
	// reset by a watchdog reboot): kernel start (bootloader and firmware
	// before), setup (), loop ()
	if (strcmp (pCommand, "boottime") == 0)
	{
		pReply->Format ("kernel %u ms, setup %u ms, loop %u ms",
				pThis->m_nBootTicks[BootKernel] / 1000,
				pThis->m_nBootTicks[BootSetup] / 1000,
				pThis->m_nBootTicks[BootLoop] / 1000);

		return TRUE;
	}

	if (strcmp (pCommand, "touch") == 0)
	{
		pThis->m_Touch.GetStatus (pReply);

		return TRUE;
	}

	if (strcmp (pCommand, "inputs") == 0)
	{
		pReply->Format ("0x%04X", pThis->m_Input.GetState ());

		return TRUE;
	}

	if (strcmp (pCommand, "screenshot") == 0)
	{
		pThis->SendScreenshot ();
		*pReply = "ok";

		return TRUE;
	}

	// paths on the SD card, relative to its root
	char From[128], To[128];
	if (sscanf (pCommand, "sdmv %127s %127s", From, To) == 2)
	{
		CString FromPath, ToPath;
		FromPath.Format ("SD:/%s", From);
		ToPath.Format ("SD:/%s", To);
		f_unlink (ToPath);
		FRESULT Result = f_rename (FromPath, ToPath);
		if (Result == FR_OK)
		{
			*pReply = "ok";
		}
		else
		{
			pReply->Format ("error %d", Result);
		}

		return TRUE;
	}

	// a USB drive (FatFs "USB:" = umsd1), for speedtest; the file system
	// object holds a DMA buffer: on the heap (xHCI needs DMA buffers above
	// the kernel image)
	if (strcmp (pCommand, "usbmount") == 0)
	{
		static FATFS *s_pUSBFileSystem = new FATFS;
		FRESULT Result = f_mount (s_pUSBFileSystem, "USB:", 1);
		if (Result == FR_OK)
		{
			*pReply = "ok";
		}
		else
		{
			pReply->Format ("error %d", Result);
		}

		return TRUE;
	}

	// storage speed: write a file of MB megabytes to VOLUME (SD:, USB:),
	// read it back, delete it; MB/s and the audio underruns meanwhile
	unsigned nMB;
	if (   sscanf (pCommand, "speedtest %15s %u", From, &nMB) == 2
	    && nMB > 0 && nMB <= 1024)
	{
		static const unsigned ChunkSize = 64 * 1024;
		static u8 *Chunk = new (HEAP_LOW) u8[ChunkSize];	// DMA: see usbmount
		CString Path;
		Path.Format ("%s/speedtest.bin", From);
		const unsigned nChunks = nMB * 1024 * 1024 / ChunkSize;
		const unsigned nUnderruns = pThis->m_AudioDevice.GetUnderruns ();

		FIL File;
		FRESULT Result = f_open (&File, Path, FA_WRITE | FA_CREATE_ALWAYS);
		if (Result != FR_OK)
		{
			pReply->Format ("open: error %d", Result);

			return TRUE;
		}
		for (unsigned i = 0; i < ChunkSize; i++)
		{
			Chunk[i] = (u8) i;
		}
		u64 nStart = CTimer::GetClockTicks64 ();
		UINT nDone;
		for (unsigned i = 0; i < nChunks && Result == FR_OK; i++)
		{
			Result = f_write (&File, Chunk, ChunkSize, &nDone);
			pThis->m_NetDebug.Alive ();	// long tests: watchdog, hang monitor
		}
		if (Result == FR_OK)
		{
			Result = f_sync (&File);
		}
		u64 nWriteUs = CTimer::GetClockTicks64 () - nStart;
		f_close (&File);

		u64 nReadUs = 0;
		if (Result == FR_OK)
		{
			Result = f_open (&File, Path, FA_READ);
		}
		if (Result == FR_OK)
		{
			nStart = CTimer::GetClockTicks64 ();
			for (unsigned i = 0; i < nChunks && Result == FR_OK; i++)
			{
				Result = f_read (&File, Chunk, ChunkSize, &nDone);
				pThis->m_NetDebug.Alive ();
			}
			nReadUs = CTimer::GetClockTicks64 () - nStart;
			f_close (&File);
		}
		f_unlink (Path);

		if (Result != FR_OK)
		{
			pReply->Format ("error %d", Result);

			return TRUE;
		}
		pReply->Format ("%u MB: write %.1f MB/s, read %.1f MB/s, underruns %u",
				nMB, nMB * 1e6 / nWriteUs, nMB * 1e6 / nReadUs,
				pThis->m_AudioDevice.GetUnderruns () - nUnderruns);

		return TRUE;
	}

	// a directory (tools/synthkits.py); one that exists already: ok
	if (sscanf (pCommand, "sdmkdir %127s", From) == 1)
	{
		CString Path;
		Path.Format ("SD:/%s", From);
		FRESULT Result = f_mkdir (Path);
		if (Result == FR_OK || Result == FR_EXIST)
		{
			*pReply = "ok";
		}
		else
		{
			pReply->Format ("error %d", Result);
		}

		return TRUE;
	}

	if (sscanf (pCommand, "sdrm %127s", From) == 1)
	{
		CString Path;
		Path.Format ("SD:/%s", From);
		FRESULT Result = f_unlink (Path);
		if (Result == FR_OK)
		{
			*pReply = "ok";
		}
		else
		{
			pReply->Format ("error %d", Result);
		}

		return TRUE;
	}

	if (pThis->m_Jam.Command (pCommand, pReply))
	{
		return TRUE;
	}

	if (strcmp (pCommand, "mykontrol") == 0)
	{
		char Status[128];
		mykontrol_status (Status, sizeof Status);
		*pReply = Status;

		return TRUE;
	}

	if (strcmp (pCommand, "mdtstats") == 0)
	{
		pReply->Format ("blocks=%u underruns=%u cpu=%.1f cpumax=%.1f mem=%u memmax=%u temp=%u"
				" display_updates=%u display_max_us=%u input_errors=%u"
				" usbmidi_devices=%u usbmidi_rx=%u usbmidi_dropped=%u",
				pThis->m_AudioDevice.GetBlocks (), pThis->m_AudioDevice.GetUnderruns (),
				AudioProcessorUsage (), AudioProcessorUsageMax (),
				AudioMemoryUsage (), AudioMemoryUsageMax (),
				pThis->m_CPUThrottle.GetTemperature (),
				pThis->m_Display.GetUpdates (), pThis->m_Display.GetMaxUpdateUs (),
				pThis->m_Input.GetReadErrors (),
				pThis->m_USBMIDI.GetConnected (), pThis->m_USBMIDI.GetReceived (),
				pThis->m_USBMIDI.GetDropped ());

		return TRUE;
	}

	return FALSE;
}

// the sketch's display image to the dev host, UDP port 5002: packets of
// { u32 first pixel, u32 total pixels, u32 width, u32 height, u16 RGB565[] }
// the display image (native resolution) to the dev host, UDP port 5002:
// packets of { u32 first pixel, u32 total pixels, u32 width, u32 height,
// u16 RGB565[] }
void CKernel::SendScreenshot (void)
{
	if (!m_pScreenshotSocket)
	{
		m_pScreenshotSocket = new CSocket (&m_Net, IPPROTO_UDP);
	}

	CILI9341Emulator *pEmulator = CILI9341Emulator::Get ();
	const unsigned nWidth = CILI9341Emulator::NativeWidth;
	const unsigned nHeight = CILI9341Emulator::NativeHeight;
	const unsigned nTotal = nWidth * nHeight;

	u16 *pImage = new u16[nTotal];
	for (unsigned y = 0; y < nHeight; y++)
	{
		memcpy (pImage + y * nWidth, pEmulator->GetNativeRow (y), nWidth * 2);
	}

	CIPAddress Host (CNetDebug::Get ()->GetRequester ());	// who asked

	const unsigned PixelsPerPacket = 640;
	u8 Packet[16 + PixelsPerPacket * 2];
	unsigned nSeq = 0;
	for (unsigned nPixel = 0; nPixel < nTotal; nPixel += PixelsPerPacket, nSeq++)
	{
		unsigned nCount = nTotal - nPixel;
		if (nCount > PixelsPerPacket)
		{
			nCount = PixelsPerPacket;
		}

		u32 Header[4] = {nPixel, nTotal, nWidth, nHeight};
		memcpy (Packet, Header, sizeof Header);
		memcpy (Packet + 16, pImage + nPixel, nCount * 2);

		m_pScreenshotSocket->SendTo (Packet, 16 + nCount * 2, 0, Host, 5002);

		if (nSeq % 8 == 7)
		{
			m_Scheduler.MsSleep (1);
		}
	}

	delete [] pImage;
}
