// audio_silence_core.cpp - silence skipping for the Teensy builds of MicroDexed-touch
//
// Not compiled on its own: pio_scripts/audio_silence.py builds the Teensy core's
// AudioStream.cpp with these parts inserted (into a copy in the build folder; the
// installed Teensyduino stays unchanged), the same engine the ports have in
// port/addon/teensyaudio/AudioStream.cpp:
//
//   - a block of zeros is not delivered to objects that treat a missing block as
//     silence (mixers, amplifiers),
//   - effects (reverbs, delays, chorus, filters, panorama ...) are not updated once
//     their output has been silent for a while and their input stays silent,
//   - synths that know they are silent (no voice playing) output a silent block
//     without rendering one: audio_transmit_silence(), audio_silent_updates().
//
// The core's AudioStream.h is not changed: the per-object state is a table here,
// so every library and object file sees the same class layout.
//
// The parts, between the markers, go to: PREFIX before AudioStream::transmit(),
// TRANSMIT as the body of AudioStream::transmit(), ISR as the body of
// software_isr() (update_all()), SUFFIX at the end of the file.

//@@PREFIX
// ---- MicroDexed-touch: silence skipping (pio_scripts/audio_silence.py) ----------
//   AUDIO_SKIP_NONE      always updated, always gets every block
//   AUDIO_SKIP_STATELESS output depends on the current input only (mixers,
//                        amplifiers): a zero block is not delivered, the object
//                        works on the missing block as silence
//   AUDIO_SKIP_STATEFUL  an effect with memory: gets a zero block in place of the
//                        missing one until it has output silence for quiet_k
//                        updates, then it is not updated while its inputs are silent
enum { AUDIO_SKIP_NONE = 0, AUDIO_SKIP_STATELESS = 1, AUDIO_SKIP_STATEFUL = 2 };

struct AudioSkipState		// 12 bytes
{
	AudioStream *obj;
	uint16_t quiet;		// updates since the last non-silent output
	uint16_t quiet_k;	// silent updates before skipping
	uint8_t policy;		// AUDIO_SKIP_*
	uint8_t elided;		// inputs whose zero block was not delivered
	uint8_t tx : 1, tx_nonzero : 1, tx_last : 1;
};

// in RAM1 (6 KB, zeroed at start), not in RAM2 (DMAMEM): RAM2 is also the heap
// MicroDexed-touch creates its audio objects in, and DMAMEM is not zeroed
#define AUDIO_SKIP_SLOTS 512	// a power of two, more than the objects (about 350)
static AudioSkipState audio_skip_table[AUDIO_SKIP_SLOTS];
static bool audio_skip_ready;
static audio_block_t *audio_skip_zero;		// held for ever: ref_count never drops to 0
static AudioStream *audio_skip_last;		// the last object put into the table

static inline unsigned audio_skip_hash(const AudioStream *p)
{
	return ((uint32_t) p * 2654435761u) >> 23;	// 9 bits
}

static AudioSkipState *audio_skip_find(const AudioStream *p)
{
	if (!audio_skip_ready) return nullptr;
	for (unsigned i = audio_skip_hash(p), n = 0; n < AUDIO_SKIP_SLOTS; i = (i + 1) & (AUDIO_SKIP_SLOTS - 1), n++) {
		AudioSkipState *s = &audio_skip_table[i];
		if (s->obj == p) return s;
		if (!s->obj) return nullptr;
	}
	return nullptr;
}

static AudioSkipState *audio_skip_insert(AudioStream *p)
{
	for (unsigned i = audio_skip_hash(p), n = 0; n < AUDIO_SKIP_SLOTS; i = (i + 1) & (AUDIO_SKIP_SLOTS - 1), n++) {
		AudioSkipState *s = &audio_skip_table[i];
		if (s->obj == p) return s;
		if (!s->obj) { s->obj = p; return s; }
	}
	return nullptr;		// table full: this object is never skipped
}

static bool audio_block_is_zero(const audio_block_t *block)
{
	if (block == audio_skip_zero) return true;
	const uint32_t *p = (const uint32_t *) block->data;
	const uint32_t *end = p + AUDIO_BLOCK_SAMPLES / 2;
	uint32_t acc = 0;
	do {
		acc |= p[0] | p[1] | p[2] | p[3];
		if (acc) return false;
		p += 4;
	} while (p < end);
	return true;
}

// the classes are recognized by weak references to their vtables (no RTTI); the
// same list as the ports' AudioStream.cpp
#define VT_STR2(x) #x
#define VT_STR(x) VT_STR2(x)
#define VT(name, mangled) extern "C" const void *name[] __asm__(VT_STR(__USER_LABEL_PREFIX__) mangled) __attribute__((weak))

