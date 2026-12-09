//
// hostaudio.h
//
// The audio "core" of the host builds: runs the Teensy Audio graph
// (AudioStream::update_all()) every AUDIO_BLOCK_SAMPLES frames at the
// engine's rate (SampleRate: the build's MDT_SAMPLE_RATE, port/sample-rate.mk), like
// CTeensyAudioDevice::AudioCoreRun() on the Pi:
//  - the platform's audio output (e.g. linux/sdlaudio.h) calls Render() from
//    its callback, for as many frames as the device asks for, or
//    RenderResampled() at the device's rate (e.g. JACK, linux/jackaudio.h):
//    cubic (Catmull-Rom) interpolation between the engine's frames, cheap
//    and good enough for 44.1 <-> 48 kHz (at the engine's rate the frames
//    pass unchanged)
//  - null output (no audio device, e.g. --headless): rendered in real time
//    on a thread of its own and dropped
// Either way, the rendering thread is "core" 1. Optionally the output is
// recorded to a WAV file (test aid).
//
// Test aid "audioprof" (hostaudioprof.cpp, control command audioprof): while
// on, the graph is updated by UpdateAllProfiled() instead of update_all(),
// which times every active object's update() (the clock around each one),
// and RenderBlock() / RenderResampled() are timed; off by default (then one
// flag test per block). Optionally the null output emulates a device period
// (e.g. 480 frames at 48 kHz, as JACK): RenderResampled() once per period.
//
// The idle gate (SetIdle()): after a while of silence without input the
// graph is not updated, RenderBlock() outputs zeros (power saving on phones).
//
#ifndef _hostaudio_h
#define _hostaudio_h

#include <stdint.h>
#include <stdio.h>
#include <string>
#include <AudioStream.h>	// AUDIO_SAMPLE_RATE_EXACT

class CHostAudio
{
public:
	CHostAudio (void);

	// multi-core rendering (AudioStream::parallel_set()): the audio thread and
	// nThreads - 1 helper threads (1: off). The caller holds the audio lock,
	// or the graph isn't running yet.
	static void SetThreads (unsigned nThreads);
	// the default: 3 threads (measured on 4x Cortex-A7 phones, LINUX_BUILD_PLAN.md
	// "Audio threads"), at most the cores less one, at least 1
	static unsigned DefaultThreads (void);
	// with threads: the next block's tasks during this block's tail, inside a
	// period (AudioStream::parallel_overlap_set(); default on)
	static void SetOverlap (bool bOn);
	// with threads: wake the helpers only when at least nUs of a block's
	// tasks would leave the audio thread (AudioStream::parallel_gate_set();
	// default 30)
	static void SetGate (unsigned nUs);
	// with threads: voice parts (AudioStream::parallel_split_set(),
	// parallel_item_set()): Auto (the default): from the measured hand-off;
	// else split a task into its parts when its cost minus its largest part
	// is at least nUs (0: whenever it has 2 or more), items of at least nUs
	// (0: one part per item)
	static const unsigned Auto = 0xFFFFFFFFu;	// AudioStream::PARALLEL_AUTO
	static void SetSplit (unsigned nUs);
	static void SetItem (unsigned nUs);
	// the CPUs of the render threads (the output's audio thread and the
	// helpers), one set for all, applied when each starts: "none" (the
	// default: as the system schedules them), "auto" (all but CPU0 with 4 or
	// more CPUs) or a list ("1-3", "1,2,3"); false: not understood. Before
	// the output starts.
	static bool SetCPUs (const char *pSpec);
	// test aid: the render thread's flush-to-zero bits (audio_fp_flush_bits():
	// x86 FTZ + DAZ, ARM FZ) set (1) or cleared (0) before its next period,
	// -1: as the output's thread has them (the default); the helpers take
	// the render thread's bits (AudioStream.cpp)
	static void SetFlushToZero (int nOn)	{ __atomic_store_n (&s_nFlushToZero, nOn, __ATOMIC_RELAXED); }
	static int GetFlushToZero (void)	{ return __atomic_load_n (&s_nFlushToZero, __ATOMIC_RELAXED); }

	void SetRecordFile (const char *pFileName);

	// nFrames of interleaved stereo, 16 bit, from the output's callback
	void Render (int16_t *pOutput, unsigned nFrames);

	// nFrames at nRate Hz, float, to pLeft[i * nStride] and pRight[i * nStride]
	// (planar: nStride 1, interleaved: pRight = pLeft + 1, nStride 2)
	void RenderResampled (float *pLeft, float *pRight, unsigned nStride, unsigned nFrames,
			      unsigned nRate);

	// null output, on a thread, does not return: renders in real time, paced
	// by the clock at the engine's block rate (375 blocks/s at 48 kHz)
	void RunNull (void);

	static const unsigned SampleRate = (unsigned) AUDIO_SAMPLE_RATE_EXACT;	// the engine's

	// called on each thread that renders, once, before its first block (e.g.
	// to prefault its stack, linux/memlock.h); set before the output starts
	static void SetThreadHandler (void (*pHandler) (void))	{ s_pThreadHandler = pHandler; }

