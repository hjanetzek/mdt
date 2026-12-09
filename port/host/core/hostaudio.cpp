//
// hostaudio.cpp
//
#include "hostaudio.h"

bool audio_lock_wait_free (unsigned nMaxUs);	// platform_host.cpp
bool host_audio_cpus_set (const char *pSpec);
void host_audio_cpus_apply (void);
#include "Audio.h"
#include <circle/logger.h>
#include <circle/multicore.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

unsigned CHostAudio::DefaultThreads (void)
{
	const long nCores = sysconf (_SC_NPROCESSORS_ONLN);
	unsigned nThreads = 3;
	if (nCores > 0 && (unsigned) nCores - 1 < nThreads)
	{
		nThreads = nCores > 1 ? (unsigned) nCores - 1 : 1;
	}

	return nThreads;
}

void CHostAudio::SetThreads (unsigned nThreads)
{
	AudioStream::parallel_set (nThreads);
}

void CHostAudio::SetOverlap (bool bOn)
{
	AudioStream::parallel_overlap_set (bOn);
}

bool CHostAudio::SetCPUs (const char *pSpec)
{
	return host_audio_cpus_set (pSpec);
}

void CHostAudio::SetGate (unsigned nUs)
{
	AudioStream::parallel_gate_set (nUs);
}

static_assert (CHostAudio::Auto == AudioStream::PARALLEL_AUTO, "the same \"auto\"");

void CHostAudio::SetSplit (unsigned nUs)
{
	AudioStream::parallel_split_set (nUs);
}

void CHostAudio::SetItem (unsigned nUs)
{
	AudioStream::parallel_item_set (nUs);
}

LOGMODULE ("audio");

void (*CHostAudio::s_pThreadHandler) (void) = nullptr;
int CHostAudio::s_nFlushToZero = -1;

void CHostAudio::EnterThread (void)
{
	CMultiCoreSupport::SetThisCore (1);	// the output's audio thread renders

	static thread_local bool t_bEntered = false;
	if (!t_bEntered)
	{
		t_bEntered = true;
		host_audio_cpus_apply ();
		if (s_pThreadHandler)
		{
			(*s_pThreadHandler) ();
		}
	}

	const int nFlushToZero = GetFlushToZero ();	// test aid (SetFlushToZero())
	if (nFlushToZero >= 0)
	{
		const uint32_t nMode = audio_fp_mode ();
		const uint32_t nWant = nFlushToZero ? nMode | audio_fp_flush_bits () : nMode & ~audio_fp_flush_bits ();
		if (nWant != nMode)
		{
			audio_fp_mode_set (nWant);
		}
	}
}

CHostAudio::CHostAudio (void)
:	m_nBlocks (0),
	m_nUnderruns (0),
	m_nSkipped (0),
	m_nBlockFrames (0),
	m_nBlockPos (0),
	m_nSrcFrames (SrcHistory),
	m_fSrcPos (1.0),
	m_pRecordFile (nullptr),
	m_nRecordedFrames (0),
	m_nNullPeriod (0),
	m_nNullRate (0)
{
	SetThreads (DefaultThreads ());	// main() / the control port may change it

	// the idle gate: on by default, 30 s; $MDT_IDLE_DSP (seconds, or off),
	// main() (--idle-dsp) and the control port (idle_dsp) may change it
	unsigned nIdle = 30;
	const char *pIdle = getenv ("MDT_IDLE_DSP");
	if (pIdle && *pIdle)
	{
		nIdle = strcmp (pIdle, "off") == 0 ? 0 : (unsigned) atoi (pIdle);
	}
	SetIdle (nIdle);

	for (unsigned i = 0; i < SrcHistory; i++)
	{
		m_SrcLeft[i] = m_SrcRight[i] = 0.0f;
	}
}

static void PutWAVHeader (FILE *pFile, uint32_t nFrames)
{
	uint32_t nDataBytes = nFrames * 4;
	uint8_t Header[44];
	auto Put32 = [&] (unsigned nOffset, uint32_t nValue)
		{ for (unsigned i = 0; i < 4; i++) Header[nOffset + i] = nValue >> (8 * i); };
	auto Put16 = [&] (unsigned nOffset, uint16_t nValue)
		{ Header[nOffset] = nValue; Header[nOffset + 1] = nValue >> 8; };

	memcpy (Header, "RIFF", 4);	Put32 (4, 36 + nDataBytes);
	memcpy (Header + 8, "WAVEfmt ", 8);
	Put32 (16, 16);			Put16 (20, 1);		// PCM
	Put16 (22, 2);			Put32 (24, CHostAudio::SampleRate);
	Put32 (28, CHostAudio::SampleRate * 4);	Put16 (32, 4);		Put16 (34, 16);
	memcpy (Header + 36, "data", 4);	Put32 (40, nDataBytes);

	fseek (pFile, 0, SEEK_SET);
	fwrite (Header, 1, sizeof Header, pFile);
	fseek (pFile, 0, SEEK_END);
}

