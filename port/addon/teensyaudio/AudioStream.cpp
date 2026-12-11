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


#include <Arduino.h>
#include "AudioStream.h"

// Circle port: plenty of RAM, MicroDexed-touch uses far less than this
#define MAX_AUDIO_MEMORY (4 * 1024 * 1024)

#define NUM_MASKS  (((MAX_AUDIO_MEMORY / AUDIO_BLOCK_SAMPLES / 2) + 31) / 32)

audio_block_t * AudioStream::memory_pool;
uint32_t AudioStream::memory_pool_available_mask[NUM_MASKS];
uint16_t AudioStream::memory_pool_first_mask;

uint32_t AudioStream::cpu_cycles_total = 0;
uint32_t AudioStream::cpu_cycles_total_max = 0;
uint16_t AudioStream::memory_used = 0;
uint16_t AudioStream::memory_used_max = 0;
AudioConnection* AudioStream::unused = NULL; // linked list of unused but not destructed connections
uint32_t AudioStream::silence_updates = 0;
// Circle port: the next block's tasks render during this block's tail
// (multi-core rendering, the overlap): task-to-tail transmits wait in the
// connection. Written by the audio core while no task runs.
static bool parallel_pre_active = false;

// Set up the pool of audio data blocks
// placing them all onto the free list
void AudioStream::initialize_memory(audio_block_t *data, unsigned int num)
{
	unsigned int i;
	unsigned int maxnum = MAX_AUDIO_MEMORY / AUDIO_BLOCK_SAMPLES / 2;

	//Serial.println("AudioStream initialize_memory");
	//delay(10);
	if (num > maxnum) num = maxnum;
	__disable_irq();
	memory_pool = data;
	memory_pool_first_mask = 0;
	for (i=0; i < NUM_MASKS; i++) {
		memory_pool_available_mask[i] = 0;
	}
	for (i=0; i < num; i++) {
		memory_pool_available_mask[i >> 5] |= (1 << (i & 0x1F));
	}
	for (i=0; i < num; i++) {
		data[i].memory_pool_index = i;
	}
	// Circle port: the audio device always calls update_all()
	__enable_irq();
}

// Allocate 1 audio data block.  If successful
// the caller is the only owner of this new block
audio_block_t * AudioStream::allocate(void)
{
	uint32_t n, index, avail;
	uint32_t *p, *end;
	audio_block_t *block;
	uint32_t used;

	p = memory_pool_available_mask;
	end = p + NUM_MASKS;
	__disable_irq();
	index = memory_pool_first_mask;
	p += index;
	while (1) {
		if (p >= end) {
			__enable_irq();
			//Serial.println("alloc:null");
			return NULL;
		}
		avail = *p;
		if (avail) break;
		index++;
		p++;
	}
	n = __builtin_clz(avail);
	avail &= ~(0x80000000 >> n);
	*p = avail;
	if (!avail) index++;
	memory_pool_first_mask = index;
	used = memory_used + 1;
	memory_used = used;
	if (used > memory_used_max) memory_used_max = used;	// Circle port: under the lock (render threads)
	__enable_irq();
	index = p - memory_pool_available_mask;
	block = memory_pool + ((index << 5) + (31 - n));
	block->ref_count = 1;
	//Serial.print("alloc:");
	//Serial.println((uint32_t)block, HEX);
	return block;
}

// Release ownership of a data block.  If no
// other streams have ownership, the block is
// returned to the free pool
void AudioStream::release(audio_block_t *block)
{
	//if (block == NULL) return;
	uint32_t mask = (0x80000000 >> (31 - (block->memory_pool_index & 0x1F)));
	uint32_t index = block->memory_pool_index >> 5;

	__disable_irq();
	if (block->ref_count > 1) {
		block->ref_count--;
	} else {
		//Serial.print("reles:");
		//Serial.println((uint32_t)block, HEX);
		memory_pool_available_mask[index] |= mask;
		if (index < memory_pool_first_mask) memory_pool_first_mask = index;
		memory_used--;
	}
	__enable_irq();
}

// Transmit an audio data block
// to all streams that connect to an output.  The block
// becomes owned by all the recepients, but also is still
// owned by this object.  Normally, a block must be released
// by the caller after it's transmitted.  This allows the
// caller to transmit to same block to more than 1 output,
// and then release it once after all transmit calls.
void AudioStream::transmit(audio_block_t *block, unsigned char index)
{
	// Circle port: silence skipping (audio_silent_updates()), only for the
	// objects that asked
	if (silence_tracked) {
		const uint32_t *w = (const uint32_t *) block->data;
		uint32_t acc = 0;
		for (unsigned i = 0; i < AUDIO_BLOCK_SAMPLES / 2; i++) acc |= w[i];
		if (acc) silence_since = __atomic_load_n(&silence_updates, __ATOMIC_RELAXED);
	}
	for (AudioConnection *c = destination_list; c != NULL; c = c->next_dest) {
		if (c->src_index == index) {
			// Circle port: the next block's task renders during this
			// block's tail, which still reads the input: the block waits
			// in the connection (parallel_deliver())
			if (c->to_tail && __atomic_load_n(&parallel_pre_active, __ATOMIC_RELAXED)) {
				if (c->pending == NULL) {
					c->pending = block;
					block->ref_count++;
				}
				continue;
			}
			if (c->dst->inputQueue[c->dest_index] == NULL) {
				c->dst->inputQueue[c->dest_index] = block;
				block->ref_count++;
			}
		}
	}
}


// Circle port: silence skipping for MDT's synths (AudioStream.h). Both run
// in the object's update() (or its voice parts' begin / join), which one
// render thread runs at a time: the object's fields need no lock, and
// silence_updates only changes at the start of update_all(), before any
// render thread runs (the relaxed atomic: the helpers read it in parallel).
void audio_transmit_silence(AudioStream &stream, unsigned char index)
{
	(void) stream;
	(void) index;		// no block: silence
}

uint16_t audio_silent_updates(const AudioStream &stream)
{
	const uint32_t now = __atomic_load_n(&AudioStream::silence_updates, __ATOMIC_RELAXED);
	if (!stream.silence_tracked) {
		stream.silence_tracked = true;
		stream.silence_since = now;
		return 0;
	}
	const uint32_t n = now - stream.silence_since;
	return n > 0xFFFF ? 0xFFFF : (uint16_t) n;
}

// Receive block from an input.  The block's data
// may be shared with other streams, so it must not be written
audio_block_t * AudioStream::receiveReadOnly(unsigned int index)
{
	audio_block_t *in;

	if (index >= num_inputs) return NULL;
	in = inputQueue[index];
	inputQueue[index] = NULL;
	return in;
}

// Receive block from an input.  The block will not
// be shared, so its contents may be changed.
audio_block_t * AudioStream::receiveWritable(unsigned int index)
{
	audio_block_t *in, *p;

	if (index >= num_inputs) return NULL;
	in = inputQueue[index];
	inputQueue[index] = NULL;
	if (in && in->ref_count > 1) {
		p = allocate();
		if (p) memcpy(p->data, in->data, sizeof(p->data));
		release(in);	// Circle port: was ref_count--, unlocked (render threads)
		in = p;
	}
	return in;
}

/**************************************************************************************/
// Constructor with no parameters: leave unconnected
AudioConnection::AudioConnection() 
	: src(NULL), dst(NULL),
	  src_index(0), dest_index(0),
	  isConnected(false),
	  to_tail(false), pending(NULL)	// Circle port

{
	// we are unused right now, so
	// link ourselves at the start of the unused list
	next_dest = AudioStream::unused;
	AudioStream::unused = this;
}


// Destructor
AudioConnection::~AudioConnection()
{
	AudioConnection** pp;
	
	disconnect(); // disconnect ourselves: puts us on the unused list
	// Remove ourselves from the unused list
	pp = &AudioStream::unused;
	while (*pp && *pp != this)
		pp = &((*pp)->next_dest);
	if (*pp) // found ourselves
		*pp = next_dest; // remove ourselves from the unused list
}

/**************************************************************************************/
int AudioConnection::connect(void)
{
	int result = 1;
	AudioConnection *p;
	AudioConnection **pp;
	AudioStream* s;

	do 
	{
		if (isConnected) // already connected
		{
			break;
		}
		
		if (!src || !dst) // NULL src or dst - [old] Stream object destroyed
		{
			result = 3;
			break;
		}
			
		if (dest_index >= dst->num_inputs) // input number too high
		{
			result = 2;
			break;
		}
			
		__disable_irq();
		
		// First check the destination's input isn't already in use
		s = AudioStream::first_update; // first AudioStream in the stream list
		while (s) // go through all AudioStream objects
		{
			p = s->destination_list;	// first patchCord in this stream's list
			while (p)
			{
				if (p->dst == dst && p->dest_index == dest_index) // same destination - it's in use!
				{
					__enable_irq();
					return 4;
				}
				p = p->next_dest;
			}
			s = s->next_update;
		}
		
		// Check we're on the unused list
		pp = &AudioStream::unused;
		while (*pp && *pp != this)
		{
			pp = &((*pp)->next_dest);
		}
		if (!*pp) // never found ourselves - fail
		{
			result = 5;
			break;
		}
			
		// Now try to add this connection to the source's destination list
		p = src->destination_list; // first AudioConnection
		if (p == NULL) 
		{
			src->destination_list = this;
		} 
		else 
		{
			while (p->next_dest)  // scan source Stream's connection list for duplicates
			{
				
				if (&p->src == &this->src && &p->dst == &this->dst
					&& p->src_index == this->src_index && p->dest_index == this->dest_index) 
				{
					//Source and destination already connected through another connection, abort
					__enable_irq();
					return 6;
				}
				p = p->next_dest;
			}			
			
			p->next_dest = this; // end of list, can link ourselves in
		}
		
		*pp = next_dest;  // remove ourselves from the unused list
		next_dest = NULL; // we're last in the source's destination list
		
		src->numConnections++;
		src->active = true;

		dst->numConnections++;
		dst->active = true;

		isConnected = true;
		AudioStream::update_order_dirty = true;	// Circle port
		
		result = 0;
	} while (0);
	
	__enable_irq();
	
	return result;
}


int AudioConnection::connect(AudioStream &source, unsigned char sourceOutput,
		AudioStream &destination, unsigned char destinationInput)
{
	int result = 1;
	
	if (!isConnected)
	{
		src = &source;
		dst = &destination;
		src_index = sourceOutput;
		dest_index = destinationInput;
		
		result = connect();
	}
	return result;
}

int AudioConnection::disconnect(void)
{
	AudioConnection *p;

	if (!isConnected) return 1;
	if (dest_index >= dst->num_inputs) return 2; // should never happen!
	__disable_irq();
	
	// Remove destination from source list
	p = src->destination_list;
	if (p == NULL) {
//>>> PAH re-enable the IRQ
		__enable_irq();
		return 3;
	} else if (p == this) {
		if (p->next_dest) {
			src->destination_list = next_dest;
		} else {
			src->destination_list = NULL;
		}
	} else {
		while (p)
		{
			if (p->next_dest == this) // found the parent of the disconnecting object
			{
				p-> next_dest = this->next_dest; // skip parent's link past us
				break;
			}
			else
				p = p->next_dest; // carry on down the list
		}
	}
//>>> PAH release the audio buffer properly
	//Remove possible pending src block from destination
	if(dst->inputQueue[dest_index] != NULL) {
		AudioStream::release(dst->inputQueue[dest_index]);
		// Circle port: release() is nested inside the critical section
		// here, the lock flags are not counting, so no re-disable
		dst->inputQueue[dest_index] = NULL;
	}
	// Circle port: a block waiting for the tail (between update_all() calls
	// there is none: parallel_deliver() empties them)
	if (pending != NULL) {
		AudioStream::release(pending);
		pending = NULL;
	}
	to_tail = false;

	//Check if the disconnected AudioStream objects should still be active
	src->numConnections--;
	if (src->numConnections == 0) {
		src->active = false;
	}

	dst->numConnections--;
	if (dst->numConnections == 0) {
		dst->active = false;
	}
	
	isConnected = false;
	next_dest = dst->unused;
	dst->unused = this;
	AudioStream::update_order_dirty = true;	// Circle port

	__enable_irq();
	
	return 0;
}


// When an object has taken responsibility for calling update_all()
// at each block interval (approx 2.9ms), this variable is set to
// true.  Objects that are capable of calling update_all(), typically
// input and output based on interrupts, must check this variable in
// their constructors.
bool AudioStream::update_scheduled = false;

bool AudioStream::update_setup(void)
{
	if (update_scheduled) return false;
	update_scheduled = true;
	return true;
}

void AudioStream::update_stop(void)
{
	update_scheduled = false;
}

AudioStream * AudioStream::first_update = NULL;

/**************************************************************************************/
// Circle port: the update list in data flow order
//
// The Teensy updates the objects in the order they were created, so a
// connection to an object earlier in the list delivers its block one update
// later (2.9 ms): objects created at run time (MDT's Dexed chains, Braids,
// sample players) came after the static mixers they feed, up to 3 blocks
// before the output. After connections changed (connect(), disconnect() set
// update_order_dirty under the audio lock), update_all() sorts the list
// before its next update, on the audio core and under the lock it holds
// anyway, so the sketch's core never sees a list in the making and pays
// nothing; a burst of connections (a new instrument chain) is one sort.
//
// The order: a stable topological sort (Kahn) by the creation order: of the
// objects whose inputs are all done the earliest created goes next, so
// objects without connections keep their place relative to each other and
// a list in data flow order already stays as it is. Cycles (feedback: the
// delays' feedback mixers, the two delay send mixers feeding each other):
// when no object is ready, of the objects whose open inputs all come from
// their own strongly connected component (Tarjan; a cycle whose inputs from
// outside are done), one where the signal enters the cycle (an input from
// outside it) goes first, the earliest created of them; its open inputs are
// the feedback connections, delivered one update later as on the Teensy.
// The result depends only on the graph and the creation order.
//
// Cost: O(objects + connections), static scratch, no allocation (334 objects,
// 609 connections in MDT: see LINUX_BUILD_PLAN.md). Above the scratch's size
// the list keeps its order.

