//
// hostcontrol.cpp
//
#include "hostcontrol.h"
#include "hoststatus.h"

void audio_lock_trace (char *pText, size_t nSize, bool bClear);	// platform_host.cpp
void audio_lock_trace_min (long nUs);
#include "hostdisplay.h"
#include "hostapp.h"
#include "hostmidi.h"
#include "mykontrol.h"
#include "hosthid.h"
#include "maschine_jam.h"
#include "virtual_input.h"
#include "sequencer.h"
#include "sequencer/unified_sequencer.h"
#include "sequencer/unified_seq_ui.h"
#include "sequencer/unified_seq_record.h"
#include "sequencer/unified_seq_input.h"
#include "sequencer/unified_seq_store.h"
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
#include <LCDMenuLib2.h>

extern config_t configuration;
extern sequencer_t seq;
#include <dlfcn.h>
#include "ili9341emu.h"
#include <Audio.h>
#include <SD.h>
#include <circle/logger.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

LOGMODULE ("control");

CHostControl::CHostControl (CMDTInput *pInput, CHostAudio *pAudio)
:	m_pInput (pInput),
	m_pAudio (pAudio),
	m_hSocket (-1),
	m_pCommandHandler (nullptr),
	m_pCommandParam (nullptr)
{
}

void CHostControl::SetCommandHandler (bool (*pHandler) (const char *pCommand, std::string *pReply, void *pParam),
				      void *pParam)
{
	m_pCommandParam = pParam;
	m_pCommandHandler = pHandler;
}

CHostControl::~CHostControl (void)
{
	if (m_hSocket >= 0)
	{
		close (m_hSocket);
	}
}

