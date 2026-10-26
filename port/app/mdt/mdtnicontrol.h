//
// mdtnicontrol.h
//
// A Native Instruments Komplete Kontrol M32 running the open My Kontrol
// firmware as MicroDexed-touch's controller (port/NI_CONTROLLERS_PLAN.md).
// The keyboard is a USB MIDI device: cable 0 "Keys" plays MDT, cable 1 "DAW"
// carries the My Kontrol protocol (CMyKontrolHost, Circle addon nicontrol).
//  - knob views (M / S, Plug-in): "Instrument" = keys and knobs follow the
//    instrument the current MDT page edits; "Channel" = a fixed MIDI channel,
//    Preset up / down select it
//  - knobs 1..8 (endless): volume, pan, reverb, chorus, delay, cutoff,
//    resonance, modulation of the routed channel, shown with names and
//    values on the keyboard's screen
//  - 4D: turn = right encoder (Shift: left), push = right push, left =
//    back (left push), right = right push, up / down = left encoder
//  - buttons: Undo = main menu, Browser = the page of the instrument on the
//    routed channel (again: the next one on that channel), Loop = pattern
//    editor, Quantize = song, Ideas = live sequencer, Metro = mixer,
//    Rec = arpeggiator, Play / Stop = sequencer, Shift + Mute = mute matrix,
//    Preset up / down = previous / next preset of the instrument (Dexed
//    voice, braids preset; microsynth, epiano and drum kit from the
//    performances; Channel view: the channel)
//  - lights and transport: Play, Rec, tempo
// Note-offs go to the channel their note-on went to.
//
#ifndef _mdtnicontrol_h
#define _mdtnicontrol_h

#include "mdtinput.h"
#include "mdtusbmidi.h"
#include <nicontrol/mykontrol.h>
#include <circle/device.h>
#include <circle/string.h>
#include <circle/types.h>

class CMDTNIControl
{
public:
	CMDTNIControl (CMDTInput *pInput, CMDTUSBMIDI *pUSBMIDI);

	void Initialize (void);

	void Process (void);		// in the sketch's loop context (core 0)

	// status line for the control port
	void GetStatus (CString *pStatus) const;

private:
	void SendFullState (void);
	void SendPage (void);
	void SendKnobValue (unsigned nKnob);
	void SendLights (void);
	void HandleButton (unsigned nControl);
	void HandleKnob (unsigned nKnob, int nSteps);
	void UpdateTarget (void);
	void Inject (const char *pCommand);
	void JumpToPage (const char *pPage);
	void SendCC (unsigned nChannel, unsigned nCC, unsigned nValue);

	boolean IsFollow (void) const;

	// from CMDTUSBMIDI's packet handler (USB IRQ context)
	static boolean FilterPacket (CDevice *pMIDIDevice, u8 *pPacket, void *pParam);
	boolean Filter (u8 *pPacket);

	static boolean SendHandler (const u8 *pPackets, unsigned nLength, void *pParam);

private:
	CMDTInput *m_pInput;
	CMDTUSBMIDI *m_pUSBMIDI;

	CMyKontrolHost m_Host;
	CDevice *volatile m_pMIDIDevice;	// the keyboard ("umidiN"), 0 if none
	unsigned m_nNextScan;			// ticks

	unsigned m_nChannel;			// Channel view: 0..15
	volatile unsigned m_nOutChannel;	// routed channel 0..15
	CString m_TargetName;
	boolean m_bHaveTarget;			// from a page, not the default
	CString m_FollowName;			// Instrument view: the instrument
	unsigned m_nFollowChannel;		//   followed last
	unsigned m_nNextTarget;			// ticks
	unsigned m_nShownChannel;		// of the page sent, -1: none
	CString m_ShownName;

	u8 m_NoteChannel[128];			// channel of each sounding note

	static const unsigned Knobs = 8;
	u8 m_KnobValue[16][Knobs];		// per channel

	boolean m_bWasRunning;
	boolean m_bWasRecording;
	int m_nShownTempo;
};

#endif