	unsigned GetBlocks (void) const		{ return m_nBlocks; }
	unsigned GetUnderruns (void) const	{ return m_nUnderruns; }
	// blocks rendered silent: the audio lock was held too long (RenderBlock())
	unsigned GetSkipped (void) const	{ return m_nSkipped; }
	// the output's xruns (JACK's callback; any thread)
	static void CountXRun (void)		{ __atomic_fetch_add (&s_nXRuns, 1, __ATOMIC_RELAXED); }
	static unsigned GetXRuns (void)		{ return __atomic_load_n (&s_nXRuns, __ATOMIC_RELAXED); }
	// MDT's DSP load since the last call: its rendering time per block
	// (AudioProcessorUsage()) averaged, in %; -1: no block rendered since
	float TakeLoad (void);

	// audioprof (hostaudioprof.cpp): nPeriod frames at nRate Hz: the null
	// output renders by RenderResampled() in such periods (0: in blocks)
	void ProfileStart (unsigned nPeriod = 0, unsigned nRate = 0);
	void ProfileStop (void);
	std::string ProfileDump (void);		// objects, graph and times so far
	void ProfileTrace (void);		// from now: first non-silent block per object
	std::string ProfileFirst (void);	// those blocks

	// the null output renders nPeriod frames at nRate Hz per period through
	// RenderResampled(), as a device would (bursts of blocks: the overlap of
	// the multi-core rendering, AudioStream::update_all()); 0: block by block
	void SetNullPeriod (unsigned nPeriod, unsigned nRate)
	{
		m_nNullPeriodDefault = nPeriod && nRate ? nPeriod : 0;
		m_nNullRateDefault = nPeriod && nRate ? nRate : 0;
		m_nNullRate = m_nNullRateDefault;
		m_nNullPeriod = m_nNullPeriodDefault;
	}

	// test aid: the null output renders only the periods (or blocks) asked
	// for by NullStep(), at once, from the first block on, and waits for
	// the audio lock instead of skipping a block: the same blocks for the
	// same events in every run (the overlap's bit identity check)
	void SetNullManual (bool bOn)		{ m_bNullManual = bOn; }
	void NullStep (unsigned nCount)		{ __atomic_fetch_add (&m_nNullSteps, nCount, __ATOMIC_SEQ_CST); }
	unsigned GetNullSteps (void) const	{ return __atomic_load_n (&m_nNullSteps, __ATOMIC_SEQ_CST); }

	// The idle gate (power saving, LINUX_BUILD_PLAN.md "Idle DSP"): after
	// nSeconds without activity RenderBlock() stops updating the graph and
	// outputs silence, until the next activity. Activity: a block whose
	// peak is above the threshold, or Wake() (input, MIDI, a playing
	// sequencer). The gate engages only between periods (nothing
	// pre-rendered by the overlap), and the first block after a wake
	// renders. While gated the graph's time stands still (LFOs, delay lines,
	// tails below the threshold stay as they were). 0: off. Any thread.
	void SetIdle (unsigned nSeconds);
	unsigned GetIdle (void) const;		// seconds, 0: off
	// peak in 16 bit LSB a block may have and still count as silence
	// (default 1: -90 dBFS; J6's hiss is about -100 dBFS)
	void SetIdleThreshold (unsigned nPeak)	{ __atomic_store_n (&m_nIdleThreshold, nPeak, __ATOMIC_RELAXED); }
	unsigned GetIdleThreshold (void) const	{ return __atomic_load_n (&m_nIdleThreshold, __ATOMIC_RELAXED); }
	bool IsIdle (void) const		{ return __atomic_load_n (&m_bIdleGated, __ATOMIC_RELAXED); }
	// "idle=0|1 limit=S quiet=S gated=N wakes=N gates=N rendered=N peak=N
	// wake_us=N wake_us_max=N threshold=N": quiet: seconds without activity,
	// gated: silent blocks, rendered: blocks the graph rendered, peak: the
	// largest sample since the last status, wake_us: from a wake's Wake()
	// to its first rendered block
	std::string IdleStatus (void);
	// activity (any thread): from the next block on the graph renders, and
	// the idle time starts again; set before the event reaches the sketch
	static void Wake (void);

	// Level 2, suspend: after nSeconds without activity (gated all the
	// while) the output's stream is paused (SetSuspendHandler()), so the
	// sound server can suspend the device and the CPUs idle; the next
	// Wake() restarts it (tens to hundreds of ms: the restart delay). The
	// graph is in its gated state meanwhile (no update_all() running,
	// nothing pre-rendered, the helpers asleep, no block held). 0: off.
	void SetSuspend (unsigned nSeconds);
	unsigned GetSuspend (void) const;	// seconds, 0: off
	// the output's pause (bSuspend) or restart, called on the power thread
	// (mdt-audio-pm); false: failed (the output stays as it is). The null
	// output sets its own (RunNull()). Before or after the output starts.
	typedef bool TSuspendHandler (bool bSuspend, void *pParam);
	void SetSuspendHandler (TSuspendHandler *pHandler, void *pParam);
	// called on the power thread after a suspend (true) and before a
	// restart (false), e.g. to let go of the CPU latency request
	void SetPowerNotify (void (*pNotify) (bool bSuspended));
	bool IsSuspended (void) const;
	// the sketch, before loop(): while a wake restarts a suspended output,
	// wait for its first block (at most 1 s), so the waking input reaches
	// the synths when the graph renders again (a short note is not over
	// before its first block)
	void WaitResume (void);

private:
	void PowerThread (void);
	static bool NullSuspend (bool bSuspend, void *pParam);

