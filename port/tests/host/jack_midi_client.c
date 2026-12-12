/*
 * jack_midi_client.c - test client for MDT's JACK MIDI ports (tests/host/jack_midi.sh)
 *
 *   jack_midi_client [-c CLIENT] [-p] [-N] latency COUNT
 *	note on (60, channel 1) to CLIENT:midi_in at a varying frame of a
 *	period, its onset found in CLIENT:out_l (by a second client, so the
 *	graph has no cycle: sender, MDT, receiver in one period): per note the latency in
 *	frames from the event's frame to the first sample above -40 dBFS,
 *	then min / mean / max; the notes 1.5 s apart (note off after 0.3 s)
 *   jack_midi_client [-c CLIENT] [-p] [-N] send [-w SECONDS] HEX ...
 *	each HEX (e.g. 903C64) one event, one per period; then listens on
 *	CLIENT:midi_out for SECONDS (default 1) and prints what came:
 *	"recv HEX" per event (timing clock F8 counted: "clocks N")
 *   jack_midi_client [-c CLIENT] [-p] [-N] sysex SIZE
 *	one SysEx event of SIZE bytes (F0 7D ... F7)
 *   jack_midi_client [-c CLIENT] [-p] [-N] stream SECONDS
 *	notes on channel 1 for SECONDS: 4-note chords re-struck every 50 ms,
 *	with releases, CCs and pitch bends between (load and race tests)
 *
 * -g MS: latency: the time from note to note (default 1500); -o: send: only
 * CLIENT:midi_out connected (to listen), nothing sent to MDT
 * -c: MDT's client name (default microdexed-touch); -p: the sending port is
 * registered as a physical one (JackPortIsPhysical: --jack-midi-connect auto
 * finds it); -N: no connections made (auto, or made by hand)
 * Always JACK_NO_START_SERVER: never starts a server of its own.
 */
#include <jack/jack.h>
#include <jack/midiport.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static jack_client_t *Client;
static jack_client_t *RecvClient;	/* latency: the onset in a client of its own (no cycle in the graph) */
static jack_port_t *MIDIOut, *MIDIIn, *AudioIn;

/* events to send, one per period */
#define MAX_EVENTS 4096
static unsigned char Events[MAX_EVENTS][16];
static unsigned EventSize[MAX_EVENTS];
static unsigned EventOffset[MAX_EVENTS];	/* frame in the period */
static volatile unsigned EventsQueued, EventsSent;
static volatile jack_nframes_t SentFrame[MAX_EVENTS];	/* absolute frame */

/* sysex: one large event */
static unsigned char *SysEx;
static volatile unsigned SysExSize;
static volatile int SysExState;		/* 1: to send, 2: sent, 3: did not fit */

/* latency: the onset */
static volatile int Armed;
static volatile jack_nframes_t OnsetFrame;
static volatile float Level;		/* peak of the last period */

/* received */
#define MAX_RECV 4096
static unsigned char Recv[MAX_RECV][16];
static unsigned RecvSize[MAX_RECV];
static volatile unsigned RecvCount, Clocks;

static int Process (jack_nframes_t nFrames, void *pArg)
{
	jack_nframes_t nNow = jack_last_frame_time (Client);

	if (MIDIOut)
	{
		void *pBuffer = jack_port_get_buffer (MIDIOut, nFrames);
		jack_midi_clear_buffer (pBuffer);
		if (SysExState == 1)
		{
			SysExState = jack_midi_event_write (pBuffer, 0, SysEx, SysExSize) == 0 ? 2 : 3;
		}
		else if (EventsSent < EventsQueued)
		{
			unsigned i = EventsSent;
			unsigned nOffset = EventOffset[i] < nFrames ? EventOffset[i] : nFrames - 1;
			if (jack_midi_event_write (pBuffer, nOffset, Events[i], EventSize[i]) == 0)
			{
				SentFrame[i] = nNow + nOffset;
			}
			__sync_synchronize ();
			EventsSent = i + 1;
		}
	}

	if (MIDIIn)
	{
		void *pBuffer = jack_port_get_buffer (MIDIIn, nFrames);
		unsigned n = jack_midi_get_event_count (pBuffer);
		for (unsigned i = 0; i < n; i++)
		{
			jack_midi_event_t Event;
			if (jack_midi_event_get (&Event, pBuffer, i) != 0)
			{
				continue;
			}
			if (Event.size == 1 && Event.buffer[0] == 0xF8)
			{
				Clocks++;
				continue;
			}
			if (RecvCount < MAX_RECV)
			{
				unsigned nSize = Event.size < 16 ? Event.size : 16;
				memcpy (Recv[RecvCount], Event.buffer, nSize);
				RecvSize[RecvCount] = nSize;
				__sync_synchronize ();
				RecvCount++;
			}
		}
	}

	return 0;
}