void CHostAudio::SetRecordFile (const char *pFileName)
{
	m_pRecordFile = fopen (pFileName, "wb");
	if (!m_pRecordFile)
	{
		LOGERR ("Cannot write %s", pFileName);

		return;
	}

	PutWAVHeader (m_pRecordFile, 0);
}

void CHostAudio::Record (const int16_t *pFrames, unsigned nFrames)
{
	if (!m_pRecordFile)
	{
		return;
	}

	fwrite (pFrames, 4, nFrames, m_pRecordFile);
	m_nRecordedFrames += nFrames;

	if (m_nRecordedFrames % (SampleRate / 2) < nFrames)
	{
		PutWAVHeader (m_pRecordFile, m_nRecordedFrames);	// valid every 0.5 s
		fflush (m_pRecordFile);
	}
}

void CHostAudio::Render (int16_t *pOutput, unsigned nFrames)
{
	EnterThread ();

	int16_t *pStart = pOutput;
	unsigned nTotal = nFrames;

	while (nFrames > 0)
	{
		if (m_nBlockPos == m_nBlockFrames)
		{
			// more frames after this block's: the next block follows
			// at once (the overlap, AudioStream::update_all())
			RenderBlock (m_Block, nFrames > AUDIO_BLOCK_SAMPLES);
			m_nBlockFrames = AUDIO_BLOCK_SAMPLES;
			m_nBlockPos = 0;
			m_nBlocks++;
		}

		unsigned nCopy = m_nBlockFrames - m_nBlockPos;
		if (nCopy > nFrames)
		{
			nCopy = nFrames;
		}

		memcpy (pOutput, m_Block + 2 * m_nBlockPos, nCopy * 4);
		pOutput += 2 * nCopy;
		m_nBlockPos += nCopy;
		nFrames -= nCopy;
	}

	Record (pStart, nTotal);
}

void CHostAudio::RenderResampled (float *pLeft, float *pRight, unsigned nStride, unsigned nFrames,
				  unsigned nRate)
{
	EnterThread ();

	const bool bProfile = s_bProfile;
	const uint64_t nProfileStart = bProfile ? audio_cycle_counter () : 0;

	const double fStep = (double) SampleRate / (nRate ? nRate : SampleRate);
	const float fScale = 1.0f / 32768.0f;

	for (unsigned n = 0; n < nFrames; n++)
	{
		// the frames i - 1 .. i + 2 around the position
		unsigned i = (unsigned) m_fSrcPos;
		if (i + 2 >= m_nSrcFrames)
		{
			// keep from i - 1 on, append a block
			unsigned nKeep = m_nSrcFrames - (i - 1);
			memmove (m_SrcLeft, m_SrcLeft + i - 1, nKeep * sizeof (float));
			memmove (m_SrcRight, m_SrcRight + i - 1, nKeep * sizeof (float));
			m_fSrcPos -= i - 1;
			i = 1;

			// another block in this period: the last output frame's
			// position beyond this block's frames
			const double fLast = m_fSrcPos + (double) (nFrames - 1 - n) * fStep;
			const bool bMoreFollow = (unsigned) fLast + 2 >= nKeep + AUDIO_BLOCK_SAMPLES;
			RenderBlock (m_Block, bMoreFollow);
			Record (m_Block, AUDIO_BLOCK_SAMPLES);
			m_nBlocks++;
			for (unsigned j = 0; j < AUDIO_BLOCK_SAMPLES; j++)
			{
				m_SrcLeft[nKeep + j]  = m_Block[2*j]   * fScale;
				m_SrcRight[nKeep + j] = m_Block[2*j+1] * fScale;
			}
			m_nSrcFrames = nKeep + AUDIO_BLOCK_SAMPLES;
		}

		float t = (float) (m_fSrcPos - i);
		auto Cubic = [t] (const float *p)	// Catmull-Rom from p[-1] .. p[2]
		{
			float a = p[1] - p[-1];
			float b = 2.0f * p[-1] - 5.0f * p[0] + 4.0f * p[1] - p[2];
			float c = 3.0f * (p[0] - p[1]) + p[2] - p[-1];

			return p[0] + 0.5f * t * (a + t * (b + t * c));
		};
		pLeft[n * nStride]  = Cubic (m_SrcLeft + i);
		pRight[n * nStride] = Cubic (m_SrcRight + i);

		m_fSrcPos += fStep;
	}

	if (bProfile)
	{
		ProfilePeriod (nProfileStart, nFrames);
	}
}

