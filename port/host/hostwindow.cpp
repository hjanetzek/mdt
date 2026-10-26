//
// hostwindow.cpp
//
#include "hostwindow.h"
#include "hostboard.h"
#include "ili9341emu.h"
#include "zynmcp.h"
#include <Arduino.h>
#include <circle/logger.h>
#include <signal.h>
#include <stdio.h>
#include <zlib.h>

LOGMODULE ("window");

const char CHostWindow::Help[] =
	"  mouse                touch\n"
	"  wheel, Up/Down       right encoder (navigate)\n"
	"  Left/Right           right encoder\n"
	"  Return, Space        right encoder push (hold for a long push)\n"
	"  PageUp/PageDown      left encoder (volume)\n"
	"  Escape, Backspace    left encoder push (back)\n"
	"  F1..F4               S1..S4: main menu, voice select, pattern editor, song\n"
	"  F12                  screenshot (mdt-N.png, also on SIGUSR1)\n";

// current touch for the sketch: packed (touched, x, y), see circle_touch_read()
static volatile uint32_t s_nTouch = 0;
static volatile uint32_t s_nInjectedTouch = 0;		// 0: none
static volatile uint32_t s_nInjectedUntil = 0;		// millis()

static volatile sig_atomic_t s_bScreenshotRequest = 0;

static void ScreenshotSignal (int nSignal)
{
	s_bScreenshotRequest = 1;
}

