//
// androidwindow.cpp
//
#include "androidwindow.h"
#include "hostdisplay.h"
#include "ili9341emu.h"
#include <circle/logger.h>
#include <string.h>

LOGMODULE ("window");

static const int CanvasWidth = CILI9341Emulator::NativeWidth;
static const int CanvasHeight = CILI9341Emulator::NativeHeight;

void CAndroidWindow::SetWindow (ANativeWindow *pWindow)
{
	m_pWindow = pWindow;
	if (!pWindow)
	{
		return;
	}

	m_nWindowWidth = ANativeWindow_getWidth (pWindow);
	m_nWindowHeight = ANativeWindow_getHeight (pWindow);

	// the canvas at its size in a buffer of the window's aspect ratio
	m_nBufferWidth = CanvasWidth;
	m_nBufferHeight = CanvasHeight;
	if (m_nWindowWidth * CanvasHeight > m_nWindowHeight * CanvasWidth)
	{
		m_nBufferWidth = (CanvasHeight * m_nWindowWidth + m_nWindowHeight / 2) / m_nWindowHeight;
	}
	else if (m_nWindowWidth > 0)
	{
		m_nBufferHeight = (CanvasWidth * m_nWindowHeight + m_nWindowWidth / 2) / m_nWindowWidth;
	}
	m_nOffsetX = (m_nBufferWidth - CanvasWidth) / 2;
	m_nOffsetY = (m_nBufferHeight - CanvasHeight) / 2;

	ANativeWindow_setBuffersGeometry (pWindow, m_nBufferWidth, m_nBufferHeight, WINDOW_FORMAT_RGB_565);
	LOGNOTE ("Window %dx%d, buffer %dx%d", m_nWindowWidth, m_nWindowHeight, m_nBufferWidth, m_nBufferHeight);

	Update (true);
}

void CAndroidWindow::Update (bool bForce)
{
	if (!m_pWindow)
	{
		return;
	}

	CILI9341Emulator *pEmulator = CILI9341Emulator::Get ();
	unsigned nGeneration = pEmulator->GetGeneration ();
	bool bDisplayOn = pEmulator->IsDisplayOn ();
	if (!bForce && nGeneration == m_nGeneration && bDisplayOn == m_bDisplayOn)
	{
		return;
	}

	ANativeWindow_Buffer Buffer;
	if (ANativeWindow_lock (m_pWindow, &Buffer, nullptr) != 0)
	{
		return;
	}
	m_nGeneration = nGeneration;
	m_bDisplayOn = bDisplayOn;

	// the buffers rotate: every one gets its margins cleared
	uint16_t *pPixels = static_cast<uint16_t *> (Buffer.bits);
	for (int y = 0; y < Buffer.height; y++)
	{
		uint16_t *pRow = pPixels + y * Buffer.stride;
		int nCanvasY = y - m_nOffsetY;
		if (!bDisplayOn || nCanvasY < 0 || nCanvasY >= CanvasHeight || Buffer.width < m_nOffsetX + CanvasWidth)
		{
			memset (pRow, 0, Buffer.width * sizeof (uint16_t));
			continue;
		}

		memset (pRow, 0, m_nOffsetX * sizeof (uint16_t));
		memcpy (pRow + m_nOffsetX, pEmulator->GetNativeRow (nCanvasY), CanvasWidth * sizeof (uint16_t));
		memset (pRow + m_nOffsetX + CanvasWidth, 0, (Buffer.width - m_nOffsetX - CanvasWidth) * sizeof (uint16_t));
	}

	ANativeWindow_unlockAndPost (m_pWindow);
}

bool CAndroidWindow::HandleMotion (const AInputEvent *pEvent)
{
	if (m_nWindowWidth <= 0 || m_nWindowHeight <= 0)
	{
		return false;
	}

	int nAction = AMotionEvent_getAction (pEvent) & AMOTION_EVENT_ACTION_MASK;
	bool bPressed = nAction == AMOTION_EVENT_ACTION_DOWN || nAction == AMOTION_EVENT_ACTION_MOVE;
	if (!bPressed && nAction != AMOTION_EVENT_ACTION_UP && nAction != AMOTION_EVENT_ACTION_CANCEL)
	{
		return false;
	}

	// window pixels -> buffer -> canvas
	int x = (int) (AMotionEvent_getX (pEvent, 0) * m_nBufferWidth / m_nWindowWidth) - m_nOffsetX;
	int y = (int) (AMotionEvent_getY (pEvent, 0) * m_nBufferHeight / m_nWindowHeight) - m_nOffsetY;
	host_touch_set (bPressed, x, y);

	return true;
}