void CHostAudio::RunNull (void)
{
	pthread_setname_np (pthread_self (), "mdt-audio-null");
	EnterThread ();

	const long nBlockNs = 1000000000L * AUDIO_BLOCK_SAMPLES / SampleRate;

	timespec Next;
	clock_gettime (CLOCK_MONOTONIC, &Next);

	while (true)
	{
		const bool bManual = m_bNullManual;
		if (bManual)
		{
			// test aid: only the steps asked for (SetNullManual())
			while (__atomic_load_n (&m_nNullSteps, __ATOMIC_SEQ_CST) == 0)
			{
				usleep (1000);
			}
		}

		long nNs = nBlockNs;
		const unsigned nPeriod = m_nNullPeriod, nRate = m_nNullRate;
		if (nPeriod && nRate)
		{
			// audioprof: a device's period (e.g. JACK's), resampled, dropped
			static float Frames[2 * 8192];
			const unsigned nFrames = nPeriod < 8192 ? nPeriod : 8192;
			RenderResampled (Frames, Frames + 1, 2, nFrames, nRate);
			nNs = (long) (1000000000LL * nFrames / nRate);
		}
		else
		{
			RenderBlock (m_Block, false);
			Record (m_Block, AUDIO_BLOCK_SAMPLES);
			m_nBlocks++;
		}

		if (bManual)
		{
			__atomic_fetch_sub (&m_nNullSteps, 1, __ATOMIC_SEQ_CST);
			clock_gettime (CLOCK_MONOTONIC, &Next);

			continue;
		}

		Next.tv_nsec += nNs;
		if (Next.tv_nsec >= 1000000000L)
		{
			Next.tv_nsec -= 1000000000L;
			Next.tv_sec++;
		}

		timespec Now;
		clock_gettime (CLOCK_MONOTONIC, &Now);
		if (   Now.tv_sec > Next.tv_sec
		    || (Now.tv_sec == Next.tv_sec && Now.tv_nsec > Next.tv_nsec))
		{
			m_nUnderruns++;
			Next = Now;		// too slow, no burst
		}

		clock_nanosleep (CLOCK_MONOTONIC, TIMER_ABSTIME, &Next, nullptr);
	}
}

unsigned CHostAudio::s_nXRuns = 0;

float CHostAudio::TakeLoad (void)
{
	// the two counters are read apart: a block in between is off by one
	// block, in a 200 ms average harmless
	unsigned nBlocks = __atomic_exchange_n (&m_nLoadBlocks, 0, __ATOMIC_RELAXED);
	uint64_t nCycles = __atomic_exchange_n (&m_nLoadCycles, 0, __ATOMIC_RELAXED);
	if (nBlocks == 0)
	{
		return -1;
	}

	return CYCLE_COUNTER_APPROX_PERCENT (nCycles / nBlocks);
}

