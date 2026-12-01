//
// hostcontrols.cpp
//
#include "hostcontrols.h"
#include "hostapp.h"
#include "nativefont.h"
#include <Arduino.h>
#include <string.h>
#include <stdio.h>

#include <LCDMenuLib2.h>

bool ui_dpad_edit_mode (void);	// MDT (UI.cpp): a value is being changed
extern LCDMenuLib2 LCDML;
void UI_func_mixer (uint8_t param);

// "up" is more: a value shown as a vertical bar is being changed (the mixer's
// levels); elsewhere down is clockwise, as the selection moves in lists
bool host_up_is_more (void)
{
	static LCDML_FuncPtr_pu8 const BarPages[] = { UI_func_mixer };
	if (!ui_dpad_edit_mode ())
	{
		return false;
	}
	for (LCDML_FuncPtr_pu8 pPage : BarPages)
	{
		if (LCDML.FUNC_getID () == LCDML.OTHER_getIDFromFunction (pPage))
		{
			return true;
		}
	}

	return false;
}

static const int Gap = 6;
static const int DetentPixels = 12;		// drag per encoder detent
static const int MoveSlop = 6;			// a tap moves less
static const uint32_t LongPushMs = 500;		// MDT's LONG_BUTTON_PRESS

static const uint16_t ColorBackground = 0x0000;
static const uint16_t ColorControl = 0x2104;	// dark grey
static const uint16_t ColorRidge = 0x52AA;
static const uint16_t ColorPressed = 0x0310;	// MDT's teal
static const uint16_t ColorLabel = 0xBDF7;
static const uint16_t ColorAlarm = 0xF800;	// red: a dropout, a low battery
static const int LowBattery = 15;		// %

// RGB565 from 8-bit components
static uint16_t RGB (unsigned r, unsigned g, unsigned b)
{
	return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
}

// the DSP load's colour, as Zynthian's heart: green below 50 %, towards
// yellow up to 75 %, towards red up to 100 %
static uint16_t LoadColor (int nLoad)
{
	if (nLoad < 50)
	{
		return RGB (0, 0xCC, 0);
	}
	if (nLoad < 75)
	{
		return RGB ((nLoad - 50) * 0xCC / 25, 0xCC, 0);
	}
	int nGreen = nLoad >= 100 ? 0 : (100 - nLoad) * 0xCC / 25;

	return RGB (0xCC, nGreen, 0);
}

void CHostControls::GetBufferSize (int nWindowWidth, int nWindowHeight, int nCanvasWidth, int nCanvasHeight,
				   int *pBufferWidth, int *pBufferHeight)
{
	const int nMinWidth = nCanvasWidth + 2 * MinMargin;
	*pBufferWidth = nCanvasWidth;
	*pBufferHeight = nCanvasHeight;
	if (nWindowWidth <= 0 || nWindowHeight <= 0)
	{
		return;
	}

	if (nWindowWidth * nCanvasHeight > nWindowHeight * nMinWidth)
	{
		*pBufferWidth = (nCanvasHeight * nWindowWidth + nWindowHeight / 2) / nWindowHeight;
	}
	else
	{
		*pBufferWidth = nMinWidth;
		*pBufferHeight = (nMinWidth * nWindowHeight + nWindowWidth / 2) / nWindowWidth;
	}
}