bool AudioStream::update_order_dirty = false;
uint32_t AudioStream::update_created = 0;
uint32_t AudioStream::update_order_generation = 0;
uint32_t AudioStream::update_order_sorts = 0;
uint32_t AudioStream::update_order_cycles = 0;
uint32_t AudioStream::update_order_cycles_max = 0;
uint16_t AudioStream::update_order_feedback = 0;
uint32_t AudioStream::update_graph_changes = 0;

void AudioStream::link_update(void)
{
	// the lock flags don't count: keep an __disable_irq() of the caller
	const bool locked = audio_lock_flags() & AUDIO_LOCK_IRQOFF;
	if (!locked) __disable_irq();
	update_key = update_created++;
	update_level = 0;
	update_task = -1;
	update_head = false;
	sort_index = 0;
	pre_stamp = 0;
	next_update = NULL;
	if (first_update == NULL) {
		first_update = this;
	} else {
		AudioStream *p;
		for (p=first_update; p->next_update; p = p->next_update) ;
		p->next_update = this;
	}
	if (!locked) __enable_irq();
}

void AudioStream::update_order(void)
{
	if (!update_order_dirty) return;
	update_order_dirty = false;
	update_graph_changes++;		// partition again (even if the sort keeps the order)

	uint64_t cycles = audio_cycle_counter();
	sort_update_list();
	cycles = audio_cycle_counter() - cycles;
	if (cycles > 0xFFFFFFFF) cycles = 0xFFFFFFFF;
	update_order_cycles = cycles;
	if (cycles > update_order_cycles_max) update_order_cycles_max = cycles;
	update_order_sorts++;
}

namespace {

const unsigned SORT_MAX_OBJECTS = 4096;		// < 0xFFFF (uint16_t indices)
const unsigned SORT_MAX_EDGES = 4 * SORT_MAX_OBJECTS;

AudioStream *sort_object[SORT_MAX_OBJECTS];
uint32_t sort_key[SORT_MAX_OBJECTS];		// creation order
uint16_t sort_first_edge[SORT_MAX_OBJECTS + 1];	// out edges: sort_edge[first[i] .. first[i+1]-1]
uint16_t sort_edge[SORT_MAX_EDGES];		// destination index
uint16_t sort_scc[SORT_MAX_OBJECTS];		// strongly connected component
uint16_t sort_in_outside[SORT_MAX_OBJECTS];	// open inputs from other components
uint16_t sort_in_inside[SORT_MAX_OBJECTS];	// open inputs from its own component
uint8_t sort_state[SORT_MAX_OBJECTS];		// 1: entry of its component, 2: queued
uint16_t sort_level[SORT_MAX_OBJECTS];
uint16_t sort_order[SORT_MAX_OBJECTS];		// the result
// Tarjan
uint16_t sort_index_of[SORT_MAX_OBJECTS];	// DFS number + 1, 0: not visited
uint16_t sort_low[SORT_MAX_OBJECTS];
uint16_t sort_stack[SORT_MAX_OBJECTS];		// the component stack
uint16_t sort_dfs[SORT_MAX_OBJECTS];		// the DFS path
uint16_t sort_dfs_edge[SORT_MAX_OBJECTS];	// next edge per node on the path
uint8_t sort_on_stack[SORT_MAX_OBJECTS];
// ready objects, a min-heap by creation order
uint16_t sort_heap[SORT_MAX_OBJECTS];
unsigned sort_heap_size;

void heap_push(uint16_t v)
{
	unsigned i = sort_heap_size++;
	while (i > 0) {
		unsigned parent = (i - 1) / 2;
		if (sort_key[sort_heap[parent]] <= sort_key[v]) break;
		sort_heap[i] = sort_heap[parent];
		i = parent;
	}
	sort_heap[i] = v;
}

uint16_t heap_pop(void)
{
	uint16_t top = sort_heap[0];
	uint16_t v = sort_heap[--sort_heap_size];
	unsigned i = 0;
	for (;;) {
		unsigned child = 2 * i + 1;
		if (child >= sort_heap_size) break;
		if (child + 1 < sort_heap_size && sort_key[sort_heap[child + 1]] < sort_key[sort_heap[child]]) child++;
		if (sort_key[v] <= sort_key[sort_heap[child]]) break;
		sort_heap[i] = sort_heap[child];
		i = child;
	}
	sort_heap[i] = v;
	return top;
}

// Tarjan's strongly connected components, iterative
void find_components(unsigned n)
{
	unsigned counter = 0, components = 0, stack_size = 0;
	for (unsigned i = 0; i < n; i++) {
		sort_index_of[i] = 0;
		sort_on_stack[i] = 0;
	}
	for (unsigned root = 0; root < n; root++) {
		if (sort_index_of[root]) continue;
		unsigned depth = 0;
		sort_dfs[depth] = root;
		sort_dfs_edge[depth] = sort_first_edge[root];
		sort_index_of[root] = sort_low[root] = ++counter;
		sort_stack[stack_size++] = root;
		sort_on_stack[root] = 1;
		for (;;) {
			unsigned v = sort_dfs[depth];
			if (sort_dfs_edge[depth] < sort_first_edge[v + 1]) {
				unsigned w = sort_edge[sort_dfs_edge[depth]++];
				if (!sort_index_of[w]) {
					sort_index_of[w] = sort_low[w] = ++counter;
					sort_stack[stack_size++] = w;
					sort_on_stack[w] = 1;
					depth++;
					sort_dfs[depth] = w;
					sort_dfs_edge[depth] = sort_first_edge[w];
				} else if (sort_on_stack[w] && sort_index_of[w] < sort_low[v]) {
					sort_low[v] = sort_index_of[w];
				}
				continue;
			}
			// v done
			if (sort_low[v] == sort_index_of[v]) {
				unsigned w;
				do {
					w = sort_stack[--stack_size];
					sort_on_stack[w] = 0;
					sort_scc[w] = components;
				} while (w != v);
				components++;
			}
			if (depth == 0) break;
			depth--;
			unsigned u = sort_dfs[depth];
			if (sort_low[v] < sort_low[u]) sort_low[u] = sort_low[v];
		}
	}
}

} // namespace

void AudioStream::sort_update_list(void)
{
	// the objects and their connections, as indices
	unsigned n = 0;
	for (AudioStream *p = first_update; p; p = p->next_update) {
		if (n >= SORT_MAX_OBJECTS) return;	// keep the order
		p->sort_index = n;
		sort_object[n] = p;
		sort_key[n] = p->update_key;
		n++;
	}
	if (n == 0) return;
	unsigned edges = 0;
	for (unsigned i = 0; i < n; i++) {
		sort_first_edge[i] = edges;
		for (AudioConnection *c = sort_object[i]->destination_list; c; c = c->next_dest) {
			if (!c->isConnected || !c->dst) continue;
			unsigned d = c->dst->sort_index;
			if (d >= n || sort_object[d] != c->dst) continue;	// not in the list
			if (edges >= SORT_MAX_EDGES) return;			// keep the order
			sort_edge[edges++] = d;
		}
	}
	sort_first_edge[n] = edges;

	find_components(n);

	// open inputs, from outside and inside the component
	for (unsigned i = 0; i < n; i++) {
		sort_in_outside[i] = sort_in_inside[i] = 0;
		sort_state[i] = 0;
		sort_level[i] = 0;
	}
	for (unsigned i = 0; i < n; i++) {
		for (unsigned e = sort_first_edge[i]; e < sort_first_edge[i + 1]; e++) {
			unsigned d = sort_edge[e];
			if (sort_scc[d] == sort_scc[i]) {
				sort_in_inside[d]++;
			} else {
				sort_in_outside[d]++;
				sort_state[d] = 1;		// the signal enters here
			}
		}
	}

	// Kahn: the earliest created ready object next
	sort_heap_size = 0;
	for (unsigned i = 0; i < n; i++) {
		if (!sort_in_outside[i] && !sort_in_inside[i]) {
			sort_state[i] = 2;
			heap_push(i);
		}
	}
	unsigned done = 0;
	unsigned feedback = 0;
	while (done < n) {
		if (sort_heap_size == 0) {
			// a cycle: its inputs from outside done, its entry first
			int best = -1;
			for (unsigned i = 0; i < n; i++) {
				if (sort_state[i] == 2 || sort_in_outside[i]) continue;
				if (   best < 0
				    || (sort_state[i] == 1 && sort_state[best] != 1)
				    || (sort_state[i] == sort_state[best] && sort_key[i] < sort_key[best])) {
					best = i;
				}
			}
			if (best < 0) return;		// can't happen; keep the order
			feedback += sort_in_inside[best];
			sort_in_inside[best] = 0;
			sort_state[best] = 2;
			heap_push(best);
		}
		unsigned v = heap_pop();
		sort_order[done++] = v;
		for (unsigned e = sort_first_edge[v]; e < sort_first_edge[v + 1]; e++) {
			unsigned d = sort_edge[e];
			if (sort_state[d] == 2) continue;	// a feedback connection
			if (sort_level[v] + 1 > sort_level[d]) sort_level[d] = sort_level[v] + 1;
			if (sort_scc[d] == sort_scc[v]) {
				sort_in_inside[d]--;
			} else {
				sort_in_outside[d]--;
			}
			if (!sort_in_outside[d] && !sort_in_inside[d]) {
				sort_state[d] = 2;
				heap_push(d);
			}
		}
	}

	// relink
	for (unsigned i = 0; i < n; i++) {
		AudioStream *p = sort_object[sort_order[i]];
		p->update_level = sort_level[sort_order[i]];
		p->next_update = i + 1 < n ? sort_object[sort_order[i + 1]] : NULL;
	}
	first_update = sort_object[sort_order[0]];
	for (unsigned i = 0; i < n; i++) {
		sort_object[i] = NULL;	// no stale pointers (host audioprof names objects by pointers to them)
	}
	update_order_feedback = feedback;
	update_order_generation++;
}

/**************************************************************************************/
// Circle port: multi-core rendering
//
// After connections changed (update_graph_changes), parallel_partition() splits the
// update list: an object without inputs starts a task, an object whose
// inputs all come from one task joins it; an object fed by several tasks, by
// the serial tail, by a feedback connection, or not parallel_allowed() goes
// to the serial tail, and with it everything it feeds. So a task never needs
// another task's output, and the tail never feeds a task: per block the
// tasks run in any order and at the same time, then the tail in update
// order. Each connection's input slot has one writer (a task, or the tail),
// and a task's blocks are only read in that task or by the tail (after all
// tasks), so the block's ref_count needs no lock; the pool's free mask is
// shared: its __disable_irq() is the render threads' lock during the phase
// (teensyaudio_platform.h).
//
// The overlap (parallel_update()): inside a burst the next block's tasks run
// during this block's tail. Their transmits into the tail go to the
// connection's pending slot (AudioConnection::to_tail, the list par_edges),
// so the tail's inputs keep this block's blocks; after the tail they move
// into the inputs (a full input keeps its block, as transmit() does). The
// tail then holds the only references to this block's task blocks (their
// task readers ran before), the next tasks only their own new blocks, so
// ref_count still needs no lock, apart from receiveWritable()'s copy, which
// releases through release() (an input a task object left untaken can share
// a block with the tail). The phase lock spans tail and pre-render.
//
// The work items are claimed from one word, par_sync.claim: the block's
// serial, its number of items and a mask of the items claimed, taken by
// compare and swap, so a helper waking late sees either the old block, whose
// items are all gone, or the new one, and never takes a ticket it then drops
// (with a counter of tickets and a separate range, a helper's last failing
// claim of one phase could take the first ticket of the next: the overlap
// publishes the pre-render right after the phase, and that item was lost).
// The audio core claims too and only waits for tasks that a helper has
// claimed, so a helper that is late or preempted costs at most its own task.
// The order: longest first (the tasks' last per object times); render
// thread i (0: the audio core) claims the first free item from
// i x items / threads on, then wraps around, so between two sorts a thread
// tends to render the same tasks (their state stays in its cache). At most
// PAR_MAX_ITEMS items (the mask).
//
// Voice parts (port/PER_VOICE_PLAN.md): every task's head runs as
// begin_parts(), update_part(0..k-1), join_parts() (the default begin_parts()
// is update(), so for most objects nothing changes), which tells the
// scheduler its k. A task whose head returned k > 1 at the last sort gets an
// entry (par_split): its parts' costs, measured on timed blocks. Whether it
// is split and into how many items: automatic by default (below), or with
// fixed thresholds: when the task's cost minus its largest part is at least
// par_split_us and the parts fill at least two items (about total / (2 x
// threads) each, no item below par_item_us; par_item_us 0: one part per
// item). Its parts are packed into items by cost (longest first onto the
// lightest item), published with
// the other items but held (their bits set in the claim word as if claimed,
// and in par_sync.held) until the audio core has woken the helpers and run
// the task's begin_parts(); then the bits are cleared and any thread claims
// them. A per-split counter (left) counts the items; the thread finishing the
// last runs the join: join_parts() and the task's other objects (their
// transmits into the tail go to the pending slots during a pre-render like
// any task's). No extra barrier: the join is inside the last item, so
// parallel_wait()'s done counter covers it, and every part is done before
// update_all() releases the audio lock. A part that is late only delays its
// join (counted, parallel_joins_late), never mixed as silence: the output is
// the same whatever the timing. k may differ from the sort's (k_plan): parts
// >= k in an item are skipped, parts k_plan..k-1 run in the join. Every
// render thread claims the parts' items first (lowest first: the split
// tasks are the critical path), then the others in the affinity order.
//
// The automatic split (par_split_us / par_item_us PARALLEL_AUTO, the
// default; PER_VOICE_PLAN.md step 3c): **measured times decide, the model
// only guesses first.** Per task with parts two windows of wall times
// (par_wall_t, the last 8, their interquartile mean): whole (the task's run
// when not split; while split a reference now and then: one item renders
// all its parts) and split (its begin to the end of its join), sampled on
// the blocks with wall times (timed, and every 4th block while there are
// tasks with parts). Each window is fresh while the task's cost and k are
// within 40 % / a quarter of what they were at its first sample and it is
// younger than PAR_WALL_AGE sorts; else it starts again. At each sort:
// - must split: a task whose cost exceeds the must-split limit (default
//   half a block's period, par_must_us) splits at once, whatever the
//   margins, the hold or the back-off (one instance needing more than a
//   core: OB at 32 voices on the A7), unless both windows are fresh and
//   split measured no faster than whole;
// - both windows fresh: the phase's bound whole, U = max(whole, other,
//   work / threads) (all of the work when the worth gate would close with
//   the task whole: serial), against split, S = max(split, other, (work +
//   items x hand-off) / threads); split when U - S > task / 8, back to
//   whole when < task / 32, a measured flip holding PAR_HOLD_SORTS sorts;
// - else the model (the hand-off per item measured as (split wall - its
//   ideal) / items, the interquartile mean of the last 64, par_handoff_
//   sample(); the predicted split wall: serial rest + the items' makespan +
//   items x hand-off): when it predicts a gain the task splits for
//   PAR_TRIAL_SORTS sorts (a trial, counted in probes) and the measured
//   walls then decide; a trial that loses backs off (PAR_RETRY_MIN sorts,
//   doubling to PAR_RETRY_MAX), unless the task's cost or k changes
//   markedly against the lost one;
// - split with the whole window stale: a whole reference is taken (one
//   block in a few, at most PAR_WALL_MIN); not for a task that must split
//   (its whole run would take more than half a block).
// So a task splits only when that makes the phase shorter (another task as
// long, or enough other work to fill the threads, leave nothing to gain:
// slot-level parallelism first), and into as many items (2 .. min(k, max
// items, parts / (par_item_k10 / 10 x hand-off)), the model's best) as
// their hand-offs pay for. Until 8 samples, or when no sample came for
// PAR_HANDOFF_STALE sorts, the model counts the hand-off as free (a trial
// measures it).

