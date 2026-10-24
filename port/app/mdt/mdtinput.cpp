//
// mdtinput.cpp
//
#include "mdtinput.h"
#include <TeensyTimerTool.h>
#include <circle/logger.h>

static const char From[] = "mdtinput";

volatile int CMDTInput::s_nShortcut = 0;
CMDTInput *CMDTInput::s_pThis = nullptr;

static const unsigned PressPolls = 5;		// 5 ms low: pressed
static const unsigned ReleasePolls = 30;	// 30 ms high: released

// MicroDexed-touch "C" linkage hook (UI.cpp, lcdml_menu_control())
extern "C" int circle_take_shortcut (void)
{
	return CMDTInput::TakeShortcut ();
}

CMDTInput::CMDTInput (CZynMCP23017 *pMCP)
:	m_pMCP (pMCP),
	m_usState (0xFFFF),
	m_bValid (FALSE),
	m_nReadErrors (0),
	m_Pins {
		// MicroDexed-touch config.h: ENC_L_PIN_A 32, ENC_L_PIN_B 31, BUT_L_PIN 30
		// (A and B crossed: MDT expects the other turning direction)
		{ 32, CZynMCP23017::Encoders[1].nB, nullptr },
		{ 31, CZynMCP23017::Encoders[1].nA, nullptr },
		{ 30, CZynMCP23017::Encoders[1].nSwitch, nullptr },
		// ENC_R_PIN_A 28, ENC_R_PIN_B 29, BUT_R_PIN 25
		{ 28, CZynMCP23017::Encoders[3].nB, nullptr },
		{ 29, CZynMCP23017::Encoders[3].nA, nullptr },
		{ 25, CZynMCP23017::Encoders[3].nSwitch, nullptr }
	},
	m_nLowCount {0, 0, 0, 0},
	m_nHighCount {ReleasePolls, ReleasePolls, ReleasePolls, ReleasePolls}
{
	s_pThis = this;
}

boolean CMDTInput::Initialize (void)
{
	if (!m_pMCP->Initialize ())
	{
		return FALSE;
	}

	u16 usState;
	if (m_pMCP->Read (&usState))
	{
		m_usState = usState;
		m_bValid = TRUE;
	}

	static const TArduinoPinHandler Handler =
	{
		PinMode, DigitalWrite, DigitalRead, nullptr, nullptr, AttachInterrupt
	};
	arduino_set_pin_handler (&Handler);

	arduino_timer_set_poll (Poll, this, 1000);

	return TRUE;
}

void CMDTInput::Poll (void *pParam)
{
	static_cast<CMDTInput *> (pParam)->Update ();
}

void CMDTInput::Update (void)
{
	u16 usState;
	if (!m_pMCP->Read (&usState))
	{
		m_nReadErrors++;

		return;
	}

	u16 usChanged = usState ^ m_usState;
	m_usState = usState;
	m_bValid = TRUE;

	// encoder and button pins: call each attached handler once
	void (*Called[NumPins]) (void);
	unsigned nCalled = 0;
	for (unsigned i = 0; i < NumPins; i++)
	{
		void (*pHandler) (void) = m_Pins[i].pHandler;
		if (   !pHandler
		    || !(usChanged & (1 << m_Pins[i].nBit)))
		{
			continue;
		}

		boolean bDone = FALSE;
		for (unsigned j = 0; j < nCalled; j++)
		{
			bDone |= Called[j] == pHandler;
		}

		if (!bDone)
		{
			Called[nCalled++] = pHandler;

			audio_lock_set (AUDIO_LOCK_ISR);	// like a Teensy ISR
			(*pHandler) ();
			audio_lock_clear (AUDIO_LOCK_ISR);
		}
	}

	// S1..S4
	for (unsigned i = 0; i < 4; i++)
	{
		if (usState & (1 << CZynMCP23017::Switches[i]))
		{
			m_nLowCount[i] = 0;
			if (m_nHighCount[i] < ReleasePolls)
			{
				m_nHighCount[i]++;
			}
		}
		else if (m_nHighCount[i] >= ReleasePolls)
		{
			if (++m_nLowCount[i] >= PressPolls)
			{
				m_nHighCount[i] = 0;	// wait for the release
				__atomic_store_n (&s_nShortcut, (int) i + 1, __ATOMIC_RELEASE);
			}
		}
	}
}

int CMDTInput::TakeShortcut (void)
{
	return __atomic_exchange_n (&s_nShortcut, 0, __ATOMIC_ACQUIRE);
}

int CMDTInput::FindPin (uint8_t ucPin) const
{
	for (unsigned i = 0; i < NumPins; i++)
	{
		if (m_Pins[i].ucTeensyPin == ucPin)
		{
			return i;
		}
	}

	return -1;
}

uint8_t CMDTInput::DigitalRead (uint8_t pin)
{
	int i = s_pThis->FindPin (pin);
	if (i < 0)
	{
		return HIGH;		// unconnected, pull-up
	}

	return (s_pThis->m_usState >> s_pThis->m_Pins[i].nBit) & 1 ? HIGH : LOW;
}

void CMDTInput::AttachInterrupt (uint8_t pin, void (*function) (void), int mode)
{
	int i = s_pThis->FindPin (pin);
	if (i < 0)
	{
		CLogger::Get ()->Write (From, LogDebug, "attachInterrupt(%u) ignored", pin);

		return;
	}

	s_pThis->m_Pins[i].pHandler = function;
}
