//
// teensyaudiodevice.cpp
//
// I2S setup follows Circle's CI2SSoundBaseDevice (slave mode), DMA control
// blocks follow CDMASoundBuffers, but without interrupts.
//
// Why rings of 3 control blocks: when the DMA engine starts a control block,
// it already prefetches the start of the next one. With 2 buffers the next
// one is the buffer, which has just been transferred and is to be refilled,
// so its first burst would be stale. With 3 the refilled buffer is only
// prefetched one block period later.
//
#include "teensyaudiodevice.h"
#include "output_i2s.h"
#include <circle/bcm2835.h>
#include <circle/dmacommon.h>
#include <circle/machineinfo.h>
#include <circle/memio.h>
#include <circle/memory.h>
#include <circle/new.h>
#include <circle/synchronize.h>
#include <circle/timer.h>
#include <circle/util.h>
#include <assert.h>

// PCM / I2S registers (see Circle lib/sound/i2ssoundbasedevice.cpp)
#define CHANS			2
#define CHANLEN			32

#define CS_A_STBY		(1 << 25)
#define CS_A_RXSEX		(1 << 23)
#define CS_A_DMAEN		(1 << 9)
#define CS_A_RXCLR		(1 << 4)
#define CS_A_TXCLR		(1 << 3)
#define CS_A_TXON		(1 << 2)
#define CS_A_RXON		(1 << 1)
#define CS_A_EN			(1 << 0)

#define MODE_A_CLKI		(1 << 22)
#define MODE_A_CLKM		(1 << 23)
#define MODE_A_FSI		(1 << 20)
#define MODE_A_FSM		(1 << 21)
#define MODE_A_FLEN__SHIFT	10
#define MODE_A_FSLEN__SHIFT	0

#define RXC_A_CH1WEX		(1 << 31)
#define RXC_A_CH1EN		(1 << 30)
#define RXC_A_CH1POS__SHIFT	20
#define RXC_A_CH1WID__SHIFT	16
#define RXC_A_CH2WEX		(1 << 15)
#define RXC_A_CH2EN		(1 << 14)
#define RXC_A_CH2POS__SHIFT	4
#define RXC_A_CH2WID__SHIFT	0

#define TXC_A_CH1WEX		(1 << 31)
#define TXC_A_CH1EN		(1 << 30)
#define TXC_A_CH1POS__SHIFT	20
#define TXC_A_CH1WID__SHIFT	16
#define TXC_A_CH2WEX		(1 << 15)
#define TXC_A_CH2EN		(1 << 14)
#define TXC_A_CH2POS__SHIFT	4
#define TXC_A_CH2WID__SHIFT	0

static const unsigned BlockBytes = TEENSY_AUDIO_WORDS * sizeof (s32);

CTeensyAudioDevice *CTeensyAudioDevice::s_pThis = 0;

CTeensyAudioDevice::CTeensyAudioDevice (CInterruptSystem *pInterrupt)
:	m_nTXChannel (DMA_CHANNEL_MAX+1),
	m_nRXChannel (DMA_CHANNEL_MAX+1),
	m_pDMAMemory (0),
	m_bStarted (FALSE),
	m_nBlocks (0),
	m_nUnderruns (0),
	m_nOverruns (0),
	m_nMaxRenderTicks (0),
	m_nBlockStartTicks (0)
{
	assert (s_pThis == 0);
	s_pThis = this;
}

CTeensyAudioDevice::~CTeensyAudioDevice (void)
{
	PeripheralEntry ();
	write32 (ARM_PCM_CS_A, 0);
	for (unsigned nChannel : {m_nTXChannel, m_nRXChannel})
	{
		if (nChannel <= DMA_CHANNEL_MAX)
		{
			write32 (ARM_DMACHAN_CS (nChannel), CS_RESET);
			while (read32 (ARM_DMACHAN_CS (nChannel)) & CS_RESET)
			{
				// wait
			}
			CMachineInfo::Get ()->FreeDMAChannel (nChannel);
		}
	}
	PeripheralExit ();

	delete [] m_pDMAMemory;

	s_pThis = 0;
}

