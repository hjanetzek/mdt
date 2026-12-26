//
// hostplatform.cpp
//
// The subset of Circle's API the shared port code uses (see shim/circle/),
// for the host builds: the logger on stderr, threads as "cores".
//
#include <circle/logger.h>
#include <circle/multicore.h>
#include <mutex>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>
#include <string.h>

// ---- CLogger -------------------------------------------------------------------

static const char *const Severity[] = {"!", "E", "W", "N", "D"};

void CLogger::Write (const char *pSource, TLogSeverity nSeverity, const char *pMessage, ...)
{
	static std::mutex Lock;

	timespec Now;
	clock_gettime (CLOCK_MONOTONIC, &Now);

	va_list Args;
	va_start (Args, pMessage);

	std::lock_guard<std::mutex> Guard (Lock);
	fprintf (stderr, "%5ld.%03ld %s %s: ", (long) Now.tv_sec % 100000, Now.tv_nsec / 1000000,
		 Severity[nSeverity], pSource);
	vfprintf (stderr, pMessage, Args);
	fputc ('\n', stderr);

	va_end (Args);
}

CLogger *CLogger::Get (void)
{
	static CLogger Logger;

	return &Logger;
}

// ---- CMultiCoreSupport -----------------------------------------------------------

static thread_local unsigned s_nThisCore = 0;

unsigned CMultiCoreSupport::ThisCore (void)
{
	return s_nThisCore;
}

void CMultiCoreSupport::SetThisCore (unsigned nCore)
{
	s_nThisCore = nCore;
}

// ---- newlib ---------------------------------------------------------------------

// used by dtostrf() (teensycore/nonstd.c): the digits of fValue rounded to
// nDigits decimals, like glibc's fcvt() (which bionic does not have),
// including its results for zero
extern "C" char *fcvtf (float fValue, int nDigits, int *pDecimalPoint, int *pSign)
{
	static char Buffer[400];
	char Text[400];

	double fAbs = fabs ((double) fValue);
	*pSign = signbit (fValue) != 0;
	if (nDigits < 0)
	{
		nDigits = 0;
	}
	snprintf (Text, sizeof Text, "%.*f", nDigits, fAbs);

	const char *pDot = strchr (Text, '.');
	int nInteger = pDot ? (int) (pDot - Text) : (int) strlen (Text);
	char *p = Buffer;
	for (const char *q = Text; *q; q++)
	{
		if (*q != '.')
		{
			*p++ = *q;
		}
	}
	*p = '\0';

	const char *pFirst = Buffer;
	while (*pFirst == '0')
	{
		pFirst++;
	}
	if (*pFirst == '\0')		// all zero
	{
		if (fAbs == 0 || nDigits == 0)
		{
			*pDecimalPoint = nInteger;

			return Buffer;
		}

		*pDecimalPoint = -nDigits;
		Buffer[0] = '\0';

		return Buffer;
	}

	*pDecimalPoint = nInteger - (int) (pFirst - Buffer);
	memmove (Buffer, pFirst, strlen (pFirst) + 1);

	return Buffer;
}

// the device's name for MDT's audio benchmark list (at most 31 characters,
// upper case as its other entries): the device tree's model (ARM boards and
// phones), else the DMI product name (PCs), else the host name; on Android the
// phone's model
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif
#include <unistd.h>
#include <ctype.h>

static bool ReadLine (const char *pPath, char *pBuffer, size_t nSize)
{
	FILE *pFile = fopen (pPath, "r");
	if (pFile == nullptr)
	{
		return false;
	}
	size_t n = fread (pBuffer, 1, nSize - 1, pFile);
	fclose (pFile);
	pBuffer[n] = '\0';
	pBuffer[strcspn (pBuffer, "\n")] = '\0';	// the device tree's string ends with NUL
	while (n > 0 && isspace ((unsigned char) pBuffer[strlen (pBuffer) - 1]) && pBuffer[0])
	{
		pBuffer[strlen (pBuffer) - 1] = '\0';
		n--;
	}
	return pBuffer[0] != '\0' && strncmp (pBuffer, "To be filled", 12) != 0
	       && strcmp (pBuffer, "System Product Name") != 0 && strcmp (pBuffer, "Default string") != 0;
}

extern "C" const char *host_device_name (void)
{
	static char s_Name[32];
	if (s_Name[0] != '\0')
	{
		return s_Name;
	}
	char Buffer[128] = "";
	bool bFound = false;
#ifdef __ANDROID__
	char Value[PROP_VALUE_MAX] = "";
	if (__system_property_get ("ro.product.model", Value) > 0)
	{
		snprintf (Buffer, sizeof Buffer, "%s", Value);
		bFound = true;
	}
#endif
	if (!bFound)
	{
		bFound = ReadLine ("/proc/device-tree/model", Buffer, sizeof Buffer)
			 || ReadLine ("/sys/class/dmi/id/product_name", Buffer, sizeof Buffer)
			 || (gethostname (Buffer, sizeof Buffer - 1) == 0 && Buffer[0]);
	}
	if (!bFound)
	{
		snprintf (Buffer, sizeof Buffer, "%s", "LINUX");
	}
	size_t i = 0;
	for (; Buffer[i] != '\0' && i < sizeof s_Name - 1; i++)
	{
		s_Name[i] = (char) toupper ((unsigned char) Buffer[i]);
	}
	s_Name[i] = '\0';
	return s_Name;
}
