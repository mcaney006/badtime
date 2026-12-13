#include "analyze.h"

#include "score.h"
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Heuristic thresholds: ARRANGEMENT.md */

void bt_wav_free(bt_wav *w)
{
        free(w->pcm);
        memset(w, 0, sizeof(*w));
}

static uint32_t rd_u32_le(const uint8_t *p)
{
        return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
               ((uint32_t)p[3] << 24);
}

static uint16_t rd_u16_le(const uint8_t *p)
{
        return (uint16_t)((unsigned)p[0] | ((unsigned)p[1] << 8));
}

int bt_wav_read_mem(const uint8_t *data, size_t len, bt_wav *out)
{
        size_t off = 0;
        uint32_t riff_size;
        int got_fmt = 0;
        int got_data = 0;
        uint16_t audio_format = 0;
        uint16_t channels = 0;
        uint32_t sample_rate = 0;
        uint16_t bits = 0;
        const uint8_t *pcm_ptr = NULL;
        uint32_t pcm_bytes = 0;

        memset(out, 0, sizeof(*out));
        if (data == NULL || len < 12) {
                return BT_ERR_FORMAT;
        }
        if (memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WAVE", 4) != 0) {
                return BT_ERR_FORMAT;
        }
        riff_size = rd_u32_le(data + 4);
        (void)riff_size;
        off = 12;
        while (off + 8 <= len) {
                const uint8_t *ch = data + off;
                uint32_t csz = rd_u32_le(ch + 4);
                size_t payload = off + 8;
                size_t next;

                if (csz > len || payload > len || csz > len - payload) {
                        break;
                }
                next = payload + (size_t)csz + ((csz & 1u) ? 1u : 0u);

                if (memcmp(ch, "fmt ", 4) == 0) {
                        if (csz < 16) {
                                return BT_ERR_FORMAT;
                        }
                        audio_format = rd_u16_le(data + payload);
                        channels = rd_u16_le(data + payload + 2);
                        sample_rate = rd_u32_le(data + payload + 4);
                        bits = rd_u16_le(data + payload + 14);
                        got_fmt = 1;
                } else if (memcmp(ch, "data", 4) == 0) {
                        pcm_ptr = data + payload;
                        pcm_bytes = csz;
                        if (payload + csz > len) {
                                pcm_bytes = (uint32_t)(len - payload);
                        }
                        got_data = 1;
                }
                if (next <= off) {
                        break;
                }
                off = next;
                if (off > len) {
                        break;
                }
        }

        if (!got_fmt || !got_data || pcm_ptr == NULL) {
                return BT_ERR_FORMAT;
        }
        if (audio_format != 1 || (bits != 16) ||
            (channels != 1 && channels != 2)) {
                return BT_ERR_FORMAT;
        }
        if (sample_rate != 44100 && sample_rate != 48000) {
                return BT_ERR_FORMAT;
        }
        {
                size_t frames =
                    (size_t)pcm_bytes / (size_t)(channels * (bits / 8));
                size_t i;
                if (frames == 0 || frames > BT_WAV_MAX_FRAMES) {
                        return BT_ERR_FORMAT;
                }
                out->pcm = (int16_t *)malloc(frames * (size_t)channels *
                                             sizeof(int16_t));
                if (out->pcm == NULL) {
                        return BT_ERR;
                }
                for (i = 0; i < frames * (size_t)channels; i++) {
                        size_t b = i * 2u;
                        if (b + 1 >= pcm_bytes) {
                                out->pcm[i] = 0;
                        } else {
                                out->pcm[i] =
                                    (int16_t)(int)(pcm_ptr[b] |
                                                   (pcm_ptr[b + 1] << 8));
                        }
                }
                out->frames = frames;
                out->channels = (int)channels;
                out->sample_rate = (int)sample_rate;
        }
        return BT_OK;
}

