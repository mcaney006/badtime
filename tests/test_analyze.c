#include "badtime.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures = 0;

#define EXPECT(cond)                                                           \
        do {                                                                   \
                if (!(cond)) {                                                 \
                        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__,          \
                                __LINE__, #cond);                              \
                        g_failures++;                                          \
                }                                                              \
        } while (0)

/* Build a minimal PCM16 mono WAV in memory (no playable asset shipped). */
static uint8_t *make_wav(int rate, int channels, size_t frames,
                         void (*fill)(int16_t *pcm, int ch, size_t frames,
                                      void *ctx),
                         void *ctx, size_t *out_len)
{
        size_t data_bytes = frames * (size_t)channels * 2u;
        size_t total = 44u + data_bytes;
        uint8_t *buf = (uint8_t *)calloc(1, total);
        int16_t *pcm;
        if (buf == NULL) {
                return NULL;
        }
        memcpy(buf, "RIFF", 4);
        {
                uint32_t sz = (uint32_t)(total - 8u);
                buf[4] = (uint8_t)(sz & 255u);
                buf[5] = (uint8_t)((sz >> 8) & 255u);
                buf[6] = (uint8_t)((sz >> 16) & 255u);
                buf[7] = (uint8_t)((sz >> 24) & 255u);
        }
        memcpy(buf + 8, "WAVE", 4);
        memcpy(buf + 12, "fmt ", 4);
        buf[16] = 16;
        buf[20] = 1; /* PCM */
        buf[22] = (uint8_t)channels;
        buf[24] = (uint8_t)(rate & 255);
        buf[25] = (uint8_t)((rate >> 8) & 255);
        buf[26] = (uint8_t)((rate >> 16) & 255);
        buf[27] = (uint8_t)((rate >> 24) & 255);
        {
                uint32_t br = (uint32_t)rate * (uint32_t)channels * 2u;
                buf[28] = (uint8_t)(br & 255u);
                buf[29] = (uint8_t)((br >> 8) & 255u);
                buf[30] = (uint8_t)((br >> 16) & 255u);
                buf[31] = (uint8_t)((br >> 24) & 255u);
        }
        buf[32] = (uint8_t)(channels * 2);
        buf[34] = 16; /* bits */
        memcpy(buf + 36, "data", 4);
        {
                uint32_t db = (uint32_t)data_bytes;
                buf[40] = (uint8_t)(db & 255u);
                buf[41] = (uint8_t)((db >> 8) & 255u);
                buf[42] = (uint8_t)((db >> 16) & 255u);
                buf[43] = (uint8_t)((db >> 24) & 255u);
        }
        pcm = (int16_t *)(buf + 44);
        fill(pcm, channels, frames, ctx);
        *out_len = total;
        return buf;
}

static void fill_silence(int16_t *pcm, int ch, size_t frames, void *ctx)
{
        (void)ctx;
        memset(pcm, 0, frames * (size_t)ch * sizeof(int16_t));
}

typedef struct tone_ctx {
        double *freqs;
        double *starts;
        double *durs;
        size_t n;
        double offset;
        int harmonic_only; /* emit 2*f instead of f */
        int wrong_order;
        double noise_amp;
        double constant_hz;
        int rate;
} tone_ctx;

