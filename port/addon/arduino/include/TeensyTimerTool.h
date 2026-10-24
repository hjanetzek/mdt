//
// TeensyTimerTool.h
//
// The TeensyTimerTool API used by MicroDexed-touch (PeriodicTimer,
// OneShotTimer) on Circle. All timers, whatever hardware they name, are
// served by one timer core (arduino_timer_run()), which polls the 54 MHz
// ARM counter. Callbacks run there like interrupt handlers do on the Teensy:
// they hold the audio lock (AUDIO_LOCK_ISR), so __disable_irq() and
// AudioNoInterrupts() keep them out as on the Teensy.
// Difference: a callback can not preempt the audio update, it waits until
// the update of the current block is done.
//
#ifndef _arduino_TeensyTimerTool_h
#define _arduino_TeensyTimerTool_h

#include <stdint.h>
#include <chrono>
#include <functional>
#include <type_traits>

namespace TeensyTimerTool
{
	using namespace std::chrono_literals;

	using callback_t = std::function<void (void)>;

	enum TimerGenerator
	{
		TCK, TCK32, TCK64, TCK_RTC,
		GPT1, GPT2, PIT, TMR1, TMR2, TMR3, TMR4,
		FTM0, FTM1, FTM2, FTM3, FTM4
	};

	enum class errorCode
	{
		OK = 0,
		periodOverflow = 1,
		wrongType = 2,
		notInitialized = 3,
		noFreeModule = 4,
		noFreeChannel = 5
	};

	// periods: microseconds as a number, or a std::chrono duration
	template <typename T>
	inline double toMicroseconds (T period, typename std::enable_if<std::is_arithmetic<T>::value>::type * = 0)
	{
		return (double) period;
	}

	template <class Rep, class Period>
	inline double toMicroseconds (std::chrono::duration<Rep, Period> period)
	{
		return std::chrono::duration_cast<std::chrono::duration<double, std::micro>> (period).count ();
	}

	class BaseTimer
	{
	public:
		BaseTimer (TimerGenerator generator = TCK);
		~BaseTimer (void);

		errorCode start (void);
		errorCode stop (void);
		float getMaxPeriod (void) const		{ return 1e12f; }

	protected:
		errorCode doBegin (callback_t callback, double period_us, bool periodic, bool start);
		errorCode doSetPeriod (double period_us);
		errorCode doTrigger (double delay_us);

		unsigned m_nSlot;
	};

	class PeriodicTimer : public BaseTimer
	{
	public:
		PeriodicTimer (TimerGenerator generator = TCK) : BaseTimer (generator) {}

		template <typename T>
		errorCode begin (callback_t callback, T period, bool start = true)
		{
			return doBegin (callback, toMicroseconds (period), true, start);
		}

		template <typename T>
		errorCode setPeriod (T period)
		{
			return doSetPeriod (toMicroseconds (period));
		}

		template <typename T>
		errorCode setNextPeriod (T period)
		{
			return doSetPeriod (toMicroseconds (period));
		}
	};

	class OneShotTimer : public BaseTimer
	{
	public:
		OneShotTimer (TimerGenerator generator = TCK) : BaseTimer (generator) {}

		errorCode begin (callback_t callback)
		{
			return doBegin (callback, 0.0, false, false);
		}

		template <typename T>
		errorCode trigger (T delay)
		{
			return doTrigger (toMicroseconds (delay));
		}

		template <typename T>
		errorCode triggerDirect (T delay)
		{
			return doTrigger (toMicroseconds (delay));
		}
	};

	// software timers (TCK) are ticked by the timer core itself
	inline void tick (void) {}
}

// run the timer service on the calling core, never returns
void arduino_timer_run (void) __attribute__ ((noreturn));

// Circle: call pPoll every nIntervalUs on the timer core, not as an "ISR"
// (without the audio lock), e.g. to sample input hardware; set before
// arduino_timer_run() starts
void arduino_timer_set_poll (void (*pPoll) (void *pParam), void *pParam, unsigned nIntervalUs);

#endif
