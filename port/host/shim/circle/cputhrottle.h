// circle/cputhrottle.h (host builds): the CPU temperature from sysfs
// (core/hoststatus.cpp; 50 without a sensor), for tempmonGetTemp()
#ifndef _circle_cputhrottle_h
#define _circle_cputhrottle_h
int host_cpu_temperature (void);
class CCPUThrottle
{
public:
	unsigned GetTemperature (void)
	{
		int nTemperature = host_cpu_temperature ();
		return nTemperature >= 0 ? nTemperature : 50;
	}
	static CCPUThrottle *Get (void)		{ static CCPUThrottle s_Instance; return &s_Instance; }
};
#endif
