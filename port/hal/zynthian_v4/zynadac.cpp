//
// zynadac.cpp
//
// Register values follow the configuration of the Linux hifiberry-dacplusadc
// driver, captured from the running Zynthian OS (see dumps/, at 44.1 kHz),
// changed to a 64 fs BCK with 24 bit words. The clock tree divides SCK =
// 512 fs, the same at both rates: only the oscillator differs.
//
#include "zynadac.h"
#include <circle/logger.h>
#include <circle/timer.h>
#include <assert.h>

static const char From[] = "zynadac";

static const u8 DACAddress = 0x4D;	// PCM5122
static const u8 ADCAddress = 0x4A;	// PCM1863

// PCM512x page 0 registers
enum
{
	DAC_PAGE		= 0,
	DAC_RESET		= 1,
	DAC_POWER		= 2,
	DAC_MUTE		= 3,
	DAC_PLL_EN		= 4,
	DAC_GPIO_EN		= 8,
	DAC_BCLK_LRCLK_CFG	= 9,
	DAC_MASTER_MODE		= 12,
	DAC_PLL_REF		= 13,
	DAC_DAC_REF		= 14,
	DAC_DSP_CLKDIV		= 27,
	DAC_DAC_CLKDIV		= 28,
	DAC_NCP_CLKDIV		= 29,
	DAC_OSR_CLKDIV		= 30,
	DAC_MASTER_CLKDIV_1	= 32,	// BCK = SCK / (n+1)
	DAC_MASTER_CLKDIV_2	= 33,	// LRCK = BCK / (n+1)
	DAC_FS_SPEED_MODE	= 34,
	DAC_IDAC_1		= 35,
	DAC_IDAC_2		= 36,
	DAC_ERROR_DETECT	= 37,
	DAC_I2S_1		= 40,
	DAC_I2S_2		= 41,
	DAC_DAC_ROUTING		= 42,
	DAC_DSP_PROGRAM		= 43,
	DAC_DIGITAL_VOLUME_1	= 60,
	DAC_DIGITAL_VOLUME_2	= 61,	// left
	DAC_DIGITAL_VOLUME_3	= 62,	// right
	DAC_GPIO_OUTPUT_3	= 82,
	DAC_GPIO_OUTPUT_4	= 83,
	DAC_GPIO_OUTPUT_6	= 85,
	DAC_GPIO_CONTROL_1	= 86,
	DAC_RATE_DET_1		= 91,	// read only from here
	DAC_RATE_DET_2		= 92,
	DAC_RATE_DET_3		= 93,
	DAC_RATE_DET_4		= 94,
	DAC_CLOCK_STATUS	= 95
};

// PCM186x page 0 registers
enum
{
	ADC_PAGE		= 0,
	ADC_PGA_VAL_CH1_L	= 1,
	ADC_PGA_VAL_CH1_R	= 2,
	ADC_PCM_CFG		= 11,
	ADC_CLK_CTRL		= 32,
	ADC_DEVICE_STATUS	= 114,	// 0x0f: running
	ADC_FSAMPLE_STATUS	= 115,
	ADC_DIV_STATUS		= 116,
	ADC_CLK_STATUS		= 117
};

CZynADAC::CZynADAC (CI2CMaster *pI2CMaster)
:	m_pI2CMaster (pI2CMaster),
	m_bADC (FALSE)
{
}