int bt_wav_read_file(const char *path, bt_wav *out)
{
        FILE *f;
        long sz;
        uint8_t *buf;
        size_t n;
        int rc;

        f = fopen(path, "rb");
        if (f == NULL) {
                return BT_ERR_IO;
        }
        if (fseek(f, 0, SEEK_END) != 0) {
                fclose(f);
                return BT_ERR_IO;
        }
        sz = ftell(f);
        if (sz < 0 || sz > 256L * 1024L * 1024L) {
                fclose(f);
                return BT_ERR_IO;
        }
        if (fseek(f, 0, SEEK_SET) != 0) {
                fclose(f);
                return BT_ERR_IO;
        }
        buf = (uint8_t *)malloc((size_t)sz);
        if (buf == NULL) {
                fclose(f);
                return BT_ERR;
        }
        n = fread(buf, 1, (size_t)sz, f);
        fclose(f);
        rc = bt_wav_read_mem(buf, n, out);
        free(buf);
        return rc;
}

double bt_goertzel_hann(const int16_t *pcm, int channels, int channel,
                        size_t start, size_t n, int sample_rate, double freq_hz)
{
        double omega;
        double coeff;
        double q0 = 0.0;
        double q1 = 0.0;
        double q2 = 0.0;
        double real;
        double imag;
        size_t i;
        double power;
        double norm = 0.0;

        if (pcm == NULL || n < 8 || sample_rate <= 0 || freq_hz <= 0.0 ||
            channel < 0 || channel >= channels) {
                return 0.0;
        }
        omega = 2.0 * 3.14159265358979323846 * freq_hz / (double)sample_rate;
        coeff = 2.0 * cos(omega);
        for (i = 0; i < n; i++) {
                double w = 0.5 * (1.0 - cos(2.0 * 3.14159265358979323846 *
                                            (double)i / (double)(n - 1)));
                size_t idx = (start + i) * (size_t)channels + (size_t)channel;
                double x = ((double)pcm[idx] / 32768.0) * w;
                q0 = coeff * q1 - q2 + x;
                q2 = q1;
                q1 = q0;
                norm += w * w;
        }
        real = q1 - q2 * cos(omega);
        imag = q2 * sin(omega);
        power = real * real + imag * imag;
        if (norm > 0.0) {
                power /= norm;
        }
        return power;
}

int bt_scan_build_plan(bt_scan_plan *plan)
{
        double freqs[64];
        int16_t midis[64];
        size_t n;
        size_t i;
        size_t row = 0;
        double t = 0.0;
        static const double lead[3] = {523.251, 659.255, 783.991};

        memset(plan, 0, sizeof(*plan));
        plan->lead_freqs[0] = lead[0];
        plan->lead_freqs[1] = lead[1];
        plan->lead_freqs[2] = lead[2];

        n = bt_intro_scan_freqs(freqs, midis, 64);
        if (n == 0) {
                return BT_ERR;
        }

        for (i = 0; i < 3; i++) {
                if (row >= BT_SCAN_MAX_ROWS) {
                        return BT_ERR;
                }
                plan->rows[row].t_start_s = t;
                plan->rows[row].freq_hz = lead[i];
                plan->rows[row].gate_s = 0.200;
                plan->rows[row].misses = 0;
                plan->rows[row].midi = 0;
                plan->rows[row].pass = -1;
                row++;
                t += 0.200 + 0.200;
        }

        for (i = 0; i < n; i++) {
                if (row >= BT_SCAN_MAX_ROWS) {
                        return BT_ERR;
                }
                plan->rows[row].t_start_s = t;
                plan->rows[row].freq_hz = freqs[i];
                plan->rows[row].gate_s = 0.200;
                plan->rows[row].midi = midis[i];
                plan->rows[row].pass = 0;
                row++;
                t += 0.200 + 0.200;
        }

        t += 0.400;

        for (i = 0; i < n; i++) {
                size_t j = n - 1 - i;
                if (row >= BT_SCAN_MAX_ROWS) {
                        return BT_ERR;
                }
                plan->rows[row].t_start_s = t;
                plan->rows[row].freq_hz = freqs[j];
                plan->rows[row].gate_s = 0.200;
                plan->rows[row].midi = midis[j];
                plan->rows[row].pass = 1;
                row++;
                t += 0.200 + 0.200;
        }

        plan->count = row;
        if (t > 30.0) {
                return BT_ERR_LIMIT;
        }
        return BT_OK;
}