namespace {

const unsigned PAR_MAX_TASKS = 1024;
const unsigned PAR_MAX_ITEMS = 32;		// par_sync.claim: serial << 38 | items << 32 | claimed mask
const unsigned PAR_ITEMS_SHIFT = 32;
const unsigned PAR_SERIAL_SHIFT = 38;
const unsigned PAR_MAX_SPLITS = 16;		// tasks with voice parts
const unsigned PAR_MAX_PARTS = 64;		// parts per split task (more: not split)
const unsigned PAR_MAX_SPLIT_ITEMS = 24;	// of the PAR_MAX_ITEMS

struct par_item_t {
	uint16_t first, end;			// tasks: par_norder[first..end); parts: par_part_seq[first..end)
	int8_t split;				// -1: tasks, else the par_split entry
	uint8_t index;				// parts: the item's number in its split
};

// a task's wall times, whole or split (cpu_cycles): the last
// PAR_WALL_WINDOW, with the task's cost, k and items at the first
const unsigned PAR_WALL_WINDOW = 8;
struct par_wall_t {
	uint32_t v[PAR_WALL_WINDOW];
	uint32_t cost;				// the task's cost at the first sample
	uint8_t n, next;			// samples, the next one's slot
	uint8_t k, items;			// at the first sample
	uint16_t age;				// sorts since the first sample
};

// a task whose head returned k > 1
struct par_split_t {
	uint16_t task;
	bool used;
	bool split;				// split since the last sort
	uint8_t k_plan;				// the parts at the sort
	uint8_t nitems;				// its items: par_items[first_item .. first_item + nitems)
	uint8_t first_item;
	uint32_t mask;				// their bits in the claim word
	// per block, written by the audio core before it releases the items
	uint8_t k;				// begin_parts()
	bool reverse;				// parts_reversed()
	bool active;
	// costs (cpu_cycles) of the last timed block: begin on the audio core,
	// the parts and the join where they ran
	uint32_t begin_cost, join_cost;
	uint32_t part_cost[PAR_MAX_PARTS];
	// the task's wall time on timed blocks (diagnostics): split, from its
	// begin to the end of its join; whole, its item's run
	uint64_t wall_start, wall_end;
	bool wall_timed;			// whole: timed in this call
	// the unsplit reference: on a block with wall times, while the whole
	// window is stale (ref_want), the first of its items claimed renders
	// all parts (in order; the other items none), so the task's wall time
	// unsplit is known while it is split
	bool whole;				// this block (written before the release)
	bool whole_claimed;			// atomic: an item took the parts
	bool ref_want;				// a reference wanted (the sort)
	uint8_t ref_gap;			// blocks with wall times to the next reference
	uint32_t refs;				// references taken
	// measured wall times: [0] whole, [1] split
	par_wall_t walls[2];
	// the automatic split (par_split_us = PARALLEL_AUTO)
	bool want;				// the last decision: split
	bool must;				// longer than the must-split limit
	uint8_t n_auto;				// into this many items
	uint8_t hold;				// sorts before the decision may flip again
	uint8_t trial;				// sorts left of a trial (split to measure)
	uint8_t trial_ext;			// sorts a trial waited for its measurements
	uint8_t reason;				// the last decision's (par_reason_names)
	uint8_t lost_k;				// a lost trial's k
	uint16_t retry;				// sorts before the next trial
	uint16_t backoff;			// the next lost trial's retry
	uint32_t lost_cost;			// a lost trial's task cost
	uint32_t whole_est, split_est;		// the last sort's (cpu_cycles; measured or the model's)
	bool whole_meas, split_meas;		// from the windows (else the model)
	int32_t saving;				// the saving per phase (cpu_cycles; diagnostics)
	alignas(64) unsigned left;		// atomic: items not yet done
};

AudioStream *par_objects[SORT_MAX_OBJECTS];	// the tasks' objects, task by task, in update order
uint16_t par_first[PAR_MAX_TASKS + 1];		// task t: par_objects[par_first[t] .. par_first[t + 1] - 1]
uint16_t par_order[PAR_MAX_TASKS];		// tasks, longest first
uint16_t par_norder[PAR_MAX_TASKS];		// of them the tasks not split
uint32_t par_cost[PAR_MAX_TASKS];
uint8_t par_task_k[PAR_MAX_TASKS];		// the head's last begin_parts()
int8_t par_task_split[PAR_MAX_TASKS];		// its par_split entry, -1: none
par_item_t par_items[PAR_MAX_ITEMS];		// work items: the tasks not split first, then the parts
unsigned par_nitems;
uint8_t par_part_seq[PAR_MAX_SPLIT_ITEMS * PAR_MAX_PARTS];	// the parts of the items, each in voice order
par_split_t par_split[PAR_MAX_SPLITS];
uint8_t par_split_active[PAR_MAX_SPLITS];	// the entries split since the last sort
unsigned par_nsplit;
uint32_t par_held_mask;				// the items held at the publish (all, with split tasks)
uint32_t par_held_tasks;			// of them the tasks' items (not parts)
uint32_t par_parts_mask;			// atomic (written between phases): the parts' items, claimed first
unsigned par_item_threads;			// the threads the items were made for
AudioStream *par_tail[SORT_MAX_OBJECTS];	// the serial tail, in update order
int16_t par_in_task[SORT_MAX_OBJECTS];		// scratch: -2 no input yet, -1 the tail, else the inputs' task
uint8_t par_feedback_in[SORT_MAX_OBJECTS];		// scratch: an end of a feedback connection
unsigned par_ntasks, par_ntail;
uint32_t par_partitioned = ~0u;			// the update_graph_changes partitioned
uint32_t par_partitions;			// partitions made (the pre-render's partition)
AudioConnection *par_edges[SORT_MAX_EDGES];	// the task-to-tail connections (pending slots)
unsigned par_nedges;
bool par_overlap = true;			// parallel_overlap_set()
bool par_prerendered;				// this block's tasks were rendered during the last tail
uint32_t par_pre_serial;			// +1 per pre-render (AudioStream::pre_stamp)
uint32_t par_pre_partition;			// par_partitions at the pre-render
bool par_valid;					// a partition exists (not over the scratch's size)
unsigned par_requested = 1;			// parallel_set()
unsigned par_workers;				// helpers started
unsigned par_blocks_to_order;			// per object timed blocks to the next par_sort_tasks()
#ifdef MDT_HOST
const unsigned PAR_SORT_EVERY = 1;		// the host times every 64th block (update_all())
#else
const unsigned PAR_SORT_EVERY = 64;		// Circle times every block
#endif
// the worth gate: the helpers are woken only when at least par_gate_us of a
// block's tasks would leave the audio core (the tasks' total minus the
// largest unit: a task, or a split task's part or its serial rest, from the
// last per object times); else the block renders serially
unsigned par_gate_us = 30;			// parallel_gate_set()
uint64_t par_gate_work;				// at the last sort: total - largest unit, in cpu_cycles
uint64_t par_gate_min;				// par_gate_us in cpu_cycles
uint64_t par_serial_ticks;			// at the last sort: all objects, counter ticks
bool par_resort;				// sort after the next (timed) block
unsigned par_resort_holdoff;			// blocks before the next early sort
bool par_per_object;				// this block: per object times
uint32_t par_claim_stamp;			// the claimed objects' pre_stamp (par_pre_serial or 0)
// voice parts: split a task when its cost minus its largest part is at
// least par_split_us; items of at least par_item_us (0: one part per item).
// PARALLEL_AUTO (the default for both): from the measured hand-off
// (par_sort_tasks(): the split when it shortens the phase, items of at
// least par_item_k10 / 10 x the hand-off)
unsigned par_split_us = AudioStream::PARALLEL_AUTO;	// parallel_split_set()
unsigned par_item_us = AudioStream::PARALLEL_AUTO;	// parallel_item_set()
unsigned par_item_k10 = 25;			// parallel_item_factor_set(): item minimum 2.5 x hand-off
// the hand-off: (a split task's wall time - its ideal) / its items, on
// timed blocks; per kind the last PAR_HANDOFF_WINDOW samples (cpu_cycles)
// and their interquartile mean (the mean of the middle half), the
// estimate: [0] phases whose helpers were asleep, [1] spinning, [2] all
// (the decisions use this one: cold and hot in their real proportion).
// Robust like a median (a preempted helper or a burst of them, up to a
// quarter of the window, moves it by ranks, not by their size; the 1/16
// average with a 4x clamp read 1.7-27.6 us on the S5 mini, PER_VOICE_PLAN.md
// r114), but closer to the mean cost the decision needs, and it doesn't
// collapse to 0 where most samples are (a fast hand-off: wall <= ideal)
const unsigned PAR_HANDOFF_WINDOW = 64;
uint32_t par_handoff_win[3][PAR_HANDOFF_WINDOW];
uint64_t par_handoff_est[3];			// cpu_cycles
uint32_t par_handoff_n[3];
unsigned par_handoff_age;			// sorts since the last sample
uint64_t par_item_min;				// the last sort's item minimum, cpu_cycles
uint64_t par_handoff_delay;			// test aid: counter ticks a helper spins per claimed item
bool par_handoff_delay_all;			// (all items, else only the voice items)
const unsigned PAR_HOLD_SORTS = 8;		// auto: sorts a measured decision holds (hysteresis)
const unsigned PAR_TRIAL_SORTS = 2;		// auto: a trial's sorts (split to measure)
const unsigned PAR_TRIAL_EXT = 6;		// (at most this many more waiting for the measurements)
const unsigned PAR_RETRY_MIN = 16;		// auto: sorts after a lost trial before the next
const unsigned PAR_RETRY_MAX = 512;		// (doubling per lost trial up to this)
const unsigned PAR_WALL_MIN = 3;		// samples before a window counts
const unsigned PAR_WALL_AGE = 64;		// sorts a window stays fresh
const unsigned PAR_HANDOFF_MIN = 8;		// samples before the estimate counts
const unsigned PAR_HANDOFF_STALE = 64;		// sorts without a sample: the model counts it free
unsigned par_must_us = AudioStream::PARALLEL_AUTO;	// parallel_must_set(): auto half a block
uint64_t par_must_min;				// the last sort's limit, cpu_cycles (0: none)
unsigned par_entries;				// tasks with parts (par_split entries used)
bool par_diag;					// parallel_diagnostics_set()
bool par_walls;					// this block: split tasks' wall times (timed or par_diag)
bool par_last_more_follow;			// the last update_all() had more_follow: helpers spin

uint64_t par_us_cycles(unsigned us)
{
	return ((uint64_t)us * audio_cycle_counter_hz() / 1000000) >> AUDIO_CYCLES_SHIFT;
}

// the words the render threads write per claim, on cache lines of their own
// (no false sharing between the claim word, the counters and the data the
// threads only read)
struct alignas(64) par_sync_t {
	uint64_t claim;				// atomic: serial << 38 | items << 32 | claimed mask
	uint64_t held;				// atomic: serial << 32 | items not yet released (voice parts)
	alignas(64) unsigned done;		// atomic: the block's items done
	unsigned helped;			// atomic: items the helpers rendered
	unsigned fp_sets;			// atomic: a claimer's fp bits differed, set
	unsigned joins_helper;			// atomic: split joins a helper ran
	unsigned joins_audio;			// atomic: split joins the audio core ran
};
par_sync_t par_sync;
uint64_t par_claim_serial;
unsigned par_claimers;				// atomic: render threads of this phase (claim order)
uint32_t par_fp_mode;				// the audio core's audio_fp_mode() at the publish

inline uint32_t par_serial_of_claim(uint64_t word)
{
	return (uint32_t)(word >> PAR_SERIAL_SHIFT);	// 26 bits
}

// a split task's parts into nitems items, longest first onto the lightest
// item; each item's parts in voice order in par_part_seq from seq
void par_pack(par_split_t &s, unsigned first_item, unsigned &seq)
{
	const unsigned k = s.k_plan, n = s.nitems;
	uint8_t order[PAR_MAX_PARTS];
	uint8_t item_of[PAR_MAX_PARTS];
	uint64_t load[PAR_MAX_SPLIT_ITEMS];
	for (unsigned p = 0; p < k; p++) {
		unsigned j = p;			// insertion sort by cost, descending, stable
		while (j > 0 && s.part_cost[order[j - 1]] < s.part_cost[p]) {
			order[j] = order[j - 1];
			j--;
		}
		order[j] = p;
	}
	for (unsigned i = 0; i < n; i++) load[i] = 0;
	for (unsigned j = 0; j < k; j++) {
		unsigned best = 0;
		for (unsigned i = 1; i < n; i++) {
			if (load[i] < load[best]) best = i;
		}
		item_of[order[j]] = best;
		load[best] += s.part_cost[order[j]] + 1;	// +1: parts that measured 0 spread too
	}
	s.first_item = first_item;
	s.mask = 0;
	for (unsigned i = 0; i < n; i++) {
		par_item_t &it = par_items[first_item + i];
		it.split = &s - par_split;
		it.index = i;
		it.first = seq;
		for (unsigned p = 0; p < k; p++) {
			if (item_of[p] == i) par_part_seq[seq++] = p;
		}
		it.end = seq;
		s.mask |= 1u << (first_item + i);
	}
}

// a hand-off sample (cpu_cycles per item) into the windows, their
// interquartile means again (at most every 4th block: 64 values sorted)
void par_handoff_sample(uint64_t per_item, bool hot)
{
	par_handoff_age = 0;
	const uint32_t v = per_item > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)per_item;
	const unsigned which[2] = {hot ? 1u : 0u, 2u};
	for (unsigned w : which) {
		par_handoff_win[w][par_handoff_n[w] % PAR_HANDOFF_WINDOW] = v;
		if (par_handoff_n[w] < 0xFFFFFFFF) par_handoff_n[w]++;
		const unsigned n = par_handoff_n[w] < PAR_HANDOFF_WINDOW ? par_handoff_n[w] : PAR_HANDOFF_WINDOW;
		uint32_t sorted[PAR_HANDOFF_WINDOW];
		for (unsigned i = 0; i < n; i++) {
			const uint32_t x = par_handoff_win[w][i];
			unsigned j = i;
			while (j > 0 && sorted[j - 1] > x) {
				sorted[j] = sorted[j - 1];
				j--;
			}
			sorted[j] = x;
		}
		uint64_t sum = 0;
		for (unsigned i = n / 4; i < n - n / 4; i++) sum += sorted[i];
		par_handoff_est[w] = sum / (n - 2 * (n / 4));
	}
}

