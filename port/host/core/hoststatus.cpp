//
// hoststatus.cpp
//
#include "hoststatus.h"
#include "hostapp.h"
#include "hostaudio.h"
#include <Arduino.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <mutex>
#include <thread>
#include <pthread.h>
#include <time.h>
#include <string>
#include <vector>

static const unsigned LoadMs = 200;
static const unsigned TemperatureMs = 2000;
static const unsigned BatteryMs = 15000;
static const unsigned DropoutShowMs = 1000;
static const unsigned BatteryAverage = 4;	// readings (the S3's capacity is a noisy estimate)

static THostStatus s_Status;
static std::mutex s_StatusMutex;

static std::string SysfsRoot (void)
{
	const char *pRoot = getenv ("MDT_SYSFS");
	return pRoot && *pRoot ? pRoot : "/sys";
}

// a sysfs file's first line, without the newline; false if unreadable
static bool ReadLine (const std::string &Path, char *pBuffer, size_t nSize)
{
	FILE *pFile = fopen (Path.c_str (), "r");
	if (!pFile)
	{
		return false;
	}
	bool bOK = fgets (pBuffer, nSize, pFile) != nullptr;
	fclose (pFile);
	if (bOK)
	{
		pBuffer[strcspn (pBuffer, "\n")] = '\0';
	}

	return bOK;
}

static bool ReadInt (const std::string &Path, long *pValue)
{
	char Buffer[32];
	if (!ReadLine (Path, Buffer, sizeof Buffer))
	{
		return false;
	}
	char *pEnd;
	*pValue = strtol (Buffer, &pEnd, 10);

	return pEnd != Buffer;
}

static std::vector<std::string> List (const std::string &Dir)
{
	std::vector<std::string> Names;
	DIR *pDir = opendir (Dir.c_str ());
	if (pDir)
	{
		while (const dirent *pEntry = readdir (pDir))
		{
			if (pEntry->d_name[0] != '.')
			{
				Names.push_back (pEntry->d_name);
			}
		}
		closedir (pDir);
	}

	return Names;
}

// ---- CPU temperature ----

// the thermal zones of the CPU: type cpu* (the phones: cpu0_thermal,
// cpu1_thermal, cpu_thermal), x86_pkg_temp (a PC); without one the hwmon
// sensors of PC CPUs (k10temp, coretemp); found once
static const std::vector<std::string> &CPUZones (void)
{
	static std::vector<std::string> s_Zones;
	static std::once_flag s_Once;
	std::call_once (s_Once, []
	{
		std::string Dir = SysfsRoot () + "/class/thermal";
		for (const std::string &Name : List (Dir))
		{
			char Type[64];
			if (   Name.compare (0, 12, "thermal_zone") == 0
			    && ReadLine (Dir + "/" + Name + "/type", Type, sizeof Type)
			    && (strncasecmp (Type, "cpu", 3) == 0 || strcmp (Type, "x86_pkg_temp") == 0))
			{
				s_Zones.push_back (Dir + "/" + Name + "/temp");
			}
		}
		if (!s_Zones.empty ())
		{
			return;
		}
		Dir = SysfsRoot () + "/class/hwmon";
		for (const std::string &Name : List (Dir))
		{
			char Sensor[64];
			if (   ReadLine (Dir + "/" + Name + "/name", Sensor, sizeof Sensor)
			    && (strcmp (Sensor, "k10temp") == 0 || strcmp (Sensor, "coretemp") == 0))
			{
				s_Zones.push_back (Dir + "/" + Name + "/temp1_input");
			}
		}
	});

	return s_Zones;
}

int host_cpu_temperature (void)
{
	static std::mutex s_Mutex;
	static unsigned s_nReadMs;
	static bool s_bRead;
	static int s_nTemperature = -1;

	std::lock_guard<std::mutex> Lock (s_Mutex);
	unsigned nNow = millis ();
	if (!s_bRead || nNow - s_nReadMs >= 1000)
	{
		s_bRead = true;
		s_nReadMs = nNow;
		long nMax = -1;
		for (const std::string &Zone : CPUZones ())
		{
			long nMilli;
			if (ReadInt (Zone, &nMilli) && nMilli / 1000 > nMax)
			{
				nMax = nMilli / 1000;
			}
		}
		s_nTemperature = (int) nMax;
	}

	return s_nTemperature;
}

// ---- battery ----

