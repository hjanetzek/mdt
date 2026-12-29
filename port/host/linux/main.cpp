//
// main.cpp
//
// MicroDexed-touch on the Linux desktop (see LINUX_BUILD_PLAN.md): the
// platform part, around the shared core (core/hostapp.h): the options, the
// SDL window, the audio output (JACK, SDL or none), ALSA MIDI and hidraw. The main thread is "core" 2.
//
//   mdt [options], see Usage()
//
#include "hostapp.h"
#include "hostcontrol.h"
#include "hostaudio.h"
#include "hostmidi.h"
#include "alsamidi.h"
#include "hidraw.h"
#include "sdlaudio.h"
#ifdef MDT_JACK
#include "jackaudio.h"
#include "jackmidi.h"
#endif
#include "hostwindow.h"
#ifdef MDT_DRM
#include "drmdisplay.h"
#endif
#include "memlock.h"
#include "zynboard.h"
#include <circle/logger.h>
#include <SDL.h>
#include <string.h>
#include <stdlib.h>
#include <thread>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/stat.h>

LOGMODULE ("mdt");

void host_sd_dir (const char *pPath);		// core/sd_posix.cpp

// while audio runs: no CPU idles deeper than an exit latency of 0 us (a PM
// QoS request, held as long as the file stays open). Waking a helper out of
// deep idle cost 330-400 us on an A53 (Oscairn, MULTICORE_OSCAIRN_NOTES.md);
// root or the node's group (often audio) may open it; else noted once.
static void HoldCPULatency (void)
{
	const int nFD = open ("/dev/cpu_dma_latency", O_WRONLY | O_CLOEXEC);
	if (nFD < 0)
	{
		LOGNOTE ("No CPU latency request: /dev/cpu_dma_latency: %s", strerror (errno));

		return;
	}
	const int32_t nLatencyUs = 0;
	if (write (nFD, &nLatencyUs, sizeof nLatencyUs) != (ssize_t) sizeof nLatencyUs)
	{
		LOGNOTE ("No CPU latency request: /dev/cpu_dma_latency: %s", strerror (errno));
		close (nFD);

		return;
	}
	LOGNOTE ("CPU wake-up latency held at 0 us (/dev/cpu_dma_latency)");
	// nFD stays open: the request ends with the process; while the output
	// is suspended (CHostAudio::SetSuspend()) the request is relaxed
	static int s_nFD;
	s_nFD = nFD;
	host_app_audio ()->SetPowerNotify ([] (bool bSuspended)
	{
		const int32_t nUs = bSuspended ? 2000000000 : 0;
		if (write (s_nFD, &nUs, sizeof nUs) != (ssize_t) sizeof nUs)
		{
			LOGNOTE ("CPU latency request: %s", strerror (errno));
		}
	});
}

// --input zynthian: a Zynthian V4 kit's encoders and switches (zynboard.h)
static CZynBoard *s_pBoard;

// control port commands of the front end itself, before the display's
static bool FrontEndCommand (const char *pCommand, std::string *pReply)
{
	if (strcmp (pCommand, "board") == 0)
	{
		if (s_pBoard)
		{
			s_pBoard->Describe (pReply);
		}
		else
		{
			*pReply = "virtual";
		}

		return true;
	}

	return false;
}