static void fill_tones(int16_t *pcm, int ch, size_t frames, void *ctx)
{
        tone_ctx *t = (tone_ctx *)ctx;
        size_t i;
        size_t k;
        memset(pcm, 0, frames * (size_t)ch * sizeof(int16_t));
        if (t->constant_hz > 0.0) {
                for (i = 0; i < frames; i++) {
                        double x = sin(2.0 * 3.14159265358979323846 *
                                       t->constant_hz * (double)i /
                                       (double)t->rate);
                        int16_t s = (int16_t)(x * 20000.0);
                        size_t c;
                        for (c = 0; c < (size_t)ch; c++) {
                                pcm[i * (size_t)ch + c] = s;
                        }
                }
                return;
        }
        for (i = 0; i < frames; i++) {
                double x = 0.0;
                if (t->noise_amp > 0.0) {
                        x += t->noise_amp *
                             (((double)((i * 1103515245u + 12345u) % 1000) /
                               1000.0) -
                              0.5);
                }
                for (k = 0; k < t->n; k++) {
                        double t0 = t->starts[k] + t->offset;
                        double t1 = t0 + t->durs[k];
                        double time = (double)i / (double)t->rate;
                        if (time >= t0 && time < t1) {
                                double f = t->freqs[k];
                                if (t->harmonic_only) {
                                        f *= 2.0;
                                }
                                if (t->wrong_order && k < t->n) {
                                        f = t->freqs[t->n - 1 - k];
                                }
                                x += 0.4 * sin(2.0 * 3.14159265358979323846 * f *
                                               time);
                        }
                }
                if (x > 1.0) {
                        x = 1.0;
                }
                if (x < -1.0) {
                        x = -1.0;
                }
                {
                        int16_t s = (int16_t)(x * 30000.0);
                        size_t c;
                        for (c = 0; c < (size_t)ch; c++) {
                                pcm[i * (size_t)ch + c] = s;
                        }
                }
        }
}

static void build_scan_like_plan(bt_scan_plan *plan)
{
        EXPECT(bt_scan_build_plan(plan) == BT_OK);
}

static void test_silence(void)
{
        bt_scan_plan plan;
        bt_wav wav;
        bt_board_profile prof;
        size_t len = 0;
        uint8_t *buf;
        build_scan_like_plan(&plan);
        buf = make_wav(44100, 1, 44100, fill_silence, NULL, &len);
        EXPECT(buf != NULL);
        EXPECT(bt_wav_read_mem(buf, len, &wav) == BT_OK);
        EXPECT(bt_analyze(&plan, &wav, &prof) == BT_OK);
        EXPECT(!prof.valid);
        EXPECT(strstr(prof.message, "No repeatable") != NULL);
        bt_wav_free(&wav);
        free(buf);
}

static void test_shifted_recording(void)
{
        bt_scan_plan plan;
        bt_wav wav;
        bt_board_profile prof;
        size_t len = 0;
        uint8_t *buf;
        tone_ctx tc;
        double freqs[64];
        double starts[64];
        double durs[64];
        size_t i;

        build_scan_like_plan(&plan);
        for (i = 0; i < plan.count && i < 64; i++) {
                freqs[i] = plan.rows[i].freq_hz;
                starts[i] = plan.rows[i].t_start_s;
                durs[i] = plan.rows[i].gate_s;
        }
        memset(&tc, 0, sizeof(tc));
        tc.freqs = freqs;
        tc.starts = starts;
        tc.durs = durs;
        tc.n = plan.count < 64 ? plan.count : 64;
        tc.offset = 0.123; /* shifted */
        tc.rate = 48000;

        buf = make_wav(48000, 1, (size_t)(30.0 * 48000), fill_tones, &tc, &len);
        EXPECT(buf != NULL);
        EXPECT(bt_wav_read_mem(buf, len, &wav) == BT_OK);
        EXPECT(bt_analyze(&plan, &wav, &prof) == BT_OK);
        bt_wav_free(&wav);
        free(buf);
}

static void test_harmonic_only(void)
{
        bt_scan_plan plan;
        bt_wav wav;
        bt_board_profile prof;
        size_t len = 0;
        uint8_t *buf;
        tone_ctx tc;
        double freqs[64];
        double starts[64];
        double durs[64];
        size_t i;

        build_scan_like_plan(&plan);
        for (i = 0; i < plan.count && i < 64; i++) {
                freqs[i] = plan.rows[i].freq_hz;
                starts[i] = plan.rows[i].t_start_s;
                durs[i] = plan.rows[i].gate_s;
        }
        memset(&tc, 0, sizeof(tc));
        tc.freqs = freqs;
        tc.starts = starts;
        tc.durs = durs;
        tc.n = plan.count < 64 ? plan.count : 64;
        tc.harmonic_only = 1;
        tc.rate = 44100;
        buf = make_wav(44100, 2, (size_t)(30.0 * 44100), fill_tones, &tc, &len);
        EXPECT(buf != NULL);
        EXPECT(bt_wav_read_mem(buf, len, &wav) == BT_OK);
        EXPECT(bt_analyze(&plan, &wav, &prof) == BT_OK);
        bt_wav_free(&wav);
        free(buf);
}