void CHostAudio::RenderBlock (int16_t *pOutput, bool bMoreFollow)
{
	if (IdleGate (pOutput))
	{
		return;
	}
	__atomic_store_n (&m_nIdleRendered, m_nIdleRendered + 1, __ATOMIC_RELAXED);

	// MDT's loop thread in a long AudioNoInterrupts() section: a silent block
	if (!audio_lock_wait_free (m_bNullManual ? 1000000000U : LockWaitUs))
	{
		m_nSkipped++;
		memset (pOutput, 0, AUDIO_BLOCK_SAMPLES * 2 * sizeof *pOutput);

		return;
	}

	const bool bProfile = s_bProfile;
	uint64_t nProfileStart = 0;
	if (bProfile)
	{
		nProfileStart = audio_cycle_counter ();
		if (AudioStream::parallel_threads () > 1 || AudioStream::parallel_prerendered ())
		{
			AudioStream::update_all (bMoreFollow);	// on several threads: only the block's time
		}
		else
		{
			UpdateAllProfiled ();
		}
	}
	else
	{
		AudioStream::update_all (bMoreFollow);
	}
	__atomic_fetch_add (&m_nLoadCycles, AudioStream::cpu_cycles_total, __ATOMIC_RELAXED);
	__atomic_fetch_add (&m_nLoadBlocks, 1, __ATOMIC_RELAXED);

	audio_block_t *pLeft = 0;
	audio_block_t *pRight = 0;
	if (AudioOutputI2S::s_pInstance)
	{
		AudioOutputI2S::s_pInstance->takeBlocks (&pLeft, &pRight);
	}

	for (unsigned i = 0; i < AUDIO_BLOCK_SAMPLES; i++)
	{
		pOutput[2*i]   = pLeft  ? pLeft->data[i]  : 0;
		pOutput[2*i+1] = pRight ? pRight->data[i] : 0;
	}

	IdleCheck (pOutput);

	if (pLeft || pRight)
	{
		audio_lock_set (AUDIO_LOCK_UPDATE);
		if (pLeft)
		{
			AudioStream::release (pLeft);
		}
		if (pRight)
		{
			AudioStream::release (pRight);
		}
		audio_lock_clear (AUDIO_LOCK_UPDATE);
	}

	if (bProfile)
	{
		ProfileBlock (nProfileStart);
	}
}

// ---- the idle gate ---------------------------------------------------------------

bool CHostAudio::s_bIdleWake = false;
uint64_t CHostAudio::s_nIdleWakeNs = 0;

static uint64_t NowNs (void)
{
	timespec Now;
	clock_gettime (CLOCK_MONOTONIC, &Now);

	return (uint64_t) Now.tv_sec * 1000000000u + Now.tv_nsec;
}

void CHostAudio::Wake (void)
{
	// one store per block at most (the render thread clears it), the clock
	// only then
	if (!__atomic_load_n (&s_bIdleWake, __ATOMIC_SEQ_CST))
	{
		__atomic_store_n (&s_nIdleWakeNs, NowNs (), __ATOMIC_RELAXED);
		__atomic_store_n (&s_bIdleWake, true, __ATOMIC_SEQ_CST);
	}
}

void host_audio_wake (void)
{
	CHostAudio::Wake ();
}

void CHostAudio::SetIdle (unsigned nSeconds)
{
	uint64_t nBlocks = (uint64_t) nSeconds * SampleRate / AUDIO_BLOCK_SAMPLES;
	if (nSeconds && nBlocks == 0)
	{
		nBlocks = 1;
	}
	if (nBlocks > 0xFFFFFFFFu)
	{
		nBlocks = 0xFFFFFFFFu;
	}
	__atomic_store_n (&m_nIdleLimit, (unsigned) nBlocks, __ATOMIC_RELAXED);
	Wake ();			// from now: the full time again (and off: ungated)
}

unsigned CHostAudio::GetIdle (void) const
{
	return (unsigned) ((uint64_t) __atomic_load_n (&m_nIdleLimit, __ATOMIC_RELAXED)
			   * AUDIO_BLOCK_SAMPLES / SampleRate);
}

// at the start of a block: activity since the last one (Wake()) restarts the
// idle time and ends the gate, this block renders; gated, the block is silent
// and the graph is not touched (no audio lock, no update_all(): the helpers
// sleep, futex). The gate was engaged after a period's last block (nothing
// pre-rendered, IdleCheck()), so a block after the gate starts a period
// afresh: an event before it is in it, as after any period boundary.
bool CHostAudio::IdleGate (int16_t *pOutput)
{
	bool bWake = false;
	if (__atomic_load_n (&s_bIdleWake, __ATOMIC_SEQ_CST))
	{
		bWake = __atomic_exchange_n (&s_bIdleWake, false, __ATOMIC_SEQ_CST);
	}
	if (bWake)
	{
		__atomic_store_n (&m_nIdleQuiet, 0, __ATOMIC_RELAXED);
	}

	if (!m_bIdleGated)
	{
		return false;
	}

	if (!bWake && __atomic_load_n (&m_nIdleLimit, __ATOMIC_RELAXED) != 0)
	{
		memset (pOutput, 0, AUDIO_BLOCK_SAMPLES * 2 * sizeof *pOutput);
		__atomic_store_n (&m_nIdleGatedBlocks, m_nIdleGatedBlocks + 1, __ATOMIC_RELAXED);
		if (m_nIdleQuiet != 0xFFFFFFFFu)
		{
			__atomic_store_n (&m_nIdleQuiet, m_nIdleQuiet + 1, __ATOMIC_RELAXED);
		}

		return true;
	}

	__atomic_store_n (&m_bIdleGated, false, __ATOMIC_RELAXED);
	if (bWake)
	{
		__atomic_store_n (&m_nIdleWakes, m_nIdleWakes + 1, __ATOMIC_RELAXED);
		const uint64_t nUs = (NowNs () - __atomic_load_n (&s_nIdleWakeNs, __ATOMIC_RELAXED)) / 1000;
		const unsigned nWakeUs = nUs < 0xFFFFFFFFu ? (unsigned) nUs : 0xFFFFFFFFu;
		__atomic_store_n (&m_nIdleWakeUs, nWakeUs, __ATOMIC_RELAXED);
		if (nWakeUs > m_nIdleWakeUsMax)
		{
			__atomic_store_n (&m_nIdleWakeUsMax, nWakeUs, __ATOMIC_RELAXED);
		}
	}

	return false;
}

