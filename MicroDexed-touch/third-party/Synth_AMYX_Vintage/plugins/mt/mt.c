/* mt -- MT: the tape replay keyboard of Michi71's PicoVintageSynthCollection (PicoFaceMT,
 * third_party/PicoFaceMT): every key plays a tape recording, three tracks (A/B/C) side by side on
 * the tape and a selector that picks one or rests between two, one capstan for all tapes (wow and
 * flutter move every note together), a spring that rewinds a key's tape, the key click; 16 voices,
 * mono. The tapes are Taijiguy's recordings of a 1973 tape replay keyboard (CC BY 4.0), cut by
 * Michi71 to attack plus loop; ten of them, 0.7-0.8 MB each, read from files.
 *
 * The amyx side (mt_engine.cpp holds the engine):
 *   - tapes (API v10 host services): MELLOTRON/<TAPE>.RAW under the host's data root (raw 16-bit
 *     LE mono PCM, 22.05 kHz; tools/mt_tapes.py writes them from the collection). background()
 *     lists the folder (the tapes found name tape_a/b/c: AMYX_DSP_PARAM_RUNTIME_LABELS) and loads
 *     the three tracks' tapes on demand into shared blocks (key "mt/<tape>": instances share
 *     them), publishing each with a release store; process() and the note calls hand them to the
 *     engine. A tape no track uses any more is let go once no voice plays it (the audio side
 *     acknowledges, the next background() call puts it). Without its file a track is silent (no
 *     voice, no click) and the status says "MISSING: MELLOTRON/<TAPE>.RAW" (a file of the wrong
 *     size: "ERROR: ..."); the plugin still inits and renders silence. v2..v9 hosts (init without
 *     services): silence.
 *   - parameters: the three tapes, the engine's 14 in natural units (the instrument's panel: %,
 *     cents, ms, s, the track position 0 A .. 1 B .. 2 C), voices (1..16). Groups of at most four.
 *   - MIDI: notes with velocity (it matters only with velocity sensitivity up), pitch bend,
 *     program change 0..9 (the tape on track A, as the instrument), the instrument's CC map
 *     through midi() (3 track, 7 volume, 12 / 13 wow / flutter, 64 sustain, 71 drive, 72 / 73
 *     release / attack, 74 tone, 120 / 123 all notes off);
 *   - any rate: the engine steps through the 22.05 kHz tapes at the host rate (32.32 fixed point,
 *     linear interpolation, as the original at 44.1 kHz);
 *   - the engine works in 32-frame control blocks (the capstan, the gains): process() renders
 *     whole ones and keeps the rest for the next call (block-size independent);
 *   - silence (is_silent): once no voice sounds and the output has stayed below -100 dB for 50 ms,
 *     decided per engine block from the last wake-up; any event or control call wakes it.
 * All state in mem; the engine has no writable statics. Mono: the same signal on L and R.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "amyx_dsp.h"
#include "mt_engine.h"

#if AMYX_DSP_API_VERSION < 10
#error "mt needs amyx API v10 (host services: the tapes are files)"
#endif

/* atomics between background() and the audio side: the GCC / Clang builtins (every amyx target's
 * compiler) on plain ints and pointers, not <stdatomic.h> (MicroDexed-touch's Circle build finds
 * libstdc++'s C++-only stdatomic.h first, also for C) */
#define MT_LOAD(p) __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define MT_STORE(p, v) __atomic_store_n((p), (v), __ATOMIC_RELEASE)
#define MT_XCHG(p, v) __atomic_exchange_n((p), (v), __ATOMIC_ACQ_REL)
#define MT_CAS(p, expected, v) __atomic_compare_exchange_n((p), (expected), (v), 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)

#define MT_TAPES_DIR "MELLOTRON"
#define MT_QUIET 1e-5f        /* -100 dB */
#define MT_TAIL_S 0.05f       /* quiet this long after the last voice: silent */
#define MT_NAME_MAX 40        /* a tape's file name as listed */