int bt_scan_write_csv(const char *path, const bt_scan_plan *plan)
{
        FILE *f;
        size_t i;
        f = fopen(path, "w");
        if (f == NULL) {
                return BT_ERR_IO;
        }
        fprintf(f, "t_start_s,freq_hz,gate_s,misses,midi,pass\n");
        for (i = 0; i < plan->count; i++) {
                const bt_scan_row *r = &plan->rows[i];
                fprintf(f, "%.6f,%.6f,%.6f,%llu,%d,%d\n", r->t_start_s,
                        r->freq_hz, r->gate_s, (unsigned long long)r->misses,
                        (int)r->midi, r->pass);
        }
        fclose(f);
        return BT_OK;
}

int bt_scan_read_csv(const char *path, bt_scan_plan *plan)
{
        FILE *f;
        char line[256];
        size_t row = 0;

        memset(plan, 0, sizeof(*plan));
        plan->lead_freqs[0] = 523.251;
        plan->lead_freqs[1] = 659.255;
        plan->lead_freqs[2] = 783.991;

        f = fopen(path, "r");
        if (f == NULL) {
                return BT_ERR_IO;
        }
        if (fgets(line, sizeof(line), f) == NULL) {
                fclose(f);
                return BT_ERR_FORMAT;
        }
        while (fgets(line, sizeof(line), f) != NULL) {
                bt_scan_row *r;
                double t, freq, gate;
                unsigned long long misses;
                int midi;
                int pass;
                if (row >= BT_SCAN_MAX_ROWS) {
                        fclose(f);
                        return BT_ERR;
                }
                if (sscanf(line, "%lf,%lf,%lf,%llu,%d,%d", &t, &freq, &gate,
                           &misses, &midi, &pass) != 6) {
                        continue;
                }
                r = &plan->rows[row++];
                r->t_start_s = t;
                r->freq_hz = freq;
                r->gate_s = gate;
                r->misses = (uint64_t)misses;
                r->midi = (int16_t)midi;
                r->pass = pass;
        }
        fclose(f);
        plan->count = row;
        return row > 0 ? BT_OK : BT_ERR_FORMAT;
}

static int is_clipped(const bt_wav *wav)
{
        size_t i;
        size_t n = wav->frames * (size_t)wav->channels;
        size_t clip = 0;
        for (i = 0; i < n; i++) {
                if (wav->pcm[i] == 32767 || wav->pcm[i] == -32768) {
                        clip++;
                }
        }
        return (double)clip > 0.01 * (double)n;
}

static double power_at(const bt_wav *wav, int ch, double t0, double dur,
                       double freq)
{
        double start_f;
        double n_f;
        size_t start;
        size_t n;

        if (t0 < 0.0 || dur <= 0.0) {
                return 0.0;
        }
        start_f = t0 * (double)wav->sample_rate;
        n_f = dur * (double)wav->sample_rate;
        if (start_f < 0.0 || n_f < 1.0) {
                return 0.0;
        }
        start = (size_t)start_f;
        n = (size_t)n_f;
        if (start >= wav->frames) {
                return 0.0;
        }
        if (start + n > wav->frames) {
                n = wav->frames - start;
        }
        return bt_goertzel_hann(wav->pcm, wav->channels, ch, start, n,
                                wav->sample_rate, freq);
}

static double snr_db(double sig, double noise)
{
        if (sig <= 0.0) {
                return -120.0;
        }
        if (noise <= 1e-20) {
                return 120.0;
        }
        return 10.0 * log10(sig / noise);
}

