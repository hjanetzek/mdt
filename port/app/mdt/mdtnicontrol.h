//
// mdtnicontrol.h
//
// Native Instruments Komplete Kontrol M32 as MicroDexed-touch's controller
// (port/NI_CONTROLLERS_PLAN.md, phase 1):
//  - keys play on a routed MIDI channel: "Follow" (the instrument the current
//    page edits, Plug-in) or a fixed channel (Shift + Plug-in = MIDI, then
//    Left/Right step the channel); note-offs go where their note-on went
//  - knobs 1..8 (endless): volume, pan, reverb, chorus, delay, cutoff,
//    resonance, modulation of the routed channel
//  - joycoder: turn = right encoder, click = right push, left = back (left
//    push), right = enter (right push), up/down = left encoder;
//    with Shift, turning moves the left encoder
//  - buttons: Play/Stop = sequencer, Undo/Browser/Scale/Quantize = S1..S4,
//    Arp, Ideas (live sequencer), Track (mixer), Shift + Track (mute matrix),
//    Preset up/down = right encoder -1/+1
//  - OLED: routing and the last knob, LEDs: mode and sequencer state
// The CNIKompleteKontrolM32 driver (Circle addon nicontrol) delivers buttons
// and the joycoder; keys and knobs come over USB MIDI (CMDTUSBMIDI calls
// FilterPacket()).
//
#ifndef _mdtnicontrol_h
#define _mdtnicontrol_h

#include "mdtinput.h"
#include "mdtusbmidi.h"
#include <nicontrol/nikkm32.h>
#include <circle/device.h>
#include <circle/string.h>
#include <circle/types.h>

class CMDTNIControl
{
public:
	CMDTNIControl (CMDTInput *pInput, CMDTUSBMIDI *pUSBMIDI);

	void Initialize (void);		// before the USB host controller

	void Process (void);		// in the sketch's loop context (core 0)

	// status line for the control port
	void GetStatus (CString *pStatus) const;

private:
	void Connect (CNIKompleteKontrolM32 *pDevice);
	void HandleButton (unsigned nButton, boolean bPressed);
	void HandleJoy (int nSteps);
	void UpdateTarget (void);
	void UpdateFeedback (void);
	void DrawText (unsigned nLine, const char *pText);
	void Inject (const char *pCommand);
	void JumpToPage (const char *pPage);

	// from CMDTUSBMIDI's packet handler (USB IRQ context)
	static boolean FilterPacket (CDevice *pMIDIDevice, u8 *pPacket, void *pParam);
	boolean Filter (u8 *pPacket);

	static void DeviceRemovedHandler (CDevice *pDevice, void *pContext);

private:
	CMDTInput *m_pInput;
	CMDTUSBMIDI *m_pUSBMIDI;

	CNIKompleteKontrolM32 *volatile m_pDevice;
	CDevice *volatile m_pMIDIDevice;	// its MIDI interface ("umidiN")
	CDevice::TRegistrationHandle m_hRemoved;
	unsigned m_nNextScan;			// ticks

	boolean m_bShift;
	boolean m_bFollow;			// else fixed channel
	unsigned m_nChannel;			// fixed channel 0..15
	volatile unsigned m_nOutChannel;	// routed channel 0..15
	CString m_TargetName;
	unsigned m_nNextTarget;			// ticks

	u8 m_NoteChannel[128];			// channel of each sounding note

	static const unsigned Knobs = CNIKompleteKontrolM32::KnobCount;
	u8 m_KnobRaw[Knobs];			// last value from the M32
	u8 m_KnobValue[16][Knobs];		// per channel
	volatile u32 m_nKnobRecentre;		// bit mask, knobs to set to 64
	volatile int m_nLastKnob;		// for the OLED, -1: none
	int m_nShownKnob;
	int m_nShownValue;

	CString m_Line[2];			// OLED, as drawn
	boolean m_bWasRunning;
};

#endif
