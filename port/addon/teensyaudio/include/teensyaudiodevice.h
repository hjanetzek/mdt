//
// teensyaudiodevice.h
//
// Runs the Teensy Audio Library graph on Circle:
//  - owns the I2S interface (slave mode, the codec provides the clocks)
//  - the graph is rendered on a dedicated core, AudioCoreRun() never returns
//  - DMA interrupts (core 0) and the audio core exchange blocks through
//    lock-free single producer/single consumer rings
//
#ifndef _teensyaudiodevice_h
#define _teensyaudiodevice_h

#include <circle/sound/i2ssoundbasedevice.h>
#include <circle/interrupt.h>
#include <circle/types.h>
#include "AudioStream.h"

#define TEENSY_AUDIO_FRAMES	AUDIO_BLOCK_SAMPLES
#define TEENSY_AUDIO_WORDS	(2 * TEENSY_AUDIO_FRAMES)	// interleaved stereo

class CTeensyAudioDevice : public CI2SSoundBaseDevice
{
public:
	CTeensyAudioDevice (CInterruptSystem *pInterrupt, unsigned nSampleRate = 44100);
	~CTeensyAudioDevice (void);

	// call on the audio core; renders as soon as there is room in the
	// output ring
	void AudioCoreRun (void) NORETURN;

	// statistics
	unsigned GetUnderruns (void) const	{ return m_nUnderruns; }	// DMA found no block
	unsigned GetOverruns (void) const	{ return m_nOverruns; }		// input ring full
	unsigned GetInputMissing (void) const	{ return m_nInputMissing; }	// rendered without input
	unsigned GetBlocks (void) const		{ return m_nBlocks; }
	void ResetStatistics (void);

	static CTeensyAudioDevice *Get (void);

protected:
	// called on the audio core after each rendered block, with 24 bit
	// interleaved frames; override for capturing or metering
	virtual void BlockRendered (const s32 *pOutput, const s32 *pInput) {}

private:
	unsigned GetChunk (u32 *pBuffer, unsigned nChunkSize) override;
	void PutChunk (const u32 *pBuffer, unsigned nChunkSize) override;

private:
	static const unsigned RingSize = 8;		// power of 2
	static const unsigned OutputAhead = 2;		// blocks rendered ahead of DMA

	struct TBlock
	{
		s32 Frames[TEENSY_AUDIO_WORDS];
	};

	TBlock m_OutRing[RingSize];
	volatile unsigned m_nOutHead;			// written by the audio core
	volatile unsigned m_nOutTail;			// written by the DMA IRQ

	TBlock m_InRing[RingSize];
	volatile unsigned m_nInHead;			// written by the DMA IRQ
	volatile unsigned m_nInTail;			// written by the audio core

	volatile unsigned m_nUnderruns;
	volatile unsigned m_nOverruns;
	volatile unsigned m_nInputMissing;
	volatile unsigned m_nBlocks;

	static CTeensyAudioDevice *s_pThis;
};

#endif