// MicroDexed-touch "C" linkage hook (XPT2046_Touchscreen.cpp): the touch in
// sketch coordinates
extern "C" int circle_touch_read (int *pX, int *pY)
{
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

void CHostWindow::InjectTouch (unsigned x, unsigned y, unsigned nMs)
{
	s_nInjectedUntil = millis () + nMs;
	__atomic_store_n (&s_nInjectedTouch, 0x80000000 | (x & 0x7FFF) << 16 | (y & 0xFFFF), __ATOMIC_RELEASE);
}

void CHostWindow::SetPollHandler (void (*pHandler) (void *pParam), void *pParam)
{
	m_pPollParam = pParam;
	m_pPollHandler = pHandler;
}

CHostWindow::CHostWindow (CMDTInput *pInput)
:	m_pInput (pInput),
	m_nScale (2),
	m_pWindow (nullptr),
	m_pRenderer (nullptr),
	m_pTexture (nullptr),
	m_nGeneration (~0U),
	m_nScreenshots (0),
	m_nReplayPos (0),
	m_nReplayNext (0),
	m_pPollHandler (nullptr),
	m_pPollParam (nullptr),
	m_ReplayKeyDown (SDLK_UNKNOWN),
	m_bReplayHeld (false)
{
}

bool CHostWindow::Initialize (unsigned nScale)
{
	m_nScale = nScale;

	signal (SIGUSR1, ScreenshotSignal);

	if (SDL_Init (SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0)
	{
		LOGERR ("SDL: %s", SDL_GetError ());

		return false;
	}

	m_pWindow = SDL_CreateWindow ("MicroDexed-touch", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
				      CILI9341Emulator::NativeWidth * nScale,
				      CILI9341Emulator::NativeHeight * nScale, SDL_WINDOW_RESIZABLE);
	if (!m_pWindow)
	{
		LOGERR ("SDL: %s", SDL_GetError ());

		return false;
	}

	m_pRenderer = SDL_CreateRenderer (m_pWindow, -1, SDL_RENDERER_PRESENTVSYNC);
	if (!m_pRenderer)
	{
		m_pRenderer = SDL_CreateRenderer (m_pWindow, -1, SDL_RENDERER_SOFTWARE);
	}
	if (!m_pRenderer)
	{
		LOGERR ("SDL: %s", SDL_GetError ());

		return false;
	}

	// keep the aspect ratio and sharp pixels when resized
	SDL_RenderSetLogicalSize (m_pRenderer, CILI9341Emulator::NativeWidth, CILI9341Emulator::NativeHeight);
	SDL_SetHint (SDL_HINT_RENDER_SCALE_QUALITY, "nearest");

	m_pTexture = SDL_CreateTexture (m_pRenderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
					CILI9341Emulator::NativeWidth, CILI9341Emulator::NativeHeight);
	if (!m_pTexture)
	{
		LOGERR ("SDL: %s", SDL_GetError ());

		return false;
	}

	return true;
}

void CHostWindow::SetReplay (const char *pKeys, unsigned nDelayMs)
{
	m_Replay = pKeys;
	m_nReplayPos = 0;
	m_nReplayNext = SDL_GetTicks () + nDelayMs;
}

void CHostWindow::Run (void)
{
	CILI9341Emulator *pEmulator = CILI9341Emulator::Get ();

	while (true)
	{
		SDL_Event Event;
		if (SDL_WaitEventTimeout (&Event, 15))
		{
			do
			{
				switch (Event.type)
				{
				case SDL_QUIT:
					return;

				case SDL_KEYDOWN:
				case SDL_KEYUP:
					HandleKey (Event.key.keysym.sym, Event.type == SDL_KEYDOWN, Event.key.repeat != 0);
					break;

				case SDL_MOUSEBUTTONDOWN:
				case SDL_MOUSEBUTTONUP:
					if (Event.button.button == SDL_BUTTON_LEFT)
					{
						HandleMouse (Event.button.x, Event.button.y,
							     Event.type == SDL_MOUSEBUTTONDOWN);
					}
					break;

				case SDL_MOUSEMOTION:
					if (Event.motion.state & SDL_BUTTON_LMASK)
					{
						HandleMouse (Event.motion.x, Event.motion.y, true);
					}
					break;

				case SDL_MOUSEWHEEL:
					if (Event.wheel.y)
					{
						char Command[20];
						snprintf (Command, sizeof Command, "enc r %d", -Event.wheel.y);
						m_pInput->Inject (Command);
					}
					break;
				}
			}
			while (SDL_PollEvent (&Event));
		}

		Replay ();

		if (m_pPollHandler)
		{
			(*m_pPollHandler) (m_pPollParam);
		}

		if (s_bScreenshotRequest)
		{
			s_bScreenshotRequest = 0;
			HandleKey (SDLK_F12, true, false);
		}

		unsigned nGeneration = pEmulator->GetGeneration ();
		if (nGeneration != m_nGeneration)
		{
			m_nGeneration = nGeneration;

			SDL_UpdateTexture (m_pTexture, nullptr, pEmulator->GetNativeRow (0),
					   CILI9341Emulator::NativeWidth * sizeof (uint16_t));
		}

		SDL_RenderClear (m_pRenderer);
		if (pEmulator->IsDisplayOn ())
		{
			SDL_RenderCopy (m_pRenderer, m_pTexture, nullptr, nullptr);
		}
		SDL_RenderPresent (m_pRenderer);
	}
}

void CHostWindow::HandleKey (SDL_Keycode Key, bool bPressed, bool bRepeat)
{
	// encoder turns: one detent per key press (and auto repeat)
	const char *pTurn = nullptr;
	switch (Key)
	{
	case SDLK_UP:		pTurn = "enc r -1";	break;
	case SDLK_DOWN:		pTurn = "enc r 1";	break;
	case SDLK_LEFT:		pTurn = "enc r -1";	break;
	case SDLK_RIGHT:	pTurn = "enc r 1";	break;
	case SDLK_PAGEUP:	pTurn = "enc l 1";	break;
	case SDLK_PAGEDOWN:	pTurn = "enc l -1";	break;
	}
	if (pTurn)
	{
		if (bPressed)
		{
			m_pInput->Inject (pTurn);
		}

		return;
	}

	if (bRepeat)
	{
		return;
	}

	// pushes and switches: held as long as the key
	int nBit = -1;
	switch (Key)
	{
	case SDLK_RETURN:
	case SDLK_KP_ENTER:
	case SDLK_SPACE:	nBit = CZynMCP23017::Encoders[3].nSwitch;	break;
	case SDLK_ESCAPE:
	case SDLK_BACKSPACE:	nBit = CZynMCP23017::Encoders[1].nSwitch;	break;
	case SDLK_F1:		nBit = CZynMCP23017::Switches[0];		break;
	case SDLK_F2:		nBit = CZynMCP23017::Switches[1];		break;
	case SDLK_F3:		nBit = CZynMCP23017::Switches[2];		break;
	case SDLK_F4:		nBit = CZynMCP23017::Switches[3];		break;

	case SDLK_F12:
		if (bPressed)
		{
			char FileName[32];
			snprintf (FileName, sizeof FileName, "mdt-%u.png", ++m_nScreenshots);
			if (SaveScreenshot (FileName))
			{
				LOGNOTE ("Screenshot %s", FileName);
			}
		}
		return;
	}

	if (nBit >= 0)
	{
		host_board_press (nBit, bPressed);
	}
}

void CHostWindow::HandleMouse (int nWindowX, int nWindowY, bool bPressed)
{
	if (!bPressed)
	{
		__atomic_store_n (&s_nTouch, 0, __ATOMIC_RELEASE);

		return;
	}

	// mouse events come in logical renderer coordinates (the canvas)
	CILI9341Emulator *pEmulator = CILI9341Emulator::Get ();
	if (   nWindowX < 0 || nWindowX >= (int) CILI9341Emulator::NativeWidth
	    || nWindowY < 0 || nWindowY >= (int) CILI9341Emulator::NativeHeight)
	{
		return;
	}

	uint32_t x = nWindowX * pEmulator->GetWidth () / CILI9341Emulator::NativeWidth;
	uint32_t y = nWindowY * pEmulator->GetHeight () / CILI9341Emulator::NativeHeight;
	__atomic_store_n (&s_nTouch, 0x80000000 | x << 16 | y, __ATOMIC_RELEASE);
}

void CHostWindow::Replay (void)
{
	if (   m_nReplayPos >= m_Replay.size ()
	    || SDL_TICKS_PASSED (SDL_GetTicks (), m_nReplayNext) == SDL_FALSE)
	{
		return;
	}

	if (m_bReplayHeld)
	{
		if (m_ReplayKeyDown != SDLK_UNKNOWN)
		{
			HandleKey (m_ReplayKeyDown, false, false);
			m_ReplayKeyDown = SDLK_UNKNOWN;
		}
		else
		{
			HandleMouse (0, 0, false);
		}

		m_bReplayHeld = false;
		m_nReplayNext = SDL_GetTicks () + 400;

		return;
	}

	size_t nEnd = m_Replay.find (',', m_nReplayPos);
	if (nEnd == std::string::npos)
	{
		nEnd = m_Replay.size ();
	}
	std::string Name = m_Replay.substr (m_nReplayPos, nEnd - m_nReplayPos);
	m_nReplayPos = nEnd + 1;

	int x, y;
	if (sscanf (Name.c_str (), "touch:%d:%d", &x, &y) == 2)
	{
		HandleMouse (x, y, true);
		m_bReplayHeld = true;
		m_nReplayNext = SDL_GetTicks () + 150;		// touched 150 ms

		return;
	}

	SDL_Keycode Key = SDL_GetKeyFromName (Name.c_str ());
	if (Key == SDLK_UNKNOWN)
	{
		LOGWARN ("Replay: unknown key \"%s\"", Name.c_str ());

		return;
	}

	HandleKey (Key, true, false);
	m_ReplayKeyDown = Key;
	m_bReplayHeld = true;
	m_nReplayNext = SDL_GetTicks () + 100;		// key held 100 ms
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

bool CHostWindow::SaveScreenshot (const char *pFileName)
{
	const unsigned nWidth = CILI9341Emulator::NativeWidth;
	const unsigned nHeight = CILI9341Emulator::NativeHeight;
	CILI9341Emulator *pEmulator = CILI9341Emulator::Get ();

	std::string Raw;
	for (unsigned y = 0; y < nHeight; y++)
	{
		Raw.push_back (0);		// filter: none
		const uint16_t *pRow = pEmulator->GetNativeRow (y);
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
