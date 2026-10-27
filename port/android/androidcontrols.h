//
// androidcontrols.h
//
// On-screen controls in the margins beside the canvas (Android build): the
// Zynthian V4's encoders and S1..S4, carried out by MDT's virtual input
// (host_input_*(), core/hostapp.h).
//  - left margin: the left encoder (drag up = clockwise, as PageUp on the
//    desktop), S1, S2; right margin: the right encoder (drag down =
//    clockwise, as the Down key: the selection follows the finger), S3, S4
//  - an encoder strip: drag = turn (a detent per DetentPixels), tap = push,
//    held still for LongPushMs = long push
// Coordinates are buffer pixels (the window's buffer, see androidwindow.h).
//
#ifndef _androidcontrols_h
#define _androidcontrols_h

#include <stdint.h>

class CAndroidControls
{
public:
	static const int MinMargin = 48;	// buffer pixels for the controls

	// the buffer and the canvas in it; no controls if the margins are too narrow
	void Layout (int nBufferWidth, int nBufferHeight, int nCanvasX, int nCanvasWidth);

	// draws the margins (all of the buffer outside the canvas)
	void Draw (uint16_t *pPixels, int nStride, int nHeight);

	// a pointer (finger) went down, moved or up; Down returns false if it is
	// not on a control (then it belongs to the canvas)
	bool Down (int nPointer, int x, int y);
	void Move (int nPointer, int x, int y);
	void Up (int nPointer);

	// long pushes of a finger held still; from the main loop
	void Tick (void);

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

private:
	bool m_bEnabled = false;
	int m_nBufferWidth = 0, m_nBufferHeight = 0;
	int m_nCanvasX = 0, m_nCanvasWidth = 0;
	TRect m_Rect[ControlCount];

	static const unsigned MaxFingers = 4;
	TFinger m_Finger[MaxFingers];
	bool m_bPressed[ControlCount] = {};
	int m_nScroll[2] = {};			// encoder ridges' offset (feedback)

	volatile bool m_bDirty = true;
};

#endif
