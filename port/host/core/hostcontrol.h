//
// hostcontrol.h
//
// The control port of the host builds: the UDP commands of the Pi's
// devkit (netdebug.cpp, kernel.cpp), so tools/mdtctl.py, screenshot.py and
// uiwalk.py work with --host 127.0.0.1. Listens on 127.0.0.1 only.
//   ping, uptime, quit
//   inject enc|push|s|goto|touch ...   (see CMDTInput::Inject())
//   inputs, touch, mdtstats
//   screenshot      native canvas to the sender's UDP port 5002
//   midi            the MIDI devices (hostmidi.h)
//   vmidi ...       virtual MIDI devices (hostmidi.h)
//   vhid ...        virtual HID devices (hosthid.h)
//   jam ...         Maschine Jam support (MDT maschine_jam_command())
//   mykontrol       status of the My Kontrol support (MDT mykontrol.cpp)
//   page            the open MDT page (its function, e.g. UI_func_voice_select) or "menu"
//   seq             the unified sequencer: tab=, live_mode=, track=, running=, recording=, bpm=,
//                   held=, key= (keys held in its input)
//   seq track N     select the unified sequencer's track N (1..24)
//   audioprof start [PERIOD RATE] | stop | dump [FILE]
//                   per AudioStream object update times (CHostAudio::ProfileDump(),
//                   tools/audioprof.py); PERIOD RATE: the null output renders in
//                   device periods, resampled (e.g. 480 48000, as JACK on the S3)
//   sdmv FROM TO    rename a file on the SD card (paths from its root; TO is replaced), as on the Pi
//   others          the front end's (SetCommandHandler()), e.g. the SDL window's
//                   window, pointer ..., winshot FILE (linux/hostwindow.h)
//
#ifndef _hostcontrol_h
#define _hostcontrol_h

#include "mdtinput.h"
#include "hostaudio.h"
#include <string>

class CHostControl
{
public:
	CHostControl (CMDTInput *pInput, CHostAudio *pAudio);
	~CHostControl (void);

	bool Initialize (unsigned nPort);

	// handles pending commands, on the main thread
	void Poll (void);

	// the front end's commands (on the main thread, from Poll()): true if
	// pCommand is one of them
	void SetCommandHandler (bool (*pHandler) (const char *pCommand, std::string *pReply, void *pParam),
				void *pParam);

private:
	void HandleCommand (const char *pCommand, std::string *pReply);
	void SendScreenshot (const void *pSenderAddress);

private:
	CMDTInput *m_pInput;
	CHostAudio *m_pAudio;
	int m_hSocket;

	bool (*m_pCommandHandler) (const char *pCommand, std::string *pReply, void *pParam);
	void *m_pCommandParam;
};

#endif
