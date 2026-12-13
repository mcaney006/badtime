#include "util.h"

#include <math.h>
#include <string.h>

bool bt_umul64(uint64_t a, uint64_t b, uint64_t *out)
{
        if (a != 0 && b > UINT64_MAX / a) {
                return false;
        }
        *out = a * b;
        return true;
}

bool bt_uadd64(uint64_t a, uint64_t b, uint64_t *out)
{
        if (b > UINT64_MAX - a) {
                return false;
        }
        *out = a + b;
        return true;
}

bool bt_scale_ticks(uint64_t musical, uint64_t numer, uint64_t denom,
                    uint64_t *out_ticks)
{
        uint64_t q;
        uint64_t r;
        uint64_t hi;

        if (denom == 0) {
                return false;
        }
        q = musical / denom;
        r = musical % denom;
        if (!bt_umul64(q, numer, &hi)) {
                return false;
        }
        {
                uint64_t lo_prod;
                uint64_t lo;
                if (!bt_umul64(r, numer, &lo_prod)) {
                        return false;
                }
                lo = lo_prod / denom;
                return bt_uadd64(hi, lo, out_ticks);
        }
}

double bt_midi_to_hz(int midi)
{
        if (midi <= 0) {
                return 0.0;
        }
        return 440.0 * exp2(((double)midi - 69.0) / 12.0);
}

double bt_clamp_duty(double duty)
{
        if (duty < 0.25) {
                return 0.25;
        }
        if (duty > 0.50) {
                return 0.50;
        }
        return duty;
}

void bt_sort_u64(uint64_t *a, size_t n)
{
        size_t i;
        size_t j;
        for (i = 1; i < n; i++) {
                uint64_t key = a[i];
                j = i;
                while (j > 0 && a[j - 1] > key) {
                        a[j] = a[j - 1];
                        j--;
                }
                a[j] = key;
        }
}

uint64_t bt_percentile_u64(const uint64_t *sorted, size_t count, double p)
{
        size_t idx;
        if (count == 0) {
                return 0;
        }
        if (p <= 0.0) {
                return sorted[0];
        }
        if (p >= 1.0) {
                return sorted[count - 1];
        }
        idx = (size_t)(p * (double)(count - 1) + 0.5);
        if (idx >= count) {
                idx = count - 1;
        }
        return sorted[idx];
}
