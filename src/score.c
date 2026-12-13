#include "score.h"

#include "util.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

void bt_score_init(bt_score *s)
{
        memset(s, 0, sizeof(*s));
}

void bt_score_free(bt_score *s)
{
        free(s->events);
        memset(s, 0, sizeof(*s));
}

static int ensure_cap(bt_score *s, size_t need)
{
        bt_event *n;
        size_t cap;
        if (s->capacity >= need) {
                return BT_OK;
        }
        cap = s->capacity == 0 ? 64 : s->capacity;
        while (cap < need) {
                if (cap > BT_MAX_EVENTS / 2) {
                        cap = BT_MAX_EVENTS;
                        break;
                }
                cap *= 2;
        }
        if (need > BT_MAX_EVENTS) {
                return BT_ERR;
        }
        n = (bt_event *)realloc(s->events, cap * sizeof(bt_event));
        if (n == NULL) {
                return BT_ERR;
        }
        s->events = n;
        s->capacity = cap;
        return BT_OK;
}

int bt_score_append_tone(bt_score *s, uint64_t onset_ns, uint64_t gate_ns,
                         double freq_hz, int16_t midi)
{
        bt_event *e;
        if (ensure_cap(s, s->count + 1) != BT_OK) {
                return BT_ERR;
        }
        e = &s->events[s->count++];
        memset(e, 0, sizeof(*e));
        e->onset_ns = onset_ns;
        e->gate_ns = gate_ns;
        e->freq_hz = freq_hz;
        e->midi = midi;
        e->is_rest = (freq_hz <= 0.0 || gate_ns == 0) ? 1 : 0;
        if (e->is_rest) {
                e->freq_hz = 0.0;
        }
        return BT_OK;
}

int bt_score_append_rest(bt_score *s, uint64_t onset_ns, uint64_t dur_ns)
{
        return bt_score_append_tone(s, onset_ns, dur_ns, 0.0, 0);
}

int bt_score_append_phrase(bt_score *s, const bt_phrase *phrase,
                           uint64_t base_step, const int16_t *bar_roots,
                           size_t bar_root_count, int octave_shift)
{
        size_t i;
        for (i = 0; i < phrase->note_count; i++) {
                const bt_note *n = &phrase->notes[i];
                uint64_t onset_step = base_step + (uint64_t)n->step;
                uint64_t onset_ns;
                uint64_t gate_steps = n->gate;
                uint64_t gate_ns;
                int16_t midi = n->midi;
                double hz;
                size_t bar;

                if (!bt_umul64(onset_step, BT_TICKS_PER_STEP, &onset_ns)) {
                        return BT_ERR;
                }
                if (!bt_umul64(gate_steps, BT_TICKS_PER_STEP, &gate_ns)) {
                        return BT_ERR;
                }

                if (midi == BT_ROOT) {
                        bar = (size_t)(onset_step / BT_STEPS_PER_BAR);
                        if (bar_roots == NULL || bar >= bar_root_count) {
                                return BT_ERR;
                        }
                        midi = bar_roots[bar];
                }

                if (midi > 0) {
                        midi = (int16_t)(midi + (int16_t)(octave_shift * 12));
                        if (midi < 1 || midi > 127) {
                                return BT_ERR_LIMIT;
                        }
                }

                if (!n->tied && gate_ns > 0 && midi > 0) {
                        uint64_t gap =
                            (gate_ns * (uint64_t)BT_ARTICULATION_PCT) / 100ULL;
                        if (gap == 0) {
                                gap = 1;
                        }
                        if (gap >= gate_ns) {
                                gap = gate_ns - 1;
                        }
                        gate_ns -= gap;
                }

                hz = bt_midi_to_hz((int)midi);
                if (bt_score_append_tone(s, onset_ns, gate_ns, hz, midi) !=
                    BT_OK) {
                        return BT_ERR;
                }
        }
        (void)phrase->length_steps;
        return BT_OK;
}

static int cmp_event(const void *a, const void *b)
{
        const bt_event *ea = (const bt_event *)a;
        const bt_event *eb = (const bt_event *)b;
        if (ea->onset_ns < eb->onset_ns) {
                return -1;
        }
        if (ea->onset_ns > eb->onset_ns) {
                return 1;
        }
        return 0;
}

int bt_score_finalize(bt_score *s)
{
        size_t i;
        if (s->count == 0) {
                s->duration_ns = 0;
                return BT_OK;
        }
        qsort(s->events, s->count, sizeof(bt_event), cmp_event);
        s->duration_ns = 0;
        for (i = 0; i < s->count; i++) {
                uint64_t end = s->events[i].onset_ns + s->events[i].gate_ns;
                if (end > s->duration_ns) {
                        s->duration_ns = end;
                }
        }
        return BT_OK;
}