static void Usage (const char *pProgram)
{
	fprintf (stderr, "usage: %s [options]\n"
		 "  (sample rate %u Hz: the build's MDT_SAMPLE_RATE; its SD card content:\n"
		 "  tools/sdcontent.py --rate N DIR)\n"
		 "  --sd DIR        the SD card: a directory (e.g. a copy of MicroDexed-touch's\n"
		 "                  addon/SD, tools/sdcontent.py); MDT reads and writes it;\n"
		 "                  without --sd: no card\n"
		 "  --scale N       window scale (default 2)\n"
		 "  --headless      no window (and no audio output unless --audio)\n"
		 "  --controls, --no-controls  on-screen encoders and S1..S4 beside the canvas\n"
		 "                  (default: on with a touch screen, also when first touched)\n"
		 "  --display sdl|drm[:CARD]|drm-sim:WxH|fb[:DEVICE]  the display: an SDL window\n"
		 "                  (default), or a DRM dumb buffer without SDL video (devices without\n"
		 "                  a GPU driver: the first connected display of CARD, default\n"
		 "                  /dev/dri/card0; drm-sim: a W x H panel in memory, for tests), or a\n"
		 "                  framebuffer device (fbtft SPI panels, e.g. the Zynthian V4's\n"
		 "                  piscreen2r; default: the first fb that is not the GPU's)\n"
		 "  --touch auto|none|DEVICE[:flip-x][:flip-y][:swap-xy]  with --display drm or fb: the\n"
		 "                  evdev touch device (default auto) and how its axes map to the panel\n"
		 "                  (the Zynthian V4's ADS7846: :flip-x:flip-y)\n"
		 "  --input zynthian[:i2c=/dev/i2c-1,addr=0x20,chip=gpiochipN,int=27:4|none]\n"
		 "                  a Zynthian V4 kit's encoders and switches (MCP23017 over i2c-dev;\n"
		 "                  sampled after INTA/INTB edges%s, else polled)\n"
		 "  --max-fps N     at most N presents per second while the screen keeps\n"
		 "                  changing (default 30; 0: every change)\n"
		 "  --cursor, --no-cursor  the mouse cursor (default: off with a touch screen\n"
		 "                  or on kmsdrm, else on)\n"
		 "  --rotate 0|90|180|270  draw the window rotated clockwise, e.g. 90 or 270 for\n"
		 "                  a portrait panel without a compositor (kmsdrm); the layout\n"
		 "                  is landscape, touch follows (default: $MDT_ROTATE, else 0)\n"
		 "  --audio, --no-audio  audio output (default: on with a window)\n"
		 "  --audio-driver auto|jack|sdl|none  the audio output (default auto: JACK if a\n"
		 "                  server is running, else SDL; none: as --no-audio)%s\n"
		 "  --jack-connect auto|none|L[,R]  JACK: connect out_l/out_r to the physical\n"
		 "                  playback ports (auto, default), to these ports, or not at all\n"
		 "  --jack-midi on|in|off  JACK: the ports midi_in and midi_out (on, default),\n"
		 "                  only midi_in, or none (or $MDT_JACK_MIDI); a device \"JACK MIDI\"\n"
		 "                  to MDT while one is connected\n"
		 "  --jack-midi-connect auto|none|PORTS  JACK: connect the physical MIDI capture\n"
		 "                  ports (e.g. a NetJACK2 slave's system:midi_capture_N) to\n"
		 "                  midi_in (auto), nothing (none, default: ALSA has the\n"
		 "                  hardware), or these ports: sources to midi_in, destinations\n"
		 "                  from midi_out (or $MDT_JACK_MIDI_CONNECT)\n"
		 "  --audio-buffer N     frames per SDL audio buffer (default 256)\n"
		 "  --record FILE   test aid: write the audio output to a WAV file\n"
		 "  --port N        UDP control port on 127.0.0.1 (default 5000, 0: none)\n"
		 "  --midi-connect PATTERNS  also connect ALSA clients whose name contains one of\n"
		 "                  these comma separated patterns (default: hardware only);\n"
		 "                  none: connect nothing (only what aconnect or the client connects)\n"
		 "  --midi-trace    log the messages to and from ALSA MIDI devices\n"
		 "  --no-alsa       no ALSA sequencer and hidraw (virtual MIDI and HID devices only)\n"
		 "  --audio-threads N    render the audio graph on N threads (default 3, at most\n"
		 "                  the cores less one), or $MDT_AUDIO_THREADS (LINUX_BUILD_PLAN.md)\n"
		 "  --audio-overlap 0|1  with threads: render the next block's instruments during\n"
		 "                  this block's shared tail, inside a device period (default 1,\n"
		 "                  or $MDT_AUDIO_OVERLAP; port/LINUX_BUILD_PLAN.md)\n"
		 "  --audio-gate US with threads: wake the helpers only when at least US\n"
		 "                  microseconds of a block would leave the audio thread\n"
		 "                  (default 30, 0: always; or $MDT_AUDIO_GATE)\n"
		 "  --audio-split auto|US with threads: split a synth plugin's voices over the\n"
		 "                  threads; auto (the default): when the measured hand-off pays;\n"
		 "                  US: when its block minus its largest voice is at least US\n"
		 "                  microseconds (0: always; or $MDT_AUDIO_SPLIT)\n"
		 "  --audio-item auto|US  with threads: a work item of voices at least 2.5x the\n"
		 "                  measured hand-off (auto, the default) or US microseconds\n"
		 "                  (0: one voice per item; or $MDT_AUDIO_ITEM)\n"
		 "  --audio-cpus none|auto|LIST  the CPUs of the audio thread and its helpers\n"
		 "                  (one set; auto: all but CPU0 with 4 or more CPUs; LIST:\n"
		 "                  e.g. 1-3; default none: unpinned, or $MDT_AUDIO_CPUS)\n"
		 "  --audio-ftz 0|1 test aid: flush denormals to zero on the render thread (1)\n"
		 "                  or not (0); the helpers follow it (default: as the output's\n"
		 "                  thread has it, or $MDT_AUDIO_FTZ)\n"
		 "  --idle-dsp SECONDS|off  after SECONDS of silence without input or a playing\n"
		 "                  sequencer, stop rendering until the next input (power\n"
		 "                  saving; default 30, or $MDT_IDLE_DSP; port/LINUX_BUILD_PLAN.md)\n"
		 "  --idle-suspend SECONDS|off  after SECONDS without activity, pause the audio\n"
		 "                  output (the device may suspend; the next input restarts it,\n"
		 "                  tens to hundreds of ms late; default 300, or $MDT_IDLE_SUSPEND)\n"
		 "  --null-period N[:RATE]  test aid: without an audio output, render periods of\n"
		 "                  N frames at RATE Hz (default 48000) as a device would,\n"
		 "                  bursts of blocks (default: block by block, or $MDT_NULL_PERIOD)\n"
		 "  --null-manual   test aid: without an audio output, render only the periods\n"
		 "                  asked for by the control command audiostep N\n"
		 "  --pm-qos, --no-pm-qos  while audio runs (an output or --null-period), hold\n"
		 "                  /dev/cpu_dma_latency at 0: the CPUs stay out of deep idle\n"
		 "                  (default: on, unless $MDT_PM_QOS is 0)\n"
		 "  --thp, --no-thp  transparent huge pages for MDT's memory (default: off,\n"
		 "                  prctl(PR_SET_THP_DISABLE), unless $MDT_THP is 1)\n"
		 "  --mlock, --no-mlock  lock MDT's memory after setup(), so the audio thread takes\n"
		 "                  no page faults (default: on, unless $MDT_MLOCK is 0)\n"
		 "  --replay KEYS   test aid: comma separated SDL key names and touch:X:Y (canvas\n"
		 "                  pixels, with --controls also beside the canvas: touch:-40:250),\n"
		 "                  e.g. F1,Down,Return,touch:240:200\n"
		 "keys:\n%s", pProgram, CHostAudio::SampleRate,
#ifdef MDT_GPIOD
		 "",
#else
		 " (not built: no libgpiod)",
#endif
#ifdef MDT_JACK
		 "",
#else
		 "\n                  (built without JACK)",
#endif
		 CHostWindow::Help);
}

