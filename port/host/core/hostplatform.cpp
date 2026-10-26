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