void CTeensyAudioDevice::ResetStatistics (void)
{
	m_nUnderruns = 0;
	m_nOverruns = 0;
	m_nMaxRenderTicks = 0;
}

boolean CTeensyAudioDevice::Start (void)
{
	// control blocks need 32 byte alignment, buffers get a cache line each
	static const unsigned Align = 64;
	unsigned nCBSize = (Buffers * sizeof (TDMAControlBlock) + Align-1) & ~(Align-1);
	unsigned nSize = 2 * nCBSize + 2 * Buffers * BlockBytes + Align;
	m_pDMAMemory = new (HEAP_DMA30) u8[nSize];
	if (m_pDMAMemory == 0)
	{
		return FALSE;
	}
	memset (m_pDMAMemory, 0, nSize);

	uintptr nAddress = ((uintptr) m_pDMAMemory + Align-1) & ~(uintptr) (Align-1);
	m_pTXCB = (TDMAControlBlock *) nAddress;	nAddress += nCBSize;
	m_pRXCB = (TDMAControlBlock *) nAddress;	nAddress += nCBSize;
	m_pTXBuffer = (s32 (*)[TEENSY_AUDIO_WORDS]) nAddress;	nAddress += Buffers * BlockBytes;
	m_pRXBuffer = (s32 (*)[TEENSY_AUDIO_WORDS]) nAddress;

	SetupPCM ();

	if (   !SetupDMA (&m_nTXChannel, m_pTXCB, m_pTXBuffer, TRUE)
	    || !SetupDMA (&m_nRXChannel, m_pRXCB, m_pRXBuffer, FALSE))
	{
		return FALSE;
	}

	CleanAndInvalidateDataCacheRange ((uintptr) m_pDMAMemory, nSize);

	PeripheralEntry ();

	write32 (ARM_PCM_CS_A, read32 (ARM_PCM_CS_A) | CS_A_DMAEN);

	for (unsigned nChannel : {m_nTXChannel, m_nRXChannel})
	{
		const TDMAControlBlock *pCB = nChannel == m_nTXChannel ? m_pTXCB : m_pRXCB;
		write32 (ARM_DMACHAN_CONBLK_AD (nChannel), BUS_ADDRESS ((uintptr) &pCB[0]));
		write32 (ARM_DMACHAN_CS (nChannel),   CS_WAIT_FOR_OUTSTANDING_WRITES
						    | (DEFAULT_PANIC_PRIORITY << CS_PANIC_PRIORITY_SHIFT)
						    | (DEFAULT_PRIORITY << CS_PRIORITY_SHIFT)
						    | CS_ACTIVE);
	}

	write32 (ARM_PCM_CS_A, read32 (ARM_PCM_CS_A) | CS_A_TXON | CS_A_RXON | CS_A_RXSEX);

	PeripheralExit ();

	__atomic_store_n (&m_bStarted, TRUE, __ATOMIC_RELEASE);

	return TRUE;
}

void CTeensyAudioDevice::SetupPCM (void)
{
	PeripheralEntry ();

	write32 (ARM_PCM_CS_A, 0);
	CTimer::SimpleusDelay (10);

	write32 (ARM_PCM_CS_A, read32 (ARM_PCM_CS_A) | CS_A_TXCLR | CS_A_RXCLR);
	CTimer::SimpleusDelay (10);

	// 24 bit samples at bit 1 of 32 bit slots (I2S)
	write32 (ARM_PCM_TXC_A,   TXC_A_CH1WEX | TXC_A_CH1EN
				| (1 << TXC_A_CH1POS__SHIFT) | (0 << TXC_A_CH1WID__SHIFT)
				| TXC_A_CH2WEX | TXC_A_CH2EN
				| ((CHANLEN+1) << TXC_A_CH2POS__SHIFT) | (0 << TXC_A_CH2WID__SHIFT));

	write32 (ARM_PCM_RXC_A,   RXC_A_CH1WEX | RXC_A_CH1EN
				| (1 << RXC_A_CH1POS__SHIFT) | (0 << RXC_A_CH1WID__SHIFT)
				| RXC_A_CH2WEX | RXC_A_CH2EN
				| ((CHANLEN+1) << RXC_A_CH2POS__SHIFT) | (0 << RXC_A_CH2WID__SHIFT));

	// slave: PCM clock and frame sync are inputs
	write32 (ARM_PCM_MODE_A,   MODE_A_CLKI | MODE_A_FSI | MODE_A_CLKM | MODE_A_FSM
				 | ((CHANS*CHANLEN-1) << MODE_A_FLEN__SHIFT)
				 | (CHANLEN << MODE_A_FSLEN__SHIFT));

	PeripheralExit ();

	m_PCMCLKPin.AssignPin (18);	m_PCMCLKPin.SetMode (GPIOModeAlternateFunction0);
	m_PCMFSPin.AssignPin (19);	m_PCMFSPin.SetMode (GPIOModeAlternateFunction0);
	m_PCMDINPin.AssignPin (20);	m_PCMDINPin.SetMode (GPIOModeAlternateFunction0);
	m_PCMDOUTPin.AssignPin (21);	m_PCMDOUTPin.SetMode (GPIOModeAlternateFunction0);

	PeripheralEntry ();

	write32 (ARM_PCM_CS_A, read32 (ARM_PCM_CS_A) | CS_A_STBY);
	CTimer::SimpleusDelay (50);

	write32 (ARM_PCM_CS_A, read32 (ARM_PCM_CS_A) | CS_A_EN);
	CTimer::SimpleusDelay (10);

	PeripheralExit ();
}

