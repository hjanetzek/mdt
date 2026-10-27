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

	// the canvas at its size in a buffer of the window's aspect ratio, at
	// least as wide as the canvas and the controls beside it (narrower
	// windows, e.g. 16:9 or 4:3, get a taller buffer: the canvas shrinks)
	const int nMinWidth = CanvasWidth + 2 * CAndroidControls::MinMargin;
	m_nBufferWidth = CanvasWidth;
	m_nBufferHeight = CanvasHeight;
	if (m_nWindowWidth * CanvasHeight > m_nWindowHeight * nMinWidth)
	{
		m_nBufferWidth = (CanvasHeight * m_nWindowWidth + m_nWindowHeight / 2) / m_nWindowHeight;
	}
	else if (m_nWindowWidth > 0)
	{
		m_nBufferWidth = nMinWidth;
		m_nBufferHeight = (nMinWidth * m_nWindowHeight + m_nWindowWidth / 2) / m_nWindowWidth;
	}
	m_nOffsetX = (m_nBufferWidth - CanvasWidth) / 2;
	m_nOffsetY = (m_nBufferHeight - CanvasHeight) / 2;

	m_Controls.Layout (m_nBufferWidth, m_nBufferHeight, m_nOffsetX, CanvasWidth);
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
	if (!bForce && nGeneration == m_nGeneration && bDisplayOn == m_bDisplayOn && !m_Controls.IsDirty ())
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

	// the buffers rotate: every one gets the canvas and the margins
	uint16_t *pPixels = static_cast<uint16_t *> (Buffer.bits);
	if (Buffer.width != m_nBufferWidth || Buffer.height != m_nBufferHeight)
	{
		for (int y = 0; y < Buffer.height; y++)		// not the new geometry yet
		{
			memset (pPixels + y * Buffer.stride, 0, Buffer.width * sizeof (uint16_t));
		}
		ANativeWindow_unlockAndPost (m_pWindow);
		m_nGeneration = ~0U;

		return;
	}

	for (int y = 0; y < Buffer.height; y++)
	{
		uint16_t *pRow = pPixels + y * Buffer.stride + m_nOffsetX;
		int nCanvasY = y - m_nOffsetY;
		if (!bDisplayOn || nCanvasY < 0 || nCanvasY >= CanvasHeight)
		{
			memset (pRow, 0, CanvasWidth * sizeof (uint16_t));
		}
		else
		{
			memcpy (pRow, pEmulator->GetNativeRow (nCanvasY), CanvasWidth * sizeof (uint16_t));
		}
	}
	m_Controls.Draw (pPixels, Buffer.stride, Buffer.height);

	ANativeWindow_unlockAndPost (m_pWindow);
}

bool CAndroidWindow::HandleMotion (const AInputEvent *pEvent)
{
	if (m_nWindowWidth <= 0 || m_nWindowHeight <= 0)
	{
		return false;
	}

	// window pixels -> buffer pixels
	auto BufferX = [&] (size_t i) { return (int) (AMotionEvent_getX (pEvent, i) * m_nBufferWidth / m_nWindowWidth); };
	auto BufferY = [&] (size_t i) { return (int) (AMotionEvent_getY (pEvent, i) * m_nBufferHeight / m_nWindowHeight); };

	int32_t nAction = AMotionEvent_getAction (pEvent);
	int nMasked = nAction & AMOTION_EVENT_ACTION_MASK;
	size_t nIndex = (nAction & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;

	switch (nMasked)
	{
	case AMOTION_EVENT_ACTION_DOWN:
	case AMOTION_EVENT_ACTION_POINTER_DOWN: {
		int nPointer = AMotionEvent_getPointerId (pEvent, nIndex);
		int x = BufferX (nIndex), y = BufferY (nIndex);
		if (!m_Controls.Down (nPointer, x, y) && m_nCanvasPointer < 0)
		{
			m_nCanvasPointer = nPointer;
			host_touch_set (true, x - m_nOffsetX, y - m_nOffsetY);
		}
		} break;

	case AMOTION_EVENT_ACTION_MOVE:
		for (size_t i = 0; i < AMotionEvent_getPointerCount (pEvent); i++)
		{
			int nPointer = AMotionEvent_getPointerId (pEvent, i);
			int x = BufferX (i), y = BufferY (i);
			if (nPointer == m_nCanvasPointer)
			{
				host_touch_set (true, x - m_nOffsetX, y - m_nOffsetY);
			}
			else
			{
				m_Controls.Move (nPointer, x, y);
			}
		}
		break;

	case AMOTION_EVENT_ACTION_UP:
	case AMOTION_EVENT_ACTION_POINTER_UP:
	case AMOTION_EVENT_ACTION_CANCEL: {
		size_t nFirst = nMasked == AMOTION_EVENT_ACTION_POINTER_UP ? nIndex : 0;
		size_t nLast = nMasked == AMOTION_EVENT_ACTION_POINTER_UP ? nIndex + 1 : AMotionEvent_getPointerCount (pEvent);
		for (size_t i = nFirst; i < nLast; i++)
		{
			int nPointer = AMotionEvent_getPointerId (pEvent, i);
			if (nPointer == m_nCanvasPointer)
			{
				m_nCanvasPointer = -1;
				host_touch_set (false, 0, 0);
			}
			else
			{
				m_Controls.Up (nPointer);
			}
		}
		} break;

	default:
		return false;
	}

	if (m_Controls.IsDirty ())
	{
		Update (true);
	}

	return true;
}

void CAndroidWindow::Tick (void)
{
	m_Controls.Tick ();
}