static int RecvProcess (jack_nframes_t nFrames, void *pArg)
{
	jack_nframes_t nNow = jack_last_frame_time (RecvClient);
	const float *pIn = jack_port_get_buffer (AudioIn, nFrames);
	float fPeak = 0;
	for (unsigned i = 0; i < nFrames; i++)
	{
		float f = fabsf (pIn[i]);
		if (Armed && f > 0.01f)
		{
			OnsetFrame = nNow + i;
			__sync_synchronize ();
			Armed = 0;
		}
		if (f > fPeak)
		{
			fPeak = f;
		}
	}
	Level = fPeak;

	return 0;
}

static void Queue (const unsigned char *pData, unsigned nSize, unsigned nOffset)
{
	unsigned i = EventsQueued;
	if (i >= MAX_EVENTS || nSize > 16)
	{
		return;
	}
	memcpy (Events[i], pData, nSize);
	EventSize[i] = nSize;
	EventOffset[i] = nOffset;
	__sync_synchronize ();
	EventsQueued = i + 1;
}

static void WaitSent (void)
{
	while (EventsSent < EventsQueued)
	{
		usleep (500);
	}
}

static void Usage (void)
{
	fprintf (stderr, "usage: jack_midi_client [-c CLIENT] [-p] [-N] [-o] [-g MS] latency COUNT | send [-w S] HEX ... | sysex SIZE | stream S\n");
	exit (2);
}