boolean CTeensyAudioDevice::SetupDMA (unsigned *pChannel, TDMAControlBlock *pCB,
				      s32 (*pBuffer)[TEENSY_AUDIO_WORDS], boolean bOut)
{
	*pChannel = CMachineInfo::Get ()->AllocateDMAChannel (DMA_CHANNEL_LITE);
	if (*pChannel > DMA_CHANNEL_MAX)
	{
		return FALSE;
	}

	PeripheralEntry ();

	write32 (ARM_DMA_ENABLE, read32 (ARM_DMA_ENABLE) | (1 << *pChannel));
	CTimer::SimpleusDelay (1000);

	write32 (ARM_DMACHAN_CS (*pChannel), CS_RESET);
	while (read32 (ARM_DMACHAN_CS (*pChannel)) & CS_RESET)
	{
		// wait
	}

	PeripheralExit ();

	u32 nFIFO = (ARM_PCM_FIFO_A & 0xFFFFFF) + GPU_IO_BASE;

	for (unsigned i = 0; i < Buffers; i++)
	{
		if (bOut)
		{
			pCB[i].nTransferInformation =   (DREQSourcePCMTX << TI_PERMAP_SHIFT)
						      | (DEFAULT_BURST_LENGTH << TI_BURST_LENGTH_SHIFT)
						      | TI_SRC_WIDTH | TI_SRC_INC
						      | TI_DEST_DREQ | TI_WAIT_RESP;
			pCB[i].nSourceAddress = BUS_ADDRESS ((uintptr) pBuffer[i]);
			pCB[i].nDestinationAddress = nFIFO;
		}
		else
		{
			pCB[i].nTransferInformation =   (DREQSourcePCMRX << TI_PERMAP_SHIFT)
						      | (DEFAULT_BURST_LENGTH << TI_BURST_LENGTH_SHIFT)
						      | TI_DEST_WIDTH | TI_DEST_INC
						      | TI_SRC_DREQ | TI_WAIT_RESP;
			pCB[i].nSourceAddress = nFIFO;
			pCB[i].nDestinationAddress = BUS_ADDRESS ((uintptr) pBuffer[i]);
		}

		pCB[i].nTransferLength = BlockBytes;
		pCB[i].n2DModeStride = 0;
		pCB[i].nNextControlBlockAddress = BUS_ADDRESS ((uintptr) &pCB[(i + 1) % Buffers]);
		pCB[i].nReserved[0] = 0;
		pCB[i].nReserved[1] = 0;
	}

	return TRUE;
}

// index of the control block, which the DMA engine is processing now,
// Buffers if unknown (e.g. while loading the next one)
unsigned CTeensyAudioDevice::GetCurrentBlock (unsigned nChannel, const TDMAControlBlock *pCB) const
{
	u32 nCB = read32 (ARM_DMACHAN_CONBLK_AD (nChannel));

	for (unsigned i = 0; i < Buffers; i++)
	{
		if (BUS_ADDRESS ((uintptr) &pCB[i]) == nCB)
		{
			return i;
		}
	}

	return Buffers;
}