	enum { PowerActive, PowerSuspending, PowerSuspended };
	static unsigned s_nPower;		// atomic
	unsigned m_nSuspendLimit = 0;		// atomic: blocks without activity before (0: off)
	TSuspendHandler *m_pSuspendHandler = nullptr;	// the power lock (hostaudio.cpp)
	void *m_pSuspendParam = nullptr;
	void (*m_pPowerNotify) (bool) = nullptr;	// the power lock
	bool m_bPowerThread = false;		// the power lock: started
	bool m_bResumePending = false;		// atomic: the next wake's block is a restart's
	unsigned m_nSuspends = 0;		// atomic
	unsigned m_nSuspendFails = 0;		// atomic
	unsigned m_nRestartUs = 0;		// atomic: wake to the first block after a restart
	unsigned m_nRestartUsMax = 0;		// atomic
	unsigned m_nResumeCallUs = 0;		// atomic: the handler's restart call
	bool m_bNullSuspended = false;		// atomic, changed under the power lock (RunNull())

private:
	bool IdleGate (int16_t *pOutput);	// true: this block is silent (gated)
	void IdleCheck (const int16_t *pOutput);	// after a rendered block

	static bool s_bIdleWake;		// atomic: Wake()
	static uint64_t s_nIdleWakeNs;		// atomic: when s_bIdleWake was set (test aid)
	unsigned m_nIdleWakeUs = 0;		// atomic: the last wake's delay ...
	unsigned m_nIdleWakeUsMax = 0;		// ... and the longest
	unsigned m_nIdlePeak = 0;		// atomic: since the last IdleStatus()
	unsigned m_nIdleLimit = 0;		// atomic: blocks of silence before the gate (0: off)
	unsigned m_nIdleThreshold = 1;		// atomic
	bool m_bIdleGated = false;		// atomic: written by the render thread only
	unsigned m_nIdleQuiet = 0;		// atomic: blocks without activity so far
	unsigned m_nIdleGatedBlocks = 0;	// atomic: counts
	unsigned m_nIdleWakes = 0;
	unsigned m_nIdleGates = 0;
	unsigned m_nIdleRendered = 0;

private:
	static void EnterThread (void);		// "core" 1, the thread handler once
	void RenderBlock (int16_t *pOutput, bool bMoreFollow);	// interleaved stereo; another block
								// of this period follows at once
	void Record (const int16_t *pFrames, unsigned nFrames);

	static void UpdateAllProfiled (void);	// AudioStream::update_all(), timed
	void ProfileBlock (uint64_t nStart);	// RenderBlock() from nStart (ns)
	void ProfilePeriod (uint64_t nStart, unsigned nFrames);

private:
	uint64_t m_nLoadCycles = 0;		// AudioStream::cpu_cycles_total summed ...
	unsigned m_nLoadBlocks = 0;		// ... over these blocks (TakeLoad())
	static unsigned s_nXRuns;

	volatile unsigned m_nBlocks;
	volatile unsigned m_nUnderruns;
	volatile unsigned m_nSkipped;
	static const unsigned LockWaitUs = 500;	// at most, then the block is silent

	unsigned m_nBlockFrames;		// valid frames in m_Block
	unsigned m_nBlockPos;			// next frame of m_Block to output
	int16_t m_Block[AUDIO_BLOCK_SAMPLES * 2];

	// RenderResampled(): the engine's frames from m_fSrcPos - 1 on, as float
	static const unsigned SrcHistory = 3;	// frames before a new block
	float m_SrcLeft[SrcHistory + AUDIO_BLOCK_SAMPLES];
	float m_SrcRight[SrcHistory + AUDIO_BLOCK_SAMPLES];
	unsigned m_nSrcFrames;			// valid frames
	double m_fSrcPos;			// position of the next output frame

	FILE *m_pRecordFile;
	uint32_t m_nRecordedFrames;

	static void (*s_pThreadHandler) (void);
	static int s_nFlushToZero;		// atomic: SetFlushToZero()

public:
	static volatile bool s_bProfile;	// audioprof on
private:
	volatile unsigned m_nNullPeriod;	// audioprof: emulated device period (frames)
	volatile unsigned m_nNullRate;
	unsigned m_nNullPeriodDefault = 0;	// SetNullPeriod()
	unsigned m_nNullRateDefault = 0;
	volatile bool m_bNullManual = false;	// SetNullManual()
	unsigned m_nNullSteps = 0;		// atomic: periods (blocks) to render
};

// CHostAudio::Wake() for code that can't include this header (hostmididevice.h)
void host_audio_wake (void);

#endif
