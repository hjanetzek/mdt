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
#include <android/window.h>
#include <android/asset_manager.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <string>
#include <circle/logger.h>
#include <thread>
#include <stdio.h>
#include <unistd.h>

LOGMODULE ("mdt");

void host_sd_image (const char *pPath);		// host/core/diskio_host.cpp
bool ui_screensaver_running (void);			// MDT, UI.cpp

// the size of the card image (tools/mksdimage.sh); the APK's copy lacks the
// empty end (tools/android-build.sh)
static const off_t SDImageSize = 2048LL << 20;

static CAndroidWindow s_Window;
static CAAudioOutput *s_pAudioOut;
static CHostControl *s_pControl;
static bool s_bNullAudio;
static int s_nKeepScreenOn = -1;		// the window flag set, -1: unknown

// the screen stays on, except while MDT's screensaver shows (then the
// system may turn it off as usual)
static void UpdateKeepScreenOn (android_app *pApp)
{
	int nKeepOn = ui_screensaver_running () ? 0 : 1;
	if (nKeepOn != s_nKeepScreenOn)
	{
		s_nKeepScreenOn = nKeepOn;
		ANativeActivity_setWindowFlags (pApp->activity, nKeepOn ? AWINDOW_FLAG_KEEP_SCREEN_ON : 0,
						nKeepOn ? 0 : AWINDOW_FLAG_KEEP_SCREEN_ON);
	}
}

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

// the SD card image in the app's files directory; on the first start from
// the APK (assets/sd.img), extended to its full size (sparse). The card is
// the user's afterwards: an update of the app leaves it alone.
static std::string PrepareSD (android_app *pApp)
{
	std::string Path = std::string (pApp->activity->internalDataPath) + "/sd.img";
	struct stat Stat;
	if (stat (Path.c_str (), &Stat) == 0)
	{
		return Path;
	}

	AAsset *pAsset = AAssetManager_open (pApp->activity->assetManager, "sd.img", AASSET_MODE_STREAMING);
	if (!pAsset)
	{
		LOGWARN ("No SD card image in the APK");

		return "";
	}

	std::string Temp = Path + ".new";
	int hFile = open (Temp.c_str (), O_WRONLY | O_CREAT | O_TRUNC, 0600);
	bool bOK = hFile >= 0;
	char Buffer[65536];
	int nRead;
	while (bOK && (nRead = AAsset_read (pAsset, Buffer, sizeof Buffer)) > 0)
	{
		bOK = write (hFile, Buffer, nRead) == nRead;
	}
	AAsset_close (pAsset);
	bOK = bOK && nRead == 0 && ftruncate (hFile, SDImageSize) == 0;
	if (hFile >= 0)
	{
		bOK = close (hFile) == 0 && bOK;
	}
	if (!bOK || rename (Temp.c_str (), Path.c_str ()) != 0)
	{
		LOGERR ("Cannot create %s", Path.c_str ());
		unlink (Temp.c_str ());

		return "";
	}

	LOGNOTE ("SD card image %s created", Path.c_str ());

	return Path;
}

static void StartOnce (android_app *pApp)
{
	static bool s_bStarted = false;
	if (s_bStarted)
	{
		return;
	}
	s_bStarted = true;

	StartLogcat ();
	LOGNOTE ("MicroDexed-touch for Android");

	std::string SD = PrepareSD (pApp);
	if (!SD.empty ())
	{
		host_sd_image (SD.c_str ());
	}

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
		s_nKeepScreenOn = -1;		// a new activity: set the flag again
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
	StartOnce (pApp);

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
		s_Window.Tick ();
		s_Window.Update ();
		UpdateKeepScreenOn (pApp);
	}

	s_Window.SetWindow (nullptr);	// MDT keeps running until the process ends
}