void CTeensyAudioDevice::AudioCoreRun (void)
{
	static s32 Input[TEENSY_AUDIO_WORDS];
	static s32 Output[TEENSY_AUDIO_WORDS];

	// the waits sleep until the next event (wfe): the kernel enables the
	// timer's event stream (about every 19 us) on this core
	while (!__atomic_load_n (&m_bStarted, __ATOMIC_ACQUIRE))
	{
		WaitForEvent ();
	}

	unsigned nLastTX, nLastRX;
	while ((nLastTX = GetCurrentBlock (m_nTXChannel, m_pTXCB)) >= Buffers)
	{
	}
	while ((nLastRX = GetCurrentBlock (m_nRXChannel, m_pRXCB)) >= Buffers)
	{
	}

	while (1)
	{
		// wait for the TX DMA to start the next block
		unsigned nTX = GetCurrentBlock (m_nTXChannel, m_pTXCB);
		if (nTX >= Buffers || nTX == nLastTX)
		{
			WaitForEvent ();

			continue;
		}

		u64 nStart = audio_cycle_counter ();
		m_nBlockStartTicks = nStart;

		unsigned nSteps = (nTX + Buffers - nLastTX) % Buffers;
		if (nSteps > 1)
		{
			m_nUnderruns += nSteps - 1;
		}
		nLastTX = nTX;

		// input: the RX block which has just been completed; RX and TX
		// run on the same clock, but RX may switch a moment later
		unsigned nRX;
		u64 nTimeout = nStart + audio_cycle_counter_hz () / 2000;	// 0.5 ms
		while (   ((nRX = GetCurrentBlock (m_nRXChannel, m_pRXCB)) >= Buffers || nRX == nLastRX)
		       && audio_cycle_counter () < nTimeout)
		{
		}

		if (nRX < Buffers && nRX != nLastRX)
		{
			nSteps = (nRX + Buffers - nLastRX) % Buffers;
			if (nSteps > 1)
			{
				m_nOverruns += nSteps - 1;
			}
			nLastRX = nRX;

			const s32 *pRX = m_pRXBuffer[(nRX + Buffers - 1) % Buffers];
			InvalidateDataCacheRange ((uintptr) pRX, BlockBytes);
			memcpy (Input, pRX, BlockBytes);
		}
		else
		{
			m_nOverruns++;		// no new input, repeat the last block
		}

		if (AudioInputI2S::s_pInstance)
		{
			AudioInputI2S::s_pInstance->m_pFrames = Input;
		}

		AudioStream::update_all ();

		audio_block_t *pLeft = 0;
		audio_block_t *pRight = 0;
		if (AudioOutputI2S::s_pInstance)
		{
			AudioOutputI2S::s_pInstance->takeBlocks (&pLeft, &pRight);
		}

		for (unsigned i = 0; i < TEENSY_AUDIO_FRAMES; i++)
		{
			Output[2*i]   = pLeft  ? (s32) pLeft->data[i]  << 8 : 0;
			Output[2*i+1] = pRight ? (s32) pRight->data[i] << 8 : 0;
		}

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

		BlockRendered (Output, Input);

		// the TX block which has just been transferred, it will be
		// prefetched when the DMA starts the block after the current one
		s32 *pTX = m_pTXBuffer[(nTX + Buffers - 1) % Buffers];
		memcpy (pTX, Output, BlockBytes);
		CleanAndInvalidateDataCacheRange ((uintptr) pTX, BlockBytes);

		unsigned nTicks = (unsigned) (audio_cycle_counter () - nStart);
		if (nTicks > m_nMaxRenderTicks)
		{
			m_nMaxRenderTicks = nTicks;
		}

		if (GetCurrentBlock (m_nTXChannel, m_pTXCB) != nTX)
		{
			m_nUnderruns++;		// too slow, the block may have been prefetched
		}

		m_nBlocks++;
	}
}

CTeensyAudioDevice *CTeensyAudioDevice::Get (void)
{
	return s_pThis;
}
