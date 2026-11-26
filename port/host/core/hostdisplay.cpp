//
// hostdisplay.cpp
//
#include "hostdisplay.h"
#include "ili9341emu.h"
#include "hostapp.h"
#include <Arduino.h>
#include <circle/logger.h>
#include <stdio.h>
#include <string>
#include <zlib.h>

LOGMODULE ("display");

// current touch for the sketch: packed (touched, x, y), see circle_touch_read()
static volatile uint32_t s_nTouch = 0;
static volatile uint32_t s_nInjectedTouch = 0;		// 0: none
static volatile uint32_t s_nInjectedUntil = 0;		// millis()

// a touch lasts at least this long for the sketch, which polls it (a quick
// tap, e.g. Android's "input tap", would be missed)
static const uint32_t MinTouchMs = 80;
static volatile uint32_t s_nPressedAt;			// millis()
static volatile bool s_bReleasePending;

// MicroDexed-touch "C" linkage hook (XPT2046_Touchscreen.cpp): the touch in
// sketch coordinates
extern "C" int circle_touch_read (int *pX, int *pY)
{
	if (s_bReleasePending && millis () - s_nPressedAt >= MinTouchMs)
	{
		s_bReleasePending = false;
		__atomic_store_n (&s_nTouch, 0, __ATOMIC_RELEASE);
	}

	uint32_t nTouch = __atomic_load_n (&s_nTouch, __ATOMIC_ACQUIRE);
	uint32_t nInjected = __atomic_load_n (&s_nInjectedTouch, __ATOMIC_ACQUIRE);
	if (nInjected && (int32_t) (millis () - s_nInjectedUntil) < 0)
	{
		nTouch = nInjected;
	}

	if (!(nTouch & 0x80000000))
	{
		return 0;
	}

	*pX = (nTouch >> 16) & 0x7FFF;
	*pY = nTouch & 0xFFFF;

	return 1;
}

void host_touch_inject (unsigned x, unsigned y, unsigned nMs)
{
	s_nInjectedUntil = millis () + nMs;
	__atomic_store_n (&s_nInjectedTouch, 0x80000000 | (x & 0x7FFF) << 16 | (y & 0xFFFF), __ATOMIC_RELEASE);
}

// the window's touch at native canvas pixels (480 x 320)
void host_touch_set (bool bTouched, int nCanvasX, int nCanvasY)
{
	host_app_wake ();

	if (!bTouched)
	{
		if (millis () - s_nPressedAt < MinTouchMs)
		{
			s_bReleasePending = true;	// released by circle_touch_read()
		}
		else
		{
			__atomic_store_n (&s_nTouch, 0, __ATOMIC_RELEASE);
		}

		return;
	}

	if (   nCanvasX < 0 || nCanvasX >= (int) CILI9341Emulator::NativeWidth
	    || nCanvasY < 0 || nCanvasY >= (int) CILI9341Emulator::NativeHeight)
	{
		return;
	}

	CILI9341Emulator *pEmulator = CILI9341Emulator::Get ();
	uint32_t x = nCanvasX * pEmulator->GetWidth () / CILI9341Emulator::NativeWidth;
	uint32_t y = nCanvasY * pEmulator->GetHeight () / CILI9341Emulator::NativeHeight;
	if (!(s_nTouch & 0x80000000))
	{
		s_nPressedAt = millis ();
	}
	s_bReleasePending = false;
	__atomic_store_n (&s_nTouch, 0x80000000 | x << 16 | y, __ATOMIC_RELEASE);
}

// ---- PNG -------------------------------------------------------------------------

static void PutU32 (std::string *pOut, uint32_t nValue)
{
	for (int i = 24; i >= 0; i -= 8)
	{
		pOut->push_back ((char) (nValue >> i));
	}
}

static void PutChunk (FILE *pFile, const char *pType, const std::string &Data)
{
	std::string Chunk;
	PutU32 (&Chunk, Data.size ());
	Chunk += pType;
	Chunk += Data;
	uLong nCRC = crc32 (0, (const Bytef *) Chunk.data () + 4, Chunk.size () - 4);
	PutU32 (&Chunk, nCRC);
	fwrite (Chunk.data (), 1, Chunk.size (), pFile);
}

bool host_screenshot_png (const char *pFileName)
{
	return host_png_write_rgb565 (pFileName, CILI9341Emulator::Get ()->GetNativeRow (0),
				      CILI9341Emulator::NativeWidth,
				      CILI9341Emulator::NativeWidth, CILI9341Emulator::NativeHeight);
}

bool host_png_write_rgb565 (const char *pFileName, const uint16_t *pPixels, unsigned nStride,
			    unsigned nWidth, unsigned nHeight)
{
	std::string Raw;
	for (unsigned y = 0; y < nHeight; y++)
	{
		Raw.push_back (0);		// filter: none
		const uint16_t *pRow = pPixels + y * nStride;
		for (unsigned x = 0; x < nWidth; x++)
		{
			uint16_t c = pRow[x];
			Raw.push_back ((char) ((c >> 11) * 255 / 31));
			Raw.push_back ((char) (((c >> 5) & 0x3F) * 255 / 63));
			Raw.push_back ((char) ((c & 0x1F) * 255 / 31));
		}
	}

	uLongf nCompressed = compressBound (Raw.size ());
	std::string Compressed (nCompressed, '\0');
	compress ((Bytef *) &Compressed[0], &nCompressed, (const Bytef *) Raw.data (), Raw.size ());
	Compressed.resize (nCompressed);

	FILE *pFile = fopen (pFileName, "wb");
	if (!pFile)
	{
		LOGERR ("Cannot write %s", pFileName);

		return false;
	}

	fwrite ("\x89PNG\r\n\x1a\n", 1, 8, pFile);
	std::string Header;
	PutU32 (&Header, nWidth);
	PutU32 (&Header, nHeight);
	Header += std::string ("\x08\x02\x00\x00\x00", 5);	// 8 bit RGB
	PutChunk (pFile, "IHDR", Header);
	PutChunk (pFile, "IDAT", Compressed);
	PutChunk (pFile, "IEND", "");
	fclose (pFile);

	return true;
}