/* Intro fixture: roots 62 60 59 58; attacks 0 1 2 4 7 9 11 13 14 15. */

static const bt_note k_intro_notes[] = {
        {0, BT_ROOT, 1, 0}, {1, BT_ROOT, 1, 0}, {2, 74, 1, 0},
        {4, 69, 1, 0},      {7, 68, 1, 0},      {9, 67, 1, 0},
        {11, 65, 2, 0},     {13, 62, 1, 0},     {14, 65, 1, 0},
        {15, 67, 1, 0},
};

static const bt_phrase k_intro_bar = {
        "intro_bar", k_intro_notes,
        sizeof(k_intro_notes) / sizeof(k_intro_notes[0]), 16,
};

static const bt_note k_verse_a[] = {
        {0, BT_ROOT, 1, 0}, {1, BT_ROOT, 1, 0}, {2, 74, 1, 0},
        {4, 69, 1, 0},      {7, 68, 1, 0},      {9, 67, 1, 0},
        {11, 65, 2, 0},     {13, 62, 1, 0},     {14, 65, 1, 0},
        {15, 67, 1, 0},
};

static const bt_phrase k_ph_verse_a = {
        "verse_a", k_verse_a,
        sizeof(k_verse_a) / sizeof(k_verse_a[0]), 16,
};

static const bt_note k_verse_b[] = {
        {0, 69, 1, 0}, {2, 70, 1, 0}, {4, 71, 1, 0}, {6, 74, 2, 0},
        {9, 71, 1, 0}, {11, 74, 1, 0}, {13, 76, 2, 1},
};

static const bt_phrase k_ph_verse_b = {
        "verse_b", k_verse_b,
        sizeof(k_verse_b) / sizeof(k_verse_b[0]), 16,
};

static const bt_note k_bridge[] = {
        {0, 65, 2, 0}, {3, 67, 1, 0}, {5, 69, 2, 0}, {8, 70, 1, 0},
        {10, 71, 2, 0}, {13, 74, 2, 0},
};

static const bt_phrase k_ph_bridge = {
        "bridge", k_bridge,
        sizeof(k_bridge) / sizeof(k_bridge[0]), 16,
};

static const bt_note k_chorus[] = {
        {0, 77, 2, 0}, {3, 76, 1, 0}, {5, 74, 2, 0}, {8, 72, 1, 0},
        {10, 71, 2, 0}, {13, 69, 1, 0}, {15, 67, 1, 0},
};

static const bt_phrase k_ph_chorus = {
        "chorus", k_chorus,
        sizeof(k_chorus) / sizeof(k_chorus[0]), 16,
};

static const bt_note k_ending[] = {
        {0, 65, 2, 0}, {3, 67, 2, 0}, {6, 69, 2, 0}, {9, 70, 2, 0},
        {12, 62, 4, 1},
};

static const bt_phrase k_ph_ending = {
        "ending", k_ending,
        sizeof(k_ending) / sizeof(k_ending[0]), 16,
};

static int append_with_root(bt_score *s, const bt_phrase *ph, const bt_note *src,
                            uint64_t step, int16_t root, int octave_shift)
{
        bt_note expanded[16];
        bt_phrase tmp;
        size_t n;

        if (ph->note_count > 16) {
                return BT_ERR;
        }
        for (n = 0; n < ph->note_count; n++) {
                expanded[n] = src[n];
                if (expanded[n].midi == BT_ROOT) {
                        expanded[n].midi = root;
                }
        }
        tmp = *ph;
        tmp.notes = expanded;
        return bt_score_append_phrase(s, &tmp, step, NULL, 0, octave_shift);
}

int bt_compile_intro(bt_score *s, int octave_shift)
{
        static const int16_t roots[4] = {62, 60, 59, 58};
        size_t bar;

        bt_score_init(s);
        s->octave_shift = octave_shift;
        for (bar = 0; bar < 4; bar++) {
                if (bt_score_append_phrase(s, &k_intro_bar,
                                           (uint64_t)bar * 16ULL, roots, 4,
                                           octave_shift) != BT_OK) {
                        return BT_ERR;
                }
        }
        return bt_score_finalize(s);
}

/* Order: intro4 | verse_a8 | verse_b2 | intro4 | bridge2 | chorus4 |
 * bridge2 | chorus4 | ending2. Toby Fox / NinSheetMusic #5055 contour. */
