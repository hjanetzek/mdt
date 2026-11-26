//
// memlock.h
//
// Locks MicroDexed-touch's memory, so the audio thread takes no page faults
// (major faults: code or tables evicted from the page cache; minor ones:
// first touches of buffers). MDT comes from the Teensy 4.1 (at most 16 MB
// PSRAM, here "PSRAM" is the heap, extmem_malloc()): its own memory is
// bounded, the libraries' (Mesa, LLVM: 100+ MB mapped) is not.
//
// When setup() has returned (the audio buffers, sample pools and delay lines
// are allocated), on the sketch's thread:
//  - with an unlimited RLIMIT_MEMLOCK (or CAP_IPC_LOCK, or a limit of at least
//    twice the mapped size + 256 MB): mlockall (MCL_CURRENT | MCL_FUTURE |
//    MCL_ONFAULT): the resident pages and every page touched later are locked,
//    untouched mappings stay unloaded; then MDT's own memory is populated
//    (madvise (MADV_POPULATE_READ / _WRITE), else mlock()): the binary's
//    segments (code, const tables, data, bss), the "PSRAM" allocations
//    and the audio threads' stacks
//  - else (e.g. 8 MB in a systemd session) or when mlockall() fails: mlock()
//    of MDT's own memory as far as the limit allows, in this order: the audio
//    threads' stacks, data and bss, code, const data, the "PSRAM"
//    allocations, the resident pages of the anonymous mappings made during
//    setup() (the sketch's heap)
// Later "PSRAM" allocations (>= 64 kB, e.g. samples) are populated and, in the
// second case, locked as the limit allows. Every audio thread prefaults
// (and in the second case locks) StackPrefault bytes of its stack when it
// renders first. The result goes to the log (VmLck, the resident locked
// size, what didn't fit and why).
//
#ifndef _memlock_h
#define _memlock_h

// in main(), before the audio output starts and before host_app_start()
// (false: --no-mlock, MDT_MLOCK=0: nothing is locked)
void host_memlock_enable (bool bEnable);

#endif