void CHostControls::Layout (int nBufferWidth, int nBufferHeight, int nCanvasX, int nCanvasWidth)
{
	m_nBufferWidth = nBufferWidth;
	m_nBufferHeight = nBufferHeight;
	m_nCanvasX = nCanvasX;
	m_nCanvasWidth = nCanvasWidth;

	int nMargin = nCanvasX;
	m_bEnabled = nMargin >= MinMargin;
	if (!m_bEnabled)
	{
		return;
	}

	// per margin: the status line on top, the encoder strip, two buttons below
	int w = nMargin - 2 * Gap;
	int nStatus = NativeFont2.nHeight;
	int nButton = (nBufferHeight - 4 * Gap) / 6;
	int nStrip = nBufferHeight - 2 * nButton - 5 * Gap - nStatus;
	int xLeft = Gap;
	int xRight = nCanvasX + nCanvasWidth + Gap;

	m_StatusRect[0] = {xLeft, Gap, w, nStatus};
	m_StatusRect[1] = {xRight, Gap, w, nStatus};
	int y0 = Gap + nStatus + Gap;
	m_Rect[ControlEncoderLeft]  = {xLeft, y0, w, nStrip};
	m_Rect[ControlEncoderRight] = {xRight, y0, w, nStrip};
	int y1 = y0 + nStrip + Gap;
	int y2 = y1 + nButton + Gap;
	m_Rect[ControlS1] = {xLeft, y1, w, nButton};
	m_Rect[ControlS2] = {xLeft, y2, w, nButton};
	m_Rect[ControlS3] = {xRight, y1, w, nButton};
	m_Rect[ControlS4] = {xRight, y2, w, nButton};

	m_bDirty = true;
}

CHostControls::TControl CHostControls::Find (int x, int y) const
{
	if (!m_bEnabled)
	{
		return ControlNone;
	}

	if (x >= m_nCanvasX && x < m_nCanvasX + m_nCanvasWidth)
	{
		return ControlNone;
	}

	for (int i = 0; i < ControlCount; i++)
	{
		if (m_Rect[i].Contains (x, y))
		{
			return (TControl) i;
		}
	}

	return ControlNone;
}

CHostControls::TFinger *CHostControls::GetFinger (int nPointer)
{
	for (TFinger &Finger : m_Finger)
	{
		if (Finger.nPointer == nPointer)
		{
			return &Finger;
		}
	}

	return nullptr;
}

bool CHostControls::Down (int nPointer, int x, int y)
{
	TControl Control = Find (x, y);
	if (Control == ControlNone)
	{
		return false;
	}

	TFinger *pFinger = GetFinger (-1);
	if (!pFinger)
	{
		return true;			// too many fingers: ignored
	}

	pFinger->nPointer = nPointer;
	pFinger->Control = Control;
	pFinger->nStartY = pFinger->nStepY = y;
	pFinger->nDownMs = millis ();
	pFinger->bMoved = false;
	pFinger->bLongDone = false;

	m_bPressed[Control] = true;
	m_bDirty = true;

	return true;
}

void CHostControls::Move (int nPointer, int x, int y)
{
	TFinger *pFinger = GetFinger (nPointer);
	if (!pFinger)
	{
		return;
	}

	if (y - pFinger->nStartY > MoveSlop || pFinger->nStartY - y > MoveSlop)
	{
		pFinger->bMoved = true;
	}

	if (   pFinger->Control != ControlEncoderLeft
	    && pFinger->Control != ControlEncoderRight)
	{
		return;
	}

	int nEncoder = pFinger->Control == ControlEncoderLeft ? 0 : 1;
	int nSteps = 0;
	while (y - pFinger->nStepY >= DetentPixels)
	{
		pFinger->nStepY += DetentPixels;
		nSteps++;
	}
	while (pFinger->nStepY - y >= DetentPixels)
	{
		pFinger->nStepY -= DetentPixels;
		nSteps--;
	}
	if (nSteps == 0)
	{
		return;
	}

	// nSteps > 0: dragged down
	m_nScroll[nEncoder] += nSteps * DetentPixels / 3;
	m_bDirty = true;
	if (nEncoder == 0)
	{
		host_input_turn (HostEncoderLeft, -nSteps);	// up = clockwise
	}
	else
	{
		// down = clockwise (the selection follows the finger), except for a
		// level shown as a vertical bar being changed: up = more
		host_input_turn (HostEncoderRight, host_up_is_more () ? -nSteps : nSteps);
	}
}