void par_handoff_reset(void)
{
	for (unsigned w = 0; w < 3; w++) par_handoff_est[w] = par_handoff_n[w] = 0;
	par_handoff_age = 0;
}

// the parts' makespan packed into n items (longest first onto the
// lightest, as par_pack()), the items on min(n, threads) threads (longest
// first onto the least loaded)
uint64_t par_makespan(const par_split_t &s, unsigned k, unsigned n, unsigned threads)
{
	uint8_t order[PAR_MAX_PARTS];
	uint64_t load[PAR_MAX_SPLIT_ITEMS] = {}, run[PAR_MAX_SPLIT_ITEMS] = {};
	for (unsigned p = 0; p < k; p++) {
		unsigned j = p;
		while (j > 0 && s.part_cost[order[j - 1]] < s.part_cost[p]) {
			order[j] = order[j - 1];
			j--;
		}
		order[j] = p;
	}
	for (unsigned j = 0; j < k; j++) {
		unsigned best = 0;
		for (unsigned i = 1; i < n; i++) {
			if (load[i] < load[best]) best = i;
		}
		load[best] += s.part_cost[order[j]];
	}
	for (unsigned i = 1; i < n; i++) {		// the items, longest first
		const uint64_t v = load[i];
		unsigned j = i;
		while (j > 0 && load[j - 1] < v) {
			load[j] = load[j - 1];
			j--;
		}
		load[j] = v;
	}
	if (threads > n) threads = n;
	if (threads > PAR_MAX_SPLIT_ITEMS) threads = PAR_MAX_SPLIT_ITEMS;
	uint64_t longest = 0;
	for (unsigned i = 0; i < n; i++) {
		unsigned least = 0;
		for (unsigned j = 1; j < threads; j++) {
			if (run[j] < run[least]) least = j;
		}
		run[least] += load[i];
		if (run[least] > longest) longest = run[least];
	}
	return longest;
}

// a split task's predicted wall time: its serial rest (begin, join, its
// other objects), its items' makespan and a hand-off per item
uint64_t par_split_wall(const par_split_t &s, unsigned k, uint64_t task, uint64_t parts, unsigned n, unsigned threads, uint64_t handoff)
{
	const uint64_t rest = task > parts ? task - parts : 0;
	return rest + par_makespan(s, k, n, threads) + n * handoff;
}

struct par_split_choice_t {
	unsigned n;			// items (< 2: none pays)
	int64_t saving;			// cpu_cycles per phase
};

// the automatic split: the phase can't be shorter than its longest task
// nor than its work over the threads. Unsplit: max(task, other, work /
// threads); split into n items: max(split wall, other, (work + n x
// hand-off) / threads). The saving is the difference, the best n of 2 ..
// n_max (ties: fewer items); the current n (cur) is kept unless another
// saves task / 32 more. So a task splits only when it is the phase's
// critical path (other tasks long enough to fill the threads, or a rival
// as long as it, leave nothing to gain: slot-level parallelism first),
// and only into as many items as their hand-offs pay for.
par_split_choice_t par_split_saving(const par_split_t &s, unsigned k, uint64_t task, uint64_t parts, uint64_t other,
				    uint64_t work, unsigned threads, uint64_t handoff, uint64_t n_max, unsigned cur)
{
	auto bound = [&](uint64_t wall, uint64_t w) {
		uint64_t b = wall > other ? wall : other;
		const uint64_t share = w / threads;
		return b > share ? b : share;
	};
	const int64_t unsplit = (int64_t)bound(task, work);
	par_split_choice_t best = {0, INT64_MIN}, current = {0, INT64_MIN};
	for (unsigned n = 2; n <= n_max; n++) {
		const int64_t saving = unsplit - (int64_t)bound(par_split_wall(s, k, task, parts, n, threads, handoff), work + n * handoff);
		if (saving > best.saving) best = {n, saving};
		if (n == cur) current = {n, saving};
	}
	if (current.n && best.saving <= current.saving + (int64_t)(task / 32)) return current;
	return best;
}

// the last decision's reason (audiothreads parts: reason=)
enum par_reason_t : uint8_t {
	PR_NONE,	// not decided yet
	PR_FIXED,	// fixed thresholds
	PR_CANT,	// fewer than 2 items possible
	PR_MUST,	// longer than the must-split limit
	PR_MODEL,	// whole: the model predicts no gain
	PR_TRIAL,	// split to measure (the model predicted a gain)
	PR_BACKOFF,	// whole: a trial lost at this cost and k, retry later
	PR_SPLIT,	// split: measured faster
	PR_WHOLE,	// whole: measured no faster
	PR_LOST,	// a trial or a split measured no faster: whole
	PR_HOLD,	// a measured decision holding
	PR_REF		// split: the whole window stale, a reference wanted
};
const char *const par_reason_names[] = {"none", "fixed", "cant", "must", "model", "trial", "backoff",
					"split", "whole", "lost", "hold", "ref"};

// the task's cost or k moved markedly from a window's (or a lost trial's):
// the cost by more than 40 %, k by more than a quarter (at least 2)
bool par_moved(uint64_t was_cost, unsigned was_k, uint64_t cost, unsigned k)
{
	const uint64_t d = cost > was_cost ? cost - was_cost : was_cost - cost;
	if (d * 5 > was_cost * 2) return true;
	const unsigned dk = k > was_k ? k - was_k : was_k - k;
	return dk > (was_k / 4 > 2 ? was_k / 4 : 2);
}

// a wall time sample (cpu_cycles) at the task's cost, k and items; a window
// whose task moved (or a split's items changed) starts again
void par_wall_add(par_wall_t &w, uint64_t cycles, uint64_t cost, unsigned k, unsigned items)
{
	if (w.n && (par_moved(w.cost, w.k, cost, k) || w.items != items)) w.n = 0;
	if (w.n == 0) {
		w.cost = cost > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)cost;
		w.k = k;
		w.items = items;
		w.age = 0;
		w.next = 0;
	}
	w.v[w.next] = cycles > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)cycles;
	w.next = (w.next + 1) % PAR_WALL_WINDOW;
	if (w.n < PAR_WALL_WINDOW) w.n++;
}

// the window counts (at least PAR_WALL_MIN samples at about this cost and
// k, younger than PAR_WALL_AGE sorts); a stale one starts again
bool par_wall_fresh(par_wall_t &w, uint64_t cost, unsigned k)
{
	if (w.n && (par_moved(w.cost, w.k, cost, k) || w.age > PAR_WALL_AGE)) w.n = 0;
	return w.n >= PAR_WALL_MIN;
}

uint32_t par_wall_est(const par_wall_t &w);

// a wall time far off its window (twice or half its estimate): the task's
// load changed since its costs were measured (notes started or ended). Not
// a sample then (nor a hand-off sample: its parts' costs are old), but a
// timed block and a sort soon (par_resort), so the costs, the windows and
// the decision follow within a few blocks instead of at the next regular
// sort. A preempted helper costs a spurious early sort at most
bool par_wall_jumped(const par_wall_t &w, uint64_t cycles)
{
	if (w.n < PAR_WALL_MIN) return false;
	const uint64_t est = par_wall_est(w);
	if (cycles <= 2 * est && 2 * cycles >= est) return false;
	if (!par_resort && !par_resort_holdoff) {
		par_resort = true;		// update_all() times the next block
		par_resort_holdoff = 16;
	}
	return true;
}

// the window's interquartile mean
uint32_t par_wall_est(const par_wall_t &w)
{
	uint32_t sorted[PAR_WALL_WINDOW];
	const unsigned n = w.n;
	for (unsigned i = 0; i < n; i++) {
		const uint32_t x = w.v[i];
		unsigned j = i;
		while (j > 0 && sorted[j - 1] > x) {
			sorted[j] = sorted[j - 1];
			j--;
		}
		sorted[j] = x;
	}
	if (n == 0) return 0;
	uint64_t sum = 0;
	for (unsigned i = n / 4; i < n - n / 4; i++) sum += sorted[i];
	return (uint32_t)(sum / (n - 2 * (n / 4)));
}