VT(vt_mix2,  "_ZTV10AudioMixerILi2EE");
VT(vt_mix3,  "_ZTV10AudioMixerILi3EE");
VT(vt_mix4t, "_ZTV10AudioMixerILi4EE");
VT(vt_mix8,  "_ZTV10AudioMixerILi8EE");
VT(vt_mix14, "_ZTV10AudioMixerILi14EE");
VT(vt_mix17, "_ZTV10AudioMixerILi17EE");
VT(vt_mix20, "_ZTV10AudioMixerILi20EE");
VT(vt_mix44, "_ZTV10AudioMixerILi44EE");
VT(vt_mix4,  "_ZTV11AudioMixer4");
VT(vt_amp,   "_ZTV14AudioAmplifier");
VT(vt_peak,  "_ZTV16AudioAnalyzePeak");
VT(vt_s2m,   "_ZTV21AudioEffectStereoMono");
VT(vt_m2s,   "_ZTV21AudioEffectMonoStereo");
VT(vt_pan,   "_ZTV25AudioEffectStereoPanorama");
VT(vt_moddl, "_ZTV25AudioEffectModulatedDelay");
VT(vt_moddls,"_ZTV31AudioEffectModulatedDelayStereo");
VT(vt_flange,"_ZTV17AudioEffectFlange");
VT(vt_biquad,"_ZTV17AudioFilterBiquad");
VT(vt_svf,   "_ZTV24AudioFilterStateVariable");
VT(vt_plate, "_ZTV22AudioEffectPlateReverb");
VT(vt_mbc,   "_ZTV24AudioMultiBandCompressor");
VT(vt_dlyx,  "_ZTV25AudioEffectDelayExternal8");
VT(vt_dly,   "_ZTV16AudioEffectDelay");

#define AUDIO_SKIP_BLOCKS(ms)	((uint16_t) ((ms) * 44100u / (1000u * AUDIO_BLOCK_SAMPLES) + 1u))

static bool audio_skip_is(const void *vptr, const void **vt)
{
	return vt && vptr == (const void *) (vt + 2);	// Itanium C++ ABI: two entries in
}

static uint8_t audio_skip_classify(const AudioStream *p, uint16_t *quiet_k)
{
	const void *v = *(const void * const *) p;
#define IS(vt) audio_skip_is(v, vt)
	if (IS(vt_mix2) || IS(vt_mix3) || IS(vt_mix4t) || IS(vt_mix8) || IS(vt_mix14)
	    || IS(vt_mix17) || IS(vt_mix20) || IS(vt_mix44) || IS(vt_mix4) || IS(vt_amp)) {
		*quiet_k = 0;
		return AUDIO_SKIP_STATELESS;
	}
	// one silent update: a peak meter reads 0 once, stereo-mono (which drops both
	// blocks when one is missing) sees both inputs until it is skipped
	if (IS(vt_peak) || IS(vt_s2m)) {
		*quiet_k = 1;
		return AUDIO_SKIP_STATEFUL;
	}
	if (IS(vt_dlyx) || IS(vt_dly)) {
		*quiet_k = AUDIO_SKIP_BLOCKS(10500);	// longer than the longest delay (10 s)
		return AUDIO_SKIP_STATEFUL;
	}
	if (IS(vt_m2s) || IS(vt_pan) || IS(vt_moddl) || IS(vt_moddls) || IS(vt_flange)
	    || IS(vt_biquad) || IS(vt_svf) || IS(vt_plate) || IS(vt_mbc)) {
		*quiet_k = AUDIO_SKIP_BLOCKS(500);
		return AUDIO_SKIP_STATEFUL;
	}
#undef IS
	return AUDIO_SKIP_NONE;
}
// ---- end of silence skipping helpers --------------------------------------------

//@@TRANSMIT
	// MicroDexed-touch: silence skipping (pio_scripts/audio_silence.py)
	AudioSkipState *self = audio_skip_find(this);
	bool zero = audio_skip_zero && audio_block_is_zero(block);
	if (self) {
		self->tx = 1;
		if (!zero) self->tx_nonzero = 1;
	}
	// index 0xFF with the silent block: every output (a skipped object's silence)
	bool all = index == 0xFF && block == audio_skip_zero;
	for (AudioConnection *c = destination_list; c != NULL; c = c->next_dest) {
		if (all || c->src_index == index) {
			AudioStream *dst = c->dst;
			unsigned i = c->dest_index;
			if (dst->inputQueue[i] == NULL) {
				AudioSkipState *d = zero ? audio_skip_find(dst) : nullptr;
				if (d && (d->policy == AUDIO_SKIP_STATELESS || (d->policy == AUDIO_SKIP_STATEFUL && i < 8))) {
					d->elided |= 1u << (i < 8 ? i : 7);
				} else {
					dst->inputQueue[i] = block;
					block->ref_count++;
				}
			}
		}
	}

