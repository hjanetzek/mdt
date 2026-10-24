//
// zeromalloc.cpp
//
// MicroDexed-touch zeroes the whole heap at the start of setup() (allocate
// everything, memset, free), so that objects created later start zeroed,
// and some code relies on that (e.g. Braids renders before Init()). On
// Circle the heap is not given back that way, so instead every allocation
// is zeroed: link with "--wrap=malloc" (see app/mdt/Makefile).
//
#include <stddef.h>
#include <string.h>

extern "C" void *__real_malloc (size_t nSize);

extern "C" void *__wrap_malloc (size_t nSize)
{
	void *p = __real_malloc (nSize);
	if (p)
	{
		memset (p, 0, nSize);
	}

	return p;
}