void par_sort_tasks(void)
{
	uint64_t work = 0, largest = 0;
	for (unsigned t = 0; t < par_ntasks; t++) {
		uint32_t cost = 0;
		for (unsigned i = par_first[t]; i < par_first[t + 1]; i++) {
			cost += par_objects[i]->cpu_cycles + 1;
		}
		par_cost[t] = cost;
		work += cost - (par_first[t + 1] - par_first[t]);
	}
	uint64_t tail = 0;
	for (unsigned i = 0; i < par_ntail; i++) tail += par_tail[i]->cpu_cycles;
	par_gate_min = par_us_cycles(par_gate_us);
	par_serial_ticks = (work + tail) << AUDIO_CYCLES_SHIFT;
	// insertion sort: few tasks, mostly in order from the last time
	for (unsigned i = 1; i < par_ntasks; i++) {
		uint16_t t = par_order[i];
		unsigned j = i;
		while (j > 0 && par_cost[par_order[j - 1]] < par_cost[t]) {
			par_order[j] = par_order[j - 1];
			j--;
		}
		par_order[j] = t;
	}
	const unsigned threads = par_item_threads ? par_item_threads : 1;

	// voice parts: an entry for each task whose head returned k > 1 (the
	// parts' costs: the head's evenly until measured)
	for (unsigned t = 0; t < par_ntasks; t++) {
		const unsigned k = par_task_k[t];
		if (k < 2 || k > PAR_MAX_PARTS || par_task_split[t] >= 0) continue;
		for (unsigned e = 0; e < PAR_MAX_SPLITS; e++) {
			par_split_t &s = par_split[e];
			if (s.used) continue;
			s.used = true;
			s.task = t;
			s.split = false;
			s.begin_cost = s.join_cost = 0;
			s.whole = s.ref_want = false;
			s.ref_gap = 0;
			s.refs = 0;
			s.walls[0].n = s.walls[1].n = 0;
			s.want = s.must = false;
			s.n_auto = s.hold = s.trial = s.trial_ext = 0;
			s.reason = PR_NONE;
			s.retry = s.lost_k = 0;
			s.backoff = PAR_RETRY_MIN;
			s.lost_cost = 0;
			s.whole_est = s.split_est = 0;
			s.whole_meas = s.split_meas = false;
			s.saving = 0;
			const uint32_t head = par_objects[par_first[t]]->cpu_cycles;
			for (unsigned p = 0; p < PAR_MAX_PARTS; p++) s.part_cost[p] = head / k;
			par_task_split[t] = e;
			break;
		}
	}
	// which to split, into how many items
	const bool split_auto = par_split_us == AudioStream::PARALLEL_AUTO;
	const bool item_auto = par_item_us == AudioStream::PARALLEL_AUTO;
	if (par_handoff_age < 0xFFFF) par_handoff_age++;
	const bool handoff_known = par_handoff_n[2] >= PAR_HANDOFF_MIN;
	const uint64_t handoff = handoff_known ? par_handoff_est[2] : 0;	// unmeasured: free
	// the model's hand-off: free while unmeasured or stale (a trial measures it)
	const uint64_t handoff_model = handoff_known && par_handoff_age < PAR_HANDOFF_STALE ? handoff : 0;
	const uint64_t split_min = split_auto ? 0 : par_us_cycles(par_split_us);
	const uint64_t item_min = item_auto ? handoff * par_item_k10 / 10 : par_us_cycles(par_item_us);
	par_item_min = item_min;
	// the must-split limit: half a block's period
	par_must_min = par_must_us == AudioStream::PARALLEL_AUTO
		? (((uint64_t)AUDIO_BLOCK_SAMPLES * audio_cycle_counter_hz() / (uint64_t)AUDIO_SAMPLE_RATE_EXACT) >> AUDIO_CYCLES_SHIFT) / 2
		: par_us_cycles(par_must_us);
#ifdef MDT_HOST
	unsigned max_items = 2 * threads;		// about total / (2 x threads) per item
#else
	unsigned max_items = threads;			// Circle: core 3 helps, 2 items
#endif
	if (max_items > PAR_MAX_SPLIT_ITEMS) max_items = PAR_MAX_SPLIT_ITEMS;
	// the phase's lower bound is its longest task (the critical path) or
	// its work spread over the threads, whichever is larger. The tasks
	// longest first, so a task's longer rivals are decided before it:
	// other = the longest of the others (a split one counts its split wall
	// time, measured or predicted)
	uint64_t extra = 0;				// hand-offs of the splits decided in this sort
	uint64_t earlier_unsplit = 0, earlier_split = 0;
	unsigned split_items = 0;
	par_nsplit = 0;
	par_entries = 0;
	for (unsigned e = 0; e < PAR_MAX_SPLITS; e++) {
		par_split_t &s = par_split[e];
		s.split = false;
		s.nitems = 0;
		if (!s.used) continue;
		par_entries++;
		for (unsigned w = 0; w < 2; w++) {
			if (s.walls[w].n && s.walls[w].age < 0xFFFF) s.walls[w].age++;
		}
	}
	for (unsigned i = 0; i < par_ntasks; i++) {
		const unsigned t = par_order[i];
		const uint64_t task = par_cost[t] - (par_first[t + 1] - par_first[t]);
		const int e = par_task_split[t];
		const unsigned k = par_task_k[t];
		if (e < 0 || threads < 2 || k < 2 || k > PAR_MAX_PARTS) {
			if (e >= 0) {
				par_split_t &s = par_split[e];
				s.want = s.must = s.ref_want = false;
				s.trial = 0;
				s.reason = PR_CANT;
			}
			if (task > earlier_unsplit) earlier_unsplit = task;
			continue;
		}
		par_split_t &s = par_split[e];
		uint64_t parts = 0, largest_part = 0;
		for (unsigned p = 0; p < k; p++) {
			parts += s.part_cost[p];
			if (s.part_cost[p] > largest_part) largest_part = s.part_cost[p];
		}
		uint64_t n_max = k < max_items ? k : max_items;
		if (item_min && n_max > parts / item_min) n_max = parts / item_min;
		// longer than the limit: must split (hysteresis: 3/4 of it to stay)
		const bool must = par_must_min && k >= 2
				  && task > (s.must ? par_must_min * 3 / 4 : par_must_min);
		s.must = must;
		// the measured wall times (the windows: fresh at this cost and k)
		const bool whole_meas = par_wall_fresh(s.walls[0], task, k);
		const bool split_meas = par_wall_fresh(s.walls[1], task, k);
		unsigned n = 0;
		if (!split_auto) {
			// fixed thresholds
			if (task >= largest_part + split_min && n_max >= 2) n = n_max;
			s.reason = PR_FIXED;
			s.whole_meas = whole_meas;
			s.split_meas = split_meas;
			s.whole_est = whole_meas ? par_wall_est(s.walls[0]) : 0;
			s.split_est = split_meas ? par_wall_est(s.walls[1]) : 0;
			// the whole reference (diagnostics), not where the whole run would
			// take half a block
			s.ref_want = n >= 2 && !whole_meas && !must;
		} else {
			const uint64_t later = i + 1 < par_ntasks ? par_cost[par_order[i + 1]] - (par_first[par_order[i + 1] + 1] - par_first[par_order[i + 1]]) : 0;
			uint64_t other = earlier_unsplit > earlier_split ? earlier_unsplit : earlier_split;
			if (later > other) other = later;
			// the model: the best items and its predicted saving
			const par_split_choice_t c = par_split_saving(s, k, task, parts, other, work + extra, threads, handoff_model, n_max,
								      s.want ? s.n_auto : 0);
			// items to try: the model's best; none paying (a must split): as
			// many as the threads, within the most
			unsigned n_try = c.n >= 2 ? c.n : (n_max < threads ? (unsigned)n_max : threads);
			// whole and split: measured (fresh), else the model's (whole: the
			// task's cost; split: the predicted wall)
			const uint64_t whole = whole_meas ? par_wall_est(s.walls[0]) : task;
			const uint64_t split = split_meas ? par_wall_est(s.walls[1])
							  : par_split_wall(s, k, task, parts, n_try >= 2 ? n_try : 2, threads, handoff_model);
			// the phase's bound whole (serial when the worth gate would close
			// with the task whole) against split
			const uint64_t w_all = work + extra;
			const uint64_t largest_unit = task > other ? task : other;
			const bool gated_whole = w_all - (largest_unit < w_all ? largest_unit : w_all) < par_gate_min;
			auto bound = [&](uint64_t wall, uint64_t w) {
				uint64_t b = wall > other ? wall : other;
				const uint64_t share = w / threads;
				return b > share ? b : share;
			};
			const int64_t unsplit_bound = (int64_t)(gated_whole ? w_all : bound(whole, w_all));
			const int64_t measured = unsplit_bound - (int64_t)bound(split, w_all + (n_try >= 2 ? n_try : 2) * handoff);
			const int64_t on = (int64_t)(task / 8), off = (int64_t)(task / 32);	// hysteresis
			bool want = s.want;
			uint8_t reason = s.reason;
			bool lost = false;
			s.ref_want = false;
			if (n_try < 2) {
				want = false;				// can't split
				s.trial = 0;
				reason = PR_CANT;
			} else if (must && !(whole_meas && split_meas && split >= whole)) {
				// more than the limit: split now (no hold, no back-off)
				want = true;
				s.trial = s.hold = 0;
				reason = PR_MUST;
				AudioStream::parallel_split_musts++;
			} else if (must) {
				lost = true;				// measured: the split doesn't help
			} else if (!s.want) {
				if (s.retry) s.retry--;
				if (s.hold) {
					s.hold--;
					reason = PR_HOLD;
				} else if (whole_meas && split_meas) {
					// both measured: the split from a while ago still fresh
					want = measured > on;
					reason = want ? PR_SPLIT : PR_WHOLE;
					if (want) s.hold = PAR_HOLD_SORTS;
				} else if (c.n >= 2 && c.saving > on) {
					// the model predicts a gain: a trial, unless one lost at
					// about this cost and k a short while ago
					if (s.retry && !par_moved(s.lost_cost, s.lost_k, task, k)) {
						reason = PR_BACKOFF;
					} else {
						want = true;
						s.trial = PAR_TRIAL_SORTS;
						s.trial_ext = 0;
						reason = PR_TRIAL;
						AudioStream::parallel_split_probes++;
					}
				} else {
					reason = PR_MODEL;
				}
			} else if (s.trial) {
				// a trial: the measurements decide at its end
				reason = PR_TRIAL;
				if (--s.trial == 0) {
					if ((!whole_meas || !split_meas) && s.trial_ext < PAR_TRIAL_EXT) {
						s.trial = 1;			// wait for them (a whole reference)
						s.trial_ext++;
						s.ref_want = !whole_meas;
					} else if (whole_meas && split_meas && measured <= on) {
						lost = true;
					} else {
						s.backoff = PAR_RETRY_MIN;	// paid (or unmeasurable: kept)
						reason = PR_SPLIT;
					}
				} else {
					s.ref_want = !whole_meas;
				}
			} else if (s.hold) {
				s.hold--;
				reason = PR_HOLD;
				s.ref_want = !whole_meas;
			} else if (whole_meas && split_meas) {
				if (measured < off) {
					lost = true;
				} else {
					reason = PR_SPLIT;
				}
			} else {
				// the whole time stale (the task's cost or k moved, or old):
				// a reference, split meanwhile
				s.ref_want = !whole_meas;
				reason = PR_REF;
			}
			if (lost) {
				want = false;
				s.trial = 0;
				s.lost_cost = task > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)task;
				s.lost_k = k;
				s.retry = s.backoff;
				if (s.backoff < PAR_RETRY_MAX) s.backoff *= 2;
				s.hold = PAR_HOLD_SORTS;
				reason = PR_LOST;
			}
			if (want != s.want) AudioStream::parallel_split_flips++;
			s.want = want;
			s.reason = reason;
			s.whole_meas = whole_meas;
			s.split_meas = split_meas;
			s.whole_est = whole > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)whole;
			s.split_est = split > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)split;
			const int64_t saving = whole_meas && split_meas ? measured : (c.n >= 2 ? c.saving : measured);
			s.saving = saving < INT32_MIN ? INT32_MIN : saving > INT32_MAX ? INT32_MAX : (int32_t)saving;
			AudioStream::parallel_split_decided[want ? 1 : 0]++;
			if (want) {
				// the items: the model's (the current kept unless another
				// saves more, par_split_saving())
				n = n_try;
				if (s.n_auto != n) s.walls[1].n = 0;	// another split: measure again
				s.n_auto = n;
			}
		}
		if (n < 2) {
			if (task > earlier_unsplit) earlier_unsplit = task;
			continue;
		}
		s.k_plan = k;
		s.nitems = n;
		s.split = true;
		split_items += n;
		par_split_active[par_nsplit++] = e;
		extra += n * handoff;
		const uint64_t wall = split_auto && s.split_meas ? s.split_est : par_split_wall(s, k, task, parts, n, threads, handoff);
		if (wall > earlier_split) earlier_split = wall;
	}
	// at most PAR_MAX_SPLIT_ITEMS: fewer items for the splits with the most
	while (split_items > PAR_MAX_SPLIT_ITEMS) {
		par_split_t *most = NULL;
		for (unsigned i = 0; i < par_nsplit; i++) {
			par_split_t &s = par_split[par_split_active[i]];
			if (!most || s.nitems > most->nitems) most = &s;
		}
		most->nitems--;
		split_items--;
	}
	unsigned keep = 0;
	for (unsigned i = 0; i < par_nsplit; i++) {
		par_split_t &s = par_split[par_split_active[i]];
		if (s.nitems < 2) {
			split_items -= s.nitems;
			s.nitems = 0;
			s.split = false;
		} else {
			par_split_active[keep++] = par_split_active[i];
		}
	}
	par_nsplit = keep;

	// the tasks not split, bundled into work items of about total / (4 *
	// threads): the long tasks alone, the many small ones (a voice's
	// envelope and filter, a peak meter) bundled, so a block has a few
	// dozen claims, not hundreds
	unsigned nn = 0;
	uint64_t total = 0;
	for (unsigned i = 0; i < par_ntasks; i++) {
		const unsigned t = par_order[i];
		const int e = par_task_split[t];
		if (e >= 0 && par_split[e].split) {
			// the gate's units: each part, and the rest (begin, join, the
			// task's other objects) on one thread
			const par_split_t &s = par_split[e];
			uint64_t parts = 0;
			for (unsigned p = 0; p < s.k_plan; p++) {
				parts += s.part_cost[p];
				if (s.part_cost[p] > largest) largest = s.part_cost[p];
			}
			const uint64_t task = par_cost[t] - (par_first[t + 1] - par_first[t]);
			if (task > parts && task - parts > largest) largest = task - parts;
			continue;
		}
		par_norder[nn++] = t;
		total += par_cost[t];
		const uint64_t measured = par_cost[t] - (par_first[t + 1] - par_first[t]);
		if (measured > largest) largest = measured;
	}
	par_gate_work = work - largest;
	const unsigned max_normal = PAR_MAX_ITEMS - split_items;
	uint64_t target = total / (4 * threads) + 1;
	// at most max_normal (every item but the last has >= target)
	if (max_normal < 2) {
		target = ~0ull;
	} else if (target < total / (max_normal - 1) + 1) {
		target = total / (max_normal - 1) + 1;
	}
	// the parts' items first (their tasks are the critical path: begin,
	// the parts, the join; the audio core starts claiming at item 0), then
	// the tasks'
	unsigned seq = 0;
	par_nitems = 0;
	for (unsigned i = 0; i < par_nsplit; i++) {
		par_split_t &s = par_split[par_split_active[i]];
		par_pack(s, par_nitems, seq);
		par_nitems += s.nitems;
	}
	uint64_t sum = 0;
	for (unsigned i = 0; i < nn; i++) {
		if (sum == 0) {
			par_items[par_nitems].first = i;
			par_items[par_nitems].split = -1;
			par_items[par_nitems].index = 0;
			par_nitems++;
		}
		par_items[par_nitems - 1].end = i + 1;
		sum += par_cost[par_norder[i]];
		if (sum >= target) sum = 0;
	}
	// with split tasks every item is held until their begin_parts() ran
	// (the helpers spin meanwhile, then take the parts first)
	par_held_mask = par_nsplit ? (par_nitems >= 32 ? ~0u : (1u << par_nitems) - 1) : 0;
	par_held_tasks = 0;
	for (unsigned i = 0; i < par_nsplit; i++) par_held_tasks |= par_split[par_split_active[i]].mask;
	__atomic_store_n(&par_parts_mask, par_held_tasks, __ATOMIC_RELAXED);
	par_held_tasks = par_held_mask & ~par_held_tasks;
	AudioStream::parallel_split_tasks = par_nsplit;
	AudioStream::parallel_split_items = split_items;
}

} // namespace