int bt_analyze(const bt_scan_plan *plan, const bt_wav *wav, bt_board_profile *out)
{
        double best_offset = 0.0;
        double best_score = -1e300;
        double second = -1e300;
        int ch;
        int found = 0;
        size_t i;
        static const int16_t important[] = {62, 60, 59, 58, 74};

        memset(out, 0, sizeof(*out));
        if (plan == NULL || wav == NULL || wav->pcm == NULL) {
                snprintf(out->message, sizeof(out->message),
                         "No repeatable pitch response detected.");
                return BT_ERR_ARGS;
        }
        if (is_clipped(wav)) {
                snprintf(out->message, sizeof(out->message),
                         "Rejected: clipped recording.");
                return BT_OK;
        }

        for (ch = 0; ch < wav->channels; ch++) {
                double off;
                for (off = -0.5; off <= 1.5; off += 0.005) {
                        double s = 0.0;
                        int ok = 1;
                        size_t li;
                        for (li = 0; li < 3; li++) {
                                double t = plan->rows[li].t_start_s + off;
                                double p = power_at(wav, ch, t, 0.200,
                                                    plan->lead_freqs[li]);
                                double ctrl = power_at(wav, ch, t, 0.200,
                                                       plan->lead_freqs[li] *
                                                           1.122); /* +2 semitone */
                                double idle = power_at(
                                    wav, ch, t + 0.200, 0.200,
                                    plan->lead_freqs[li]);
                                double snr = snr_db(p, ctrl + idle + 1e-18);
                                if (snr < 6.0) {
                                        ok = 0;
                                }
                                s += snr;
                        }
                        if (ok) {
                                if (s > best_score) {
                                        second = best_score;
                                        best_score = s;
                                        best_offset = off;
                                        found = 1;
                                } else if (s > second) {
                                        second = s;
                                }
                        }
                }
        }

        if (!found || (best_score - second) < 1.0) {
                snprintf(out->message, sizeof(out->message),
                         "No repeatable pitch response detected.");
                return BT_OK;
        }

        {
                int octave_scores[3] = {0, 0, 0};
                double octave_weak[3] = {1e300, 1e300, 1e300};
                int octave_count[3] = {0, 0, 0};
                bool pass1_ok = true;
                size_t pith = 0;

                for (ch = 0; ch < wav->channels; ch++) {
                        for (i = 0; i < plan->count; i++) {
                                const bt_scan_row *r = &plan->rows[i];
                                double t;
                                double p1, p2, p3, ctrl, idle;
                                double bestp;
                                int harm = 1;
                                bool present;
                                int oct;

                                if (r->pass < 0) {
                                        continue;
                                }
                                t = r->t_start_s + best_offset;
                                p1 = power_at(wav, ch, t, r->gate_s, r->freq_hz);
                                p2 = power_at(wav, ch, t, r->gate_s,
                                              r->freq_hz * 2.0);
                                p3 = power_at(wav, ch, t, r->gate_s,
                                              r->freq_hz * 3.0);
                                ctrl = power_at(wav, ch, t, r->gate_s,
                                                r->freq_hz * 1.122);
                                idle = power_at(wav, ch, t + r->gate_s, r->gate_s,
                                                r->freq_hz);
                                bestp = p1;
                                if (p2 > bestp) {
                                        bestp = p2;
                                        harm = 2;
                                }
                                if (p3 > bestp) {
                                        bestp = p3;
                                        harm = 3;
                                }
                                (void)harm;
                                present = bestp > 4.0 * (idle + 1e-18) &&
                                          snr_db(bestp, ctrl + 1e-18) >= 3.0;

                                if (fabs(snr_db(p1, idle + 1e-18)) < 2.0 &&
                                    idle > 1e-6) {
                                        present = false;
                                }

                                if (r->midi <= 0) {
                                        continue;
                                }
                                oct = ((int)r->midi - 62) / 12;
                                if (oct < 0) {
                                        oct = 0;
                                }
                                if (oct > 2) {
                                        oct = 2;
                                }

                                if (r->pass == 0 && present) {
                                        if (pith < BT_PROFILE_MAX_PITCHES) {
                                                out->pitches[pith].midi = r->midi;
                                                out->pitches[pith].freq_hz =
                                                    r->freq_hz;
                                                out->pitches[pith].score =
                                                    r->gate_s *
                                                    snr_db(bestp, idle + 1e-18);
                                                out->pitches[pith].repeatable =
                                                    true;
                                                pith++;
                                        }
                                        octave_scores[oct] += 1;
                                        octave_count[oct] += 1;
                                        {
                                                double sc = snr_db(
                                                    bestp, idle + 1e-18);
                                                if (sc < octave_weak[oct]) {
                                                        octave_weak[oct] = sc;
                                                }
                                        }
                                }
                                if (r->pass == 1 && !present) {
                                        pass1_ok = false;
                                }
                        }
                }
                out->pitch_count = pith;

                if (!pass1_ok || pith < 3) {
                        snprintf(out->message, sizeof(out->message),
                                 "No repeatable pitch response detected.");
                        return BT_OK;
                }

                {
                        int best_oct = 0;
                        int best_cov = -1;
                        int o;
                        bool has_jump = false;
                        size_t k;
                        for (o = 0; o <= 2; o++) {
                                if (octave_count[o] > best_cov ||
                                    (octave_count[o] == best_cov &&
                                     octave_weak[o] > octave_weak[best_oct])) {
                                        best_cov = octave_count[o];
                                        best_oct = o;
                                }
                        }
                        for (k = 0; k < out->pitch_count; k++) {
                                int base = (int)out->pitches[k].midi -
                                           best_oct * 12;
                                if (base == 74) {
                                        has_jump = true;
                                }
                        }
                        {
                                int distinct_imp = 0;
                                size_t im;
                                for (im = 0;
                                     im < sizeof(important) / sizeof(important[0]);
                                     im++) {
                                        size_t k2;
                                        for (k2 = 0; k2 < out->pitch_count;
                                             k2++) {
                                                if (out->pitches[k2].midi ==
                                                    (int16_t)(important[im] +
                                                              best_oct * 12)) {
                                                        distinct_imp++;
                                                        break;
                                                }
                                        }
                                }
                                if (!has_jump || distinct_imp < 3 ||
                                    best_cov < 3) {
                                        snprintf(out->message,
                                                 sizeof(out->message),
                                                 "No repeatable pitch response "
                                                 "detected.");
                                        return BT_OK;
                                }
                        }
                        out->best_octave = best_oct;
                        out->valid = true;
                        snprintf(out->message, sizeof(out->message),
                                 "best_octave=%d coverage=%d weak_snr=%.1f "
                                 "offset=%.3fs",
                                 best_oct, best_cov, octave_weak[best_oct],
                                 best_offset);
                }
        }
        return BT_OK;
}