/* the amyx parameters: name, unit, min, max, default (the instrument's), flags, group */
#define PCT(n, d, g) { n, "%", 0.0f, 100.0f, d, 0, g }
#define TAPE(n, d) { n, "", 0.0f, 9.0f, d, AMYX_DSP_PARAM_STEPPED | AMYX_DSP_PARAM_RUNTIME_LABELS, "Tapes" }
static const amyx_dsp_param_t params[] = {
    TAPE("tape_a", 9.0f),   /* the classic frame: flute, three violins, cello */
    TAPE("tape_b", 7.0f),
    TAPE("tape_c", 3.0f),
    { "track", "", 0.0f, 2.0f, 0.0f, 0, "Tapes" },
    PCT("volume", 80.0f, "Output"),
    PCT("tone", 75.0f, "Output"),
    PCT("drive", 20.0f, "Output"),
    { "pitch", "ct", -200.0f, 200.0f, 0.0f, 0, "Output" },
    PCT("wow", 25.0f, "Motor"),
    PCT("flutter", 25.0f, "Motor"),
    PCT("drag", 30.0f, "Motor"),
    { "attack", "ms", 1.0f, 500.0f, 1.0f, AMYX_DSP_PARAM_LOG, "Keys" },
    { "release", "s", 0.005f, 3.0f, 0.0107762f, AMYX_DSP_PARAM_LOG, "Keys" },
    PCT("velocity", 0.0f, "Keys"),
    PCT("click", 40.0f, "Keys"),
    { "limit", "", 0.0f, 1.0f, 0.0f, AMYX_DSP_PARAM_STEPPED, "Tape" },
    { "rewind", "s", 0.0f, 2.0f, 0.6f, 0, "Tape" },
    { "voices", "", 1.0f, 16.0f, 16.0f, AMYX_DSP_PARAM_STEPPED, "Tape" },
};
#undef PCT
#undef TAPE

#define P_NUM (sizeof(params) / sizeof(params[0]))
#define P_TAPE_A 0
#define P_TRACK 3
typedef char mt_count_check[P_NUM == MT_ENGINE_PARAMS + MT_ENGINE_TRACKS + 1 ? 1 : -1];

/* the engine's parameter of each amyx parameter (mello::Param, MT_ENGINE_TAPE_A + t, MT_ENGINE_VOICES) */
static const uint8_t engine_id[P_NUM] = {
    MT_ENGINE_TAPE_A, MT_ENGINE_TAPE_A + 1, MT_ENGINE_TAPE_A + 2, 3,   /* tapes, track */
    0, 1, 9, 2,              /* volume, tone, drive, pitch */
    7, 8, 10,                /* wow, flutter, drag */
    4, 5, 6, 13,             /* attack, release, velocity, click */
    11, 12, MT_ENGINE_VOICES,   /* limit, rewind, voices */
};

static const amyx_dsp_param_info_t param_info[P_NUM] = {
    { "Tape A", "Tape A", NULL, 0 },
    { "Tape B", "Tape B", NULL, 0 },
    { "Tape C", "Tape C", NULL, 0 },
    { "Track", "Track", NULL, 0 },
    { "Volume", "Volume", NULL, 0 },
    { "Tone", "Tone", NULL, 0 },
    { "Drive", "Drive", NULL, 0 },
    { "Pitch", "Pitch", NULL, 0 },
    { "Wow", "Wow", NULL, 0 },
    { "Flutter", "Flutter", NULL, 0 },
    { "Drag", "Drag", NULL, 0 },
    { "Attack", "Attack", NULL, 0 },
    { "Release", "Release", NULL, 0 },
    { "Velocity", "Velocity", NULL, 0 },
    { "Click", "Click", NULL, 0 },
    { "Tape Limit", "Limit", NULL, 0 },
    { "Rewind", "Rewind", NULL, 0 },
    { "Voices", "Voices", NULL, 0 },
};

/* a tape's state between background() and the audio side */
enum { DROP_NONE = 0, DROP_ASKED, DROP_DONE };

