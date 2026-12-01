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

namespace {

const unsigned PAR_MAX_TASKS = 1024;
const unsigned PAR_MAX_ITEMS = 32;		// par_sync.claim: serial << 38 | items << 32 | claimed mask
const unsigned PAR_ITEMS_SHIFT = 32;
const unsigned PAR_SERIAL_SHIFT = 38;

AudioStream *par_objects[SORT_MAX_OBJECTS];	// the tasks' objects, task by task, in update order
uint16_t par_first[PAR_MAX_TASKS + 1];		// task t: par_objects[par_first[t] .. par_first[t + 1] - 1]
uint16_t par_order[PAR_MAX_TASKS];		// tasks, longest first
uint32_t par_cost[PAR_MAX_TASKS];
uint16_t par_item[PAR_MAX_TASKS + 1];		// work items: par_order[par_item[k] .. par_item[k + 1] - 1]
unsigned par_nitems;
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
// largest, from the last per object times); else the block renders serially
unsigned par_gate_us = 30;			// parallel_gate_set()
uint64_t par_gate_work;				// at the last sort: total - largest task, in cpu_cycles
uint64_t par_gate_min;				// par_gate_us in cpu_cycles
uint64_t par_serial_ticks;			// at the last sort: all objects, counter ticks
bool par_resort;				// sort after the next (timed) block
unsigned par_resort_holdoff;			// blocks before the next early sort
bool par_per_object;				// this block: per object times
uint32_t par_claim_stamp;			// the claimed objects' pre_stamp (par_pre_serial or 0)

// the words the render threads write per claim, on cache lines of their own
// (no false sharing between the claim word, the counters and the data the
// threads only read)
struct alignas(64) par_sync_t {
	uint64_t claim;				// atomic: serial << 38 | items << 32 | claimed mask
	alignas(64) unsigned done;		// atomic: the block's items done
	unsigned helped;			// atomic: items the helpers rendered
	unsigned fp_sets;			// atomic: a claimer's fp bits differed, set
};
par_sync_t par_sync;
uint64_t par_claim_serial;
unsigned par_claimers;				// atomic: render threads of this phase (claim order)
uint32_t par_fp_mode;				// the audio core's audio_fp_mode() at the publish

void par_sort_tasks(void)
{
	uint64_t work = 0, largest = 0;
	for (unsigned t = 0; t < par_ntasks; t++) {
		uint32_t cost = 0;
		for (unsigned i = par_first[t]; i < par_first[t + 1]; i++) {
			cost += par_objects[i]->cpu_cycles + 1;
		}
		par_cost[t] = cost;
		const uint32_t measured = cost - (par_first[t + 1] - par_first[t]);
		work += measured;
		if (measured > largest) largest = measured;
	}
	// the worth gate's numbers (the +1 per object above only orders tasks
	// that measured 0)
	uint64_t tail = 0;
	for (unsigned i = 0; i < par_ntail; i++) tail += par_tail[i]->cpu_cycles;
	par_gate_work = work - largest;
	par_gate_min = ((uint64_t)par_gate_us * audio_cycle_counter_hz() / 1000000) >> AUDIO_CYCLES_SHIFT;
	par_serial_ticks = (work + tail) << AUDIO_CYCLES_SHIFT;
	// insertion sort: few tasks, mostly in order from the last time
	uint64_t total = 0;
	for (unsigned i = 1; i < par_ntasks; i++) {
		uint16_t t = par_order[i];
		unsigned j = i;
		while (j > 0 && par_cost[par_order[j - 1]] < par_cost[t]) {
			par_order[j] = par_order[j - 1];
			j--;
		}
		par_order[j] = t;
	}
	for (unsigned i = 0; i < par_ntasks; i++) total += par_cost[i];
	// work items of about total / (4 * threads): the long tasks alone, the
	// many small ones (a voice's envelope and filter, a peak meter) bundled,
	// so a block has a few dozen claims, not hundreds
	const unsigned threads = par_item_threads ? par_item_threads : 1;
	uint64_t target = total / (4 * threads) + 1;
	// at most PAR_MAX_ITEMS (every item but the last has >= target)
	if (target < total / (PAR_MAX_ITEMS - 1) + 1) target = total / (PAR_MAX_ITEMS - 1) + 1;
	par_nitems = 0;
	uint64_t sum = 0;
	for (unsigned i = 0; i < par_ntasks; i++) {
		if (sum == 0) par_item[par_nitems++] = i;
		sum += par_cost[par_order[i]];
		if (sum >= target) sum = 0;
	}
	par_item[par_nitems] = par_ntasks;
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

void AudioStream::parallel_set(unsigned threads)
{
	par_requested = threads < 1 ? 1 : threads;
	parallel_blocks = 0;		// the statistics from here
	parallel_phase_ticks = parallel_tail_ticks = 0;
	parallel_overlap_blocks = 0;
	parallel_overlap_ticks = 0;
	parallel_gated = 0;
	parallel_gate_opened = 0;
}

void AudioStream::parallel_gate_set(unsigned us)
{
	par_gate_us = us;
	par_gate_min = ((uint64_t)us * audio_cycle_counter_hz() / 1000000) >> AUDIO_CYCLES_SHIFT;
	parallel_set(par_requested);	// the statistics from here
}

unsigned AudioStream::parallel_gate(void)
{
	return par_gate_us;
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
		for (AudioConnection *c = p->destination_list; c; c = c->next_dest) {
			c->to_tail = false;	// pending is empty (parallel_deliver())
		}
	}
	parallel_tasks = parallel_serial = 0;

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
	for (unsigned t = 0; t < tasks; t++) par_order[t] = t;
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
	if (cycles > 0xFFFF) cycles = 0xFFFF;
	p->cpu_cycles = cycles;
	if (cycles > p->cpu_cycles_max) p->cpu_cycles_max = cycles;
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
		const unsigned threads = __atomic_load_n(&par_claimers, __ATOMIC_RELAXED);
		const unsigned start = thread < threads ? thread * items / threads : 0;
		const uint32_t ahead = unclaimed & (~0u << start);
		k = __builtin_ctz(ahead ? ahead : unclaimed);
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
	const bool per_object = par_per_object;
	const uint32_t stamp = par_claim_stamp;		// the pre-render's, else 0
	for (unsigned j = par_item[k]; j < par_item[k + 1]; j++) {
		const unsigned t = par_order[j];
		for (unsigned i = par_first[t]; i < par_first[t + 1]; i++) {
			AudioStream *p = par_objects[i];
			p->pre_stamp = stamp;
			update_object(p, per_object);
		}
	}
	__atomic_fetch_add(&par_sync.done, 1, __ATOMIC_RELEASE);
	return true;
}

// a helper: the items it can claim (with the audio core's floating-point
// bits; a platform whose helper core does other work restores its own after
// this, Circle's audio_worker_poll())
void AudioStream::parallel_run_tasks(unsigned helper)
{
	while (parallel_claim(1 + helper)) {
		__atomic_fetch_add(&par_sync.helped, 1, __ATOMIC_RELAXED);
	}
}

// the audio core: a block's tasks up for claiming (no task runs now)
void AudioStream::parallel_publish(unsigned items)
{
	par_fp_mode = audio_fp_mode();
	__atomic_store_n(&par_claimers, par_item_threads, __ATOMIC_RELAXED);
	__atomic_store_n(&par_sync.done, 0, __ATOMIC_RELAXED);
	__atomic_store_n(&par_sync.claim, ++par_claim_serial << PAR_SERIAL_SHIFT | (uint64_t)items << PAR_ITEMS_SHIFT,
			 __ATOMIC_RELEASE);
}

// the audio core claims too (it never only waits), then waits for the items
// a helper claimed
void AudioStream::parallel_wait(void)
{
	while (parallel_claim(0)) ;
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
// too: its allocate() / release() run while the helpers' do.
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
		for (AudioStream *p = first_update; p; p = p->next_update) {
			if (p->pre_stamp != par_pre_serial) update_object(p, per_object);
		}
		return;
	}
	if (!helpers) {
		for (AudioStream *p = first_update; p; p = p->next_update) {
			update_object(p, per_object);
		}
		return;
	}

