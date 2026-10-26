//
// ffsystem_host.cpp
//
// FatFs OS dependent functions for the Linux host build (see Circle's
// addon/fatfs/ffsystem.cpp): volume mutexes, LFN buffers, timestamps.
//
#include <fatfs/ff.h>
#include <mutex>
#include <stdlib.h>
#include <time.h>

static std::recursive_mutex s_Mutex[FF_VOLUMES + 1];

extern "C" int ff_mutex_create (int vol)	{ return 1; }
extern "C" void ff_mutex_delete (int vol)	{}
extern "C" int ff_mutex_take (int vol)		{ s_Mutex[vol].lock (); return 1; }
extern "C" void ff_mutex_give (int vol)		{ s_Mutex[vol].unlock (); }

extern "C" void *ff_memalloc (UINT msize)	{ return malloc (msize); }
extern "C" void ff_memfree (void *mblock)	{ free (mblock); }

extern "C" DWORD get_fattime (void)
{
	time_t Now = time (nullptr);
	tm Local;
	localtime_r (&Now, &Local);

	return   (DWORD) (Local.tm_year - 80) << 25 | (DWORD) (Local.tm_mon + 1) << 21
	       | (DWORD) Local.tm_mday << 16 | (DWORD) Local.tm_hour << 11
	       | (DWORD) Local.tm_min << 5 | (DWORD) Local.tm_sec / 2;
}
