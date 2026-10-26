//
// mdtjam.h
//
// A Native Instruments Maschine Jam for MicroDexed-touch (port/MASCHINE_JAM_PLAN.md).
// Step 1: device test. Events go to the log; pads light while pressed, strips
// show their position, the encoder steps the palette shown on the scene
// buttons. Control port: "jam" (status), "jam test" (palette on the pads),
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
	void Clear (void);
	void ShowPalette (void);

	static void DeviceRemovedHandler (CDevice *pDevice, void *pContext);

private:
	CNIMaschineJam *volatile m_pJam;	// 0 if none
	CDevice::TRegistrationHandle m_hRemoved;
	unsigned m_nNextScan;			// ticks
	unsigned m_nNextUpdate;			// ticks

	unsigned m_nEvents;
	unsigned m_nPaletteBase;		// first colour on the scene buttons
};

#endif