	if (par_item_threads != 1 + helpers) {
		par_item_threads = 1 + helpers;
		par_sort_tasks();
		par_blocks_to_order = PAR_SORT_EVERY;
	}
	par_per_object = per_object;

	const uint64_t start = audio_cycle_counter();
	const bool worth = par_gate_work >= par_gate_min;
	if (!worth && !prerendered) {
		// the worth gate: too little to hand off, serially in update order
		// (the same output: tasks never feed each other, the tail runs
		// after them either way)
		for (AudioStream *p = first_update; p; p = p->next_update) {
			update_object(p, per_object);
		}
		parallel_gated++;
		// the load rose since the costs were measured (notes started): a
		// timed block and a sort now instead of at the next regular one
		if (par_resort_holdoff) par_resort_holdoff--;
		if (   !per_object && !par_resort && !par_resort_holdoff
		    && audio_cycle_counter() - start > par_serial_ticks + (par_gate_min << AUDIO_CYCLES_SHIFT)) {
			par_resort = true;		// update_all() times the next block
			par_resort_holdoff = 16;
		}
		parallel_sort_after(per_object);
		return;
	}

	if (!prerendered) {
		par_claim_stamp = 0;
		parallel_publish(par_nitems);
		audio_parallel_begin();
		audio_workers_wake(parallel_run_tasks, helpers);
		parallel_wait();
		audio_parallel_end();
	} else {
		parallel_overlap_blocks++;
	}
	const uint64_t tail = audio_cycle_counter();

	if (more_follow && par_overlap && worth) {
		// the next block's tasks during this tail
		par_claim_stamp = ++par_pre_serial;
		__atomic_store_n(&parallel_pre_active, true, __ATOMIC_RELAXED);
		parallel_publish(par_nitems);
		audio_parallel_begin();
		audio_workers_wake(parallel_run_tasks, helpers);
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
	parallel_sort_after(per_object);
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

	uint64_t totalcycles = audio_cycle_counter();
	// Circle port: the objects in update order, or tasks on several
	// threads, then the serial tail (parallel_set())
	parallel_update(per_object, more_follow);
	totalcycles = (audio_cycle_counter() - totalcycles) >> AUDIO_CYCLES_SHIFT;
	if (totalcycles > 0xFFFF) totalcycles = 0xFFFF;
	AudioStream::cpu_cycles_total = totalcycles;
	if (totalcycles > AudioStream::cpu_cycles_total_max)
		AudioStream::cpu_cycles_total_max = totalcycles;

	audio_lock_clear(AUDIO_LOCK_UPDATE);
}

