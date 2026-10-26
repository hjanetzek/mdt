//
// hostplatform.cpp
//
// The subset of Circle's API the shared port code uses (see shim/circle/),
// for the Linux host build: the logger on stderr, threads as "cores".
//
#include <circle/logger.h>
#include <circle/multicore.h>
#include <mutex>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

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

// used by dtostrf() (teensycore/nonstd.c); glibc has the double version
extern "C" char *fcvtf (float fValue, int nDigits, int *pDecimalPoint, int *pSign)
{
	return fcvt (fValue, nDigits, pDecimalPoint, pSign);
}
