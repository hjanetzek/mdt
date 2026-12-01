//
// hoststatus.h
//
// The device's status for the on-screen controls' margins (hostcontrols.cpp),
// as Zynthian shows it in its top bar: MDT's DSP load (its rendering time per
// block over the block's time, averaged), dropouts (JACK xruns, blocks
// rendered silent), the battery (sysfs power_supply: the first supply of type
// Battery that isn't a peripheral's, scope != Device; a charger online) and
// the CPU temperature (sysfs thermal zones of type cpu*, the hottest; on a
// PC the hwmon sensor k10temp or coretemp).
// Nothing is shown for what a device hasn't (no battery: the N2, a desktop).
//   MDT_SYSFS=DIR: sysfs read from DIR instead of /sys (test aid)
//
#ifndef _hoststatus_h
#define _hoststatus_h

struct THostStatus
{
	int nLoad = -1;			// %, -1: unknown (no audio yet)
	bool bDropout = false;		// a dropout in the last second
	int nBattery = -1;		// %, -1: no battery
	bool bCharging = false;		// charging, or a charger online
	int nTemperature = -1;		// CPU, degrees C, -1: no sensor
};

// a thread that reads the status (load: every 200 ms, temperature: 2 s,
// battery: 15 s); with the audio running (host_app_start())
void host_status_start (void);

THostStatus host_status_get (void);	// the last read (any thread)
bool operator!= (const THostStatus &A, const THostStatus &B);

// the CPU temperature (degrees C, -1: no sensor), at most one read per second;
// any thread (tempmonGetTemp(): MDT's System Info page)
int host_cpu_temperature (void);

// test aid "status": load=34 dropout=0 battery=63 charging=1 temp=52
void host_status_describe (char *pBuffer, unsigned nSize);

#endif