typedef struct {
    void *eng;                      /* the engine, after this header in mem */
    const amyx_dsp_host_t *host;
    /* background() -> audio side */
    const int16_t *loaded[MT_ENGINE_MAX_TAPES];   /* a tape's shared block (release store) */
    int drop[MT_ENGINE_MAX_TAPES];  /* DROP_ASKED by background(), DROP_DONE by the audio side */
    unsigned found;                 /* the tapes found (bits), for param_str (names: below, before it) */
    /* audio side -> background() */
    int want[MT_ENGINE_TRACKS];     /* the tracks' tapes */
    int kick;                       /* a tape or the folder to look at again */
    int acked;                      /* a DROP_DONE to put */
    /* background() only */
    uint32_t held;                  /* the tapes this instance holds a reference to (bits) */
    uint32_t scanned;               /* the folder listed at least once */
    char names[MT_ENGINE_MAX_TAPES][MT_NAME_MAX];   /* the files as listed (their case) */
    uint32_t bad;                   /* found with the wrong size (bits) */
    char status[AMYX_DSP_STATUS_MAX];   /* the last status sent */
    /* audio side */
    uint32_t tail, quiet, avail;
    int sleep_next, sleeping;
    float buf[MT_ENGINE_CHUNK];     /* the engine's last block */
} mt_t;

#define MT_HDR ((sizeof(mt_t) + 15u) & ~(size_t)15u)

static amyx_dsp_mem_req_t mt_mem_req(float sr, uint32_t max_block)
{
    (void)sr; (void)max_block;
    amyx_dsp_mem_req_t r = { MT_HDR + mt_engine_bytes(), 0 };
    return r;
}

/* ---- the stub host for v2..v9 hosts (init without services): no files, silence */
static int64_t stub_size(void *c, const char *p) { (void)c; (void)p; return -1; }
static int64_t stub_read(void *c, const char *p, void *d, uint64_t o, size_t n) { (void)c; (void)p; (void)d; (void)o; (void)n; return -1; }
static int stub_list(void *c, const char *d, void (*cb)(void *, const char *, int64_t), void *x) { (void)c; (void)d; (void)cb; (void)x; return -1; }
static const void *stub_get(void *c, const char *k, size_t s, int (*f)(void *, void *), void *x) { (void)c; (void)k; (void)s; (void)f; (void)x; return NULL; }
static void stub_put(void *c, const char *k) { (void)c; (void)k; }
static void stub_status(void *c, const char *t) { (void)c; (void)t; }
static const amyx_dsp_host_t stub_host = { sizeof(amyx_dsp_host_t), NULL, stub_size, stub_read, stub_list, stub_get, stub_put, stub_status };

/* ---- the audio side's view of the tapes (process(), the events: one thread) */

/* the engine takes the tapes background() published, and lets go of the ones it asked for once
 * no track uses them and no voice plays them */
static void mt_sync_tapes(mt_t *s)
{
    const uint32_t n = mt_engine_tapes();
    for (uint32_t i = 0; i < n; i++) {
        int d = MT_LOAD(&s->drop[i]);
        if (d == DROP_ASKED) {
            int used = 0;
            for (int t = 0; t < MT_ENGINE_TRACKS; t++)
                used |= mt_engine_track_tape(s->eng, t) == (int)i;
            if (!used && !mt_engine_tape_in_use(s->eng, i)) {
                mt_engine_set_pcm(s->eng, i, NULL);
                int asked = DROP_ASKED;
                if (MT_CAS(&s->drop[i], &asked, DROP_DONE))
                    MT_STORE(&s->acked, 1);
            }
            continue;
        }
        if (d != DROP_NONE)
            continue;
        const int16_t *p = MT_LOAD(&s->loaded[i]);
        if (p != mt_engine_pcm(s->eng, i))
            mt_engine_set_pcm(s->eng, i, p);
    }
}

/* an event or control call: render again (a new quiet count from here) */
static void mt_wake(mt_t *s)
{
    s->sleep_next = 0;
    if (!s->sleeping)
        return;
    s->sleeping = 0;
    s->quiet = 0;
}

static void mt_tracks_changed(mt_t *s)
{
    for (int t = 0; t < MT_ENGINE_TRACKS; t++)
        MT_STORE(&s->want[t], mt_engine_track_tape(s->eng, t));
    MT_STORE(&s->kick, 1);
}

static float mt_clamp(uint32_t i, float v)
{
    const amyx_dsp_param_t *q = &params[i];
    if (v < q->min) v = q->min;
    if (v > q->max) v = q->max;
    if (q->flags & AMYX_DSP_PARAM_STEPPED) v = roundf(v);
    return v;
}