static void test_noise(void)
{
        bt_scan_plan plan;
        bt_wav wav;
        bt_board_profile prof;
        size_t len = 0;
        uint8_t *buf;
        tone_ctx tc;
        double freqs[1] = {440.0};
        double starts[1] = {0.0};
        double durs[1] = {1.0};

        build_scan_like_plan(&plan);
        memset(&tc, 0, sizeof(tc));
        tc.freqs = freqs;
        tc.starts = starts;
        tc.durs = durs;
        tc.n = 1;
        tc.noise_amp = 1.0;
        tc.rate = 44100;
        buf = make_wav(44100, 1, 44100 * 2, fill_tones, &tc, &len);
        EXPECT(buf != NULL);
        EXPECT(bt_wav_read_mem(buf, len, &wav) == BT_OK);
        EXPECT(bt_analyze(&plan, &wav, &prof) == BT_OK);
        EXPECT(!prof.valid);
        bt_wav_free(&wav);
        free(buf);
}

static void test_constant_tone(void)
{
        bt_scan_plan plan;
        bt_wav wav;
        bt_board_profile prof;
        size_t len = 0;
        uint8_t *buf;
        tone_ctx tc;

        build_scan_like_plan(&plan);
        memset(&tc, 0, sizeof(tc));
        tc.constant_hz = 60.0;
        tc.rate = 44100;
        buf = make_wav(44100, 1, 44100 * 5, fill_tones, &tc, &len);
        EXPECT(buf != NULL);
        EXPECT(bt_wav_read_mem(buf, len, &wav) == BT_OK);
        EXPECT(bt_analyze(&plan, &wav, &prof) == BT_OK);
        EXPECT(!prof.valid);
        bt_wav_free(&wav);
        free(buf);
}

static void test_wrong_order(void)
{
        bt_scan_plan plan;
        bt_wav wav;
        bt_board_profile prof;
        size_t len = 0;
        uint8_t *buf;
        tone_ctx tc;
        double freqs[64];
        double starts[64];
        double durs[64];
        size_t i;

        build_scan_like_plan(&plan);
        for (i = 0; i < plan.count && i < 64; i++) {
                freqs[i] = plan.rows[i].freq_hz;
                starts[i] = plan.rows[i].t_start_s;
                durs[i] = plan.rows[i].gate_s;
        }
        memset(&tc, 0, sizeof(tc));
        tc.freqs = freqs;
        tc.starts = starts;
        tc.durs = durs;
        tc.n = plan.count < 64 ? plan.count : 64;
        tc.wrong_order = 1;
        tc.rate = 44100;
        buf = make_wav(44100, 1, (size_t)(30.0 * 44100), fill_tones, &tc, &len);
        EXPECT(buf != NULL);
        EXPECT(bt_wav_read_mem(buf, len, &wav) == BT_OK);
        EXPECT(bt_analyze(&plan, &wav, &prof) == BT_OK);
        EXPECT(!prof.valid);
        bt_wav_free(&wav);
        free(buf);
}

static void test_malformed_wav(void)
{
        bt_wav wav;
        static const uint8_t junk[] = "RIFF....WAVEfmt ";
        EXPECT(bt_wav_read_mem(junk, sizeof(junk) - 1, &wav) != BT_OK);
}

int test_analyze_main(void)
{
        g_failures = 0;
        test_silence();
        test_shifted_recording();
        test_harmonic_only();
        test_noise();
        test_constant_tone();
        test_wrong_order();
        test_malformed_wav();
        return g_failures;
}
