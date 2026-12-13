#ifndef BADTIME_UTIL_H
#define BADTIME_UTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
        BT_OK = 0,
        BT_ERR = 1,
        BT_ERR_CANCEL = 2,
        BT_ERR_LIMIT = 3,
        BT_ERR_IO = 4,
        BT_ERR_FORMAT = 5,
        BT_ERR_ARGS = 6,
        BT_ERR_SUSPEND = 7
};

#define BT_CACHELINE 64

bool bt_umul64(uint64_t a, uint64_t b, uint64_t *out);
bool bt_uadd64(uint64_t a, uint64_t b, uint64_t *out);
bool bt_scale_ticks(uint64_t musical, uint64_t numer, uint64_t denom,
                    uint64_t *out_ticks);
double bt_midi_to_hz(int midi);
double bt_clamp_duty(double duty);
uint64_t bt_percentile_u64(const uint64_t *sorted, size_t count, double p);
void bt_sort_u64(uint64_t *a, size_t n);

#endif /* BADTIME_UTIL_H */