static void mt_set_param(void *mem, uint32_t i, float v)
{
    mt_t *s = (mt_t *)mem;
    if (i >= P_NUM) return;
    mt_engine_set(s->eng, engine_id[i], mt_clamp(i, v));
    if (i < P_TAPE_A + MT_ENGINE_TRACKS)
        mt_tracks_changed(s);
    mt_wake(s);
}

static float mt_get_param(void *mem, uint32_t i)
{
    const mt_t *s = (const mt_t *)mem;
    return i < P_NUM ? mt_engine_get(s->eng, engine_id[i]) : 0.0f;
}

/* any non-audio thread, also while background() runs; mem NULL (MDT's table): no names */
static void mt_param_str(void *mem, uint32_t i, float v, char *buf, uint32_t len)
{
    if (!len) return;
    int kind;
    float lo, hi;
    if (i >= P_NUM || !mt_engine_range(engine_id[i], &kind, &lo, &hi)) { buf[0] = 0; return; }
    v = mt_clamp(i, v);
    const int k = (int)lroundf(v);
    if (i < P_TAPE_A + MT_ENGINE_TRACKS) {   /* the tapes found */
        const mt_t *s = (const mt_t *)mem;
        const unsigned found = s ? MT_LOAD(&s->found) : 0u;
        snprintf(buf, len, "%s", k >= 0 && (found >> k) & 1u ? mt_engine_tape_name((uint32_t)k) : "");
    } else if (i == P_TRACK) {
        snprintf(buf, len, "%s", v < 0.25f ? "A" : v < 0.75f ? "A+B" : v < 1.25f ? "B" : v < 1.75f ? "B+C" : "C");
    } else if (kind == MT_K_SWITCH) {
        snprintf(buf, len, "%s", v >= 0.5f ? "8 s" : "off");
    } else if (kind == MT_K_INDEX || kind == MT_K_PCT) {
        snprintf(buf, len, "%d%s", k, params[i].unit);
    } else if (params[i].unit[0] == 'c') {   /* cents */
        snprintf(buf, len, "%+d ct", k);
    } else if (params[i].unit[0] == 'm') {   /* ms */
        snprintf(buf, len, "%.0f ms", (double)v);
    } else {   /* s: release, rewind */
        if (v < 0.0005f) snprintf(buf, len, "off");
        else if (v < 1.0f) snprintf(buf, len, "%.0f ms", (double)(v * 1000.0f));
        else snprintf(buf, len, "%.2f s", (double)v);
    }
}

/* the C table against the engine's ranges (a drifted table fails init) */
static int mt_table_ok(void)
{
    if (mt_engine_tapes() < 1 || mt_engine_tapes() > MT_ENGINE_MAX_TAPES) return 0;
    for (uint32_t i = 0; i < P_NUM; i++) {
        const amyx_dsp_param_t *q = &params[i];
        int kind;
        float lo, hi;
        if (!mt_engine_range(engine_id[i], &kind, &lo, &hi)) return 0;
        const int stepped = (q->flags & AMYX_DSP_PARAM_STEPPED) != 0;
        const int log = (q->flags & AMYX_DSP_PARAM_LOG) != 0;
        if (q->min != lo || q->max != hi) return 0;
        if (stepped != (kind == MT_K_SWITCH || kind == MT_K_INDEX)) return 0;
        if (log != (kind == MT_K_LOG)) return 0;
    }
    return 1;
}

static int mt_init_ex(void *mem, void *fast_mem, float sr, uint32_t max_block, const amyx_dsp_host_t *host)
{
    (void)fast_mem; (void)max_block;
    mt_t *s = (mt_t *)mem;
    if (!mt_table_ok()) return -1;
    memset(s, 0, sizeof(*s));
    s->host = host;
    for (uint32_t i = 0; i < MT_ENGINE_MAX_TAPES; i++) {
        MT_STORE(&s->loaded[i], NULL);
        MT_STORE(&s->drop[i], DROP_NONE);
    }
    MT_STORE(&s->found, 0u);
    MT_STORE(&s->acked, 0);
    s->eng = mt_engine_init((char *)mem + MT_HDR, sr);
    s->tail = (uint32_t)(MT_TAIL_S * sr / (float)MT_ENGINE_CHUNK + 0.5f) * MT_ENGINE_CHUNK;
    for (uint32_t i = 0; i < P_NUM; i++)   /* the declared defaults */
        mt_engine_set(s->eng, engine_id[i], params[i].def);
    for (int t = 0; t < MT_ENGINE_TRACKS; t++)
        MT_STORE(&s->want[t], mt_engine_track_tape(s->eng, t));
    MT_STORE(&s->kick, 1);   /* the folder and the tracks' tapes: background(), called after init_ex */
    snprintf(s->status, sizeof s->status, "loading");
    host->status(host->ctx, s->status);
    return 0;
}

