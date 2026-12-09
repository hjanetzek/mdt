//
// jackaudio.cpp
//
#include "jackaudio.h"
#include <circle/logger.h>
#include <jack/jack.h>
#include <atomic>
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

static int Process (jack_nframes_t nFrames, void *pParam)
{
	if (s_bShutdown.load (std::memory_order_relaxed))
	{
		return 0;
	}

	float *pLeft = static_cast<float *> (jack_port_get_buffer (s_pPort[0], nFrames));
	float *pRight = static_cast<float *> (jack_port_get_buffer (s_pPort[1], nFrames));
	s_pAudio->RenderResampled (pLeft, pRight, 1, nFrames, s_nRate.load (std::memory_order_relaxed));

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
	if (!ppPorts || !ppPorts[0])
	{
		LOGWARN ("No physical playback ports, not connected");
	}
	else
	{
		Connect (pOut[0], ppPorts[0]);
		Connect (pOut[1], ppPorts[1] ? ppPorts[1] : ppPorts[0]);	// mono: both
	}

	jack_free (ppPorts);
}

// the idle suspend (CHostAudio::SetSuspend()): the client is deactivated, so
// the server (PipeWire) may suspend the device, and activated again. A
// server drops an inactive client's connections: they are kept and made again.
static std::vector<std::string> s_Connections[2];

static bool Suspend (bool bSuspend, void *pParam)
{
	if (s_bShutdown)
	{
		return false;
	}

	if (bSuspend)
	{
		for (unsigned i = 0; i < 2; i++)
		{
			s_Connections[i].clear ();
			const char **ppPorts = jack_port_get_all_connections (s_pClient, s_pPort[i]);
			for (unsigned j = 0; ppPorts && ppPorts[j]; j++)
			{
				s_Connections[i].push_back (ppPorts[j]);
			}
			jack_free (ppPorts);
		}

		return jack_deactivate (s_pClient) == 0;
	}

	if (jack_activate (s_pClient) != 0)
	{
		LOGWARN ("Cannot activate the client again");

		return false;
	}
	for (unsigned i = 0; i < 2; i++)
	{
		for (const std::string &rPort : s_Connections[i])
		{
			int nResult = jack_connect (s_pClient, jack_port_name (s_pPort[i]), rPort.c_str ());
			if (nResult != 0 && nResult != EEXIST)
			{
				LOGWARN ("Cannot connect %s to %s again", jack_port_name (s_pPort[i]), rPort.c_str ());
			}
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
