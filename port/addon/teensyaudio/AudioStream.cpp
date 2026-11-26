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

uint16_t AudioStream::cpu_cycles_total = 0;
uint16_t AudioStream::cpu_cycles_total_max = 0;
uint16_t AudioStream::memory_used = 0;
uint16_t AudioStream::memory_used_max = 0;
AudioConnection* AudioStream::unused = NULL; // linked list of unused but not destructed connections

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
	__enable_irq();
	index = p - memory_pool_available_mask;
	block = memory_pool + ((index << 5) + (31 - n));
	block->ref_count = 1;
	if (used > memory_used_max) memory_used_max = used;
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
	for (AudioConnection *c = destination_list; c != NULL; c = c->next_dest) {
		if (c->src_index == index) {
			if (c->dst->inputQueue[c->dest_index] == NULL) {
				c->dst->inputQueue[c->dest_index] = block;
				block->ref_count++;
			}
		}
	}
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
		in->ref_count--;
		in = p;
	}
	return in;
}

/**************************************************************************************/
// Constructor with no parameters: leave unconnected
AudioConnection::AudioConnection() 
	: src(NULL), dst(NULL),
	  src_index(0), dest_index(0),
	  isConnected(false)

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

void AudioStream::link_update(void)
{
	// the lock flags don't count: keep an __disable_irq() of the caller
	const bool locked = audio_lock_flags() & AUDIO_LOCK_IRQOFF;
	if (!locked) __disable_irq();
	update_key = update_created++;
	update_level = 0;
	sort_index = 0;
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

void AudioStream::update_all(void)
{
	AudioStream *p;

	audio_lock_set(AUDIO_LOCK_UPDATE);

#ifdef MDT_HOST
	// the host builds' counter is clock_gettime(), which per object took
	// ~10 % of the rendering: per object every 16th update only (MDT reads
	// only the totals, AudioProcessorUsage())
	static unsigned updates;
	const bool per_object = (++updates & 15) == 0;
#else
	const bool per_object = true;
#endif

	// Circle port: after connections changed, first the order
	update_order();

	uint64_t totalcycles = audio_cycle_counter();
	//digitalWriteFast(2, HIGH);
	for (p = AudioStream::first_update; p; p = p->next_update) {
		if (p->active && !per_object) {
			p->update();
		} else if (p->active) {
			uint64_t cycles = audio_cycle_counter();
			p->update();
			// TODO: traverse inputQueueArray and release
			// any input blocks that weren't consumed?
			cycles = (audio_cycle_counter() - cycles) >> AUDIO_CYCLES_SHIFT;
			if (cycles > 0xFFFF) cycles = 0xFFFF;
			p->cpu_cycles = cycles;
			if (cycles > p->cpu_cycles_max) p->cpu_cycles_max = cycles;
		}
	}
	//digitalWriteFast(2, LOW);
	totalcycles = (audio_cycle_counter() - totalcycles) >> AUDIO_CYCLES_SHIFT;
	if (totalcycles > 0xFFFF) totalcycles = 0xFFFF;
	AudioStream::cpu_cycles_total = totalcycles;
	if (totalcycles > AudioStream::cpu_cycles_total_max)
		AudioStream::cpu_cycles_total_max = totalcycles;

	audio_lock_clear(AUDIO_LOCK_UPDATE);
}