static int mt_init(void *mem, void *fast_mem, float sr, uint32_t max_block)
{
    return mt_init_ex(mem, fast_mem, sr, max_block, &stub_host);
}

/* ---- loading (background thread) */

typedef struct {
    mt_t *s;
    uint32_t tape;
} mt_fill_t;

static void mt_path(const mt_t *s, uint32_t i, char *path, size_t len)
{
    snprintf(path, len, MT_TAPES_DIR "/%s", s->names[i][0] ? s->names[i] : mt_engine_tape_file(i));
}

static int mt_fill(void *block, void *ctx)
{
    const mt_fill_t *f = (const mt_fill_t *)ctx;
    const amyx_dsp_host_t *h = f->s->host;
    char path[sizeof(MT_TAPES_DIR) + MT_NAME_MAX + 1];
    mt_path(f->s, f->tape, path, sizeof path);
    const size_t bytes = (size_t)mt_engine_tape_samples(f->tape) * 2u;
    if (h->read_file(h->ctx, path, block, 0, bytes) != (int64_t)bytes)
        return -1;
    const uint16_t one = 1;
    if (*(const uint8_t *)&one == 0) {   /* a big-endian host: the files are little-endian */
        uint8_t *b = (uint8_t *)block;
        for (size_t k = 0; k + 1 < bytes; k += 2) {
            const uint8_t t = b[k];
            b[k] = b[k + 1];
            b[k + 1] = t;
        }
    }
    return 0;
}

static void mt_key(uint32_t i, char *key, size_t len)
{
    /* "mt/<tape>": the file name without .RAW, lower case (the same contents for every caller) */
    const char *f = mt_engine_tape_file(i);
    size_t n = 0;
    n += (size_t)snprintf(key, len, "mt/");
    for (; *f && *f != '.' && n + 1 < len; f++, n++)
        key[n] = (char)(*f >= 'A' && *f <= 'Z' ? *f - 'A' + 'a' : *f);
    key[n < len ? n : len - 1] = 0;
}

static int mt_name_eq(const char *a, const char *b)   /* ASCII, case-insensitive (FAT cards) */
{
    for (; *a && *b; a++, b++) {
        const char x = *a >= 'a' && *a <= 'z' ? (char)(*a - 'a' + 'A') : *a;
        const char y = *b >= 'a' && *b <= 'z' ? (char)(*b - 'a' + 'A') : *b;
        if (x != y) return 0;
    }
    return *a == *b;
}

typedef struct {
    mt_t *s;
    uint32_t found, bad;
} mt_scan_t;

static void mt_scan_entry(void *ctx, const char *name, int64_t size)
{
    mt_scan_t *c = (mt_scan_t *)ctx;
    const uint32_t n = mt_engine_tapes();
    for (uint32_t i = 0; i < n; i++)
        if (mt_name_eq(name, mt_engine_tape_file(i)) && strlen(name) < MT_NAME_MAX) {
            snprintf(c->s->names[i], MT_NAME_MAX, "%s", name);
            if (size == (int64_t)mt_engine_tape_samples(i) * 2)
                c->found |= 1u << i;
            else
                c->bad |= 1u << i;
        }
}

/* the status, when it changed (or force: the tapes found changed, hosts re-read the labels) */
static void mt_set_status(mt_t *s, const char *text, int force)
{
    if (!force && !strcmp(s->status, text))
        return;
    snprintf(s->status, sizeof s->status, "%s", text);
    s->host->status(s->host->ctx, text);
}

