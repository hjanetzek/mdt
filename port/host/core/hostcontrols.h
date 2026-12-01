//
// hostcontrols.h
//
// On-screen controls in the margins beside the canvas (host builds with a
// touch screen: Android, the SDL window with --controls): the Zynthian V4's
// encoders and S1..S4, carried out by MDT's virtual input (host_input_*(),
// core/hostapp.h), and the device's status above them (hoststatus.h): the
// DSP load on the left (XRUN after a dropout), the battery on the right (the
// CPU temperature without one).
//  - left margin: the left encoder (drag up = clockwise, as PageUp on the
//    desktop), S1, S2; right margin: the right encoder (drag down =
//    clockwise, as the Down key: the selection follows the finger), S3, S4
//  - an encoder strip: drag = turn (a detent per DetentPixels), tap = push,
//    held still for LongPushMs = long push
// Coordinates are buffer pixels: the front end's buffer, the window's aspect
// ratio with the canvas centred in it (GetBufferSize()), scaled to the window
// (android/androidwindow.cpp, linux/hostwindow.cpp). Pointers (fingers, the
// mouse) are numbered by the front end, >= 0.
//
#ifndef _hostcontrols_h
#define _hostcontrols_h

#include <stdint.h>
#include "hoststatus.h"

// the right encoder's "up" (strip, keys, wheel) means more: a vertical bar's
// value is being changed (e.g. the mixer); else down is clockwise
bool host_up_is_more (void);

class CHostControls
{
public:
	static const int MinMargin = 48;	// buffer pixels for the controls

	// the buffer for a window: its aspect ratio, the canvas at its size in it,
	// at least as wide as the canvas and the controls beside it (narrower
	// windows, e.g. 16:9 or 4:3, get a taller buffer: the canvas shrinks)
	static void GetBufferSize (int nWindowWidth, int nWindowHeight, int nCanvasWidth, int nCanvasHeight,
				   int *pBufferWidth, int *pBufferHeight);

	// the buffer and the canvas in it; no controls if the margins are too narrow
	void Layout (int nBufferWidth, int nBufferHeight, int nCanvasX, int nCanvasWidth);

	// draws the margins (all of the buffer outside the canvas)
	void Draw (uint16_t *pPixels, int nStride, int nHeight);

	// a pointer (finger) went down, moved or up; Down returns false if it is
	// not on a control (then it belongs to the canvas)
	bool Down (int nPointer, int x, int y);
	void Move (int nPointer, int x, int y);
	void Up (int nPointer);

	// long pushes of a finger held still, the status; from the main loop
	void Tick (void);

	// test aid: "off" or the controls' rectangles, e.g. "L 6,6,68,196 R ..."
	void Describe (char *pBuffer, unsigned nSize) const;

	// something to redraw
	bool IsDirty (void) const	{ return m_bDirty; }

private:
	enum TControl { ControlNone = -1, ControlEncoderLeft, ControlEncoderRight,
			ControlS1, ControlS2, ControlS3, ControlS4, ControlCount };

	struct TRect { int x, y, w, h; bool Contains (int px, int py) const
		{ return px >= x && px < x + w && py >= y && py < y + h; } };

	struct TFinger
	{
		int nPointer = -1;		// -1: free
		TControl Control;
		int nStartY, nStepY;		// buffer pixels
		uint32_t nDownMs;
		bool bMoved, bLongDone;
	};

	TControl Find (int x, int y) const;
	TFinger *GetFinger (int nPointer);
	void FillRect (uint16_t *pPixels, int nStride, const TRect &Rect, uint16_t usColor);
	void DrawText (uint16_t *pPixels, int nStride, int x, int y, const char *pText, uint16_t usColor,
		       const struct TNativeFont &Font);
	void DrawStatus (uint16_t *pPixels, int nStride);

private:
	bool m_bEnabled = false;
	int m_nBufferWidth = 0, m_nBufferHeight = 0;
	int m_nCanvasX = 0, m_nCanvasWidth = 0;
	TRect m_Rect[ControlCount];
	TRect m_StatusRect[2];			// above the encoder strips: left, right
	THostStatus m_Status;			// shown

	static const unsigned MaxFingers = 4;
	TFinger m_Finger[MaxFingers];
	bool m_bPressed[ControlCount] = {};
	int m_nScroll[2] = {};			// encoder ridges' offset (feedback)

	volatile bool m_bDirty = true;
};

#endif