void CHostControls::Up (int nPointer)
{
	TFinger *pFinger = GetFinger (nPointer);
	if (!pFinger)
	{
		return;
	}

	TControl Control = pFinger->Control;
	if (!pFinger->bMoved && !pFinger->bLongDone)
	{
		switch (Control)
		{
		case ControlEncoderLeft:	host_input_push (HostEncoderLeft, false);	break;
		case ControlEncoderRight:	host_input_push (HostEncoderRight, false);	break;
		case ControlS1:			host_input_shortcut (1);			break;
		case ControlS2:			host_input_shortcut (2);			break;
		case ControlS3:			host_input_shortcut (3);			break;
		case ControlS4:			host_input_shortcut (4);			break;
		default:							break;
		}
	}

	pFinger->nPointer = -1;
	m_bPressed[Control] = false;
	for (const TFinger &Finger : m_Finger)
	{
		if (Finger.nPointer >= 0 && Finger.Control == Control)
		{
			m_bPressed[Control] = true;
		}
	}
	m_bDirty = true;
}

void CHostControls::Tick (void)
{
	uint32_t nNow = millis ();
	for (TFinger &Finger : m_Finger)
	{
		if (   Finger.nPointer < 0 || Finger.bMoved || Finger.bLongDone
		    || nNow - Finger.nDownMs < LongPushMs
		    || (Finger.Control != ControlEncoderLeft && Finger.Control != ControlEncoderRight))
		{
			continue;
		}

		Finger.bLongDone = true;
		host_input_push (Finger.Control == ControlEncoderLeft ? HostEncoderLeft : HostEncoderRight, true);
	}

	THostStatus Status = host_status_get ();
	if (m_bEnabled && Status != m_Status)
	{
		m_Status = Status;
		m_bDirty = true;
	}
}

void CHostControls::FillRect (uint16_t *pPixels, int nStride, const TRect &Rect, uint16_t usColor)
{
	for (int y = Rect.y; y < Rect.y + Rect.h; y++)
	{
		if (y < 0 || y >= m_nBufferHeight)
		{
			continue;
		}
		uint16_t *pRow = pPixels + y * nStride;
		for (int x = Rect.x; x < Rect.x + Rect.w; x++)
		{
			if (x >= 0 && x < m_nBufferWidth)
			{
				pRow[x] = usColor;
			}
		}
	}
}

void CHostControls::DrawText (uint16_t *pPixels, int nStride, int x, int y, const char *pText, uint16_t usColor,
				  const TNativeFont &Font)
{
	for (; *pText; pText++, x += Font.nWidth)
	{
		const uint32_t *pGlyph = Font.Glyph (*pText);
		if (!pGlyph)
		{
			continue;
		}
		for (int nRow = 0; nRow < Font.nHeight; nRow++)
		{
			int py = y + nRow;
			if (py < 0 || py >= m_nBufferHeight)
			{
				continue;
			}
			for (int nCol = 0; nCol < Font.nWidth; nCol++)
			{
				int px = x + nCol;
				if (   px >= 0 && px < m_nBufferWidth
				    && (pGlyph[nRow] >> (Font.nWidth - 1 - nCol)) & 1)
				{
					pPixels[py * nStride + px] = usColor;
				}
			}
		}
	}
}

void CHostControls::Describe (char *pBuffer, unsigned nSize) const
{
	static const char *const Names[ControlCount] = {"L", "R", "S1", "S2", "S3", "S4"};

	snprintf (pBuffer, nSize, "%s", m_bEnabled ? "" : "off");
	for (int i = 0; m_bEnabled && i < ControlCount; i++)
	{
		size_t nLength = strlen (pBuffer);
		snprintf (pBuffer + nLength, nSize - nLength, "%s%s %d,%d,%d,%d", i ? " " : "", Names[i],
			  m_Rect[i].x, m_Rect[i].y, m_Rect[i].w, m_Rect[i].h);
	}
}