//@@ISR
	// MicroDexed-touch: the update with silence skipping (pio_scripts/audio_silence.py)
	AudioStream *p;

	uint32_t totalcycles = ARM_DWT_CYCCNT;

	// the silent block, and the objects made since the last update into the table
	// (once the block pool exists: the graph runs before AudioMemory())
	if (!audio_skip_zero) {
		audio_skip_zero = AudioStream::allocate();
	}
	if (audio_skip_zero) {
		memset(audio_skip_zero->data, 0, sizeof audio_skip_zero->data);	// in case someone wrote to it
		audio_skip_ready = true;
		p = audio_skip_last ? audio_skip_last->next_update : AudioStream::first_update;
		for (; p; p = p->next_update) {
			AudioSkipState *s = audio_skip_insert(p);
			if (s) s->policy = audio_skip_classify(p, &s->quiet_k);
			audio_skip_last = p;
		}
	}

	for (p = AudioStream::first_update; p; p = p->next_update) {
		if (p->active) {
			uint32_t cycles = ARM_DWT_CYCCNT;
			AudioSkipState *s = audio_skip_find(p);
			bool fed = false;
			if (s && s->policy != AUDIO_SKIP_NONE) {
				unsigned elided = s->elided;
				s->elided = 0;
				bool silent = true;	// no real (non-zero or undelivered) input block
				for (unsigned i = 0; i < p->num_inputs; i++) {
					if (p->inputQueue[i]) { silent = false; break; }
				}
				if (silent && (s->policy == AUDIO_SKIP_STATELESS || s->quiet >= s->quiet_k)) {
					// skipped: output what it would have output, silence
					if (s->policy == AUDIO_SKIP_STATELESS ? elided != 0 : s->tx_last) {
						p->transmit(audio_skip_zero, 0xFF);	// on every output
					}
					p->cpu_cycles = 0;
					continue;
				}
				if (s->policy == AUDIO_SKIP_STATEFUL) {
					for (unsigned m = elided, i = 0; m; m >>= 1, i++) {
						if ((m & 1) && !p->inputQueue[i]) {
							p->inputQueue[i] = audio_skip_zero;
							audio_skip_zero->ref_count++;
						}
					}
				}
				fed = !silent;
			}
			if (s) s->tx = s->tx_nonzero = 0;
			p->update();
			if (s) {
				s->tx_last = s->tx;
				if (fed || s->tx_nonzero) s->quiet = 0;
				else if (s->quiet < 0xFFFF) s->quiet++;
			}
			// TODO: traverse inputQueueArray and release
			// any input blocks that weren't consumed?
			cycles = (ARM_DWT_CYCCNT - cycles) >> 6;
			p->cpu_cycles = cycles;
			if (cycles > p->cpu_cycles_max) p->cpu_cycles_max = cycles;
		}
	}
	totalcycles = (ARM_DWT_CYCCNT - totalcycles) >> 6;
	AudioStream::cpu_cycles_total = totalcycles;
	if (totalcycles > AudioStream::cpu_cycles_total_max)
		AudioStream::cpu_cycles_total_max = totalcycles;

	asm("DSB");

//@@SUFFIX

// ---- MicroDexed-touch: silence skipping for the synths --------------------------
// a silent block without rendering one (transmit() is protected: reached through
// a pointer to the member, taken in a derived class)
struct AudioSkipAccess : public AudioStream
{
	static void tx(AudioStream &stream, audio_block_t *block, unsigned char index)
	{
		void (AudioStream::*pTransmit)(audio_block_t *, unsigned char) = &AudioSkipAccess::transmit;
		(stream.*pTransmit)(block, index);
	}
};

void audio_transmit_silence(AudioStream &stream, unsigned char index)
{
	if (audio_skip_zero) AudioSkipAccess::tx(stream, audio_skip_zero, index);
}

// the updates since the last non-silent output of this object
uint16_t audio_silent_updates(const AudioStream &stream)
{
	AudioSkipState *s = audio_skip_find(&stream);
	return s ? s->quiet : 0;
}
