//
// hostcompat.h
//
// Included first in every file of the Linux host build (-include): what
// newlib on the Teensy and on Circle has and glibc lacks or declares
// differently.
//
#ifndef _hostcompat_h
#define _hostcompat_h

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

// newlib's itoa() and utoa()
static inline char *host_xtoa (unsigned long nValue, char *pBuffer, int nRadix, int bNegative)
{
	char Digits[sizeof (unsigned long) * 8 + 1];
	int n = 0;
	do
	{
		unsigned d = nValue % nRadix;
		Digits[n++] = d < 10 ? '0' + d : 'a' + d - 10;
		nValue /= nRadix;
	}
	while (nValue);

	char *p = pBuffer;
	if (bNegative)
	{
		*p++ = '-';
	}
	while (n)
	{
		*p++ = Digits[--n];
	}
	*p = '\0';

	return pBuffer;
}

static inline char *itoa (int nValue, char *pBuffer, int nRadix)
{
	if (nRadix == 10 && nValue < 0)
	{
		return host_xtoa (-(unsigned long) nValue, pBuffer, 10, 1);
	}

	return host_xtoa ((unsigned) nValue, pBuffer, nRadix, 0);
}

static inline char *utoa (unsigned nValue, char *pBuffer, int nRadix)
{
	return host_xtoa (nValue, pBuffer, nRadix, 0);
}

#ifdef __cplusplus
}
#endif

// MicroDexed-touch defines its own basename(const char *), which clashes
// with glibc's C++ overloads (string.h is already included above)
#define basename mdt_basename

#endif
