//
// jackaudio.cpp
//
#include "jackaudio.h"
#include "jackmidi.h"
#include <circle/logger.h>
#include <jack/jack.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <errno.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>

LOGMODULE ("jack");

static CHostAudio *s_pAudio;
static jack_client_t *s_pClient;
static jack_port_t *s_pPort[2];
static std::atomic<unsigned> s_nRate;
static std::atomic<bool> s_bShutdown;
static std::atomic<unsigned> s_nXRuns;
// the suspend with JACK MIDI input connected: the client stays active (to
// receive), the process callback outputs silence without rendering
static std::atomic<bool> s_bPaused {false};
static std::atomic<bool> s_bRendering {false};

// --jack-connect auto and playback ports that come and go (a NetJACK2 slave
// registers system:playback_N once its master is found, and again after the
// master was gone): while out_l and out_r have no connection, the physical
// playback ports registered later are connected
static std::mutex s_LateLock;
static std::condition_variable s_LateCond;
static bool s_bAutoWatch = false;		// auto: watching the registrations
static bool s_bLateCheck = false;		// a port was registered since

static int Process (jack_nframes_t nFrames, void *pParam)
{
	if (s_bShutdown.load (std::memory_order_relaxed))
	{
		return 0;
	}

	jack_midi_process (nFrames);

	float *pLeft = static_cast<float *> (jack_port_get_buffer (s_pPort[0], nFrames));
	float *pRight = static_cast<float *> (jack_port_get_buffer (s_pPort[1], nFrames));

	s_bRendering.store (true);	// seq_cst: Suspend() sets s_bPaused, then waits for this
	if (s_bPaused.load ())
	{
		s_bRendering.store (false, std::memory_order_release);
		memset (pLeft, 0, nFrames * sizeof *pLeft);
		memset (pRight, 0, nFrames * sizeof *pRight);
		jack_midi_process_end ();

		return 0;
	}
	s_pAudio->RenderResampled (pLeft, pRight, 1, nFrames, s_nRate.load (std::memory_order_relaxed));
	s_bRendering.store (false, std::memory_order_release);
	jack_midi_process_end ();	// the period's MIDI to MDT now: applied before the next one

	return 0;
}

static int SampleRate (jack_nframes_t nRate, void *pParam)
{
	s_nRate = nRate;

	return 0;
}

static int XRun (void *pParam)
{
	s_nXRuns++;
	CHostAudio::CountXRun ();	// the status (hoststatus.cpp)

	return 0;
}

// on a JACK thread, which must not call JACK: the null output takes over
static void Shutdown (jack_status_t Status, const char *pReason, void *pParam)
{
	if (s_bShutdown.exchange (true))
	{
		return;
	}

	jack_midi_shutdown ();
	{
		std::lock_guard<std::mutex> Guard (s_LateLock);	// the late connect thread ends
		s_LateCond.notify_all ();
	}

	std::string Reason (pReason ? pReason : "");
	std::thread ([Reason]
	{
		LOGWARN ("Server gone (%s), no audio output", Reason.c_str ());
		usleep (20000);		// a running process callback has returned
		s_pAudio->RunNull ();
	}).detach ();
}

static void Connect (const char *pFrom, const char *pTo)
{
	int nResult = jack_connect (s_pClient, pFrom, pTo);
	if (nResult != 0 && nResult != EEXIST)
	{
		LOGWARN ("Cannot connect %s to %s", pFrom, pTo);

		return;
	}

	LOGNOTE ("%s -> %s", pFrom, pTo);
}

static void ConnectPorts (const char *pConnect)
{
	if (strcmp (pConnect, "none") == 0)
	{
		return;
	}

	const char *pOut[2] = {jack_port_name (s_pPort[0]), jack_port_name (s_pPort[1])};

	if (strcmp (pConnect, "auto") != 0)
	{
		std::string Ports (pConnect);
		size_t nComma = Ports.find (',');
		std::string Left = Ports.substr (0, nComma);
		std::string Right = nComma == std::string::npos ? Left : Ports.substr (nComma + 1);
		Connect (pOut[0], Left.c_str ());
		Connect (pOut[1], Right.c_str ());

		return;
	}

	const char **ppPorts = jack_get_ports (s_pClient, nullptr, JACK_DEFAULT_AUDIO_TYPE,
					       JackPortIsPhysical | JackPortIsInput);
	const bool bFound = ppPorts && ppPorts[0];
	if (!bFound)
	{
		LOGNOTE ("No physical playback ports (yet): connecting when they appear");
	}
	else
	{
		Connect (pOut[0], ppPorts[0]);
		Connect (pOut[1], ppPorts[1] ? ppPorts[1] : ppPorts[0]);	// mono: both
	}
	jack_free (ppPorts);

	std::lock_guard<std::mutex> Guard (s_LateLock);
	s_bAutoWatch = true;
}

