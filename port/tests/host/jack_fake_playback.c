/*
 * jack_fake_playback.c - test client for MDT's late playback ports
 * (tests/host/jack_late_playback.sh): registers two audio input ports flagged
 * JackPortIsPhysical, as a NetJACK2 slave registers system:playback_N once its
 * master is found, then waits until something connects to both (--jack-connect
 * auto) and checks that signal arrives.
 *
 *   jack_fake_playback [-d MS] [-t SECONDS]
 *	-d: delay before the second port (default 50 ms: a stereo pair in two
 *	registrations); -t: how long to wait for the connections (default 10 s)
 * Prints "connected L R" (the connection counts) and "peak X" (the largest
 * sample seen once connected); exit 0 if both ports got a connection.
 * Always JACK_NO_START_SERVER: never starts a server of its own.
 */
#include <jack/jack.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static jack_port_t *In[2];
static volatile float Peak;

static int Process (jack_nframes_t nFrames, void *pArg)
{
	for (int c = 0; c < 2; c++)
	{
		if (!In[c])
		{
			continue;
		}
		const float *p = (const float *) jack_port_get_buffer (In[c], nFrames);
		for (jack_nframes_t i = 0; i < nFrames; i++)
		{
			if (fabsf (p[i]) > Peak)
			{
				Peak = fabsf (p[i]);
			}
		}
	}

	return 0;
}

int main (int argc, char **argv)
{
	int nDelayMs = 50, nWait = 10;
	int opt;
	while ((opt = getopt (argc, argv, "d:t:")) != -1)
	{
		if (opt == 'd') nDelayMs = atoi (optarg);
		else if (opt == 't') nWait = atoi (optarg);
		else return 2;
	}

	jack_client_t *pClient = jack_client_open ("fake_playback", JackNoStartServer, NULL);
	if (!pClient)
	{
		fprintf (stderr, "no JACK server\n");
		return 2;
	}
	jack_set_process_callback (pClient, Process, NULL);
	if (jack_activate (pClient) != 0)
	{
		return 2;
	}

	const unsigned long Flags = JackPortIsInput | JackPortIsPhysical | JackPortIsTerminal;
	In[0] = jack_port_register (pClient, "playback_1", JACK_DEFAULT_AUDIO_TYPE, Flags, 0);
	usleep (nDelayMs * 1000);
	In[1] = jack_port_register (pClient, "playback_2", JACK_DEFAULT_AUDIO_TYPE, Flags, 0);
	if (!In[0] || !In[1])
	{
		fprintf (stderr, "cannot register\n");
		return 2;
	}

	int nL = 0, nR = 0;
	for (int i = 0; i < nWait * 10; i++)
	{
		nL = jack_port_connected (In[0]);
		nR = jack_port_connected (In[1]);
		if (nL > 0 && nR > 0)
		{
			break;
		}
		usleep (100000);
	}
	printf ("connected %d %d\n", nL, nR);
	if (nL > 0 && nR > 0)
	{
		Peak = 0.0f;
		sleep (2);	/* signal: the caller plays a note */
		printf ("peak %.4f\n", Peak);
	}
	fflush (stdout);
	jack_client_close (pClient);

	return nL > 0 && nR > 0 ? 0 : 1;
}