boolean CZynADAC::Initialize (unsigned nSampleRate)
{
	assert (m_pI2CMaster);

	// GPIO6 enables the 22.5792 MHz oscillator, GPIO3 the 24.576 MHz one
	// (as the Linux driver hifiberry_dacplus.c, mask 0x24), GPIO4 the LED
	u8 ucOscillator;
	switch (nSampleRate)
	{
	case 44100:	ucOscillator = 0x20;	break;
	case 48000:	ucOscillator = 0x04;	break;
	default:
		CLogger::Get ()->Write (From, LogError, "%u Hz not supported (44100 or 48000)",
					nSampleRate);

		return FALSE;
	}

	u8 ucValue;
	if (!ReadDAC (DAC_PAGE, &ucValue))
	{
		CLogger::Get ()->Write (From, LogError, "PCM5122 not found");

		return FALSE;
	}

	const u8 InitSequence[][2] =
	{
		{DAC_PAGE,		0x00},
		{DAC_POWER,		0x10},	// standby
		{DAC_RESET,		0x11},	// reset registers and modules
		{DAC_RESET,		0x00},

		// GPIO3, 4 and 6 are register controlled outputs: the
		// oscillator of the rate (above) and the LED (0x08)
		{DAC_GPIO_EN,		0x2C},
		{DAC_GPIO_OUTPUT_3,	0x02},
		{DAC_GPIO_OUTPUT_4,	0x02},
		{DAC_GPIO_OUTPUT_6,	0x02},
		{DAC_GPIO_CONTROL_1,	(u8) (ucOscillator | 0x08)},

		// clock tree from SCK = 512 fs, no PLL
		{DAC_PLL_EN,		0x00},
		{DAC_PLL_REF,		0x00},
		{DAC_DAC_REF,		0x30},	// DAC clock from SCK
		{DAC_ERROR_DETECT,	0x7B},	// ignore clock errors, no divider autoset
		{DAC_DSP_CLKDIV,	0x00},	// / 1
		{DAC_DAC_CLKDIV,	0x03},	// / 4
		{DAC_NCP_CLKDIV,	0x03},	// / 4
		{DAC_OSR_CLKDIV,	0x07},	// / 8
		{DAC_FS_SPEED_MODE,	0x00},	// single speed
		{DAC_IDAC_1,		0x02},	// 512 DSP cycles per sample
		{DAC_IDAC_2,		0x00},

		// I2S master: BCK = SCK / 8 = 64 fs, LRCK = BCK / 64
		{DAC_MASTER_MODE,	0x7C},	// reset BCK/LRCK dividers
		{DAC_MASTER_CLKDIV_1,	0x07},
		{DAC_MASTER_CLKDIV_2,	0x3F},
		{DAC_MASTER_MODE,	0x7F},
		{DAC_BCLK_LRCLK_CFG,	0x11},	// BCK and LRCK are outputs

		{DAC_I2S_1,		0x02},	// I2S, 24 bit
		{DAC_I2S_2,		0x00},
		{DAC_DAC_ROUTING,	0x11},	// left -> left, right -> right
		{DAC_DSP_PROGRAM,	0x01},

		{DAC_DIGITAL_VOLUME_1,	0x00},
		{DAC_DIGITAL_VOLUME_2,	0x30},	// 0 dB
		{DAC_DIGITAL_VOLUME_3,	0x30},

		{DAC_POWER,		0x00},	// run
		{DAC_MUTE,		0x00}
	};

	for (unsigned i = 0; i < sizeof InitSequence / sizeof InitSequence[0]; i++)
	{
		if (!WriteDAC (InitSequence[i][0], InitSequence[i][1]))
		{
			CLogger::Get ()->Write (From, LogError, "PCM5122 write failed (reg %u)",
						(unsigned) InitSequence[i][0]);

			return FALSE;
		}

		if (InitSequence[i][0] == DAC_GPIO_CONTROL_1)
		{
			CTimer::SimpleMsDelay (10);	// oscillator start-up
		}
	}

	CTimer::SimpleMsDelay (50);

	u8 ucClockStatus = 0xFF;
	ReadDAC (DAC_CLOCK_STATUS, &ucClockStatus);
	CLogger::Get ()->Write (From, LogNotice, "PCM5122 at 0x%02X ready, %u Hz, clock status 0x%02X",
				(unsigned) DACAddress, nSampleRate, (unsigned) ucClockStatus);

	// The ADC runs from its power-on defaults: I2S slave with clock auto
	// detection, 24 bit, ADC1 L/R = VIN1L/R, 0 dB PGA
	if (WriteADC (ADC_PAGE, 0x00))
	{
		m_bADC = TRUE;
		CLogger::Get ()->Write (From, LogNotice, "PCM1863 at 0x%02X found",
					(unsigned) ADCAddress);
	}
	else
	{
		CLogger::Get ()->Write (From, LogWarning, "PCM1863 not found");
	}

	return TRUE;
}

boolean CZynADAC::SetDACVolume (int nHalfDB)
{
	if (nHalfDB < -207)
	{
		nHalfDB = -207;
	}
	else if (nHalfDB > 48)
	{
		nHalfDB = 48;
	}

	u8 ucValue = (u8) (0x30 - nHalfDB);

	return    WriteDAC (DAC_DIGITAL_VOLUME_2, ucValue)
	       && WriteDAC (DAC_DIGITAL_VOLUME_3, ucValue);
}

boolean CZynADAC::SetADCGain (int nHalfDB)
{
	if (!m_bADC)
	{
		return FALSE;
	}

	if (nHalfDB < -24)
	{
		nHalfDB = -24;
	}
	else if (nHalfDB > 64)
	{
		nHalfDB = 64;
	}

	u8 ucValue = (u8) (s8) nHalfDB;

	return    WriteADC (ADC_PGA_VAL_CH1_L, ucValue)
	       && WriteADC (ADC_PGA_VAL_CH1_R, ucValue);
}

boolean CZynADAC::WriteDAC (u8 ucReg, u8 ucValue)
{
	const u8 Cmd[] = {ucReg, ucValue};

	return m_pI2CMaster->Write (DACAddress, Cmd, sizeof Cmd) == (int) sizeof Cmd;
}

boolean CZynADAC::ReadDAC (u8 ucReg, u8 *pValue)
{
	return    m_pI2CMaster->Write (DACAddress, &ucReg, 1) == 1
	       && m_pI2CMaster->Read (DACAddress, pValue, 1) == 1;
}

boolean CZynADAC::WriteADC (u8 ucReg, u8 ucValue)
{
	const u8 Cmd[] = {ucReg, ucValue};

	return m_pI2CMaster->Write (ADCAddress, Cmd, sizeof Cmd) == (int) sizeof Cmd;
}