static int mt_background(void *mem)
{
    mt_t *s = (mt_t *)mem;
    const amyx_dsp_host_t *h = s->host;
    const uint32_t n = mt_engine_tapes();
    char key[AMYX_DSP_KEY_MAX];

    /* the tapes the audio side has let go of */
    if (MT_XCHG(&s->acked, 0))
        for (uint32_t i = 0; i < n; i++)
            if (MT_LOAD(&s->drop[i]) == DROP_DONE) {
                MT_STORE(&s->loaded[i], NULL);
                mt_key(i, key, sizeof key);
                h->shared_put(h->ctx, key);
                s->held &= ~(1u << i);
                MT_STORE(&s->drop[i], DROP_NONE);
                MT_STORE(&s->kick, 1);   /* maybe wanted again meanwhile */
            }
    if (!MT_XCHG(&s->kick, 0))
        return 0;

    /* the folder: which tapes are there (their names for param_str, then the bits) */
    mt_scan_t scan = { s, 0, 0 };
    if (h->list_dir(h->ctx, MT_TAPES_DIR, mt_scan_entry, &scan) < 0)
        scan.found = scan.bad = 0;
    s->bad = scan.bad;
    const int first = !s->scanned;
    const int changed = MT_XCHG(&s->found, scan.found) != scan.found;
    s->scanned = 1;

    /* the tracks' tapes: load the missing, let go of the others */
    uint32_t want = 0;
    for (int t = 0; t < MT_ENGINE_TRACKS; t++) {
        const int k = MT_LOAD(&s->want[t]);
        if (k >= 0 && (uint32_t)k < n)
            want |= 1u << k;
    }
    char status[AMYX_DSP_STATUS_MAX] = "";
    for (int t = 0; t < MT_ENGINE_TRACKS; t++) {   /* in track order: the status names track A's first */
        const int k = MT_LOAD(&s->want[t]);
        if (k < 0 || (uint32_t)k >= n)
            continue;
        const uint32_t i = (uint32_t)k;
        if (MT_LOAD(&s->drop[i]) == DROP_ASKED) {   /* wanted again before the audio side let go */
            int asked = DROP_ASKED;
            if (MT_CAS(&s->drop[i], &asked, DROP_NONE))
                continue;
        }
        if (s->held & (1u << i) || MT_LOAD(&s->drop[i]) != DROP_NONE)
            continue;
        if (!(scan.found & (1u << i))) {
            if (!status[0])
                snprintf(status, sizeof status, "%s: " MT_TAPES_DIR "/%s", (scan.bad >> i) & 1u ? "ERROR" : "MISSING",
                         mt_engine_tape_file(i));
            continue;
        }
        mt_fill_t f = { s, i };
        mt_key(i, key, sizeof key);
        const int16_t *pcm = (const int16_t *)h->shared_get(h->ctx, key, (size_t)mt_engine_tape_samples(i) * 2u, mt_fill, &f);
        if (!pcm) {
            if (!status[0])
                snprintf(status, sizeof status, "ERROR: " MT_TAPES_DIR "/%s", mt_engine_tape_file(i));
            continue;
        }
        s->held |= 1u << i;
        MT_STORE(&s->loaded[i], pcm);
    }
    for (uint32_t i = 0; i < n; i++)
        if ((s->held & (1u << i)) && !(want & (1u << i)))
            MT_STORE(&s->drop[i], DROP_ASKED);

    mt_set_status(s, status, first || changed);   /* the labels may have changed: hosts re-read them on status() */
    return 0;
}

/* ---- the engine (audio thread) */

static void mt_reset(void *mem)
{
    mt_t *s = (mt_t *)mem;
    mt_engine_reset(s->eng);
    s->avail = 0;
    mt_wake(s);
}

static void mt_note_on(void *mem, uint8_t note, float vel)
{
    mt_t *s = (mt_t *)mem;
    mt_sync_tapes(s);   /* a tape loaded while the slot slept */
    int v = (int)lroundf(vel * 127.0f);
    mt_engine_note_on(s->eng, note, (uint8_t)(v < 1 ? 1 : v > 127 ? 127 : v));
    mt_wake(s);
}

static void mt_note_off(void *mem, uint8_t note)
{
    mt_t *s = (mt_t *)mem;
    mt_engine_note_off(s->eng, note);
    mt_wake(s);
}