bool (*AudioStream::parallel_allowed)(AudioStream *object) = NULL;
uint16_t AudioStream::parallel_tasks = 0;
uint16_t AudioStream::parallel_serial = 0;
uint32_t AudioStream::parallel_blocks = 0;
uint32_t AudioStream::parallel_helped = 0;
uint16_t AudioStream::parallel_items = 0;
uint64_t AudioStream::parallel_phase_ticks = 0;
uint64_t AudioStream::parallel_tail_ticks = 0;
uint32_t AudioStream::parallel_gated = 0;
uint32_t AudioStream::parallel_gate_opened = 0;
uint32_t AudioStream::parallel_fp_mode = 0;
uint32_t AudioStream::parallel_fp_sets = 0;
uint32_t AudioStream::parallel_overlap_blocks = 0;
uint64_t AudioStream::parallel_overlap_ticks = 0;
uint16_t AudioStream::parallel_split_tasks = 0;
uint16_t AudioStream::parallel_split_items = 0;
uint32_t AudioStream::parallel_split_blocks = 0;
uint32_t AudioStream::parallel_joins_helper = 0;
uint32_t AudioStream::parallel_joins_audio = 0;
uint32_t AudioStream::parallel_joins_late = 0;
uint64_t AudioStream::parallel_split_wall_ticks[2];
uint64_t AudioStream::parallel_split_ideal_ticks[2];
uint32_t AudioStream::parallel_split_timed[2];
uint64_t AudioStream::parallel_whole_wall_ticks[2];
uint32_t AudioStream::parallel_whole_timed[2];
uint32_t AudioStream::parallel_split_decided[2];
uint32_t AudioStream::parallel_split_flips = 0;
uint32_t AudioStream::parallel_split_probes = 0;
uint32_t AudioStream::parallel_split_musts = 0;
uint32_t AudioStream::parallel_split_refs = 0;

void AudioStream::parallel_set(unsigned threads)
{
	par_requested = threads < 1 ? 1 : threads;
	parallel_blocks = 0;		// the statistics from here
	parallel_phase_ticks = parallel_tail_ticks = 0;
	parallel_overlap_blocks = 0;
	parallel_overlap_ticks = 0;
	parallel_gated = 0;
	parallel_gate_opened = 0;
	parallel_split_blocks = 0;
	parallel_joins_late = 0;
	for (unsigned i = 0; i < 2; i++) {
		parallel_split_wall_ticks[i] = parallel_split_ideal_ticks[i] = parallel_whole_wall_ticks[i] = 0;
		parallel_split_timed[i] = parallel_whole_timed[i] = 0;
		parallel_split_decided[i] = 0;
	}
	parallel_split_flips = parallel_split_probes = 0;
	parallel_split_musts = parallel_split_refs = 0;
	// the helpers' counters: no item runs now (the caller holds the audio lock)
	__atomic_store_n(&par_sync.joins_helper, 0, __ATOMIC_RELAXED);
	__atomic_store_n(&par_sync.joins_audio, 0, __ATOMIC_RELAXED);
	parallel_joins_helper = parallel_joins_audio = 0;
}

void AudioStream::parallel_gate_set(unsigned us)
{
	par_gate_us = us;
	par_gate_min = par_us_cycles(us);
	parallel_set(par_requested);	// the statistics from here
}

unsigned AudioStream::parallel_gate(void)
{
	return par_gate_us;
}

void AudioStream::parallel_split_set(unsigned us)
{
	par_split_us = us;
	par_resort = true;		// applied after the next timed block
	parallel_set(par_requested);	// the statistics from here
}

unsigned AudioStream::parallel_split(void)
{
	return par_split_us;
}

void AudioStream::parallel_item_set(unsigned us)
{
	par_item_us = us;
	par_resort = true;
	parallel_set(par_requested);
}

unsigned AudioStream::parallel_item(void)
{
	return par_item_us;
}

void AudioStream::parallel_item_factor_set(unsigned tenths)
{
	par_item_k10 = tenths;
	par_resort = true;
	parallel_set(par_requested);
}

unsigned AudioStream::parallel_item_factor(void)
{
	return par_item_k10;
}

void AudioStream::parallel_must_set(unsigned us)
{
	par_must_us = us;
	par_resort = true;
	parallel_set(par_requested);
}

unsigned AudioStream::parallel_must(void)
{
	return par_must_us;
}

void AudioStream::parallel_handoff_delay_set(unsigned us, bool all)
{
	par_handoff_delay = (uint64_t)us * audio_cycle_counter_hz() / 1000000;
	par_handoff_delay_all = all;
	par_handoff_reset();		// the hand-off changes: measure again
	par_resort = true;
	parallel_set(par_requested);
}

unsigned AudioStream::parallel_handoff_delay(void)
{
	return (unsigned)(par_handoff_delay * 1000000 / audio_cycle_counter_hz());
}

bool AudioStream::parallel_handoff_delay_all(void)
{
	return par_handoff_delay_all;
}

// the hand-off estimate (0: cold, 1: hot, 2: all) and the last sort's item
// minimum, in ns; samples behind the estimate
unsigned AudioStream::parallel_handoff_ns(unsigned which)
{
	if (which > 2) which = 2;
	return (unsigned)((par_handoff_est[which] << AUDIO_CYCLES_SHIFT) * 1000000000ull / audio_cycle_counter_hz());
}

unsigned AudioStream::parallel_handoff_samples(unsigned which)
{
	return par_handoff_n[which > 2 ? 2 : which];
}

unsigned AudioStream::parallel_item_min_ns(void)
{
	return (unsigned)((par_item_min << AUDIO_CYCLES_SHIFT) * 1000000000ull / audio_cycle_counter_hz());
}

// diagnostics: per task with parts " part_task=T split=0|1 k=K items=N
// saving_ns=S split_wall_ns=W whole_ref_ns=R refs=N whole_n=A split_n=B
// meas=WS must=0|1 reason=R trial=T retry=R begin_ns=B join_ns=J
// parts_ns=P0,P1,..." (saving, split wall and whole: the last sort's,
// measured or the model's (meas: 1 measured, whole then split), whole_n /
// split_n: the windows' samples; the costs the last timed block's, begin
// and join only when split); the caller holds the audio lock
void AudioStream::parallel_split_describe(char *text, unsigned size)
{
	unsigned len = 0;
	text[0] = '\0';
	const uint64_t hz = audio_cycle_counter_hz();
	auto ns = [hz](uint64_t cycles) { return (unsigned)((cycles << AUDIO_CYCLES_SHIFT) * 1000000000ull / hz); };
	for (unsigned e = 0; e < PAR_MAX_SPLITS && len < size; e++) {
		const par_split_t &s = par_split[e];
		if (!s.used) continue;
		const unsigned k = s.split ? s.k_plan : par_task_k[s.task];
		const int saving = s.saving < 0 ? -(int)ns(-(int64_t)s.saving) : (int)ns(s.saving);
		int n = snprintf(text + len, size - len, " part_task=%u split=%u k=%u items=%u saving_ns=%d split_wall_ns=%u whole_ref_ns=%u refs=%u"
				 " whole_n=%u split_n=%u meas=%u%u must=%u reason=%s trial=%u retry=%u begin_ns=%u join_ns=%u parts_ns=",
				 (unsigned)s.task, s.split ? 1u : 0u, k, (unsigned)s.nitems, saving,
				 ns(s.split_est), ns(s.whole_est), (unsigned)s.refs,
				 (unsigned)s.walls[0].n, (unsigned)s.walls[1].n, s.whole_meas ? 1u : 0u, s.split_meas ? 1u : 0u,
				 s.must ? 1u : 0u, par_reason_names[s.reason], (unsigned)s.trial, (unsigned)s.retry,
				 ns(s.begin_cost), ns(s.join_cost));
		if (n < 0) break;
		len += n;
		for (unsigned p = 0; p < k && p < PAR_MAX_PARTS && len < size; p++) {
			n = snprintf(text + len, size - len, p ? ",%u" : "%u", ns(s.part_cost[p]));
			if (n < 0) break;
			len += n;
		}
	}
}

void AudioStream::parallel_overlap_set(bool on)
{
	par_overlap = on;		// pre-rendered tasks are still used (parallel_update())
	parallel_set(par_requested);	// the statistics from here
}

bool AudioStream::parallel_overlap(void)
{
	return par_overlap;
}

bool AudioStream::parallel_prerendered(void)
{
	return par_prerendered;
}

unsigned AudioStream::parallel_threads(void)
{
	unsigned helpers = par_requested - 1 < par_workers ? par_requested - 1 : par_workers;
	return 1 + helpers;
}

void AudioStream::parallel_partition(void)
{
	par_partitioned = update_graph_changes;
	par_partitions++;
	par_valid = false;
	par_ntasks = par_ntail = par_nedges = 0;
	for (AudioStream *p = first_update; p; p = p->next_update) {
		p->update_head = false;
		for (AudioConnection *c = p->destination_list; c; c = c->next_dest) {
			c->to_tail = false;	// pending is empty (parallel_deliver())
		}
	}
	parallel_tasks = parallel_serial = 0;
	// the voice parts' entries belong to the old tasks
	for (unsigned e = 0; e < PAR_MAX_SPLITS; e++) {
		par_split[e].used = par_split[e].split = false;
		par_split[e].nitems = 0;
	}
	par_nsplit = 0;
	par_held_mask = par_held_tasks = 0;
	__atomic_store_n(&par_parts_mask, 0u, __ATOMIC_RELAXED);
	parallel_split_tasks = parallel_split_items = 0;

	unsigned n = 0;
	for (AudioStream *p = first_update; p; p = p->next_update) {
		if (n >= SORT_MAX_OBJECTS) return;	// serial
		p->sort_index = n++;
	}
	for (unsigned i = 0; i < n; i++) {
		par_in_task[i] = -2;
		par_feedback_in[i] = 0;
	}
	// both ends of feedback connections (against the order) in the tail:
	// there the destination still runs before its source, as in the
	// serial order (a block later)
	unsigned i = 0;
	for (AudioStream *p = first_update; p; p = p->next_update, i++) {
		for (AudioConnection *c = p->destination_list; c; c = c->next_dest) {
			if (!c->isConnected || !c->dst) continue;
			const unsigned d = c->dst->sort_index;
			if (d < n && d <= i) par_feedback_in[d] = par_feedback_in[i] = 1;
		}
	}

	// the tasks, in update order (sources before their destinations)
	unsigned tasks = 0;
	i = 0;
	for (AudioStream *p = first_update; p; p = p->next_update, i++) {
		int task = par_in_task[i];
		if (task == -2) {
			task = tasks < PAR_MAX_TASKS ? (int)tasks++ : -1;	// a source
		}
		if (par_feedback_in[i] || (parallel_allowed && !parallel_allowed(p))) {
			task = -1;
		}
		p->update_task = task;
		for (AudioConnection *c = p->destination_list; c; c = c->next_dest) {
			if (!c->isConnected || !c->dst) continue;
			unsigned d = c->dst->sort_index;
			if (d >= n || d <= i) continue;		// feedback: above
			if (par_in_task[d] == -2) {
				par_in_task[d] = task;
			} else if (par_in_task[d] != task) {
				par_in_task[d] = -1;		// fed by two tasks (or the tail)
			}
		}
	}

	// the objects task by task (a counting sort, stable), the tail
	for (unsigned t = 0; t <= tasks; t++) par_first[t] = 0;
	for (AudioStream *p = first_update; p; p = p->next_update) {
		if (p->update_task >= 0) par_first[p->update_task + 1]++;
	}
	for (unsigned t = 0; t < tasks; t++) par_first[t + 1] += par_first[t];
	for (unsigned t = 0; t < tasks; t++) par_order[t] = par_first[t];	// the fill positions
	for (AudioStream *p = first_update; p; p = p->next_update) {
		if (p->update_task >= 0) {
			par_objects[par_order[p->update_task]++] = p;
		} else {
			par_tail[par_ntail++] = p;
		}
	}
	for (unsigned t = 0; t < tasks; t++) {
		par_order[t] = t;
		par_task_k[t] = 0;
		par_task_split[t] = -1;
		// the head: the source that started the task (a task whose source
		// went to the tail is empty: everything it feeds went with it)
		if (par_first[t] < par_first[t + 1]) par_objects[par_first[t]]->update_head = true;
	}
	par_ntasks = tasks;
	// the task-to-tail connections: pending slots while the next block's
	// tasks render during the tail
	for (AudioStream *p = first_update; p; p = p->next_update) {
		if (p->update_task < 0) continue;
		for (AudioConnection *c = p->destination_list; c; c = c->next_dest) {
			if (!c->isConnected || !c->dst) continue;
			const unsigned d = c->dst->sort_index;
			if (d >= n || c->dst->update_task >= 0) continue;
			if (par_nedges >= SORT_MAX_EDGES) return;	// serial
			c->to_tail = true;
			par_edges[par_nedges++] = c;
		}
	}
	par_sort_tasks();
	par_blocks_to_order = PAR_SORT_EVERY;
	parallel_tasks = tasks;
	parallel_serial = par_ntail;
	par_valid = true;
}

