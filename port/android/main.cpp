//
// main.cpp
//
// MicroDexed-touch on Android (see ANDROID_PORT_PLAN.md): the platform part
// around the shared core (host/core/hostapp.h), a NativeActivity with
// android_native_app_glue. Its thread is "core" 2: window, input. The
// control port has a thread of its own. MDT starts once per process; the
// activity may come and go.
//
#include "hostapp.h"
#include "hostcontrol.h"
#include "androidwindow.h"
#include "aaudioout.h"
#include <android_native_app_glue.h>
#include <android/log.h>
#include <circle/logger.h>
#include <thread>
#include <stdio.h>
#include <unistd.h>

LOGMODULE ("mdt");

static CAndroidWindow s_Window;
static CAAudioOutput *s_pAudioOut;
static CHostControl *s_pControl;
static bool s_bNullAudio;

// stdout and stderr (CLogger, Serial) to logcat, line by line
static void StartLogcat (void)
{
	int Pipe[2];
	if (pipe (Pipe) != 0)
	{
		return;
	}
	setvbuf (stdout, nullptr, _IOLBF, 0);
	setvbuf (stderr, nullptr, _IONBF, 0);
	dup2 (Pipe[1], STDOUT_FILENO);
	dup2 (Pipe[1], STDERR_FILENO);

	std::thread ([hRead = Pipe[0]]
	{
		char Line[512];
		size_t nLength = 0;
		char c;
		while (read (hRead, &c, 1) == 1)
		{
			if (c == '\n' || nLength == sizeof Line - 1)
			{
				Line[nLength] = '\0';
				__android_log_write (ANDROID_LOG_INFO, "mdt", Line);
				nLength = 0;
				if (c == '\n')
				{
					continue;
				}
			}
			Line[nLength++] = c;
		}
	}).detach ();
}

static void StartOnce (void)
{
	static bool s_bStarted = false;
	if (s_bStarted)
	{
		return;
	}
	s_bStarted = true;

	StartLogcat ();
	LOGNOTE ("MicroDexed-touch for Android");

	host_app_initialize ();

	// on a thread of its own: it works while the activity is gone too
	s_pControl = new CHostControl (host_app_input (), host_app_audio ());
	if (s_pControl->Initialize (5000))	// 127.0.0.1 only
	{
		std::thread ([] { while (true) { s_pControl->Poll (); usleep (10000); } }).detach ();
	}

	s_pAudioOut = new CAAudioOutput (host_app_audio ());
	if (!s_pAudioOut->Start ())
	{
		LOGNOTE ("No audio output");
		s_bNullAudio = true;
		std::thread ([] { host_app_audio ()->RunNull (); }).detach ();
	}

	host_app_start ();
}

static void HandleCommand (android_app *pApp, int32_t nCommand)
{
	switch (nCommand)
	{
	case APP_CMD_INIT_WINDOW:
		s_Window.SetWindow (pApp->window);
		break;

	case APP_CMD_TERM_WINDOW:
		s_Window.SetWindow (nullptr);
		break;

	case APP_CMD_WINDOW_RESIZED:
	case APP_CMD_CONFIG_CHANGED:
		if (pApp->window)
		{
			s_Window.SetWindow (pApp->window);
		}
		break;

	case APP_CMD_RESUME:
		if (!s_bNullAudio)
		{
			s_pAudioOut->Start ();
		}
		break;

	case APP_CMD_PAUSE:
		if (!s_bNullAudio)
		{
			s_pAudioOut->Stop ();
		}
		break;

	default:
		break;
	}
}

static int32_t HandleInput (android_app *pApp, AInputEvent *pEvent)
{
	switch (AInputEvent_getType (pEvent))
	{
	case AINPUT_EVENT_TYPE_MOTION:
		return s_Window.HandleMotion (pEvent) ? 1 : 0;

	case AINPUT_EVENT_TYPE_KEY:
		// Back: a push of the left encoder (back), as Escape on the desktop;
		// injected with its own timing, a key press may be shorter than the
		// switch debouncing
		if (AKeyEvent_getKeyCode (pEvent) == AKEYCODE_BACK)
		{
			if (   AKeyEvent_getAction (pEvent) == AKEY_EVENT_ACTION_DOWN
			    && AKeyEvent_getRepeatCount (pEvent) == 0)
			{
				host_app_input ()->Inject ("push l");
			}

			return 1;
		}
		return 0;

	default:
		return 0;
	}
}

void android_main (android_app *pApp)
{
	StartOnce ();

	pApp->onAppCmd = HandleCommand;
	pApp->onInputEvent = HandleInput;

	while (!pApp->destroyRequested)
	{
		int nEvents;
		android_poll_source *pSource;
		while (ALooper_pollOnce (15, nullptr, &nEvents, (void **) &pSource) >= 0)
		{
			if (pSource)
			{
				pSource->process (pApp, pSource);
			}
			if (pApp->destroyRequested)
			{
				break;
			}
		}

		s_pAudioOut->Check ();
		s_Window.Update ();
	}

	s_Window.SetWindow (nullptr);	// MDT keeps running until the process ends
}
