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
#endif
#include "hostwindow.h"
#include "memlock.h"
#include <circle/logger.h>
#include <SDL.h>
#include <string.h>
#include <stdlib.h>
#include <thread>
#include <unistd.h>

LOGMODULE ("mdt");

void host_sd_image (const char *pPath);		// diskio_host.cpp

static void Usage (const char *pProgram)
{
	fprintf (stderr, "usage: %s [options]\n"
		 "  --sd IMAGE      SD card image (tools/mksdimage.sh)\n"
		 "  --scale N       window scale (default 2)\n"
		 "  --headless      no window (and no audio output unless --audio)\n"
		 "  --controls, --no-controls  on-screen encoders and S1..S4 beside the canvas\n"
		 "                  (default: on with a touch screen, also when first touched)\n"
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
		 "  --audio-ftz 0|1 test aid: flush denormals to zero on the render thread (1)\n"
		 "                  or not (0); the helpers follow it (default: as the output's\n"
		 "                  thread has it, or $MDT_AUDIO_FTZ)\n"
		 "  --null-period N[:RATE]  test aid: without an audio output, render periods of\n"
		 "                  N frames at RATE Hz (default 48000) as a device would,\n"
		 "                  bursts of blocks (default: block by block, or $MDT_NULL_PERIOD)\n"
		 "  --null-manual   test aid: without an audio output, render only the periods\n"
		 "                  asked for by the control command audiostep N\n"
		 "  --mlock, --no-mlock  lock MDT's memory after setup(), so the audio thread takes\n"
		 "                  no page faults (default: on, unless $MDT_MLOCK is 0)\n"
		 "  --replay KEYS   test aid: comma separated SDL key names and touch:X:Y (canvas\n"
		 "                  pixels, with --controls also beside the canvas: touch:-40:250),\n"
		 "                  e.g. F1,Down,Return,touch:240:200\n"
		 "keys:\n%s", pProgram,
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
	const char *pReplay = nullptr;
	unsigned nReplayDelayMs = 5000;
	unsigned nPort = 5000;
	int nAudio = -1;		// -1: default
	unsigned nAudioBuffer = 256;
	const char *pAudioDriver = "auto";
	const char *pJACKConnect = "auto";
	const char *pRecord = nullptr;
	const char *pMIDIConnect = nullptr;
	bool bALSA = true;
	const char *pMLock = getenv ("MDT_MLOCK");	// the option wins
	bool bMLock = !pMLock || (strcmp (pMLock, "0") != 0 && strcmp (pMLock, "off") != 0
				  && strcmp (pMLock, "no") != 0);
	const char *pRotate = getenv ("MDT_ROTATE");	// the option wins
	const char *pThreads = getenv ("MDT_AUDIO_THREADS");	// the option wins
	unsigned nAudioThreads = pThreads ? atoi (pThreads) : CHostAudio::DefaultThreads ();
	const char *pOverlap = getenv ("MDT_AUDIO_OVERLAP");	// the option wins
	const char *pNullPeriod = getenv ("MDT_NULL_PERIOD");	// the option wins
	const char *pFTZ = getenv ("MDT_AUDIO_FTZ");		// the option wins
	const char *pGate = getenv ("MDT_AUDIO_GATE");		// the option wins
	bool bNullManual = false;
	for (int i = 1; i < argc; i++)
	{
		if (strcmp (argv[i], "--sd") == 0 && i + 1 < argc)
		{
			host_sd_image (argv[++i]);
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
		else if (strcmp (argv[i], "--audio-threads") == 0 && i + 1 < argc)
		{
			nAudioThreads = atoi (argv[++i]);
		}
		else if (strcmp (argv[i], "--audio-overlap") == 0 && i + 1 < argc)
		{
			pOverlap = argv[++i];
		}
		else if (strcmp (argv[i], "--audio-gate") == 0 && i + 1 < argc)
		{
			pGate = argv[++i];
		}
		else if (strcmp (argv[i], "--audio-ftz") == 0 && i + 1 < argc)
		{
			pFTZ = argv[++i];
		}
		else if (strcmp (argv[i], "--null-period") == 0 && i + 1 < argc)
		{
			pNullPeriod = argv[++i];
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

	host_app_initialize ();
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

	CHostControl Control (host_app_input (), pAudio);
	if (nPort)
	{
		Control.Initialize (nPort);
	}

	CHostWindow Window (host_app_input ());
	if (!bHeadless && !Window.Initialize (nScale ? nScale : 1, nControls, nRotate, nCursor))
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
			bAudio = jack_audio_start (pAudio, pJACKConnect);
		}
#else
		if (strcmp (pAudioDriver, "jack") == 0)
		{
			LOGWARN ("Built without JACK");
		}
		(void) pJACKConnect;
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

	host_app_start ();

	if (bHeadless)
	{
		while (true)
		{
			Control.Poll ();
			usleep (10000);
		}
	}

	Control.SetCommandHandler ([] (const char *pCommand, std::string *pReply, void *pParam)
				   { return static_cast<CHostWindow *> (pParam)->HandleCommand (pCommand, pReply); },
				   &Window);
	Window.SetPollHandler ([] (void *pParam) { static_cast<CHostControl *> (pParam)->Poll (); }, &Control);

	if (pReplay)
	{
		Window.SetReplay (pReplay, nReplayDelayMs);
	}

	Window.Run ();

	_exit (0);		// the other threads do not return
}
