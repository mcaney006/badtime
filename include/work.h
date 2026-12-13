#ifndef BADTIME_WORK_H
#define BADTIME_WORK_H

#include <stddef.h>
#include <stdint.h>

#include "clock.h"

/* Hot-path u64 chains with wraparound; checksum keeps -O3 from stripping work. */

typedef uint64_t (*bt_work_fn)(uint64_t seed, size_t iters, void *user);

uint64_t bt_work_chain(uint64_t seed, size_t iters, void *user);
uint64_t bt_work_count(uint64_t seed, size_t iters, void *user);

typedef struct bt_work_count_state {
        uint64_t total_iters;
        uint64_t calls;
} bt_work_count_state;

size_t bt_work_calibrate(bt_clock *clk, bt_work_fn fn, void *user,
                         uint64_t target_ns);

#endif /* BADTIME_WORK_H */
