#ifndef BADTIME_SCORE_H
#define BADTIME_SCORE_H

#include <stddef.h>
#include <stdint.h>

enum {
        BT_TICKS_PER_STEP = 125000000ULL, /* 125 ms @ 120 BPM, nanoseconds */
        BT_STEPS_PER_BAR = 16,
        BT_ARTICULATION_PCT = 10,
        BT_MAX_EVENTS = 8192
};

#define BT_ROOT (-1) /* substitute bar root at compile */

typedef struct bt_note {
        uint16_t step;
        int16_t midi; /* 0 = rest; BT_ROOT = bar root */
        uint16_t gate;
        uint8_t tied;
} bt_note;

typedef struct bt_phrase {
        const char *name;
        const bt_note *notes;
        size_t note_count;
        uint16_t length_steps;
} bt_phrase;

typedef struct bt_event {
        uint64_t onset_ns;
        uint64_t gate_ns;
        double freq_hz;
        int16_t midi;
        uint8_t is_rest;
} bt_event;

typedef struct bt_score {
        bt_event *events;
        size_t count;
        size_t capacity;
        uint64_t duration_ns;
        int octave_shift;
} bt_score;

void bt_score_init(bt_score *s);
void bt_score_free(bt_score *s);

int bt_score_append_phrase(bt_score *s, const bt_phrase *phrase,
                           uint64_t base_step, const int16_t *bar_roots,
                           size_t bar_root_count, int octave_shift);

int bt_score_append_tone(bt_score *s, uint64_t onset_ns, uint64_t gate_ns,
                         double freq_hz, int16_t midi);

int bt_score_append_rest(bt_score *s, uint64_t onset_ns, uint64_t dur_ns);

int bt_score_finalize(bt_score *s);

int bt_compile_intro(bt_score *s, int octave_shift);
int bt_compile_megalovania(bt_score *s, int octave_shift);
int bt_compile_probe(bt_score *s);

size_t bt_intro_scan_freqs(double *out_hz, int16_t *out_midi, size_t cap);

#endif /* BADTIME_SCORE_H */