int bt_profile_save(const char *path, const bt_board_profile *p)
{
        FILE *f;
        size_t i;
        f = fopen(path, "w");
        if (f == NULL) {
                return BT_ERR_IO;
        }
        fprintf(f, "badtime_profile_v1\n");
        fprintf(f, "valid=%d\n", p->valid ? 1 : 0);
        fprintf(f, "best_octave=%d\n", p->best_octave);
        fprintf(f, "message=%s\n", p->message);
        fprintf(f, "pitch_count=%zu\n", p->pitch_count);
        for (i = 0; i < p->pitch_count; i++) {
                fprintf(f, "pitch,%d,%.6f,%.6f,%d\n", (int)p->pitches[i].midi,
                        p->pitches[i].freq_hz, p->pitches[i].score,
                        p->pitches[i].repeatable ? 1 : 0);
        }
        fclose(f);
        return BT_OK;
}

int bt_profile_load(const char *path, bt_board_profile *p)
{
        FILE *f;
        char line[512];
        memset(p, 0, sizeof(*p));
        f = fopen(path, "r");
        if (f == NULL) {
                return BT_ERR_IO;
        }
        if (fgets(line, sizeof(line), f) == NULL ||
            strncmp(line, "badtime_profile_v1", 18) != 0) {
                fclose(f);
                return BT_ERR_FORMAT;
        }
        while (fgets(line, sizeof(line), f) != NULL) {
                int v;
                if (sscanf(line, "valid=%d", &v) == 1) {
                        p->valid = v != 0;
                } else if (sscanf(line, "best_octave=%d", &v) == 1) {
                        p->best_octave = v;
                } else if (strncmp(line, "message=", 8) == 0) {
                        strncpy(p->message, line + 8, sizeof(p->message) - 1);
                        {
                                size_t L = strlen(p->message);
                                if (L > 0 && p->message[L - 1] == '\n') {
                                        p->message[L - 1] = '\0';
                                }
                        }
                } else if (sscanf(line, "pitch_count=%d", &v) == 1) {
                        (void)v;
                } else if (strncmp(line, "pitch,", 6) == 0) {
                        int midi, rep;
                        double hz, sc;
                        if (p->pitch_count >= BT_PROFILE_MAX_PITCHES) {
                                continue;
                        }
                        if (sscanf(line, "pitch,%d,%lf,%lf,%d", &midi, &hz, &sc,
                                   &rep) == 4) {
                                size_t i = p->pitch_count++;
                                p->pitches[i].midi = (int16_t)midi;
                                p->pitches[i].freq_hz = hz;
                                p->pitches[i].score = sc;
                                p->pitches[i].repeatable = rep != 0;
                        }
                }
        }
        fclose(f);
        return BT_OK;
}