inline void AudioStream::update_object(AudioStream *p, bool per_object)
{
	if (!p->active) return;
	if (!per_object) {
		p->update();
		return;
	}
	uint64_t cycles = audio_cycle_counter();
	p->update();
	cycles = (audio_cycle_counter() - cycles) >> AUDIO_CYCLES_SHIFT;
	if (cycles > 0xFFFFFFFFu) cycles = 0xFFFFFFFFu;
	p->cpu_cycles = cycles;
	if (cycles > p->cpu_cycles_max) p->cpu_cycles_max = cycles;
}

// a task's head, whole: begin_parts(), its parts in order, join_parts() (the
// same as its update(); the scheduler learns k); with an entry and per
// object times, each part timed
void AudioStream::update_head_object(AudioStream *p, bool per_object)
{
	const unsigned t = p->update_task;
	if (!p->active) {
		par_task_k[t] = 0;
		return;
	}
	const int e = par_task_split[t];
	const bool timed = per_object && e >= 0;
	const uint64_t start = per_object ? audio_cycle_counter() : 0;
	const unsigned k = p->begin_parts();
	par_task_k[t] = k;
	if (k) {
		const bool reverse = p->parts_reversed();
		for (unsigned i = 0; i < k; i++) {
			const unsigned part = reverse ? k - 1 - i : i;
			if (timed && part < PAR_MAX_PARTS) {
				const uint64_t c = audio_cycle_counter();
				p->update_part(part);
				par_split[e].part_cost[part] = (audio_cycle_counter() - c) >> AUDIO_CYCLES_SHIFT;
			} else {
				p->update_part(part);
			}
		}
	}
	p->join_parts();
	if (per_object) {
		uint64_t cycles = (audio_cycle_counter() - start) >> AUDIO_CYCLES_SHIFT;
		if (cycles > 0xFFFFFFFFu) cycles = 0xFFFFFFFFu;
		p->cpu_cycles = cycles;
		if (cycles > p->cpu_cycles_max) p->cpu_cycles_max = cycles;
	}
}

// a task not split, whole
void AudioStream::parallel_run_task(unsigned t, bool per_object, uint32_t stamp)
{
	const unsigned first = par_first[t], end = par_first[t + 1];
	if (first == end) return;
	AudioStream *head = par_objects[first];
	const int e = par_task_split[t];
	const uint64_t start = (per_object || par_walls) && e >= 0 ? audio_cycle_counter() : 0;
	head->pre_stamp = stamp;
	update_head_object(head, per_object);
	for (unsigned i = first + 1; i < end; i++) {
		AudioStream *p = par_objects[i];
		p->pre_stamp = stamp;
		update_object(p, per_object);
	}
	if (start) {
		par_split[e].wall_start = start;
		par_split[e].wall_end = audio_cycle_counter();
		par_split[e].wall_timed = true;
	}
}

// a parts item: its parts below this block's k (reversed: the split's items
// taken from the other end, each item's parts k-1..0)
void AudioStream::parallel_run_parts(unsigned item, bool per_object)
{
	const par_item_t &it = par_items[item];
	par_split_t &s = par_split[it.split];
	const bool reverse = s.reverse;
	const unsigned k = s.k;
	const par_item_t &mine = reverse ? par_items[s.first_item + s.nitems - 1 - it.index] : it;
	AudioStream *head = par_objects[par_first[s.task]];
	const bool whole = s.whole;
	// the unsplit reference: the first of its items claimed renders all
	if (whole && __atomic_exchange_n(&s.whole_claimed, true, __ATOMIC_RELAXED)) return;
	const unsigned k_whole = k < s.k_plan ? k : s.k_plan;
	const unsigned n = whole ? k_whole : mine.end - mine.first;
	for (unsigned i = 0; i < n; i++) {
		const unsigned part = whole ? (reverse ? k_whole - 1 - i : i)
					    : par_part_seq[reverse ? mine.end - 1 - i : mine.first + i];
		if (part >= k) continue;
		if (per_object) {
			const uint64_t c = audio_cycle_counter();
			head->update_part(part);
			s.part_cost[part] = (audio_cycle_counter() - c) >> AUDIO_CYCLES_SHIFT;
		} else {
			head->update_part(part);
		}
	}
}

// the thread that finished a split task's last item: the parts beyond the
// sort's k, join_parts(), the task's other objects
void AudioStream::parallel_join(unsigned split, unsigned thread, bool per_object, uint32_t stamp)
{
	par_split_t &s = par_split[split];
	const unsigned first = par_first[s.task], end = par_first[s.task + 1];
	AudioStream *head = par_objects[first];
	const uint64_t start = per_object ? audio_cycle_counter() : 0;
	for (unsigned part = s.k_plan; part < s.k; part++) {
		head->update_part(s.reverse ? s.k - 1 - (part - s.k_plan) : part);
	}
	if (s.active) head->join_parts();
	if (per_object) s.join_cost = (audio_cycle_counter() - start) >> AUDIO_CYCLES_SHIFT;
	for (unsigned i = first + 1; i < end; i++) {
		AudioStream *p = par_objects[i];
		p->pre_stamp = stamp;
		update_object(p, per_object);
	}
	if (per_object || par_walls) s.wall_end = audio_cycle_counter();
	__atomic_fetch_add(thread ? &par_sync.joins_helper : &par_sync.joins_audio, 1, __ATOMIC_RELAXED);
}

// the audio core, after the publish and the wake: each split task's
// begin_parts(), then its items released for claiming
void AudioStream::parallel_begin_splits(bool per_object, uint32_t stamp)
{
	for (unsigned i = 0; i < par_nsplit; i++) {
		par_split_t &s = par_split[par_split_active[i]];
		AudioStream *head = par_objects[par_first[s.task]];
		head->pre_stamp = stamp;
		s.active = head->active;
		const uint64_t start = per_object || par_walls ? audio_cycle_counter() : 0;
		s.wall_start = start;
		const unsigned k = s.active ? head->begin_parts() : 0;
		if (per_object) s.begin_cost = (audio_cycle_counter() - start) >> AUDIO_CYCLES_SHIFT;
		par_task_k[s.task] = k;
		s.k = k;
		s.reverse = k && head->parts_reversed();
		// the unsplit reference while the whole window is stale: on every
		// other block with wall times
		s.whole = par_walls && k && s.ref_want && s.ref_gap == 0;
		__atomic_store_n(&s.whole_claimed, false, __ATOMIC_RELAXED);	// released below
		if (s.whole) {
			s.ref_gap = 1;
		} else if (par_walls && s.ref_gap) {
			s.ref_gap--;
		}
		__atomic_store_n(&s.left, s.nitems, __ATOMIC_RELAXED);
		__atomic_fetch_and(&par_sync.claim, ~(uint64_t)s.mask, __ATOMIC_RELEASE);
		__atomic_fetch_and(&par_sync.held, ~(uint64_t)s.mask, __ATOMIC_RELEASE);
	}
	// then the other tasks' items
	if (par_held_tasks) {
		__atomic_fetch_and(&par_sync.claim, ~(uint64_t)par_held_tasks, __ATOMIC_RELEASE);
		__atomic_fetch_and(&par_sync.held, ~(uint64_t)par_held_tasks, __ATOMIC_RELEASE);
	}
}