void CHostControls::Draw (uint16_t *pPixels, int nStride, int nHeight)
{
	m_bDirty = false;

	// the margins
	TRect Left = {0, 0, m_nCanvasX, nHeight};
	TRect Right = {m_nCanvasX + m_nCanvasWidth, 0, m_nBufferWidth - m_nCanvasX - m_nCanvasWidth, nHeight};
	FillRect (pPixels, nStride, Left, ColorBackground);
	FillRect (pPixels, nStride, Right, ColorBackground);
	if (!m_bEnabled)
	{
		return;
	}

	static const char *const Labels[ControlCount] = {"", "", "S1", "S2", "S3", "S4"};
	for (int i = 0; i < ControlCount; i++)
	{
		const TRect &Rect = m_Rect[i];
		FillRect (pPixels, nStride, Rect, m_bPressed[i] ? ColorPressed : ColorControl);

		if (i == ControlEncoderLeft || i == ControlEncoderRight)
		{
			// ridges that move with the finger
			int nOffset = ((m_nScroll[i] % 16) + 16) % 16;
			for (int y = Rect.y + nOffset; y < Rect.y + Rect.h; y += 16)
			{
				FillRect (pPixels, nStride, {Rect.x + 8, y, Rect.w - 16, 2}, ColorRidge);
			}
			continue;	// no label: the side tells the encoders apart
		}

		// the small font if the large one does not fit (narrow margins)
		const TNativeFont *pFont = &NativeFont2;
		if ((int) strlen (Labels[i]) * pFont->nWidth > Rect.w - 4)
		{
			pFont = &NativeFont1;
		}
		int nText = strlen (Labels[i]) * pFont->nWidth;
		DrawText (pPixels, nStride, Rect.x + (Rect.w - nText) / 2, Rect.y + (Rect.h - pFont->nHeight) / 2,
			  Labels[i], ColorLabel, *pFont);
	}

	DrawStatus (pPixels, nStride);
}

// left: "DSP 34%" (coloured by the load), "XRUN" after a dropout; right: the
// battery "63%" ("+": charging; red when low), or "52C" without a battery
void CHostControls::DrawStatus (uint16_t *pPixels, int nStride)
{
	char Text[2][16] = {"", ""};
	uint16_t Color[2] = {ColorLabel, ColorLabel};
	if (m_Status.bDropout)
	{
		strcpy (Text[0], "XRUN");
		Color[0] = ColorAlarm;
	}
	else if (m_Status.nLoad >= 0)
	{
		snprintf (Text[0], sizeof Text[0], "DSP %d%%", m_Status.nLoad);
		Color[0] = LoadColor (m_Status.nLoad);
	}
	if (m_Status.nBattery >= 0)
	{
		snprintf (Text[1], sizeof Text[1], "%s%d%%", m_Status.bCharging ? "+" : "", m_Status.nBattery);
		if (m_Status.nBattery <= LowBattery && !m_Status.bCharging)
		{
			Color[1] = ColorAlarm;
		}
	}
	else if (m_Status.nTemperature >= 0)
	{
		snprintf (Text[1], sizeof Text[1], "%dC", m_Status.nTemperature);
	}

	// one font for both sides: the large one if both fit
	const TNativeFont *pFont = &NativeFont2;
	for (int i = 0; i < 2; i++)
	{
		if ((int) strlen (Text[i]) * pFont->nWidth > m_StatusRect[i].w)
		{
			pFont = &NativeFont1;
		}
	}
	// narrow margins: the load without "DSP "
	if ((int) strlen (Text[0]) * pFont->nWidth > m_StatusRect[0].w && !strncmp (Text[0], "DSP ", 4))
	{
		memmove (Text[0], Text[0] + 4, strlen (Text[0] + 4) + 1);
	}

	for (int i = 0; i < 2; i++)
	{
		const TRect &Rect = m_StatusRect[i];
		int nText = strlen (Text[i]) * pFont->nWidth;
		DrawText (pPixels, nStride, Rect.x + (Rect.w - nText) / 2, Rect.y + (Rect.h - pFont->nHeight) / 2,
			  Text[i], Color[i], *pFont);
	}
}