int main (int argc, char **argv)
{
	unsigned nScale = 2;
	bool bHeadless = false;
	int nControls = -1;		// -1: with a touch screen
	int nCursor = -1;		// -1: off with a touch screen or kmsdrm
	int nMaxFPS = -1;		// -1: the window's default
	const char *pDisplay = "sdl";	// --display
	const char *pTouch = "auto";
	const char *pInput = nullptr;	// --input
	const char *pReplay = nullptr;
	unsigned nReplayDelayMs = 5000;
	unsigned nPort = 5000;
	int nAudio = -1;		// -1: default
	unsigned nAudioBuffer = 256;
	const char *pAudioDriver = "auto";
	const char *pJACKConnect = "auto";
	const char *pJACKMIDI = getenv ("MDT_JACK_MIDI");	// the option wins
	const char *pJACKMIDIConnect = getenv ("MDT_JACK_MIDI_CONNECT");	// the option wins
	const char *pRecord = nullptr;
	const char *pMIDIConnect = nullptr;
	bool bALSA = true;
	const char *pMLock = getenv ("MDT_MLOCK");	// the option wins
	bool bMLock = !pMLock || (strcmp (pMLock, "0") != 0 && strcmp (pMLock, "off") != 0
				  && strcmp (pMLock, "no") != 0);
	const char *pPMQoS = getenv ("MDT_PM_QOS");	// the option wins
	bool bPMQoS = !pPMQoS || (strcmp (pPMQoS, "0") != 0 && strcmp (pPMQoS, "off") != 0
				  && strcmp (pPMQoS, "no") != 0);
	const char *pTHP = getenv ("MDT_THP");		// the option wins
	bool bTHP = pTHP && (strcmp (pTHP, "1") == 0 || strcmp (pTHP, "on") == 0 || strcmp (pTHP, "yes") == 0);
	const char *pRotate = getenv ("MDT_ROTATE");	// the option wins
	const char *pThreads = getenv ("MDT_AUDIO_THREADS");	// the option wins
	unsigned nAudioThreads = pThreads ? atoi (pThreads) : CHostAudio::DefaultThreads ();
	const char *pOverlap = getenv ("MDT_AUDIO_OVERLAP");	// the option wins
	const char *pNullPeriod = getenv ("MDT_NULL_PERIOD");	// the option wins
	const char *pFTZ = getenv ("MDT_AUDIO_FTZ");		// the option wins
	const char *pGate = getenv ("MDT_AUDIO_GATE");		// the option wins
	const char *pCPUs = getenv ("MDT_AUDIO_CPUS");		// the option wins
	const char *pSplit = getenv ("MDT_AUDIO_SPLIT");	// the option wins
	const char *pItem = getenv ("MDT_AUDIO_ITEM");		// the option wins
	bool bNullManual = false;
	const char *pIdleDSP = nullptr;		// $MDT_IDLE_DSP: CHostAudio
	const char *pIdleSuspend = nullptr;	// $MDT_IDLE_SUSPEND: CHostAudio
	for (int i = 1; i < argc; i++)
	{
		if (strcmp (argv[i], "--sd") == 0 && i + 1 < argc)
		{
			const char *pDir = argv[++i];
			struct stat Stat;
			if (stat (pDir, &Stat) != 0 || !S_ISDIR (Stat.st_mode))
			{
				fprintf (stderr, "--sd %s: not a directory (the SD card is a directory:"
					 " tools/sdcontent.py DIR)\n", pDir);
				return 1;
			}
			host_sd_dir (pDir);
		}
		else if (strcmp (argv[i], "--scale") == 0 && i + 1 < argc)
		{
			nScale = atoi (argv[++i]);
		}
		else if (strcmp (argv[i], "--rotate") == 0 && i + 1 < argc)
		{
			pRotate = argv[++i];
		}
		else if (strcmp (argv[i], "--headless") == 0)
		{
			bHeadless = true;
		}
		else if (strcmp (argv[i], "--controls") == 0 || strcmp (argv[i], "--no-controls") == 0)
		{
			nControls = strcmp (argv[i], "--controls") == 0;
		}
		else if (strcmp (argv[i], "--display") == 0 && i + 1 < argc)
		{
			pDisplay = argv[++i];
		}
		else if (strcmp (argv[i], "--touch") == 0 && i + 1 < argc)
		{
			pTouch = argv[++i];
		}
		else if (strcmp (argv[i], "--input") == 0 && i + 1 < argc)
		{
			pInput = argv[++i];
		}
		else if (strcmp (argv[i], "--max-fps") == 0 && i + 1 < argc)
		{
			nMaxFPS = atoi (argv[++i]);
		}
		else if (strcmp (argv[i], "--cursor") == 0 || strcmp (argv[i], "--no-cursor") == 0)
		{
			nCursor = strcmp (argv[i], "--cursor") == 0;
		}
		else if (strcmp (argv[i], "--audio") == 0 || strcmp (argv[i], "--no-audio") == 0)
		{
			nAudio = strcmp (argv[i], "--audio") == 0;
		}
		else if (strcmp (argv[i], "--audio-driver") == 0 && i + 1 < argc)
		{
			pAudioDriver = argv[++i];
			if (strcmp (pAudioDriver, "none") == 0)
			{
				nAudio = 0;
			}
			else if (   strcmp (pAudioDriver, "auto") != 0 && strcmp (pAudioDriver, "jack") != 0
				 && strcmp (pAudioDriver, "sdl") != 0)
			{
				Usage (argv[0]);

				return 1;
			}
			else if (nAudio < 0)
			{
				nAudio = 1;		// also headless
			}
		}
		else if (strcmp (argv[i], "--jack-connect") == 0 && i + 1 < argc)
		{
			pJACKConnect = argv[++i];
		}
		else if (strcmp (argv[i], "--jack-midi") == 0 && i + 1 < argc)
		{
			pJACKMIDI = argv[++i];
			if (strcmp (pJACKMIDI, "on") != 0 && strcmp (pJACKMIDI, "in") != 0 && strcmp (pJACKMIDI, "off") != 0)
			{
				Usage (argv[0]);

				return 1;
			}
		}
		else if (strcmp (argv[i], "--jack-midi-connect") == 0 && i + 1 < argc)
		{
			pJACKMIDIConnect = argv[++i];
		}
		else if (strcmp (argv[i], "--audio-buffer") == 0 && i + 1 < argc)
		{
			nAudioBuffer = atoi (argv[++i]);
		}
		else if (strcmp (argv[i], "--record") == 0 && i + 1 < argc)
		{
			pRecord = argv[++i];
		}
		else if (strcmp (argv[i], "--midi-trace") == 0)
		{
			host_midi_trace (true);
		}
		else if (strcmp (argv[i], "--midi-connect") == 0 && i + 1 < argc)
		{
			pMIDIConnect = argv[++i];
		}
		else if (strcmp (argv[i], "--no-alsa") == 0)
		{
			bALSA = false;
		}
		else if (strcmp (argv[i], "--mlock") == 0 || strcmp (argv[i], "--no-mlock") == 0)
		{
			bMLock = strcmp (argv[i], "--mlock") == 0;
		}
		else if (strcmp (argv[i], "--pm-qos") == 0 || strcmp (argv[i], "--no-pm-qos") == 0)
		{
			bPMQoS = strcmp (argv[i], "--pm-qos") == 0;
		}
		else if (strcmp (argv[i], "--thp") == 0 || strcmp (argv[i], "--no-thp") == 0)
		{
			bTHP = strcmp (argv[i], "--thp") == 0;
		}
		else if (strcmp (argv[i], "--audio-threads") == 0 && i + 1 < argc)
		{
			nAudioThreads = atoi (argv[++i]);
		}
		else if (strcmp (argv[i], "--audio-overlap") == 0 && i + 1 < argc)
		{
			pOverlap = argv[++i];
		}
		else if (strcmp (argv[i], "--audio-cpus") == 0 && i + 1 < argc)
		{
			pCPUs = argv[++i];
		}
		else if (strcmp (argv[i], "--audio-gate") == 0 && i + 1 < argc)
		{
			pGate = argv[++i];
		}
		else if (strcmp (argv[i], "--audio-split") == 0 && i + 1 < argc)
		{
			pSplit = argv[++i];
		}
		else if (strcmp (argv[i], "--audio-item") == 0 && i + 1 < argc)
		{
			pItem = argv[++i];
		}
		else if (strcmp (argv[i], "--audio-ftz") == 0 && i + 1 < argc)
		{
			pFTZ = argv[++i];
		}
		else if (strcmp (argv[i], "--null-period") == 0 && i + 1 < argc)
		{
			pNullPeriod = argv[++i];
		}
		else if (strcmp (argv[i], "--idle-dsp") == 0 && i + 1 < argc)
		{
			pIdleDSP = argv[++i];
		}
		else if (strcmp (argv[i], "--idle-suspend") == 0 && i + 1 < argc)
		{
			pIdleSuspend = argv[++i];
		}
		else if (strcmp (argv[i], "--null-manual") == 0)
		{
			bNullManual = true;
		}
		else if (strcmp (argv[i], "--port") == 0 && i + 1 < argc)
		{
			nPort = atoi (argv[++i]);
		}
		else if (strcmp (argv[i], "--replay") == 0 && i + 1 < argc)
		{
			pReplay = argv[++i];
		}
		else if (strcmp (argv[i], "--replay-delay") == 0 && i + 1 < argc)
		{
			nReplayDelayMs = atoi (argv[++i]);
		}
		else
		{
			Usage (argv[0]);

			return 1;
		}
	}

	unsigned nRotate = 0;
	if (pRotate && *pRotate)
	{
		char *pEnd;
		nRotate = strtoul (pRotate, &pEnd, 10);
		if (*pEnd || nRotate % 90 || nRotate >= 360)
		{
			fprintf (stderr, "%s: rotation %s: 0, 90, 180 or 270\n", argv[0], pRotate);
			Usage (argv[0]);

			return 1;
		}
	}

	if (bHeadless)
	{
		// SDL's handlers would turn SIGINT and SIGTERM into SDL_QUIT events,
		// which only the window reads
		SDL_SetHint (SDL_HINT_NO_SIGNAL_HANDLERS, "1");
	}

	if (pCPUs && !CHostAudio::SetCPUs (pCPUs))
	{
		fprintf (stderr, "%s: audio CPUs %s: none, auto or a list (1-3, 1,2,3)\n", argv[0], pCPUs);
		Usage (argv[0]);

		return 1;
	}

	// transparent huge pages off before the large allocations (the sample
	// memory, the audio pool): khugepaged collapsing pages under the audio
	// thread stalled Oscairn's for 5-23 ms every 10 s
	int nTHPError = 0;
	if (!bTHP)
	{
#ifdef PR_SET_THP_DISABLE
		if (prctl (PR_SET_THP_DISABLE, 1, 0, 0, 0) != 0)
		{
			nTHPError = errno;
		}
#else
		nTHPError = ENOSYS;
#endif
	}

	if (pInput && strcmp (pInput, "virtual") != 0)
	{
		if (strncmp (pInput, "zynthian", 8) != 0 || (pInput[8] && pInput[8] != ':'))
		{
			fprintf (stderr, "%s: --input %s: zynthian[:OPTIONS] or virtual\n", argv[0], pInput);

			return 1;
		}
		s_pBoard = new CZynBoard;
		if (!s_pBoard->Open (pInput[8] ? pInput + 9 : "", host_app_mcp ()))
		{
			return 1;
		}
		host_board_set_bus (s_pBoard);
	}

	host_app_initialize ();
	if (!bTHP)
	{
		if (nTHPError)
		{
			LOGNOTE ("Transparent huge pages not disabled: %s", strerror (nTHPError));
		}
		else
		{
			LOGNOTE ("Transparent huge pages disabled for MDT");
		}
	}
	if (bALSA)
	{
		host_midi_start (pMIDIConnect);
		host_hidraw_start ();
	}

	CHostAudio *pAudio = host_app_audio ();
	CHostAudio::SetThreads (nAudioThreads);	// multi-core rendering (1: off)
	if (pOverlap && *pOverlap)
	{
		CHostAudio::SetOverlap (atoi (pOverlap) != 0);
	}
	if (pGate && *pGate)
	{
		CHostAudio::SetGate (atoi (pGate));
	}
	if (pSplit && *pSplit)
	{
		CHostAudio::SetSplit (strcmp (pSplit, "auto") == 0 ? CHostAudio::Auto : atoi (pSplit));
	}
	if (pItem && *pItem)
	{
		CHostAudio::SetItem (strcmp (pItem, "auto") == 0 ? CHostAudio::Auto : atoi (pItem));
	}
	if (pFTZ && *pFTZ)
	{
		CHostAudio::SetFlushToZero (atoi (pFTZ) != 0);
	}
	if (pNullPeriod && *pNullPeriod)
	{
		unsigned nPeriod = 0, nRate = 48000;
		sscanf (pNullPeriod, "%u:%u", &nPeriod, &nRate);
		pAudio->SetNullPeriod (nPeriod, nRate);
	}
	pAudio->SetNullManual (bNullManual);
	if (pIdleDSP)
	{
		pAudio->SetIdle (strcmp (pIdleDSP, "off") == 0 ? 0 : atoi (pIdleDSP));
	}
	if (pIdleSuspend)
	{
		pAudio->SetSuspend (strcmp (pIdleSuspend, "off") == 0 ? 0 : atoi (pIdleSuspend));
	}

	CHostControl Control (host_app_input (), pAudio);
	if (nPort)
	{
		Control.Initialize (nPort);
	}

	CHostWindow Window (host_app_input ());
	const bool bDRM = !bHeadless && (strncmp (pDisplay, "drm", 3) == 0 || strncmp (pDisplay, "fb", 2) == 0);
#ifdef MDT_DRM
	CHostDRM DRM (host_app_input ());
	if (bDRM)
	{
		if (nMaxFPS >= 0)
		{
			DRM.SetMaxFPS (nMaxFPS);
		}
		if (!DRM.Initialize (pDisplay, nRotate, pTouch, nControls))
		{
			return 1;
		}
	}
#else
	if (bDRM)
	{
		LOGERR ("Built without libdrm: no --display drm or fb");

		return 1;
	}
#endif
	if (!bHeadless && !bDRM && nMaxFPS >= 0)
	{
		Window.SetMaxFPS (nMaxFPS);
	}
	if (!bHeadless && !bDRM && !Window.Initialize (nScale ? nScale : 1, nControls, nRotate, nCursor))
	{
		return 1;
	}

	// the libraries' mappings (SDL, Mesa) are there now: the anonymous ones
	// made from here on are MDT's (memlock.h)
	host_memlock_enable (bMLock);

	if (pRecord)
	{
		pAudio->SetRecordFile (pRecord);
	}
	if (nAudio < 0)
	{
		nAudio = !bHeadless;
	}
	bool bAudio = false;
	if (nAudio)
	{
		bool bAuto = strcmp (pAudioDriver, "auto") == 0;
#ifdef MDT_JACK
		if (bAuto || strcmp (pAudioDriver, "jack") == 0)
		{
			jack_midi_configure (pJACKMIDI, pJACKMIDIConnect);
			bAudio = jack_audio_start (pAudio, pJACKConnect);
		}
#else
		if (strcmp (pAudioDriver, "jack") == 0)
		{
			LOGWARN ("Built without JACK");
		}
		(void) pJACKConnect;
		(void) pJACKMIDI;
		(void) pJACKMIDIConnect;
#endif
		if (!bAudio && (bAuto || strcmp (pAudioDriver, "sdl") == 0))
		{
			bAudio = sdl_audio_start (pAudio, nAudioBuffer);
		}
	}
	if (!bAudio)
	{
		LOGNOTE ("No audio output");
		std::thread ([pAudio] { pAudio->RunNull (); }).detach ();
	}
	// the null output block by block (the tests) is no device
	if (bPMQoS && (bAudio || (pNullPeriod && *pNullPeriod)))
	{
		HoldCPULatency ();
	}

	host_app_start ();

	if (bHeadless)
	{
		Control.SetCommandHandler ([] (const char *pCommand, std::string *pReply, void *)
					   { return FrontEndCommand (pCommand, pReply); }, nullptr);
		while (true)
		{
			Control.Poll ();
			usleep (10000);
		}
	}

#ifdef MDT_DRM
	if (bDRM)
	{
		Control.SetCommandHandler ([] (const char *pCommand, std::string *pReply, void *pParam)
					   { return FrontEndCommand (pCommand, pReply)
						    || static_cast<CHostDRM *> (pParam)->HandleCommand (pCommand, pReply); },
					   &DRM);
		DRM.SetPollHandler ([] (void *pParam) { static_cast<CHostControl *> (pParam)->Poll (); }, &Control);
		DRM.Run ();
	}
#endif
	Control.SetCommandHandler ([] (const char *pCommand, std::string *pReply, void *pParam)
				   { return FrontEndCommand (pCommand, pReply)
					    || static_cast<CHostWindow *> (pParam)->HandleCommand (pCommand, pReply); },
				   &Window);
	Window.SetPollHandler ([] (void *pParam) { static_cast<CHostControl *> (pParam)->Poll (); }, &Control);

	if (pReplay)
	{
		Window.SetReplay (pReplay, nReplayDelayMs);
	}

	Window.Run ();

	_exit (0);		// the other threads do not return
}