// render thread `thread` (0: the audio core) claims an item of the current
// block and renders it; false: none left
bool AudioStream::parallel_claim(unsigned thread)
{
	uint64_t word = __atomic_load_n(&par_sync.claim, __ATOMIC_ACQUIRE);
	unsigned k;
	for (;;) {
		const unsigned items = (word >> PAR_ITEMS_SHIFT) & 63;
		const uint32_t all = items >= 32 ? ~0u : (1u << items) - 1;
		const uint32_t unclaimed = ~(uint32_t)word & all;
		if (unclaimed == 0) return false;
		// from this thread's start on, else the first free one (a stale
		// par_claimers only moves the start)
		// voice parts first (their split tasks are the critical path),
		// the lowest first
		const uint32_t parts = unclaimed & __atomic_load_n(&par_parts_mask, __ATOMIC_RELAXED);
		if (parts) {
			k = __builtin_ctz(parts);
		} else {
			const unsigned threads = __atomic_load_n(&par_claimers, __ATOMIC_RELAXED);
			const unsigned start = thread < threads ? thread * items / threads : 0;
			const uint32_t ahead = unclaimed & (~0u << start);
			k = __builtin_ctz(ahead ? ahead : unclaimed);
		}
		if (__atomic_compare_exchange_n(&par_sync.claim, &word, word | (1u << k), true,
						__ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) break;
	}
	// the audio core's flush-to-zero / default NaN / rounding bits (written
	// before the publish, which the claim synchronizes with)
	const uint32_t fp_mode = par_fp_mode;
	if (audio_fp_mode() != fp_mode) {
		audio_fp_mode_set(fp_mode);
		__atomic_fetch_add(&par_sync.fp_sets, 1, __ATOMIC_RELAXED);
	}
	const par_item_t &it = par_items[k];
	if (thread && par_handoff_delay && (it.split >= 0 || par_handoff_delay_all)) {
		// test aid: a slower hand-off (a Cortex-A7's on the desktop), the
		// voice items only (all: every item)
		const uint64_t until = audio_cycle_counter() + par_handoff_delay;
		while (audio_cycle_counter() < until) audio_cpu_relax();
	}
	const bool per_object = par_per_object;
	const uint32_t stamp = par_claim_stamp;		// the pre-render's, else 0
	if (it.split < 0) {
		for (unsigned j = it.first; j < it.end; j++) {
			parallel_run_task(par_norder[j], per_object, stamp);
		}
	} else {
		parallel_run_parts(k, per_object);
		// the last of the split's items: the join
		if (__atomic_fetch_sub(&par_split[it.split].left, 1, __ATOMIC_ACQ_REL) == 1) {
			parallel_join(it.split, thread, per_object, stamp);
		}
	}
	__atomic_fetch_add(&par_sync.done, 1, __ATOMIC_RELEASE);
	return true;
}

// a helper: the items it can claim (with the audio core's floating-point
// bits; a platform whose helper core does other work restores its own after
// this, Circle's audio_worker_poll()). Parts items still held (their task's
// begin_parts() runs on the audio core) are waited for.
void AudioStream::parallel_run_tasks(unsigned helper)
{
	for (;;) {
		if (parallel_claim(1 + helper)) {
			__atomic_fetch_add(&par_sync.helped, 1, __ATOMIC_RELAXED);
			continue;
		}
		const uint64_t held = __atomic_load_n(&par_sync.held, __ATOMIC_ACQUIRE);
		const uint64_t word = __atomic_load_n(&par_sync.claim, __ATOMIC_RELAXED);
		if ((uint32_t)held != 0 && (uint32_t)(held >> 32) == par_serial_of_claim(word)) {
			audio_cpu_relax();
			continue;
		}
		// none held: released before held was cleared, so one more claim
		// sees them
		if (!parallel_claim(1 + helper)) break;
		__atomic_fetch_add(&par_sync.helped, 1, __ATOMIC_RELAXED);
	}
}

// the audio core: a block's tasks up for claiming (no task runs now); the
// parts items held until parallel_begin_splits(). Only inside the parallel
// phase (after audio_parallel_begin()): a helper still in
// parallel_run_tasks() from the last phase claims at once, and its lock
// calls must take the render threads' lock; before the phase they took the
// audio lock, which the audio core holds through update_all(), and the
// audio core waited in parallel_wait() for that item: a deadlock (the Pi 2
// under JACK, SCHED_FIFO, after minutes; LINUX_BUILD_PLAN.md)
void AudioStream::parallel_publish(unsigned items)
{
	par_fp_mode = audio_fp_mode();
	__atomic_store_n(&par_claimers, par_item_threads, __ATOMIC_RELAXED);
	__atomic_store_n(&par_sync.done, 0, __ATOMIC_RELAXED);
	++par_claim_serial;
	const uint64_t claim = par_claim_serial << PAR_SERIAL_SHIFT | (uint64_t)items << PAR_ITEMS_SHIFT;
	__atomic_store_n(&par_sync.held, (uint64_t)par_serial_of_claim(claim) << 32 | par_held_mask, __ATOMIC_RELAXED);
	__atomic_store_n(&par_sync.claim, claim | par_held_mask, __ATOMIC_RELEASE);
	if (par_nsplit) parallel_split_blocks++;
}

// the audio core claims too (it never only waits), then waits for the items
// a helper claimed
void AudioStream::parallel_wait(void)
{
	while (parallel_claim(0)) ;
	for (unsigned i = 0; i < par_nsplit; i++) {
		if (__atomic_load_n(&par_split[par_split_active[i]].left, __ATOMIC_RELAXED)) {
			parallel_joins_late++;		// diagnostics: the audio core waits for parts
		}
	}
	while (__atomic_load_n(&par_sync.done, __ATOMIC_ACQUIRE) < par_nitems) {
		audio_cpu_relax();
	}
}

// after the tail: the pre-rendered tasks' blocks into the tail's inputs. An
// input the tail did not take keeps its block and the new one is dropped,
// as transmit() does in the serial order (tail, then the next tasks)
void AudioStream::parallel_deliver(void)
{
	for (unsigned e = 0; e < par_nedges; e++) {
		AudioConnection *c = par_edges[e];
		audio_block_t *block = c->pending;
		if (block == NULL) continue;
		c->pending = NULL;
		audio_block_t **slot = &c->dst->inputQueue[c->dest_index];
		if (*slot == NULL) {
			*slot = block;
		} else {
			release(block);
		}
	}
}

// the audio core: the objects in update order (task heads as their parts),
// without those a pre-render rendered (skip_prerendered)
void AudioStream::update_serially(bool per_object, bool skip_prerendered)
{
	for (AudioStream *p = first_update; p; p = p->next_update) {
		if (skip_prerendered && p->pre_stamp == par_pre_serial) continue;
		if (p->update_head) {
			update_head_object(p, per_object);
		} else {
			update_object(p, per_object);
		}
	}
}

// the audio core, under the audio lock
//
// The overlap: with more_follow (another block of the device's period
// follows at once), the helpers render the next block's tasks while the
// audio core runs this block's tail, then the audio core claims what is
// left; their transmits into tail objects wait in the connections'
// pending slots, delivered after the tail (parallel_deliver()), so the tail
// reads this block's inputs only. The next update_all() then runs only its
// tail (and pre-renders again). The first block of a burst renders its own
// tasks: an event before it (MIDI, UI, sequencer) is in it. All of it in
// one update_all(), under the audio lock: between calls no render thread
// runs and no block waits in a pending slot. The phase lock spans the tail
// too: its allocate() / release() run while the helpers' do. Split tasks:
// their begin_parts() after the wake (the next block's at the pre-render's
// publish), their parts and joins inside the items.
void AudioStream::parallel_update(bool per_object, bool more_follow)
{
	if (par_partitioned != update_graph_changes) parallel_partition();

	unsigned helpers = 0;
	if (par_requested > 1 && par_valid && par_ntasks > 1) {
		static unsigned retry;
		if (par_workers < par_requested - 1 && retry-- == 0) {
			// started from the audio core: the helpers inherit its scheduling
			// (real-time); fewer than asked for (Circle: the cores that poll):
			// again every 256 blocks
			par_workers = audio_workers_start(par_requested - 1);
			retry = 255;
		}
		helpers = par_requested - 1 < par_workers ? par_requested - 1 : par_workers;
	}

	const bool prerendered = par_prerendered;
	par_prerendered = false;
	if (prerendered && (!helpers || par_pre_partition != par_partitions)) {
		// the graph or the threads changed since the pre-render: in update
		// order, without the objects already rendered for this block
		update_serially(per_object, true);
		return;
	}
	if (!helpers) {
		update_serially(per_object, false);
		return;
	}

	if (par_item_threads != 1 + helpers) {
		par_item_threads = 1 + helpers;
		par_handoff_reset();		// measured with the old threads
		par_sort_tasks();
		par_blocks_to_order = PAR_SORT_EVERY;
	}
	par_per_object = per_object;

	const uint64_t start = audio_cycle_counter();
	const bool worth = par_gate_work >= par_gate_min;
	if (par_resort_holdoff) par_resort_holdoff--;
	if (!worth && !prerendered) {
		// the worth gate: too little to hand off, serially in update order
		// (the same output: tasks never feed each other, the tail runs
		// after them either way)
		update_serially(per_object, false);
		parallel_gated++;
		// the load rose since the costs were measured (notes started): a
		// timed block and a sort now instead of at the next regular one
		if (   !per_object && !par_resort && !par_resort_holdoff
		    && audio_cycle_counter() - start > par_serial_ticks + (par_gate_min << AUDIO_CYCLES_SHIFT)) {
			par_resort = true;		// update_all() times the next block
			par_resort_holdoff = 16;
		}
		parallel_sort_after(per_object);
		return;
	}

	// the helpers spin (hot) when the last update_all() of this burst woke
	// them, or a phase of this call did
	bool hot = par_last_more_follow;
	par_last_more_follow = more_follow;
	// walls on timed blocks, every block with the diagnostics, and every
	// 4th block while there are tasks with parts (the automatic split's
	// windows, its hand-off samples; with fixed thresholds the references)
	static unsigned wall_blocks;
	par_walls =    per_object || par_diag
		    || ((par_split_us == PARALLEL_AUTO ? par_entries : par_nsplit) && (++wall_blocks & 3) == 0);
	if (!prerendered) {
		par_claim_stamp = 0;
		audio_parallel_begin();		// before the publish (parallel_publish())
		parallel_publish(par_nitems);
		audio_workers_wake(parallel_run_tasks, helpers);
		parallel_begin_splits(per_object, 0);
		parallel_wait();
		audio_parallel_end();
		parallel_account(per_object, hot, false);
		hot = true;
	} else {
		parallel_overlap_blocks++;
	}
	const uint64_t tail = audio_cycle_counter();

	if (more_follow && par_overlap && worth) {
		// the next block's tasks during this tail
		par_claim_stamp = ++par_pre_serial;
		__atomic_store_n(&parallel_pre_active, true, __ATOMIC_RELAXED);
		audio_parallel_begin();
		parallel_publish(par_nitems);
		audio_workers_wake(parallel_run_tasks, helpers);
		parallel_begin_splits(per_object, par_claim_stamp);
		for (unsigned i = 0; i < par_ntail; i++) {
			update_object(par_tail[i], per_object);
		}
		const uint64_t tail_end = audio_cycle_counter();
		parallel_wait();
		audio_parallel_end();
		__atomic_store_n(&parallel_pre_active, false, __ATOMIC_RELAXED);
		parallel_deliver();
		par_prerendered = true;
		par_pre_partition = par_partitions;
		parallel_tail_ticks += tail_end - tail;
		parallel_overlap_ticks += audio_cycle_counter() - tail_end;
		parallel_account(per_object, hot, true);
	} else {
		for (unsigned i = 0; i < par_ntail; i++) {
			update_object(par_tail[i], per_object);
		}
		parallel_tail_ticks += audio_cycle_counter() - tail;
	}
	parallel_phase_ticks += tail - start;
	parallel_blocks++;
	parallel_helped = __atomic_load_n(&par_sync.helped, __ATOMIC_RELAXED);
	parallel_items = par_nitems;
	parallel_fp_mode = par_fp_mode;
	parallel_fp_sets = __atomic_load_n(&par_sync.fp_sets, __ATOMIC_RELAXED);
	parallel_joins_helper = __atomic_load_n(&par_sync.joins_helper, __ATOMIC_RELAXED);
	parallel_joins_audio = __atomic_load_n(&par_sync.joins_audio, __ATOMIC_RELAXED);
	parallel_sort_after(per_object);
}

// after a phase: a split head's cost (its begin, parts and join) on timed
// blocks; the diagnostics (timed blocks, or every block with
// parallel_diagnostics_set()): the split tasks' wall time against the ideal
// (begin, the items' makespan on the render threads, join: the rest is the
// hand-off and the other items in the way; per item it is the hand-off
// estimate the automatic split uses), the whole
// tasks' with parts, apart for phases whose helpers were spinning (hot)
void AudioStream::parallel_account(bool per_object, bool hot, bool prerender)
{
	if (!par_walls) return;
	for (unsigned i = 0; i < par_nsplit; i++) {
		const par_split_t &s = par_split[par_split_active[i]];
		const unsigned k = s.k < s.k_plan ? s.k : s.k_plan;
		uint64_t cycles = s.begin_cost + s.join_cost;
		for (unsigned p = 0; p < k; p++) cycles += s.part_cost[p];
		// the items' makespan on the render threads (longest first onto
		// the least loaded)
		uint64_t item[PAR_MAX_SPLIT_ITEMS], load[PAR_MAX_SPLIT_ITEMS] = {};
		for (unsigned j = 0; j < s.nitems; j++) {
			const par_item_t &it = par_items[s.first_item + j];
			uint64_t sum = 0;
			for (unsigned q = it.first; q < it.end; q++) {
				if (par_part_seq[q] < k) sum += s.part_cost[par_part_seq[q]];
			}
			unsigned i = j;
			while (i > 0 && item[i - 1] < sum) {
				item[i] = item[i - 1];
				i--;
			}
			item[i] = sum;
		}
		// a pre-render's items run beside the tail: the helpers only (the
		// audio core joins after the tail)
		unsigned threads = prerender && par_item_threads > 1 ? par_item_threads - 1 : par_item_threads;
		if (threads > PAR_MAX_SPLIT_ITEMS) threads = PAR_MAX_SPLIT_ITEMS;
		uint64_t longest = 0;
		for (unsigned j = 0; j < s.nitems; j++) {
			unsigned least = 0;
			for (unsigned i = 1; i < threads; i++) {
				if (load[i] < load[least]) least = i;
			}
			load[least] += item[j];
			if (load[least] > longest) longest = load[least];
		}
		const uint64_t wall = s.wall_end - s.wall_start;
		par_split_t &w = par_split[par_split_active[i]];
		const uint64_t task_cost = par_cost[s.task] - (par_first[s.task + 1] - par_first[s.task]);
		if (k && s.whole) {
			// the unsplit reference (item 0 rendered all parts)
			parallel_whole_wall_ticks[hot] += wall;
			parallel_whole_timed[hot]++;
			parallel_split_refs++;
			w.refs++;
			if (per_object || !par_wall_jumped(w.walls[0], wall >> AUDIO_CYCLES_SHIFT)) {
				par_wall_add(w.walls[0], wall >> AUDIO_CYCLES_SHIFT, task_cost, s.k, 0);
			}
			if (w.walls[0].n >= PAR_WALL_MIN) w.ref_want = false;
		} else if (k) {
			const uint64_t ideal = (s.begin_cost + longest + s.join_cost) << AUDIO_CYCLES_SHIFT;
			parallel_split_wall_ticks[hot] += wall;
			parallel_split_ideal_ticks[hot] += ideal;
			parallel_split_timed[hot]++;
			const bool same_items = w.walls[1].items == s.nitems;
			if (per_object || !same_items || !par_wall_jumped(w.walls[1], wall >> AUDIO_CYCLES_SHIFT)) {
				par_wall_add(w.walls[1], wall >> AUDIO_CYCLES_SHIFT, task_cost, s.k, s.nitems);
				par_handoff_sample(((wall > ideal ? wall - ideal : 0) >> AUDIO_CYCLES_SHIFT) / s.nitems, hot);
			}
		}
		if (!per_object) continue;
		if (cycles > 0xFFFFFFFFu) cycles = 0xFFFFFFFFu;
		AudioStream *head = par_objects[par_first[s.task]];
		head->cpu_cycles = cycles;
		if (cycles > head->cpu_cycles_max) head->cpu_cycles_max = cycles;
	}
	for (unsigned e = 0; e < PAR_MAX_SPLITS; e++) {
		par_split_t &s = par_split[e];
		if (!s.used || !s.wall_timed) continue;
		s.wall_timed = false;
		const unsigned k = par_task_k[s.task];
		if (k) {
			const uint64_t wall = s.wall_end - s.wall_start;
			parallel_whole_wall_ticks[hot] += wall;
			parallel_whole_timed[hot]++;
			// whole: its window (k > 1: the task's parts in one run)
			if (k > 1 && (per_object || !par_wall_jumped(s.walls[0], wall >> AUDIO_CYCLES_SHIFT))) {
				par_wall_add(s.walls[0], wall >> AUDIO_CYCLES_SHIFT,
					     par_cost[s.task] - (par_first[s.task + 1] - par_first[s.task]), k, 0);
			}
		}
	}
}

void AudioStream::parallel_diagnostics_set(bool on)
{
	par_diag = on;
	parallel_set(par_requested);	// the statistics from here
}

// after a block with per object times: the tasks sorted and bundled again
// every PAR_SORT_EVERY such blocks, or at once when the worth gate saw the
// load rise (par_resort)
void AudioStream::parallel_sort_after(bool per_object)
{
	if (!per_object) return;
	if (par_resort || --par_blocks_to_order == 0) {
		const bool was_worth = par_gate_work >= par_gate_min;
		par_sort_tasks();
		par_blocks_to_order = PAR_SORT_EVERY;
		par_resort = false;
		if (!was_worth && par_gate_work >= par_gate_min) parallel_gate_opened++;
	}
}

bool AudioStream::parallel_timing_wanted(void)
{
	return par_resort;
}

void AudioStream::update_all(bool more_follow)
{
	audio_lock_set(AUDIO_LOCK_UPDATE);

#ifdef MDT_HOST
	// the host builds' counter is clock_gettime(), which per object took
	// ~10 % of the rendering (and is a system call where the vDSO can't
	// read the counter: ~900 ns each on the Galaxy S5 mini): per object
	// every 64th update only (MDT reads only the totals,
	// AudioProcessorUsage(); the scheduler orders its tasks every 64)
	static unsigned updates;
	const bool per_object = (++updates & 63) == 0 || parallel_timing_wanted();
#else
	const bool per_object = true;
#endif

	// Circle port: after connections changed, first the order
	update_order();

	// silence skipping: one more update (audio_silent_updates())
	__atomic_store_n(&silence_updates, silence_updates + 1, __ATOMIC_RELAXED);

	uint64_t totalcycles = audio_cycle_counter();
	// Circle port: the objects in update order, or tasks on several
	// threads, then the serial tail (parallel_set())
	parallel_update(per_object, more_follow);
	totalcycles = (audio_cycle_counter() - totalcycles) >> AUDIO_CYCLES_SHIFT;
	if (totalcycles > 0xFFFFFFFFu) totalcycles = 0xFFFFFFFFu;
	AudioStream::cpu_cycles_total = totalcycles;
	if (totalcycles > AudioStream::cpu_cycles_total_max)
		AudioStream::cpu_cycles_total_max = totalcycles;

	audio_lock_clear(AUDIO_LOCK_UPDATE);
}