// JACK's notification thread (no JACK calls here): JACK MIDI's auto connect,
// and --jack-connect auto's watch
static void PortRegistration (jack_port_id_t nPort, int nRegister, void *pParam)
{
	jack_midi_port_registration (nPort, nRegister);

	if (nRegister)
	{
		std::lock_guard<std::mutex> Guard (s_LateLock);
		if (s_bAutoWatch)
		{
			s_bLateCheck = true;
			s_LateCond.notify_one ();
		}
	}
}

// auto: after a port registration, once the registrations have settled (a
// stereo pair arrives as two, the first alone would be connected as mono),
// connects the physical playback ports if out_l and out_r have no connection
// (at the start none existed yet, or a NetJACK2 master was gone and its
// slave's ports came again). Only on registrations: a connection removed by
// hand while the ports stay is not made again.
static void LateConnectThread (void)
{
	pthread_setname_np (pthread_self (), "mdt-jack-connect");

	std::unique_lock<std::mutex> Lock (s_LateLock);
	while (!s_bShutdown)
	{
		s_LateCond.wait (Lock, [] { return s_bLateCheck || s_bShutdown.load (); });
		if (s_bShutdown)
		{
			break;
		}

		// settle: more registrations restart the wait
		do
		{
			s_bLateCheck = false;
			s_LateCond.wait_for (Lock, std::chrono::milliseconds (300),
					     [] { return s_bLateCheck || s_bShutdown.load (); });
		}
		while (s_bLateCheck && !s_bShutdown);
		if (s_bShutdown)
		{
			break;
		}

		Lock.unlock ();
		if (jack_port_connected (s_pPort[0]) == 0 && jack_port_connected (s_pPort[1]) == 0)
		{
			const char **ppPorts = jack_get_ports (s_pClient, nullptr, JACK_DEFAULT_AUDIO_TYPE,
							       JackPortIsPhysical | JackPortIsInput);
			if (ppPorts && ppPorts[0])
			{
				LOGNOTE ("Physical playback ports appeared");
				Connect (jack_port_name (s_pPort[0]), ppPorts[0]);
				Connect (jack_port_name (s_pPort[1]), ppPorts[1] ? ppPorts[1] : ppPorts[0]);
			}
			jack_free (ppPorts);
		}
		Lock.lock ();
	}
}

// the idle suspend (CHostAudio::SetSuspend()): the client is deactivated, so
// the server (PipeWire) may suspend the device, and activated again. A
// server drops an inactive client's connections: they are kept and made again.
// With JACK MIDI input connected (or --jack-midi-connect auto) the client
// stays active instead (a deactivated client receives no MIDI, a note could
// not wake MDT; its ports can't be connected): the process callback outputs
// silence without rendering (s_bPaused).
static std::vector<jack_port_t *> s_Ports;		// audio and MIDI
static std::vector<std::vector<std::string>> s_Connections;	// per port

