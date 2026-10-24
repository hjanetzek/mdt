//
// teensyaudiodevice.h
//
// Runs the Teensy Audio Library graph on Circle. The audio core owns the
// I2S interface completely:
//  - PCM/I2S block in slave mode (the codec provides BCK/LRCK), 2 x 32 bit
//    slots with 24 bit samples
//  - TX and RX DMA run through rings of control blocks without interrupts
//  - AudioCoreRun() polls the DMA position, renders a block with
//    update_all() and writes it into the TX buffer which has just been
//    transferred; the RX buffer which has just been filled is the input
//
// No interrupt latency on core 0 (network, USB) can disturb the audio.
// Measured: Circle's IRQ driven sound DMA lost blocks when core 0 was
// blocked for > 3 ms while handling network packets.
//
#ifndef _teensyaudiodevice_h
#define _teensyaudiodevice_h

#include <circle/interrupt.h>
#include <circle/dmachannel.h>
#include <circle/gpiopin.h>
#include <circle/types.h>
#include "AudioStream.h"

#define TEENSY_AUDIO_FRAMES	AUDIO_BLOCK_SAMPLES
#define TEENSY_AUDIO_WORDS	(2 * TEENSY_AUDIO_FRAMES)	// interleaved stereo

class CTeensyAudioDevice
{
public:
	CTeensyAudioDevice (CInterruptSystem *pInterrupt = 0);	// no interrupts used
	virtual ~CTeensyAudioDevice (void);

	// sets up I2S and DMA and starts the transfer (silence until the
	// audio core runs); call on core 0
	boolean Start (void);

	// call on the audio core, never returns
	void AudioCoreRun (void) NORETURN;

	// statistics
	unsigned GetBlocks (void) const		{ return m_nBlocks; }
	unsigned GetUnderruns (void) const	{ return m_nUnderruns; }	// TX block missed
	unsigned GetOverruns (void) const	{ return m_nOverruns; }		// RX block missed
	unsigned GetInputMissing (void) const	{ return 0; }			// compatibility
	unsigned GetMaxRenderTicks (void) const	{ return m_nMaxRenderTicks; }	// cntpct ticks
	void ResetStatistics (void);

	static CTeensyAudioDevice *Get (void);

protected:
	// called on the audio core after each rendered block, with 24 bit
	// interleaved frames; override for capturing or metering
	virtual void BlockRendered (const s32 *pOutput, const s32 *pInput) {}

	// audio_cycle_counter() when the DMA switched to the current block,
	// i.e. when the last sample of the current input block was received
	u64 GetBlockStartTicks (void) const	{ return m_nBlockStartTicks; }

private:
	static const unsigned Buffers = 3;	// per direction, see .cpp

	unsigned GetCurrentBlock (unsigned nChannel, const TDMAControlBlock *pCB) const;

	void SetupPCM (void);
	boolean SetupDMA (unsigned *pChannel, TDMAControlBlock *pCB, s32 (*pBuffer)[TEENSY_AUDIO_WORDS],
			  boolean bOut);

private:
	CGPIOPin m_PCMCLKPin;
	CGPIOPin m_PCMFSPin;
	CGPIOPin m_PCMDINPin;
	CGPIOPin m_PCMDOUTPin;

	unsigned m_nTXChannel;
	unsigned m_nRXChannel;

	u8 *m_pDMAMemory;			// control blocks and buffers (HEAP_DMA30)
	TDMAControlBlock *m_pTXCB;		// [Buffers]
	TDMAControlBlock *m_pRXCB;
	s32 (*m_pTXBuffer)[TEENSY_AUDIO_WORDS];	// [Buffers][TEENSY_AUDIO_WORDS]
	s32 (*m_pRXBuffer)[TEENSY_AUDIO_WORDS];

	volatile boolean m_bStarted;

	volatile unsigned m_nBlocks;
	volatile unsigned m_nUnderruns;
	volatile unsigned m_nOverruns;
	volatile unsigned m_nMaxRenderTicks;
	u64 m_nBlockStartTicks;

	static CTeensyAudioDevice *s_pThis;
};

#endif
