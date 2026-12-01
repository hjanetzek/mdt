//
// zynadac.h
//
// Codec setup of the Zynthian V4 audio board (HifiBerry DAC+ADC compatible):
//   PCM5122 DAC (I2C 0x4d)  I2S clock master from one of its two oscillators:
//                           22.5792 MHz (44.1 kHz) or 24.576 MHz (48 kHz),
//                           both 512 fs
//   PCM1863 ADC (I2C 0x4a)  I2S slave on the same BCK/LRCK
// Frame format is fixed to what CI2SSoundBaseDevice expects in slave mode:
// I2S, 2 x 32 bit slots (BCK = 64 fs), 24 bit data, 44.1 or 48 kHz.
//
#ifndef _zynadac_h
#define _zynadac_h

#include <circle/i2cmaster.h>
#include <circle/types.h>

class CZynADAC
{
public:
	CZynADAC (CI2CMaster *pI2CMaster);

	// DAC and ADC at nSampleRate (44100 or 48000: the oscillator); returns
	// FALSE if the DAC is not found or the rate is not supported
	boolean Initialize (unsigned nSampleRate);

	// digital volume, -103.5 .. +24 dB in 0.5 dB steps
	boolean SetDACVolume (int nHalfDB);

	// ADC PGA gain -12 .. +32 dB in 0.5 dB steps
	boolean SetADCGain (int nHalfDB);

	boolean HasADC (void) const	{ return m_bADC; }

private:
	boolean WriteDAC (u8 ucReg, u8 ucValue);
	boolean ReadDAC (u8 ucReg, u8 *pValue);
	boolean WriteADC (u8 ucReg, u8 ucValue);

private:
	CI2CMaster *m_pI2CMaster;
	boolean m_bADC;
};

#endif
