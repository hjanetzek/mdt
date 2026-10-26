//
// mdtjam.h
//
// A Native Instruments Maschine Jam as MicroDexed-touch's AKAI APC mini mk2
// (port/MASCHINE_JAM_PLAN.md): MDT's APC support (apc.cpp) runs unchanged.
//  - pads           -> APC grid notes 0..63 (note 0 = bottom left), ch 1
//  - scene 1..8     -> APC right buttons 112..119 (top to bottom)
//  - group A..H     -> APC track buttons 100..107 (below the grid)
//  - Shift          -> 122
//  - strips 1..8    -> faders, CC 48..55; the bars show what the faders edit
//    (step velocities, sample volume, pan, ...), one colour per kind
//  - LEDs: apc(note, colour, channel) -> Jam palette (tools/apc2jam.py),
//    channel = brightness, pulse or blink
// Control port: "jam" (status), "jam test" (palette on the pads),
// "jam pad <0..63> <colour>", "jam clear".
//
#ifndef _mdtjam_h
#define _mdtjam_h

#include <nicontrol/nimaschinejam.h>
#include <circle/device.h>
#include <circle/string.h>
#include <circle/types.h>

class CMDTJam
{
public:
	CMDTJam (void);

	void Initialize (void);		// before the USB host controller

	void Process (void);		// in the sketch's loop context (core 0)

	// control port command "jam ...", FALSE if not ours
	boolean Command (const char *pCommand, CString *pReply);

private:
	void Attach (CNIMaschineJam *pJam);
	void HandleEvent (const TNIEvent &Event);
	void HandleStrip (unsigned nStrip, int nPosition);
	void UpdateStrips (void);
	void Clear (void);
	void Blink (boolean bOn);

	void SetLED (u8 ucNote, u8 ucColour, u8 ucChannel);
	static void LEDHandler (u8 ucNote, u8 ucColour, u8 ucChannel, void *pParam);

	static void DeviceRemovedHandler (CDevice *pDevice, void *pContext);

private:
	CNIMaschineJam *volatile m_pJam;	// 0 if none
	CDevice::TRegistrationHandle m_hRemoved;
	unsigned m_nNextScan;			// ticks
	unsigned m_nNextUpdate;			// ticks
	unsigned m_nNextBlink;			// ticks
	unsigned m_nNextStrips;			// ticks
	boolean m_bBlinkOn;

	// RGB LEDs as the APC set them: 0..63 pads, 64..71 scene, 72..79 groups
	static const unsigned RGBLEDs = 80;
	enum TMode : u8 { ModeSolid, ModePulse, ModeBlink };
	u8 m_Colour[RGBLEDs];			// Jam palette index
	u8 m_Mode[RGBLEDs];			// TMode

	u8 m_Fader[CNIMaschineJam::StripCount];	// last CC value
	boolean m_bTouched[CNIMaschineJam::StripCount];

	unsigned m_nEvents;
};

#endif