bool CHostControl::Initialize (unsigned nPort)
{
	m_hSocket = socket (AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
	if (m_hSocket < 0)
	{
		return false;
	}

	sockaddr_in Address = {};
	Address.sin_family = AF_INET;
	Address.sin_port = htons (nPort);
	Address.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
	if (bind (m_hSocket, (sockaddr *) &Address, sizeof Address) < 0)
	{
		LOGERR ("Cannot bind to UDP port %u", nPort);
		close (m_hSocket);
		m_hSocket = -1;

		return false;
	}

	LOGNOTE ("Control port 127.0.0.1:%u", nPort);

	return true;
}

// control commands that only read (status, test aids): they leave the idle
// audio graph idle (CHostAudio::SetIdle()); all others may play or change
// sound and wake it. vmidi wakes it by its messages (hostmididevice.h).
static bool IsQuery (const char *pCommand)
{
	static const char *const Exact[] = { "seq", "perf", "idle_dsp", "idle_dsp status" };
	for (const char *pQuery : Exact)
	{
		if (strcmp (pCommand, pQuery) == 0)
		{
			return true;
		}
	}

	static const char *const Words[] =	// with or without arguments
	{
		"ping", "status", "uptime", "mdtstats", "inputs", "page", "locktrace",
		"audiostep", "audioprof", "audiothreads", "screenshot", "vmidi", "window", "quit"
	};
	for (const char *pQuery : Words)
	{
		const size_t nLength = strlen (pQuery);
		if (strncmp (pCommand, pQuery, nLength) == 0 && (pCommand[nLength] == '\0' || pCommand[nLength] == ' '))
		{
			return true;
		}
	}

	return false;
}

void CHostControl::Poll (void)
{
	if (m_hSocket < 0)
	{
		return;
	}

	while (true)
	{
		char Buffer[1500];
		sockaddr_in Sender;
		socklen_t nSenderLength = sizeof Sender;
		ssize_t nLength = recvfrom (m_hSocket, Buffer, sizeof Buffer - 1, 0,
					    (sockaddr *) &Sender, &nSenderLength);
		if (nLength <= 0)
		{
			return;
		}

		Buffer[nLength] = '\0';
		while (nLength > 0 && (Buffer[nLength-1] == '\n' || Buffer[nLength-1] == '\r'))
		{
			Buffer[--nLength] = '\0';
		}

		// most commands are input for the sketch
		if (IsQuery (Buffer))
		{
			host_app_wake_sketch ();
		}
		else
		{
			host_app_wake ();
		}

		std::string Reply;
		if (strcmp (Buffer, "screenshot") == 0)
		{
			SendScreenshot (&Sender);
			Reply = "ok";
		}
		else if (strncmp (Buffer, "vmidi ", 6) == 0)
		{
			host_vmidi_command (Buffer + 6, Sender, m_hSocket, &Reply);
		}
		else if (strncmp (Buffer, "vhid ", 5) == 0)
		{
			host_vhid_command (Buffer + 5, Sender, m_hSocket, &Reply);
		}
		else
		{
			HandleCommand (Buffer, &Reply);
		}

		sendto (m_hSocket, Reply.data (), Reply.size (), 0, (sockaddr *) &Sender, nSenderLength);

		if (strcmp (Buffer, "quit") == 0)
		{
			LOGNOTE ("quit");
			mykontrol_bye ();	// sent by the sketch thread
			usleep (100000);
			_exit (0);
		}
	}
}

extern LCDMenuLib2 LCDML;

// the menu element with the LCDML id nID below pMenu, nullptr if none
static LCDMenuLib2_menu *FindMenu (LCDMenuLib2_menu *pMenu, unsigned nID)
{
	for (; pMenu != nullptr; pMenu = pMenu->getSibling (1))
	{
		if (pMenu->getID () == nID)
		{
			return pMenu;
		}

		LCDMenuLib2_menu *pFound = FindMenu (pMenu->getChild (0), nID);
		if (pFound != nullptr)
		{
			return pFound;
		}
	}

	return nullptr;
}

// the open MDT page: its function's name (e.g. "UI_func_voice_select", from
// the dynamic symbols, see LDFLAGS) or "menu"; test aid, racy but harmless
static std::string PageName (void)
{
	unsigned nID = LCDML.FUNC_getID ();
	if (nID == 0xFF)
	{
		return "menu";
	}

	LCDMenuLib2_menu *pMenu = FindMenu (LCDML.MENU_getRootObj (), nID);
	Dl_info Info;
	if (   pMenu == nullptr
	    || !dladdr ((void *) pMenu->getCbFunction (), &Info)
	    || Info.dli_sname == nullptr)
	{
		return "id " + std::to_string (nID);
	}

	// _Z<length><name>h: void name (uint8_t)
	const char *pName = Info.dli_sname;
	if (pName[0] == '_' && pName[1] == 'Z')
	{
		char *pEnd;
		unsigned long nLength = strtoul (pName + 2, &pEnd, 10);
		return std::string (pEnd, nLength);
	}

	return pName;
}

void CHostControl::HandleCommand (const char *pCommand, std::string *pReply)
{
	char Text[2048];

	if (strcmp (pCommand, "ping") == 0)
	{
		*pReply = "pong";
	}
	else if (strncmp (pCommand, "locktrace min ", 14) == 0)
	{
		audio_lock_trace_min (atol (pCommand + 14));
		*pReply = "ok";
	}
	else if (strcmp (pCommand, "locktrace") == 0 || strcmp (pCommand, "locktrace clear") == 0)
	{
		// audio lock holds by MDT's threads longer than the render thread waits
		audio_lock_trace (Text, sizeof Text, strcmp (pCommand, "locktrace clear") == 0);
		*pReply = Text;
	}
	else if (strcmp (pCommand, "uptime") == 0)
	{
		snprintf (Text, sizeof Text, "%lu", (unsigned long) (millis () / 1000));
		*pReply = Text;
	}
	else if (strcmp (pCommand, "quit") == 0)
	{
		*pReply = "bye";	// Poll() exits after the reply
	}
	else if (strcmp (pCommand, "status") == 0)
	{
		host_status_describe (Text, sizeof Text);	// load, dropout, battery, temperature
		*pReply = Text;
	}
	else if (strncmp (pCommand, "inject ", 7) == 0)
	{
		unsigned x, y, nMs = 150;
		int More[6];			// x, y of up to three more fingers
		int nValues = sscanf (pCommand + 7, "touch %u %u %u %d %d %d %d %d %d", &x, &y, &nMs,
				      &More[0], &More[1], &More[2], &More[3], &More[4], &More[5]);
		if (nValues >= 2)
		{
			host_touch_inject_more (More, nValues > 3 ? (nValues - 3) / 2 : 0);
			host_touch_inject (x, y, nMs);
			*pReply = "ok";
		}
		else
		{
			*pReply = m_pInput->Inject (pCommand + 7) ? "ok" : "error";
		}
	}
	else if (strcmp (pCommand, "inputs") == 0)
	{
		snprintf (Text, sizeof Text, "0x%04X", m_pInput->GetState ());
		*pReply = Text;
	}
	else if (strcmp (pCommand, "touch") == 0)
	{
		int x, y;
		*pReply = circle_touch_read (&x, &y) ? (snprintf (Text, sizeof Text, "touched x=%d y=%d", x, y), Text)
						      : "released";
	}
	else if (strncmp (pCommand, "jam", 3) == 0 && (pCommand[3] == '\0' || pCommand[3] == ' '))
	{
		maschine_jam_command (pCommand + 3, Text, sizeof Text);	// racy test aid
		*pReply = Text;
	}
#ifdef LXR_DRUMS
	else if (strncmp (pCommand, "lxr", 3) == 0 && (pCommand[3] == '\0' || pCommand[3] == ' '))
	{
		lxrdrums_command (pCommand + 3, Text, sizeof Text);	// racy test aid
		*pReply = Text;
	}
#endif
	else if (strncmp (pCommand, "engines", 7) == 0 && (pCommand[7] == '\0' || pCommand[7] == ' '))
	{
		engines_command (pCommand + 7, Text, sizeof Text);	// the engine table (test aid)
		*pReply = Text;
	}
	else if (strncmp (pCommand, "dexed", 5) == 0 && (pCommand[5] == '\0' || pCommand[5] == ' '))
	{
		dexed_command (pCommand + 5, Text, sizeof Text);	// a Dexed instance's voice parts, notes (test aid)
		*pReply = Text;
	}
	else if (strncmp (pCommand, "mixer", 5) == 0 && (pCommand[5] == '\0' || pCommand[5] == ' '))
	{
		mixer_command (pCommand + 5, Text, sizeof Text);	// the mixer page's strips (racy test aid)
		*pReply = Text;
	}
#ifdef SYNTH_PLUGINS
	else if (strncmp (pCommand, "plugin", 6) == 0 && (pCommand[6] == '\0' || pCommand[6] == ' '))
	{
		plugins_command (pCommand + 6, Text, sizeof Text);	// test aid (switching holds the audio off)
		*pReply = Text;
	}
#endif
	else if (strcmp (pCommand, "page") == 0)
	{
		*pReply = PageName ();
	}
	else if (strncmp (pCommand, "seq track ", 10) == 0)
	{
		// select a track 1..24 (racy test aid), as the sequencer's own track selection
		const int nTrack = atoi (pCommand + 10);
		if (nTrack >= 1 && nTrack <= USEQ_NUM_TRACKS)
		{
			useqSel.track = nTrack - 1;
			if (useq_page_tab () != 0xFF)
			{
				useq_ui_full_redraw ();
			}
			*pReply = "ok";
		}
		else
		{
			*pReply = "usage: seq track 1..24";
		}
	}
	else if (strncmp (pCommand, "seq dest ", 9) == 0)
	{
		// the selected track's internal instrument (UseqInstrument), or
		// "usb CH": the USB host MIDI devices (all of them) on channel CH
		// (racy test aids)
		const int nDest = atoi (pCommand + 9);
		int nChannel;
		if (sscanf (pCommand + 9, "usb %d", &nChannel) == 1 && nChannel >= 1 && nChannel <= 16)
		{
			UseqTrack &rTrack = useqStore.track (useqSel.track);
			rTrack.device = USEQ_DEV_MIDI_USB;
			rTrack.channel = nChannel;
			*pReply = "ok";
		}
		else if (useq_ins_valid (nDest))
		{
			UseqTrack &rTrack = useqStore.track (useqSel.track);
			rTrack.device = USEQ_DEV_INTERNAL;
			rTrack.instrument = nDest;
			*pReply = "ok";
		}
		else
		{
			*pReply = "usage: seq dest INSTRUMENT (an internal UseqInstrument code) | usb CH";
		}
	}
	else if (strcmp (pCommand, "perf") == 0)
	{
		// the loaded performance (test aid; MIDI loads one: CC 103 on channel 16)
		snprintf (Text, sizeof Text, "perf=%u name=%s running=%u",
			  configuration.sys.performance_number, seq.name, seq_any_running ());
		*pReply = Text;
	}
	else if (strcmp (pCommand, "seq") == 0)
	{
		// the unified sequencer (racy test aid): the tab its page shows (-1:
		// not open), the LIVE tab's view, the selected track (1..24), transport,
		// and the keys held in its input (count, lowest, -1: none)
		const uint8_t Tab = useq_page_tab ();
		int nHeld = 0, nLowest = -1;
		for (int i = 127; i >= 0; i--)
		{
			if (useq_input_key_down (i))
			{
				nHeld++;
				nLowest = i;
			}
		}
		snprintf (Text, sizeof Text, "tab=%d live_mode=%u track=%u running=%u recording=%u bpm=%u held=%d key=%d",
			  Tab == 0xFF ? -1 : Tab, useq_live_mode (), useqSel.track + 1u,
			  seq_any_running (), useqRecorder.armed (), (unsigned) (seq_current_bpm () + 0.5f),
			  nHeld, nLowest);
		*pReply = Text;
	}
	else if (strncmp (pCommand, "go ", 3) == 0)
	{
		// open a page by its function's name, as "page" prints it (test aid):
		// the dynamic symbol _Z<length><name>h, void name (uint8_t)
		std::string Name = pCommand + 3;
		std::string Symbol = "_Z" + std::to_string (Name.size ()) + Name + "h";
		void *pFunc = dlsym (RTLD_DEFAULT, Symbol.c_str ());
		if (pFunc != nullptr)
		{
			virtual_input_jump_func ((LCDML_FuncPtr_pu8) pFunc);	// from the loop
			*pReply = "ok";
		}
		else
		{
			*pReply = "no page " + Name;
		}
	}
	else if (strncmp (pCommand, "sdmv ", 5) == 0)
	{
		// a file on the SD card renamed, as the Pi's control port does
		// (kernel.cpp; paths from the card's root, TO is replaced)
		char From[128], To[128];
		if (sscanf (pCommand + 5, "%126s %126s", From + 1, To + 1) == 2)
		{
			From[0] = To[0] = '/';
			SD.remove (To);
			*pReply = SD.rename (From, To) ? "ok" : "error";
		}
		else
		{
			*pReply = "usage: sdmv FROM TO";
		}
	}
	else if (strcmp (pCommand, "midi") == 0)
	{
		host_midi_status (pReply);
	}
	else if (strcmp (pCommand, "mykontrol") == 0)
	{
		mykontrol_status (Text, sizeof Text);
		*pReply = Text;
	}
	else if (strcmp (pCommand, "mdtstats") == 0)
	{
		snprintf (Text, sizeof Text, "blocks=%u underruns=%u cpu=%.1f cpumax=%.1f mem=%u memmax=%u",
			  m_pAudio->GetBlocks (), m_pAudio->GetUnderruns (),
			  AudioProcessorUsage (), AudioProcessorUsageMax (),
			  AudioMemoryUsage (), AudioMemoryUsageMax ());
		*pReply = Text;
	}
	else if (strncmp (pCommand, "audiothreads", 12) == 0 && (pCommand[12] == '\0' || pCommand[12] == ' '))
	{
		auto Mean = [] (uint64_t nTicks, uint32_t nCount)
			{ return (unsigned) (nTicks / (nCount ? nCount : 1)); };
		// multi-core rendering: [N] threads (1: off) [overlap 0|1]; the
		// partition and its use
		unsigned nThreads;
		if (sscanf (pCommand + 12, " %u", &nThreads) == 1)
		{
			audio_lock_set (AUDIO_LOCK_NOINT);
			CHostAudio::SetThreads (nThreads);
			audio_lock_clear (AUDIO_LOCK_NOINT);
		}
		const char *pOverlap = strstr (pCommand + 12, " overlap ");
		unsigned nOverlap;
		if (pOverlap && sscanf (pOverlap + 9, "%u", &nOverlap) == 1)
		{
			audio_lock_set (AUDIO_LOCK_NOINT);
			AudioStream::parallel_overlap_set (nOverlap != 0);
			audio_lock_clear (AUDIO_LOCK_NOINT);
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
			audio_lock_set (AUDIO_LOCK_NOINT);
			AudioStream::parallel_gate_set (nGate);
			audio_lock_clear (AUDIO_LOCK_NOINT);
		}
		const char *pSplit = Arg ("split");
		unsigned nSplit;
		if (pSplit && Threshold (pSplit, &nSplit))
		{
			audio_lock_set (AUDIO_LOCK_NOINT);
			AudioStream::parallel_split_set (nSplit);
			audio_lock_clear (AUDIO_LOCK_NOINT);
		}
		const char *pItem = Arg ("item");
		unsigned nItem;
		if (pItem && Threshold (pItem, &nItem))
		{
			audio_lock_set (AUDIO_LOCK_NOINT);
			AudioStream::parallel_item_set (nItem);
			audio_lock_clear (AUDIO_LOCK_NOINT);
		}
		const char *pItemK = Arg ("itemk");	// auto: item minimum = K x hand-off
		float fItemK;
		if (pItemK && sscanf (pItemK, "%f", &fItemK) == 1 && fItemK >= 0.0f)
		{
			audio_lock_set (AUDIO_LOCK_NOINT);
			AudioStream::parallel_item_factor_set ((unsigned) (fItemK * 10.0f + 0.5f));
			audio_lock_clear (AUDIO_LOCK_NOINT);
		}
		const char *pMust = Arg ("must");	// auto: a task above US splits regardless
		unsigned nMust;
		if (pMust && Threshold (pMust, &nMust))
		{
			audio_lock_set (AUDIO_LOCK_NOINT);
			AudioStream::parallel_must_set (nMust);
			audio_lock_clear (AUDIO_LOCK_NOINT);
		}
		// test aid: a helper's slow hand-off, US [all] (all: every item, else
		// the voice items)
		const char *pDelay = Arg ("handoff_delay");
		unsigned nDelay;
		if (pDelay && sscanf (pDelay, "%u", &nDelay) == 1)
		{
			const char *pAll = pDelay;
			while (*pAll >= '0' && *pAll <= '9') pAll++;
			const bool bAll = strncmp (pAll, " all", 4) == 0 && (pAll[4] == '\0' || pAll[4] == ' ');
			audio_lock_set (AUDIO_LOCK_NOINT);
			AudioStream::parallel_handoff_delay_set (nDelay, bAll);
			audio_lock_clear (AUDIO_LOCK_NOINT);
		}
		const char *pDiag = Arg ("diag");
		unsigned nDiag;
		if (pDiag && sscanf (pDiag, "%u", &nDiag) == 1)
		{
			audio_lock_set (AUDIO_LOCK_NOINT);
			AudioStream::parallel_diagnostics_set (nDiag != 0);	// split wall times every block
			audio_lock_clear (AUDIO_LOCK_NOINT);
		}
		const char *pFTZ = Arg ("ftz");
		int nFTZ;
		if (pFTZ && sscanf (pFTZ, "%d", &nFTZ) == 1)
		{
			CHostAudio::SetFlushToZero (nFTZ);	// test aid: -1, 0, 1
		}
		const unsigned nBlocks = AudioStream::parallel_blocks ? AudioStream::parallel_blocks : 1;
		const unsigned nOverlapBlocks = AudioStream::parallel_overlap_blocks;
		char SplitText[12], ItemText[12], MustText[12];
		auto Format = [] (char *pText, size_t nSize, unsigned nUs)
		{
			if (nUs == AudioStream::PARALLEL_AUTO)
			{
				snprintf (pText, nSize, "auto");
			}
			else
			{
				snprintf (pText, nSize, "%u", nUs);
			}
		};
		Format (SplitText, sizeof SplitText, AudioStream::parallel_split ());
		Format (ItemText, sizeof ItemText, AudioStream::parallel_item ());
		Format (MustText, sizeof MustText, AudioStream::parallel_must ());
		snprintf (Text, sizeof Text, "threads=%u tasks=%u items=%u serial=%u blocks=%u helped=%u"
			  " phase_ns=%u tail_ns=%u overlap=%u overlap_blocks=%u overlap_ns=%u gate_us=%u gated=%u gate_opened=%u fp=0x%x fp_set=%u ftz=%d"
			  " split_us=%s item_us=%s itemk=%.1f handoff_ns=%u handoff_cold_hot_ns=%u/%u handoff_n=%u item_min_ns=%u"
			  " decided=%u/%u flips=%u probes=%u musts=%u refs=%u must_us=%s handoff_delay_us=%u handoff_all=%u"
			  " split_tasks=%u split_items=%u split_blocks=%u joins_helper=%u joins_audio=%u joins_late=%u"
			  " split_task_ns=%u/%u split_ideal_ns=%u/%u whole_task_ns=%u/%u timed=%u/%u",
			  AudioStream::parallel_threads (), AudioStream::parallel_tasks,
			  AudioStream::parallel_items, AudioStream::parallel_serial,
			  (unsigned) AudioStream::parallel_blocks, (unsigned) AudioStream::parallel_helped,
			  (unsigned) (AudioStream::parallel_phase_ticks / nBlocks),
			  (unsigned) (AudioStream::parallel_tail_ticks / nBlocks),
			  AudioStream::parallel_overlap () ? 1 : 0, nOverlapBlocks,
			  (unsigned) (AudioStream::parallel_overlap_ticks / (nOverlapBlocks ? nOverlapBlocks : 1)),
			  AudioStream::parallel_gate (), (unsigned) AudioStream::parallel_gated,
			  (unsigned) AudioStream::parallel_gate_opened,
			  (unsigned) AudioStream::parallel_fp_mode, (unsigned) AudioStream::parallel_fp_sets,
			  CHostAudio::GetFlushToZero (),
			  SplitText, ItemText, AudioStream::parallel_item_factor () / 10.0,
			  AudioStream::parallel_handoff_ns (2), AudioStream::parallel_handoff_ns (0),
			  AudioStream::parallel_handoff_ns (1), AudioStream::parallel_handoff_samples (2),
			  AudioStream::parallel_item_min_ns (),
			  (unsigned) AudioStream::parallel_split_decided[0], (unsigned) AudioStream::parallel_split_decided[1],
			  (unsigned) AudioStream::parallel_split_flips, (unsigned) AudioStream::parallel_split_probes,
			  (unsigned) AudioStream::parallel_split_musts, (unsigned) AudioStream::parallel_split_refs, MustText,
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
		if (strstr (pCommand + 12, "parts"))
		{
			// test aid: each split task's last measured costs
			const size_t nLen = strlen (Text);
			audio_lock_set (AUDIO_LOCK_NOINT);
			AudioStream::parallel_split_describe (Text + nLen, sizeof Text - nLen);
			audio_lock_clear (AUDIO_LOCK_NOINT);
		}
		*pReply = Text;
	}
	else if (strncmp (pCommand, "idle_dsp", 8) == 0 && (pCommand[8] == '\0' || pCommand[8] == ' '))
	{
		// the idle gate (CHostAudio::SetIdle()): idle_dsp [on|off|SECONDS|
		// threshold LSB|suspend SECONDS|suspend off|status]; on: the default
		// time (30 s); suspend: the output paused (CHostAudio::SetSuspend())
		const char *pArg = pCommand[8] ? pCommand + 9 : "status";
		unsigned nValue;
		if (strcmp (pArg, "on") == 0)
		{
			m_pAudio->SetIdle (30);
		}
		else if (strcmp (pArg, "off") == 0)
		{
			m_pAudio->SetIdle (0);
		}
		else if (strcmp (pArg, "suspend off") == 0)
		{
			m_pAudio->SetSuspend (0);
		}
		else if (sscanf (pArg, "suspend %u", &nValue) == 1)
		{
			m_pAudio->SetSuspend (nValue);
		}
		else if (sscanf (pArg, "threshold %u", &nValue) == 1)
		{
			m_pAudio->SetIdleThreshold (nValue);
		}
		else if (sscanf (pArg, "%u", &nValue) == 1)
		{
			m_pAudio->SetIdle (nValue);
		}
		else if (strcmp (pArg, "status") != 0)
		{
			*pReply = "usage: idle_dsp on|off|SECONDS|threshold LSB|suspend SECONDS|suspend off|status";

			return;
		}
		*pReply = m_pAudio->IdleStatus ();
	}
	else if (strncmp (pCommand, "audiostep", 9) == 0 && (pCommand[9] == '\0' || pCommand[9] == ' '))
	{
		// test aid (--null-manual): render N periods (blocks) now; the steps left
		unsigned nCount;
		if (sscanf (pCommand + 9, " %u", &nCount) == 1)
		{
			m_pAudio->NullStep (nCount);
		}
		snprintf (Text, sizeof Text, "steps=%u blocks=%u", m_pAudio->GetNullSteps (), m_pAudio->GetBlocks ());
		*pReply = Text;
	}
	else if (strncmp (pCommand, "audioprof", 9) == 0 && (pCommand[9] == '\0' || pCommand[9] == ' '))
	{
		// per object update times (test aid, hostaudioprof.cpp)
		unsigned nPeriod = 0, nRate = 0;
		char File[256];
		if (sscanf (pCommand + 9, " start %u %u", &nPeriod, &nRate) == 2 || strcmp (pCommand + 9, " start") == 0)
		{
			m_pAudio->ProfileStart (nPeriod, nRate);
			*pReply = "ok";
		}
		else if (strcmp (pCommand + 9, " stop") == 0)
		{
			m_pAudio->ProfileStop ();
			*pReply = "ok";
		}
		else if (strcmp (pCommand + 9, " trace") == 0)
		{
			m_pAudio->ProfileTrace ();
			*pReply = "ok";
		}
		else if (strcmp (pCommand + 9, " sort") == 0)
		{
			// sort the update list again at the next block; the reply: the
			// sorts so far and the time of the last one
			audio_lock_set (AUDIO_LOCK_UPDATE);
			AudioStream::update_order_invalidate ();
			snprintf (Text, sizeof Text, "sorts=%u last_ns=%.0f max_ns=%.0f feedback=%u",
				  (unsigned) AudioStream::update_order_sorts,
				  AudioStream::update_order_cycles * 1e9 / audio_cycle_counter_hz (),
				  AudioStream::update_order_cycles_max * 1e9 / audio_cycle_counter_hz (),
				  (unsigned) AudioStream::update_order_feedback);
			audio_lock_clear (AUDIO_LOCK_UPDATE);
			*pReply = Text;
		}
		else if (strcmp (pCommand + 9, " first") == 0)
		{
			*pReply = m_pAudio->ProfileFirst ();
		}
		else if (strcmp (pCommand + 9, " dump") == 0)
		{
			*pReply = m_pAudio->ProfileDump ();
		}
		else if (sscanf (pCommand + 9, " dump %255s", File) == 1)
		{
			std::string Dump = m_pAudio->ProfileDump ();
			FILE *pFile = fopen (File, "w");
			*pReply = pFile && fwrite (Dump.data (), 1, Dump.size (), pFile) == Dump.size () ? "ok" : "error";
			if (pFile)
			{
				fclose (pFile);
			}
		}
		else
		{
			*pReply = "usage: audioprof start [PERIOD RATE] | stop | dump [FILE] | trace | first | sort";
		}
	}
	else if (m_pCommandHandler && (*m_pCommandHandler) (pCommand, pReply, m_pCommandParam))
	{
	}
	else
	{
		snprintf (Text, sizeof Text, "error: unknown command \"%s\"", pCommand);
		*pReply = Text;
	}
}

// packets of { u32 first pixel, u32 total pixels, u32 width, u32 height,
// u16 RGB565[] }, as kernel.cpp sends them
void CHostControl::SendScreenshot (const void *pSenderAddress)
{
	sockaddr_in Target = *(const sockaddr_in *) pSenderAddress;
	Target.sin_port = htons (5002);

	CILI9341Emulator *pEmulator = CILI9341Emulator::Get ();
	const unsigned nWidth = CILI9341Emulator::NativeWidth;
	const unsigned nHeight = CILI9341Emulator::NativeHeight;
	const unsigned nTotal = nWidth * nHeight;

	uint16_t *pImage = new uint16_t[nTotal];
	for (unsigned y = 0; y < nHeight; y++)
	{
		memcpy (pImage + y * nWidth, pEmulator->GetNativeRow (y), nWidth * 2);
	}

	const unsigned PixelsPerPacket = 640;
	uint8_t Packet[16 + PixelsPerPacket * 2];
	for (unsigned nPixel = 0, nSeq = 0; nPixel < nTotal; nPixel += PixelsPerPacket, nSeq++)
	{
		unsigned nCount = nTotal - nPixel < PixelsPerPacket ? nTotal - nPixel : PixelsPerPacket;

		uint32_t Header[4] = {nPixel, nTotal, nWidth, nHeight};
		memcpy (Packet, Header, sizeof Header);
		memcpy (Packet + 16, pImage + nPixel, nCount * 2);

		sendto (m_hSocket, Packet, 16 + nCount * 2, 0, (sockaddr *) &Target, sizeof Target);

		if (nSeq % 32 == 31)
		{
			usleep (200);
		}
	}

	delete [] pImage;
}
