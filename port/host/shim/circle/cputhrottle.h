// circle/cputhrottle.h (Linux host build): no temperature sensor
#ifndef _circle_cputhrottle_h
#define _circle_cputhrottle_h
class CCPUThrottle
{
public:
	unsigned GetTemperature (void)		{ return 50; }
	static CCPUThrottle *Get (void)		{ return nullptr; }
};
#endif