int bt_compile_megalovania(bt_score *s, int octave_shift)
{
        static const int16_t intro_roots[] = {62, 60, 59, 58};
        static const int16_t verse_roots[] = {62, 60, 59, 58, 62, 60, 57, 58};
        uint64_t step = 0;
        size_t i;

        bt_score_init(s);
        s->octave_shift = octave_shift;

        for (i = 0; i < 4; i++) {
                if (bt_score_append_phrase(s, &k_intro_bar, step, intro_roots, 4,
                                           octave_shift) != BT_OK) {
                        return BT_ERR;
                }
                step += 16;
        }
        for (i = 0; i < 8; i++) {
                if (append_with_root(s, &k_ph_verse_a, k_verse_a, step,
                                     verse_roots[i], octave_shift) != BT_OK) {
                        return BT_ERR;
                }
                step += 16;
        }
        for (i = 0; i < 2; i++) {
                if (bt_score_append_phrase(s, &k_ph_verse_b, step, NULL, 0,
                                           octave_shift) != BT_OK) {
                        return BT_ERR;
                }
                step += 16;
        }
        for (i = 0; i < 4; i++) {
                if (append_with_root(s, &k_intro_bar, k_intro_notes, step,
                                     intro_roots[i], octave_shift) != BT_OK) {
                        return BT_ERR;
                }
                step += 16;
        }
        for (i = 0; i < 2; i++) {
                if (bt_score_append_phrase(s, &k_ph_bridge, step, NULL, 0,
                                           octave_shift) != BT_OK) {
                        return BT_ERR;
                }
                step += 16;
        }
        for (i = 0; i < 4; i++) {
                if (bt_score_append_phrase(s, &k_ph_chorus, step, NULL, 0,
                                           octave_shift) != BT_OK) {
                        return BT_ERR;
                }
                step += 16;
        }
        for (i = 0; i < 2; i++) {
                if (bt_score_append_phrase(s, &k_ph_bridge, step, NULL, 0,
                                           octave_shift) != BT_OK) {
                        return BT_ERR;
                }
                step += 16;
        }
        for (i = 0; i < 4; i++) {
                if (bt_score_append_phrase(s, &k_ph_chorus, step, NULL, 0,
                                           octave_shift) != BT_OK) {
                        return BT_ERR;
                }
                step += 16;
        }
        for (i = 0; i < 2; i++) {
                if (bt_score_append_phrase(s, &k_ph_ending, step, NULL, 0,
                                           octave_shift) != BT_OK) {
                        return BT_ERR;
                }
                step += 16;
        }

        return bt_score_finalize(s);
}

int bt_compile_probe(bt_score *s)
{
        static const double freqs[4] = {440.0, 659.255, 523.251, 440.0};
        uint64_t t = 500000000ULL;
        size_t i;

        bt_score_init(s);
        if (bt_score_append_rest(s, 0, 500000000ULL) != BT_OK) {
                return BT_ERR;
        }
        for (i = 0; i < 4; i++) {
                if (bt_score_append_tone(s, t, 750000000ULL, freqs[i], 0) !=
                    BT_OK) {
                        return BT_ERR;
                }
                t += 750000000ULL;
                if (bt_score_append_rest(s, t, 375000000ULL) != BT_OK) {
                        return BT_ERR;
                }
                t += 375000000ULL;
        }
        return bt_score_finalize(s);
}

size_t bt_intro_scan_freqs(double *out_hz, int16_t *out_midi, size_t cap)
{
        static const int16_t base_pitches[] = {62, 60, 59, 58, 74, 69, 68, 67,
                                               65};
        double seen[64];
        size_t seen_n = 0;
        size_t out_n = 0;
        int shift;
        size_t i;

        for (shift = 0; shift <= 2; shift++) {
                for (i = 0; i < sizeof(base_pitches) / sizeof(base_pitches[0]);
                     i++) {
                        int16_t m = (int16_t)(base_pitches[i] + shift * 12);
                        double hz = bt_midi_to_hz((int)m);
                        size_t j;
                        bool dup = false;
                        for (j = 0; j < seen_n; j++) {
                                if (fabs(seen[j] - hz) < 0.05) {
                                        dup = true;
                                        break;
                                }
                        }
                        if (dup) {
                                continue;
                        }
                        if (seen_n < 64) {
                                seen[seen_n++] = hz;
                        }
                        if (out_n < cap) {
                                out_hz[out_n] = hz;
                                out_midi[out_n] = m;
                                out_n++;
                        }
                }
        }
        return out_n;
}