// after a rendered block: its peak above the threshold is activity; after the
// idle time without activity the gate engages, but only between periods:
// with a block pre-rendered by the overlap (AudioStream::update_all() with
// more_follow) the next update_all() must run to finish it
void CHostAudio::IdleCheck (const int16_t *pOutput)
{
	const unsigned nLimit = __atomic_load_n (&m_nIdleLimit, __ATOMIC_RELAXED);
	if (nLimit == 0)
	{
		return;
	}

	int nPeak = 0;
	for (unsigned i = 0; i < AUDIO_BLOCK_SAMPLES * 2; i++)
	{
		const int nValue = pOutput[i] < 0 ? -pOutput[i] : pOutput[i];
		nPeak = nValue > nPeak ? nValue : nPeak;
	}
	if ((unsigned) nPeak > __atomic_load_n (&m_nIdlePeak, __ATOMIC_RELAXED))
	{
		__atomic_store_n (&m_nIdlePeak, (unsigned) nPeak, __ATOMIC_RELAXED);	// test aid, racy
	}
	const bool bLoud = (unsigned) nPeak > __atomic_load_n (&m_nIdleThreshold, __ATOMIC_RELAXED);

	unsigned nQuiet = 0;
	if (!bLoud)
	{
		nQuiet = m_nIdleQuiet;
		if (nQuiet < nLimit)
		{
			nQuiet++;
		}
	}
	__atomic_store_n (&m_nIdleQuiet, nQuiet, __ATOMIC_RELAXED);

	if (nQuiet >= nLimit && !AudioStream::parallel_prerendered ())
	{
		__atomic_store_n (&m_bIdleGated, true, __ATOMIC_RELAXED);
		__atomic_store_n (&m_nIdleGates, m_nIdleGates + 1, __ATOMIC_RELAXED);
	}
}

std::string CHostAudio::IdleStatus (void)
{
	char Text[300];
	const unsigned nLimit = __atomic_load_n (&m_nIdleLimit, __ATOMIC_RELAXED);
	const unsigned nThreshold = GetIdleThreshold ();
	snprintf (Text, sizeof Text,
		  "idle=%d limit=%.1f quiet=%.1f gated=%u wakes=%u gates=%u rendered=%u peak=%u"
		  " wake_us=%u wake_us_max=%u threshold=%u (%.1f dBFS)",
		  IsIdle () ? 1 : 0,
		  (double) nLimit * AUDIO_BLOCK_SAMPLES / SampleRate,
		  (double) __atomic_load_n (&m_nIdleQuiet, __ATOMIC_RELAXED) * AUDIO_BLOCK_SAMPLES / SampleRate,
		  __atomic_load_n (&m_nIdleGatedBlocks, __ATOMIC_RELAXED),
		  __atomic_load_n (&m_nIdleWakes, __ATOMIC_RELAXED),
		  __atomic_load_n (&m_nIdleGates, __ATOMIC_RELAXED),
		  __atomic_load_n (&m_nIdleRendered, __ATOMIC_RELAXED),
		  __atomic_exchange_n (&m_nIdlePeak, 0, __ATOMIC_RELAXED),
		  __atomic_load_n (&m_nIdleWakeUs, __ATOMIC_RELAXED),
		  __atomic_load_n (&m_nIdleWakeUsMax, __ATOMIC_RELAXED),
		  nThreshold, nThreshold ? 20.0 * log10 (nThreshold / 32768.0) : -999.0);

	return Text;
}