// the battery (capacity %, -1: none) and whether it charges or a charger is
// online; the supplies are listed again each read (a charger comes and goes)
static int ReadBattery (bool *pCharging)
{
	std::string Dir = SysfsRoot () + "/class/power_supply";
	int nCapacity = -1;
	bool bCharging = false, bCharger = false;
	for (const std::string &Name : List (Dir))
	{
		std::string Supply = Dir + "/" + Name + "/";
		char Type[32], Buffer[32];
		if (!ReadLine (Supply + "type", Type, sizeof Type))
		{
			continue;
		}
		if (strcmp (Type, "Battery") == 0)
		{
			long nValue;
			// a peripheral's (a pen's, a keyboard's) has scope Device
			if (   nCapacity >= 0
			    || (ReadLine (Supply + "scope", Buffer, sizeof Buffer) && strcmp (Buffer, "Device") == 0)
			    || !ReadInt (Supply + "capacity", &nValue))
			{
				continue;
			}
			nCapacity = nValue < 0 ? 0 : nValue > 100 ? 100 : (int) nValue;
			bCharging =    ReadLine (Supply + "status", Buffer, sizeof Buffer)
				    && strcmp (Buffer, "Charging") == 0;
		}
		else if (strcmp (Type, "USB") == 0 || strcmp (Type, "Mains") == 0)
		{
			long nOnline;
			bCharger |= ReadInt (Supply + "online", &nOnline) && nOnline == 1;
		}
	}

	*pCharging = nCapacity >= 0 && (bCharging || bCharger);

	return nCapacity;
}

// ---- the status ----

bool operator!= (const THostStatus &A, const THostStatus &B)
{
	return    A.nLoad != B.nLoad || A.bDropout != B.bDropout || A.nBattery != B.nBattery
	       || A.bCharging != B.bCharging || A.nTemperature != B.nTemperature;
}

static void Poll (unsigned nNow, THostStatus &Status)
{
	static bool s_bStarted;
	static unsigned s_nTemperatureMs, s_nBatteryMs, s_nDropoutMs;
	static unsigned s_nDropouts;
	static int s_Battery[BatteryAverage], s_nBatteryReadings;

	CHostAudio *pAudio = host_app_audio ();
	float fLoad = pAudio->TakeLoad ();
	Status.nLoad = fLoad < 0 ? -1 : (int) (fLoad + 0.5f);

	unsigned nDropouts = CHostAudio::GetXRuns () + pAudio->GetSkipped ();
	if (s_bStarted && nDropouts != s_nDropouts)
	{
		s_nDropoutMs = nNow;
		Status.bDropout = true;
	}
	s_nDropouts = nDropouts;
	if (Status.bDropout && nNow - s_nDropoutMs >= DropoutShowMs)
	{
		Status.bDropout = false;
	}

	if (!s_bStarted || nNow - s_nTemperatureMs >= TemperatureMs)
	{
		s_nTemperatureMs = nNow;
		Status.nTemperature = host_cpu_temperature ();
	}

	if (!s_bStarted || nNow - s_nBatteryMs >= BatteryMs)
	{
		s_nBatteryMs = nNow;
		bool bCharging;
		int nCapacity = ReadBattery (&bCharging);
		if (nCapacity < 0)
		{
			s_nBatteryReadings = 0;
			Status.nBattery = -1;
			Status.bCharging = false;
		}
		else
		{
			// the mean of the last readings (a charger plugged in or out
			// starts it afresh: the estimate jumps with the current)
			if (bCharging != Status.bCharging)
			{
				s_nBatteryReadings = 0;
			}
			s_Battery[s_nBatteryReadings++ % BatteryAverage] = nCapacity;
			int nCount = s_nBatteryReadings < (int) BatteryAverage ? s_nBatteryReadings : BatteryAverage;
			int nSum = 0;
			for (int i = 0; i < nCount; i++)
			{
				nSum += s_Battery[i];
			}
			Status.nBattery = (nSum + nCount / 2) / nCount;
			Status.bCharging = bCharging;
		}
	}

	s_bStarted = true;
}

void host_status_start (void)
{
	std::thread ([]
	{
		pthread_setname_np (pthread_self (), "mdt-status");

		THostStatus Status;
		while (true)
		{
			Poll (millis (), Status);
			{
				std::lock_guard<std::mutex> Lock (s_StatusMutex);
				s_Status = Status;
			}
			const timespec Delay = {0, LoadMs * 1000000L};
			nanosleep (&Delay, nullptr);
		}
	}).detach ();
}

THostStatus host_status_get (void)
{
	std::lock_guard<std::mutex> Lock (s_StatusMutex);
	return s_Status;
}

void host_status_describe (char *pBuffer, unsigned nSize)
{
	THostStatus Status = host_status_get ();
	snprintf (pBuffer, nSize, "load=%d dropout=%d battery=%d charging=%d temp=%d",
		  Status.nLoad, Status.bDropout, Status.nBattery, Status.bCharging, Status.nTemperature);
}