int main (int argc, char **argv)
{
	const char *pMDT = "microdexed-touch";
	int bPhysical = 0, bConnect = 1, bOnlyOut = 0;
	unsigned nGapMs = 1500;
	int i = 1;
	for (; i < argc && argv[i][0] == '-'; i++)
	{
		if (strcmp (argv[i], "-c") == 0 && i + 1 < argc)	pMDT = argv[++i];
		else if (strcmp (argv[i], "-p") == 0)			bPhysical = 1;
		else if (strcmp (argv[i], "-N") == 0)			bConnect = 0;
		else if (strcmp (argv[i], "-o") == 0)			bOnlyOut = 1;
		else if (strcmp (argv[i], "-g") == 0 && i + 1 < argc)	nGapMs = atoi (argv[++i]);
		else Usage ();
	}
	if (i >= argc)
	{
		Usage ();
	}
	const char *pMode = argv[i++];

	jack_status_t Status;
	Client = jack_client_open ("mdt-jack-test", JackNoStartServer, &Status);
	if (!Client)
	{
		fprintf (stderr, "no JACK server (0x%x)\n", Status);
		return 1;
	}
	unsigned long nOutFlags = JackPortIsOutput | (bPhysical ? JackPortIsPhysical | JackPortIsTerminal : 0);
	MIDIOut = jack_port_register (Client, "out", JACK_DEFAULT_MIDI_TYPE, nOutFlags, 0);
	if (strcmp (pMode, "latency") == 0)
	{
		RecvClient = jack_client_open ("mdt-jack-test-recv", JackNoStartServer, &Status);
		if (!RecvClient)
		{
			fprintf (stderr, "no JACK server (0x%x)\n", Status);
			return 1;
		}
		AudioIn = jack_port_register (RecvClient, "in", JACK_DEFAULT_AUDIO_TYPE, JackPortIsInput, 0);
		jack_set_process_callback (RecvClient, RecvProcess, NULL);
		if (jack_activate (RecvClient) != 0)
		{
			fprintf (stderr, "cannot activate\n");
			return 1;
		}
	}
	else if (strcmp (pMode, "send") == 0)
	{
		MIDIIn = jack_port_register (Client, "in", JACK_DEFAULT_MIDI_TYPE, JackPortIsInput, 0);
	}
	jack_set_process_callback (Client, Process, NULL);
	if (jack_activate (Client) != 0)
	{
		fprintf (stderr, "cannot activate\n");
		return 1;
	}

	char Name[256];
	if (bConnect)
	{
		snprintf (Name, sizeof Name, "%s:midi_in", pMDT);
		if (!bOnlyOut && jack_connect (Client, jack_port_name (MIDIOut), Name) != 0)
		{
			fprintf (stderr, "cannot connect to %s\n", Name);
			return 1;
		}
		if (MIDIIn)
		{
			snprintf (Name, sizeof Name, "%s:midi_out", pMDT);
			if (jack_connect (Client, Name, jack_port_name (MIDIIn)) != 0)
			{
				fprintf (stderr, "cannot connect from %s\n", Name);
				return 1;
			}
		}
	}
	if (AudioIn)	/* the onset: always connected */
	{
		snprintf (Name, sizeof Name, "%s:out_l", pMDT);
		if (jack_connect (Client, Name, jack_port_name (AudioIn)) != 0)
		{
			fprintf (stderr, "cannot connect from %s\n", Name);
			return 1;
		}
	}
	usleep (200000);	/* the connections are there (MDT's device appears) */

	const unsigned nPeriod = jack_get_buffer_size (Client);
	const unsigned nRate = jack_get_sample_rate (Client);
	int nResult = 0;

	if (strcmp (pMode, "latency") == 0)
	{
		unsigned nCount = i < argc ? atoi (argv[i]) : 10;
		double fSum = 0;
		long nMin = 1L << 30, nMax = -1;
		unsigned nGot = 0;
		printf ("period %u frames, %u Hz\n", nPeriod, nRate);
		for (unsigned n = 0; n < nCount; n++)
		{
			/* silence first */
			for (unsigned t = 0; t < 200 && Level > 0.001f; t++)
			{
				usleep (10000);
			}
			unsigned nOffset = (unsigned) ((double) n * nPeriod / nCount);
			Armed = 1;
			unsigned char On[3] = {0x90, 60, 110};
			unsigned nIndex = EventsQueued;
			Queue (On, 3, nOffset);
			WaitSent ();
			for (unsigned t = 0; t < 100 && Armed; t++)
			{
				usleep (5000);
			}
			if (Armed)
			{
				Armed = 0;
				printf ("note %u: offset %u: no onset\n", n, nOffset);
				nResult = 1;
			}
			else
			{
				long nLatency = (long) (OnsetFrame - SentFrame[nIndex]);
				printf ("note %u: offset %u: latency %ld frames (%.2f ms)\n", n, nOffset, nLatency,
					1000.0 * nLatency / nRate);
				fSum += nLatency;
				nGot++;
				if (nLatency < nMin) nMin = nLatency;
				if (nLatency > nMax) nMax = nLatency;
			}
			usleep (300000);
			unsigned char Off[3] = {0x80, 60, 0};
			Queue (Off, 3, 0);
			WaitSent ();
			usleep (nGapMs > 300 ? (nGapMs - 300) * 1000 : 0);
		}
		if (nGot)
		{
			printf ("latency min %ld mean %.1f max %ld frames (%.2f / %.2f / %.2f ms), period %u\n",
				nMin, fSum / nGot, nMax, 1000.0 * nMin / nRate, 1000.0 * fSum / nGot / nRate,
				1000.0 * nMax / nRate, nPeriod);
		}
	}
	else if (strcmp (pMode, "send") == 0)
	{
		double fWait = 1.0;
		if (i + 1 < argc && strcmp (argv[i], "-w") == 0)
		{
			fWait = atof (argv[i + 1]);
			i += 2;
		}
		for (; i < argc; i++)
		{
			unsigned char Data[16];
			unsigned nSize = 0;
			for (const char *p = argv[i]; p[0] && p[1] && nSize < 16; p += 2)
			{
				unsigned b;
				sscanf (p, "%2x", &b);
				Data[nSize++] = b;
			}
			Queue (Data, nSize, 0);
		}
		WaitSent ();
		usleep ((useconds_t) (fWait * 1e6));
		for (unsigned n = 0; n < RecvCount; n++)
		{
			printf ("recv ");
			for (unsigned j = 0; j < RecvSize[n]; j++)
			{
				printf ("%02X", Recv[n][j]);
			}
			printf ("\n");
		}
		printf ("clocks %u\n", Clocks);
	}
	else if (strcmp (pMode, "sysex") == 0)
	{
		SysExSize = i < argc ? atoi (argv[i]) : 1000;
		SysEx = malloc (SysExSize);
		SysEx[0] = 0xF0;
		SysEx[1] = 0x7D;		/* non-commercial */
		for (unsigned n = 2; n + 1 < SysExSize; n++)
		{
			SysEx[n] = n & 0x7F;
		}
		SysEx[SysExSize - 1] = 0xF7;
		SysExState = 1;
		while (SysExState == 1)
		{
			usleep (1000);
		}
		printf ("sysex %u bytes: %s\n", SysExSize, SysExState == 2 ? "sent" : "did not fit");
		nResult = SysExState != 2;
		usleep (300000);
	}
	else if (strcmp (pMode, "stream") == 0)
	{
		double fSeconds = i < argc ? atof (argv[i]) : 10;
		unsigned nSteps = (unsigned) (fSeconds * 20);
		unsigned char Held[4] = {0};
		srand (1);
		for (unsigned n = 0; n < nSteps; n++)
		{
			for (unsigned k = 0; k < 4; k++)
			{
				if (Held[k])
				{
					unsigned char Off[3] = {0x80, Held[k], 0};
					Queue (Off, 3, rand () % nPeriod);
				}
				Held[k] = 48 + rand () % 36;
				unsigned char On[3] = {0x90, Held[k], 40 + rand () % 80};
				Queue (On, 3, rand () % nPeriod);
			}
			unsigned char CC[3] = {0xB0, 1, rand () % 128};
			Queue (CC, 3, rand () % nPeriod);
			unsigned nBend = rand () % 16384;
			unsigned char Bend[3] = {0xE0, nBend & 0x7F, nBend >> 7};
			Queue (Bend, 3, rand () % nPeriod);
			WaitSent ();
			EventsQueued = 0;	/* the ring again (queued first: Process() sees nothing to send) */
			__sync_synchronize ();
			EventsSent = 0;
			usleep (50000);
		}
		for (unsigned k = 0; k < 4; k++)
		{
			unsigned char Off[3] = {0x80, Held[k], 0};
			Queue (Off, 3, 0);
		}
		WaitSent ();
		printf ("stream: %u steps\n", nSteps);
	}
	else
	{
		Usage ();
	}

	usleep (100000);
	jack_client_close (Client);
	if (RecvClient)
	{
		jack_client_close (RecvClient);
	}

	return nResult;
}