static bool Suspend (bool bSuspend, void *pParam)
{
	if (s_bShutdown)
	{
		return false;
	}

	if (bSuspend)
	{
		if (jack_midi_keep_active ())
		{
			s_bPaused.store (true);		// seq_cst, Process() the reverse
			while (s_bRendering.load ())	// a period being rendered
			{
				usleep (100);
			}

			return true;
		}

		s_Connections.assign (s_Ports.size (), {});
		for (unsigned i = 0; i < s_Ports.size (); i++)
		{
			const char **ppPorts = jack_port_get_all_connections (s_pClient, s_Ports[i]);
			for (unsigned j = 0; ppPorts && ppPorts[j]; j++)
			{
				s_Connections[i].push_back (ppPorts[j]);
			}
			jack_free (ppPorts);
		}

		jack_midi_set_inactive (true);
		if (jack_deactivate (s_pClient) != 0)
		{
			jack_midi_set_inactive (false);

			return false;
		}

		return true;
	}

	if (s_bPaused)
	{
		s_bPaused = false;

		return true;
	}

	if (jack_activate (s_pClient) != 0)
	{
		LOGWARN ("Cannot activate the client again");

		return false;
	}
	for (unsigned i = 0; i < s_Ports.size () && i < s_Connections.size (); i++)
	{
		const bool bOutput = jack_port_flags (s_Ports[i]) & JackPortIsOutput;
		for (const std::string &rPort : s_Connections[i])
		{
			const char *pMine = jack_port_name (s_Ports[i]);
			int nResult = bOutput ? jack_connect (s_pClient, pMine, rPort.c_str ())
					      : jack_connect (s_pClient, rPort.c_str (), pMine);
			if (nResult != 0 && nResult != EEXIST)
			{
				LOGWARN ("Cannot connect %s and %s again", pMine, rPort.c_str ());
			}
		}
	}
	jack_midi_set_inactive (false);

	{
		// playback ports may have come while the client was inactive
		std::lock_guard<std::mutex> Guard (s_LateLock);
		if (s_bAutoWatch)
		{
			s_bLateCheck = true;
			s_LateCond.notify_one ();
		}
	}

	return true;
}

static void Silent (const char *pMessage)
{
}

static void Error (const char *pMessage)
{
	LOGWARN ("%s", pMessage);
}

bool jack_audio_start (CHostAudio *pAudio, const char *pConnect)
{
	s_pAudio = pAudio;

	// without a server libjack (jack2) prints several lines to stderr
	jack_set_error_function (Silent);
	jack_set_info_function (Silent);
	jack_status_t Status;
	s_pClient = jack_client_open ("microdexed-touch", JackNoStartServer, &Status);
	jack_set_error_function (Error);
	if (!s_pClient)
	{
		LOGNOTE ("No JACK server (status 0x%x)", (unsigned) Status);

		return false;
	}

	s_pPort[0] = jack_port_register (s_pClient, "out_l", JACK_DEFAULT_AUDIO_TYPE, JackPortIsOutput, 0);
	s_pPort[1] = jack_port_register (s_pClient, "out_r", JACK_DEFAULT_AUDIO_TYPE, JackPortIsOutput, 0);
	if (!s_pPort[0] || !s_pPort[1])
	{
		LOGWARN ("Cannot register the ports");
		jack_client_close (s_pClient);

		return false;
	}

	s_Ports = {s_pPort[0], s_pPort[1]};
	jack_midi_register (s_pClient, &s_Ports);
	jack_set_port_registration_callback (s_pClient, PortRegistration, nullptr);	// one per client

	s_nRate = jack_get_sample_rate (s_pClient);
	jack_set_process_callback (s_pClient, Process, nullptr);
	jack_set_sample_rate_callback (s_pClient, SampleRate, nullptr);
	jack_set_xrun_callback (s_pClient, XRun, nullptr);
	jack_on_info_shutdown (s_pClient, Shutdown, nullptr);

	// active first: a server does not connect ports of inactive clients
	if (jack_activate (s_pClient) != 0)
	{
		LOGWARN ("Cannot activate the client");
		jack_client_close (s_pClient);

		return false;
	}

	LOGNOTE ("Client %s: %u Hz, %u frames per period", jack_get_client_name (s_pClient),
		 s_nRate.load (), (unsigned) jack_get_buffer_size (s_pClient));

	ConnectPorts (pConnect);
	jack_midi_start ();
	if (s_bAutoWatch)
	{
		std::thread (LateConnectThread).detach ();
	}

	pAudio->SetSuspendHandler (Suspend, nullptr);

	// xruns and blocks rendered silent (the audio lock held too long by MDT's
	// loop thread, e.g. while loading), logged at most every 10 s
	std::thread ([]
	{
		pthread_setname_np (pthread_self (), "mdt-jack-xruns");

		unsigned nLogged = 0, nSkippedLogged = 0;
		while (!s_bShutdown)
		{
			sleep (10);
			unsigned nXRuns = s_nXRuns;
			if (nXRuns != nLogged)
			{
				LOGWARN ("%u xruns", nXRuns - nLogged);
				nLogged = nXRuns;
			}
			unsigned nSkipped = s_pAudio->GetSkipped ();
			if (nSkipped != nSkippedLogged)
			{
				LOGNOTE ("%u blocks silent (audio lock held, e.g. loading)", nSkipped - nSkippedLogged);
				nSkippedLogged = nSkipped;
			}
		}
	}).detach ();

	return true;
}
