/* Teensyduino Core Library
 * http://www.pjrc.com/teensy/
 * Copyright (c) 2017 PJRC.COM, LLC.
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * 1. The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * 2. If the Software is incorporated into a build system that allows
 * selection among a list of target devices, then similar target
 * devices manufactured by PJRC.COM must be included in the list of
 * target devices and selectable in the same manner.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS
 * BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
 * ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#ifndef AudioStream_h
#define AudioStream_h

#ifndef __ASSEMBLER__
#include <stdio.h>  // for NULL
#include <string.h> // for memcpy
#include <stdint.h>
#include "teensyaudio_platform.h"	// Circle port

#endif

// AUDIO_BLOCK_SAMPLES determines how many samples the audio library processes
// per update.  It may be reduced to achieve lower latency response to events,
// at the expense of higher interrupt and DMA setup overhead.
//
// Less than 32 may not work with some input & output objects.  Multiples of 16
// should be used, since some synthesis objects generate 16 samples per loop.
//
// Some parts of the audio library may have hard-coded dependency on 128 samples.
// Please report these on the forum with reproducible test cases.  The following
// audio classes are known to have problems with smaller block sizes:
//   AudioInputUSB, AudioOutputUSB, AudioPlaySdWav, AudioAnalyzeFFT256,
//   AudioAnalyzeFFT1024

#ifndef AUDIO_BLOCK_SAMPLES
#define AUDIO_BLOCK_SAMPLES  128
#endif

#ifndef AUDIO_SAMPLE_RATE_EXACT
#define AUDIO_SAMPLE_RATE_EXACT 44100.0f
#endif

#define AUDIO_SAMPLE_RATE AUDIO_SAMPLE_RATE_EXACT

#define noAUDIO_DEBUG_CLASS // disable this class by default

#ifndef __ASSEMBLER__
class AudioStream;
class AudioConnection;
#if defined(AUDIO_DEBUG_CLASS)
class AudioDebug;  // for testing only, never for public release
#endif // defined(AUDIO_DEBUG_CLASS)

typedef struct audio_block_struct {
	uint8_t  ref_count;
	uint8_t  reserved1;
	uint16_t memory_pool_index;
	int16_t  data[AUDIO_BLOCK_SAMPLES];
} audio_block_t;



class AudioConnection
{
public:
	AudioConnection();
	AudioConnection(AudioStream &source, AudioStream &destination)
		: AudioConnection() { connect(source,destination); }
	AudioConnection(AudioStream &source, unsigned char sourceOutput,
		AudioStream &destination, unsigned char destinationInput)
		: AudioConnection() { connect(source,sourceOutput, destination,destinationInput); }
	friend class AudioStream;
	~AudioConnection(); 
	int disconnect(void);
	int connect(void);
	int connect(AudioStream &source, AudioStream &destination) {return connect(source,0,destination,0);};
	int connect(AudioStream &source, unsigned char sourceOutput,
		AudioStream &destination, unsigned char destinationInput);
protected:
	AudioStream* src;	// can't use references as... 
	AudioStream* dst;	// ...they can't be re-assigned!
	unsigned char src_index;
	unsigned char dest_index;
	AudioConnection *next_dest; // linked list of connections from one source
	bool isConnected;
	// Circle port: a task-to-tail connection (the partition of the
	// multi-core rendering): while the next block's tasks are rendered during
	// this block's serial tail, transmit() puts their block here; update_all()
	// moves it into the destination's input after the tail
	bool to_tail;
	audio_block_t *pending;
	friend class CHostAudio;		// Linux host build (audioprof: the graph)
#if defined(AUDIO_DEBUG_CLASS)
	friend class AudioDebug;
#endif // defined(AUDIO_DEBUG_CLASS)
};


#define AudioMemory(num) ({ \
	static __attribute__((aligned(64))) audio_block_t data[num]; \
	AudioStream::initialize_memory(data, num); \
})

// Circle port: cpu_cycles are counter ticks >> AUDIO_CYCLES_SHIFT (see
// audio_cycle_counter()), 32 bits: the Teensy's 16 bits held 262 us of the
// host builds' 1 GHz counter (a heavy plugin's task on a Cortex-A7 is ms)
#define AUDIO_CYCLES_SHIFT 2
#define CYCLE_COUNTER_APPROX_PERCENT(n) (((float)((uint32_t)(n) << AUDIO_CYCLES_SHIFT) * 100.0f * (float)(AUDIO_SAMPLE_RATE_EXACT / AUDIO_BLOCK_SAMPLES)) / (float)audio_cycle_counter_hz())

#define AudioProcessorUsage() (CYCLE_COUNTER_APPROX_PERCENT(AudioStream::cpu_cycles_total))
#define AudioProcessorUsageMax() (CYCLE_COUNTER_APPROX_PERCENT(AudioStream::cpu_cycles_total_max))
#define AudioProcessorUsageMaxReset() (AudioStream::cpu_cycles_total_max = AudioStream::cpu_cycles_total)
#define AudioMemoryUsage() (AudioStream::memory_used)
#define AudioMemoryUsageMax() (AudioStream::memory_used_max)
#define AudioMemoryUsageMaxReset() (AudioStream::memory_used_max = AudioStream::memory_used)

class AudioStream
{
public:
	AudioStream(unsigned char ninput, audio_block_t **iqueue) :
		num_inputs(ninput), inputQueue(iqueue) {
			active = false;
			destination_list = NULL;
			for (int i=0; i < num_inputs; i++) {
				inputQueue[i] = NULL;
			}
			// Circle port: appended to the update list under the
			// audio lock; update_all() sorts it by data flow
			link_update();
			cpu_cycles = 0;
			cpu_cycles_max = 0;
			numConnections = 0;
			silence_since = 0;
			silence_tracked = false;
		}
	static void initialize_memory(audio_block_t *data, unsigned int num);
	float processorUsage(void) { return CYCLE_COUNTER_APPROX_PERCENT(cpu_cycles); }
	float processorUsageMax(void) { return CYCLE_COUNTER_APPROX_PERCENT(cpu_cycles_max); }
	void processorUsageMaxReset(void) { cpu_cycles_max = cpu_cycles; }
	bool isActive(void) { return active; }
	uint32_t cpu_cycles;
	uint32_t cpu_cycles_max;
	static uint32_t cpu_cycles_total;
	static uint32_t cpu_cycles_total_max;
	static uint16_t memory_used;
	static uint16_t memory_used_max;
protected:
	bool active;
	unsigned char num_inputs;
	static audio_block_t * allocate(void);
	static void release(audio_block_t * block);
	void transmit(audio_block_t *block, unsigned char index = 0);
	audio_block_t * receiveReadOnly(unsigned int index = 0);
	audio_block_t * receiveWritable(unsigned int index = 0);
	static bool update_setup(void);
	static void update_stop(void);
public:
	// Circle port: runs the graph update directly, called by the audio
	// device on the audio core (takes the audio lock itself)
	// more_follow: another block of the same device period follows at once
	// (host builds: Render() / RenderResampled() know it), so the next
	// block's tasks may be rendered during this block's serial tail
	// (parallel_overlap_set()); false: each block on its own (Circle)
	static void update_all(bool more_follow = false);
	// Circle port: the update list in data flow order (sources before
	// their destinations; feedback connections broken), re-sorted by
	// update_all() after connections changed; the caller holds the audio
	// lock. A scheduler that partitions the list (worker threads) checks
	// update_order_generation and reads update_level: 0 for objects
	// without inputs, else 1 + the highest level of the objects feeding
	// it (feedback connections excluded); objects of one level don't
	// feed each other.
	static void update_order(void);
	static void update_order_invalidate(void) { update_order_dirty = true; }	// sort again
	static uint32_t update_order_generation;	// +1 per sort
	static uint32_t update_order_sorts;		// sorts so far
	static uint32_t update_order_cycles;		// audio_cycle_counter() ticks of the last sort
	static uint32_t update_order_cycles_max;
	static uint16_t update_order_feedback;		// connections against the order (cycles)
	uint16_t update_level;
	// Circle port: multi-core rendering. After each sort the list is split
	// into tasks (an object joins the task of its inputs when they all come
	// from one task; a source starts a task) and the serial tail (objects
	// fed by several tasks, in feedback cycles, or not allowed in parallel,
	// and everything after them). update_all() renders the tasks on the
	// audio core and parallel_threads() - 1 helpers (the platform's
	// audio_workers_*()), longest first, then the tail in update order.
	// The caller of parallel_set() holds the audio lock (or the graph is
	// not running yet).
	static void parallel_set(unsigned threads);	// 1: off (the default); resets the statistics
	static unsigned parallel_threads(void);		// set: the audio core + helpers running
	static bool (*parallel_allowed)(AudioStream *object);	// NULL: every object
	static uint16_t parallel_tasks;			// the last partition: tasks
	static uint16_t parallel_serial;		// objects in the serial tail
	static uint32_t parallel_blocks;		// blocks rendered with helpers
	static uint32_t parallel_helped;		// work items the helpers rendered
	static uint16_t parallel_items;			// work items per block (tasks bundled)
	static uint64_t parallel_phase_ticks;		// audio_cycle_counter() in the parallel phases
	static uint64_t parallel_tail_ticks;		// in the serial tails
	// the worth gate: helpers only when at least US microseconds of the
	// block's tasks would leave the audio core (their last measured total
	// minus the largest task), else the block renders serially (default 30)
	static void parallel_gate_set(unsigned us);	// resets the statistics
	static unsigned parallel_gate(void);
	static uint32_t parallel_gated;			// blocks the gate kept serial (not in parallel_blocks)
	static uint32_t parallel_gate_opened;		// sorts that opened it
	static uint32_t parallel_fp_mode;		// the audio core's audio_fp_mode(), helpers use it
	static uint32_t parallel_fp_sets;		// times a helper's bits differed and were set
	// Circle port: the overlap (pipelining): with more_follow, the helpers
	// render the next block's tasks while the audio core runs this block's
	// tail; the outputs into the tail wait in AudioConnection::pending until
	// the tail is done. On by default; everything still happens inside one
	// update_all() under the audio lock. The caller of
	// parallel_overlap_set() holds the audio lock.
	static void parallel_overlap_set(bool on);
	static bool parallel_overlap(void);
	static bool parallel_prerendered(void);		// the next block's tasks are done
	static uint32_t parallel_overlap_blocks;	// blocks whose tasks were rendered during the tail before
	static uint64_t parallel_overlap_ticks;		// after those tails: the audio core finishing the next tasks
	// Circle port: voice parts (port/PER_VOICE_PLAN.md). An object that
	// heads a task (it has no inputs) may split its update(): begin_parts()
	// (on the audio core, after the block's events) returns k, then
	// update_part(p) for each p < k on any render thread, in any order and
	// at the same time, then join_parts() (the mix, the transmits), after
	// which the task's other objects run. k = 0: begin_parts() rendered the
	// block whole (the default calls update()), join_parts() finishes it.
	// MDT's AudioPluginSlot defines methods of these signatures (plain
	// methods on the Teensy, overriding here; AUDIO_PARTS_CHECK below);
	// parts_reversed(): its test aid "plugin split S reverse", the parts in
	// the order k-1..0 (the same output).
	virtual uint8_t begin_parts(void) { update(); return 0; }
	virtual void update_part(uint8_t p) { (void)p; }
	virtual void join_parts(void) {}
	virtual bool parts_reversed(void) { return false; }
	// a task whose head returned k > 1 is split into work items of its
	// parts and a join (the task's other objects, run by the thread that
	// finishes the last item). PARALLEL_AUTO (the default for both): the
	// task's measured wall times whole and split decide (fresh: re-measured
	// when its cost or k changes), the model (the measured hand-off per
	// item, the phase's bound) only picks the first try and the items; a
	// task longer than the must-split limit (default half a block) splits
	// regardless; items of at least the item factor (tenths, default 25) x
	// the hand-off. Fixed: split when the task's cost
	// minus its largest part is at least the split threshold (US
	// microseconds; 0: whenever k > 1); an item holds parts of about total
	// / (2 x threads), at least the item minimum (US; 0: one part per
	// item). Circle: at most as many items as threads. All reset the
	// statistics
	static const unsigned PARALLEL_AUTO = 0xFFFFFFFFu;
	static void parallel_split_set(unsigned us);
	static unsigned parallel_split(void);
	static void parallel_item_set(unsigned us);
	static unsigned parallel_item(void);
	static void parallel_item_factor_set(unsigned tenths);
	static unsigned parallel_item_factor(void);
	// the hand-off estimate in ns (0: phases whose helpers were asleep, 1:
	// spinning, 2: all, the one the decisions use), its samples, and the
	// last sort's item minimum (auto: factor x hand-off)
	static unsigned parallel_handoff_ns(unsigned which);
	static unsigned parallel_handoff_samples(unsigned which);
	static unsigned parallel_item_min_ns(void);
	static uint32_t parallel_split_decided[2];	// auto: per task and sort, [0] not split, [1] split
	static uint32_t parallel_split_flips;		// auto: decisions that changed
	static uint32_t parallel_split_probes;		// auto: trials (split to measure split against whole)
	static uint32_t parallel_split_musts;		// auto: sorts a task had to split (longer than the limit)
	static uint32_t parallel_split_refs;		// whole references taken while split
	// auto: a task whose whole cost exceeds US microseconds splits
	// regardless of the margins (PARALLEL_AUTO, the default: half a block's
	// period; 0: never); resets the statistics
	static void parallel_must_set(unsigned us);
	static unsigned parallel_must(void);
	// test aid: a helper spins US microseconds before each voice item it
	// claims (all: before every item, tasks too; a slow hand-off, e.g. a
	// Cortex-A7's, on a fast machine); resets the hand-off estimate
	static void parallel_handoff_delay_set(unsigned us, bool all = false);
	static unsigned parallel_handoff_delay(void);
	static bool parallel_handoff_delay_all(void);
	static uint16_t parallel_split_tasks;		// the last sort: tasks split
	static uint16_t parallel_split_items;		// their work items per block
	static uint32_t parallel_split_blocks;		// blocks (phases) with split tasks
	static uint32_t parallel_joins_helper;		// joins a helper ran
	static uint32_t parallel_joins_audio;		// joins the audio core ran
	static uint32_t parallel_joins_late;		// joins still open when the audio core had claimed all
	// diagnostics, on timed blocks (every block with
	// parallel_diagnostics_set(true)): a split task's wall time (its begin
	// to the end of its join, counter ticks), the ideal (begin + its longest
	// item + join: the difference is the hand-off), how many; a task with
	// parts not split, and a split one's unsplit reference (when its whole
	// time is stale, on a block with wall times, one item renders all its
	// parts): its wall time. [0]: phases whose helpers were asleep (the first of a
	// burst), [1]: spinning
	static uint64_t parallel_split_wall_ticks[2];
	static uint64_t parallel_split_ideal_ticks[2];
	static uint32_t parallel_split_timed[2];
	static uint64_t parallel_whole_wall_ticks[2];
	static uint32_t parallel_whole_timed[2];
	static void parallel_diagnostics_set(bool on);	// resets the statistics
	static void parallel_split_describe(char *text, unsigned size);	// each split task's costs
	int16_t update_task;				// the object's task, -1: the serial tail
	bool update_head;				// the first object of its task
	// Circle port: silence skipping for MDT's synths (AUDIO_SILENCE_SKIP,
	// the Teensy's pio_scripts/audio_silence_core.cpp): below
	friend void audio_transmit_silence(AudioStream &stream, unsigned char index);
	friend uint16_t audio_silent_updates(const AudioStream &stream);
	static uint32_t silence_updates;		// update_all() calls so far
protected:
	friend class AudioConnection;
	friend class CTeensyAudioDevice;	// Circle port
	friend class CHostAudio;		// Linux host build
#if defined(AUDIO_DEBUG_CLASS)
	friend class AudioDebug;
#endif // defined(AUDIO_DEBUG_CLASS)
	uint8_t numConnections;
private:
	static AudioConnection* unused; // linked list of unused but not destructed connections
	AudioConnection *destination_list;
	audio_block_t **inputQueue;
	static bool update_scheduled;
	virtual void update(void) = 0;
	static AudioStream *first_update; // for update_all
	AudioStream *next_update; // for update_all
	// Circle port: data flow order (AudioStream.cpp)
	void link_update(void);
	static void sort_update_list(void);
	static bool update_order_dirty;		// connections changed
	static uint32_t update_created;		// objects created so far
	uint32_t update_key;			// creation order: the order without data flow
	uint16_t sort_index;			// scratch of sort_update_list()
	uint32_t pre_stamp;			// the pre-render that rendered it (overlap)
	static uint32_t update_graph_changes;	// update_order() found connections changed
	static void parallel_partition(void);
	static void parallel_update(bool per_object, bool more_follow);
	static void parallel_publish(unsigned items);
	static void parallel_wait(void);
	static void parallel_deliver(void);
	static void update_object(AudioStream *p, bool per_object);
	static void update_head_object(AudioStream *p, bool per_object);
	static void parallel_run_task(unsigned task, bool per_object, uint32_t stamp);
	static void parallel_run_parts(unsigned item, bool per_object);
	static void parallel_join(unsigned split, unsigned thread, bool per_object, uint32_t stamp);
	static void parallel_begin_splits(bool per_object, uint32_t stamp);
	static void parallel_account(bool per_object, bool hot, bool prerender);
	static void update_serially(bool per_object, bool skip_prerendered);
	static void parallel_run_tasks(unsigned helper);	// the helpers' function
	static bool parallel_claim(unsigned thread);
	static void parallel_sort_after(bool per_object);
	static bool parallel_timing_wanted(void);
	static audio_block_t *memory_pool;
	static uint32_t memory_pool_available_mask[];
	static uint16_t memory_pool_first_mask;
	// silence skipping: silence_updates at the object's last non-silent
	// transmit(), kept once audio_silent_updates() asked for it (the
	// object's own update() writes and reads both: one render thread at a time)
	mutable uint32_t silence_since;
	mutable bool silence_tracked;
};

// Circle port: silence skipping for MDT's synths (AUDIO_SILENCE_SKIP, set by
// the port builds; on the Teensy pio_scripts/audio_silence.py patches the
// core). A synth that knows it is silent calls, from its update():
//   audio_transmit_silence(*this, index): output index is silent this
//     update. Here it transmits nothing: a missing block is silence (the
//     Teensy Audio convention, which MDT's engines and the port's effects
//     follow), no block, no ref_count, safe on any render thread.
//   audio_silent_updates(*this): the updates since the object's last
//     non-silent output (a block with a non-zero sample; updates without a
//     transmit count as silent), at most 0xFFFF. The first call starts the
//     count at 0 (the object's transmits are checked from then on).
void audio_transmit_silence(AudioStream &stream, unsigned char index);
uint16_t audio_silent_updates(const AudioStream &stream);

// Circle port: a port-side check that a class's voice part methods override
// AudioStream's (MDT declares them without "override", so a signature drift
// would silently hide them): AUDIO_PARTS_CHECK(AudioPluginSlot);
namespace audio_parts_check {
template <class A, class B> struct same { static const bool value = false; };
template <class A> struct same<A, A> { static const bool value = true; };
template <class C, class R, class... Args> R (*plain(R (C::*)(Args...)))(Args...);
}
#define AUDIO_PARTS_CHECK_ONE(T, f) \
	static_assert(audio_parts_check::same<decltype(audio_parts_check::plain(&T::f)), decltype(audio_parts_check::plain(&AudioStream::f))>::value, \
		      #T "::" #f " must have AudioStream::" #f "'s signature (voice parts)"); \
	static_assert(!audio_parts_check::same<decltype(&T::f), decltype(&AudioStream::f)>::value, \
		      #T " must define " #f " (voice parts)")
#define AUDIO_PARTS_CHECK(T) \
	AUDIO_PARTS_CHECK_ONE(T, begin_parts); AUDIO_PARTS_CHECK_ONE(T, update_part); \
	AUDIO_PARTS_CHECK_ONE(T, join_parts); AUDIO_PARTS_CHECK_ONE(T, parts_reversed)

#if defined(AUDIO_DEBUG_CLASS)
// This class aids debugging of the internal functionality of the
// AudioStream and AudioConnection classes, but is NOT intended
// for general users of the Audio library.
class AudioDebug
{
	public:
		// info on connections
		AudioStream* getSrc(AudioConnection& c) { return c.src;};
		AudioStream* getDst(AudioConnection& c) { return c.dst;};
		unsigned char getSrcN(AudioConnection& c) { return c.src_index;};
		unsigned char getDstN(AudioConnection& c) { return c.dest_index;};
		AudioConnection* getNext(AudioConnection& c) { return c.next_dest;};
		bool isConnected(AudioConnection& c) { return c.isConnected;};
		AudioConnection* unusedList() { return AudioStream::unused;};
		
		// info on streams
		AudioConnection* dstList(AudioStream& s) { return s.destination_list;};
		audio_block_t ** inqList(AudioStream& s) { return s.inputQueue;};
		uint8_t 	 	 getNumInputs(AudioStream& s) { return s.num_inputs;};
		AudioStream*     firstUpdate(AudioStream& s) { return s.first_update;};
		AudioStream* 	 nextUpdate(AudioStream& s) { return s.next_update;};
		uint8_t 	 	 getNumConnections(AudioStream& s) { return s.numConnections;};
		bool 	 	 	 isActive(AudioStream& s) { return s.active;};
		 
		
};
#endif // defined(AUDIO_DEBUG_CLASS)

#endif // __ASSEMBLER__
#endif // AudioStream_h
