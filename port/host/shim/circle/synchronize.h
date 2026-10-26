// circle/synchronize.h (Linux host build)
#ifndef _circle_synchronize_h
#define _circle_synchronize_h
#include <circle/types.h>
#define DataMemBarrier()	__atomic_thread_fence (__ATOMIC_SEQ_CST)
#define DataSyncBarrier()	__atomic_thread_fence (__ATOMIC_SEQ_CST)
#endif
