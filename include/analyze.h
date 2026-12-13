#ifndef BADTIME_ANALYZE_H
#define BADTIME_ANALYZE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BT_WAV_MAX_FRAMES (48000u * 120u)

enum {
        BT_SCAN_MAX_ROWS = 256,
        BT_PROFILE_MAX_PITCHES = 64
};

typedef struct bt_wav {
        int sample_rate;
        int channels;
        size_t frames;
        int16_t *pcm;
} bt_wav;

typedef struct bt_scan_row {
        double t_start_s;
        double freq_hz;
        double gate_s;
        uint64_t misses;
        int16_t midi;
        int pass;
} bt_scan_row;

typedef struct bt_scan_plan {
        bt_scan_row rows[BT_SCAN_MAX_ROWS];
        size_t count;
        double lead_freqs[3];
} bt_scan_plan;

typedef struct bt_pitch_evidence {
        int16_t midi;
        double freq_hz;
        double score;
        bool repeatable;
} bt_pitch_evidence;

typedef struct bt_board_profile {
        int best_octave;
        size_t pitch_count;
        bt_pitch_evidence pitches[BT_PROFILE_MAX_PITCHES];
        char message[256];
        bool valid;
} bt_board_profile;

int bt_wav_read_file(const char *path, bt_wav *out);
int bt_wav_read_mem(const uint8_t *data, size_t len, bt_wav *out);
void bt_wav_free(bt_wav *w);

int bt_scan_build_plan(bt_scan_plan *plan);
int bt_scan_write_csv(const char *path, const bt_scan_plan *plan);
int bt_scan_read_csv(const char *path, bt_scan_plan *plan);

int bt_analyze(const bt_scan_plan *plan, const bt_wav *wav,
               bt_board_profile *out);

int bt_profile_save(const char *path, const bt_board_profile *p);
int bt_profile_load(const char *path, bt_board_profile *p);

double bt_goertzel_hann(const int16_t *pcm, int channels, int channel,
                        size_t start, size_t n, int sample_rate, double freq_hz);

#endif /* BADTIME_ANALYZE_H */