static void mt_all_notes_off(void *mem)
{
    mt_t *s = (mt_t *)mem;
    mt_engine_all_notes_off(s->eng);
    mt_wake(s);
}

static void mt_pitch_bend(void *mem, float semitones)
{
    mt_t *s = (mt_t *)mem;
    mt_engine_bend(s->eng, semitones);
    mt_wake(s);
}

static void mt_midi(void *mem, const uint8_t *msg, uint32_t len)
{
    mt_t *s = (mt_t *)mem;
    if (len >= 3 && (msg[0] & 0xF0) == 0xB0) {
        mt_engine_cc(s->eng, msg[1] & 0x7F, msg[2] & 0x7F);
        mt_wake(s);
    } else if (len >= 2 && (msg[0] & 0xF0) == 0xC0 && msg[1] < mt_engine_tapes()) {   /* the tape on track A */
        mt_engine_set(s->eng, MT_ENGINE_TAPE_A, (float)msg[1]);
        mt_tracks_changed(s);
        mt_wake(s);
    }
}

static void mt_process(void *mem, amyx_dsp_io_t *io)
{
    mt_t *s = (mt_t *)mem;
    if (s->sleeping) return;
    mt_sync_tapes(s);
    float *L = io->out[AMYX_DSP_OUT_DAC_L], *R = io->out[AMYX_DSP_OUT_DAC_R];
    uint32_t i = 0;
    while (i < io->n) {
        if (!s->avail) {
            if (s->sleep_next) {   /* the quiet block is out */
                s->sleeping = 1;
                s->sleep_next = 0;
                return;
            }
            mt_engine_render(s->eng, s->buf);
            s->avail = MT_ENGINE_CHUNK;
            /* quiet for long enough after the last voice? */
            float pk = 0.0f;
            for (uint32_t k = 0; k < MT_ENGINE_CHUNK; k++) {
                const float a = fabsf(s->buf[k]);
                if (a > pk) pk = a;
            }
            if (!mt_engine_active(s->eng) && pk < MT_QUIET) {
                s->quiet += MT_ENGINE_CHUNK;
                if (s->quiet >= s->tail)
                    s->sleep_next = 1;
            } else
                s->quiet = 0;
        }
        const uint32_t o = MT_ENGINE_CHUNK - s->avail;
        uint32_t c = s->avail;
        if (c > io->n - i) c = io->n - i;
        for (uint32_t k = 0; k < c; k++) {
            L[i + k] += s->buf[o + k];
            R[i + k] += s->buf[o + k];
        }
        s->avail -= c;
        i += c;
    }
    if (!s->avail && s->sleep_next) {   /* sleep now: is_silent() for the next block */
        s->sleeping = 1;
        s->sleep_next = 0;
    }
}

static int mt_is_silent(void *mem, uint32_t n)
{
    (void)n;
    return ((const mt_t *)mem)->sleeping;
}

const amyx_dsp_plugin_t amyx_dsp_plugin_mt = {
    .api_version = AMYX_DSP_API_VERSION,
    .name = "mt",
    .description = "MT: tape replay keyboard after a 1960s classic, tapes from files (Michi71's PicoFaceMT; Taijiguy's recordings, CC BY 4.0)",
    .license = "GPL-3.0-or-later",
    .version = 0x010000,
    .category = AMYX_DSP_CAT_SYNTH,
    .flags = AMYX_DSP_FLAG_NO_CV_IN,
    .num_params = P_NUM,
    .params = params,
    .mem_req = mt_mem_req,
    .init = mt_init,
    .process = mt_process,
    .reset = mt_reset,
    .set_param = mt_set_param,
    .param_str = mt_param_str,
    .note_on = mt_note_on,
    .note_off = mt_note_off,
    .all_notes_off = mt_all_notes_off,
    .pitch_bend = mt_pitch_bend,
    .midi = mt_midi,
    .background = mt_background,
    .get_param = mt_get_param,
    .bus_in = AMYX_DSP_BUS_NONE,
    .bus_out = AMYX_DSP_BUS(AMYX_DSP_OUT_DAC_L) | AMYX_DSP_BUS(AMYX_DSP_OUT_DAC_R),
    .is_silent = mt_is_silent,
    .param_info = param_info,
    .init_ex = mt_init_ex,
    .display_name = "MT",
};
