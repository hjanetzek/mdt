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
#include <stdlib.h>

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

#ifdef MDT_HOST
// Linux host build: operator new of the shared libstdc++ calls malloc() from
// outside our objects, which --wrap=malloc does not reach
#include <new>

void *operator new (size_t nSize)
{
	void *p = __wrap_malloc (nSize ? nSize : 1);
	if (!p)
	{
		throw std::bad_alloc ();
	}

	return p;
}

void *operator new[] (size_t nSize)			{ return operator new (nSize); }
void *operator new (size_t nSize, const std::nothrow_t &) noexcept	{ return __wrap_malloc (nSize ? nSize : 1); }
void *operator new[] (size_t nSize, const std::nothrow_t &) noexcept	{ return __wrap_malloc (nSize ? nSize : 1); }
void operator delete (void *p) noexcept			{ free (p); }
void operator delete[] (void *p) noexcept		{ free (p); }
void operator delete (void *p, size_t) noexcept		{ free (p); }
void operator delete[] (void *p, size_t) noexcept	{ free (p); }
#endif
