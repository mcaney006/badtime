#ifndef BADTIME_CLOCK_H
#define BADTIME_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Opaque clock ticks. wait_until(d) returns when now() >= d, or earlier on cancel.
 * ns_to_ticks / ticks_to_ns use the backend timebase (never assume 1 tick = 1 ns).
 */

typedef struct bt_clock bt_clock;

struct bt_clock {
        void *ctx;
        uint64_t (*now)(bt_clock *self);
        int (*wait_until)(bt_clock *self, uint64_t deadline);
        int (*ns_to_ticks)(bt_clock *self, uint64_t ns, uint64_t *out);
        int (*ticks_to_ns)(bt_clock *self, uint64_t ticks, uint64_t *out);
        uint64_t (*uptime)(bt_clock *self);
};

typedef struct bt_virt_clock {
        bt_clock base;
        uint64_t now_ticks;
        uint64_t uptime_ticks;
        uint64_t tb_numer; /* ticks * numer / denom = ns */
        uint64_t tb_denom;
        volatile int *cancel_flag;
        bool force_wake;
        uint64_t wake_at;
        uint64_t wake_count;
} bt_virt_clock;

void bt_virt_clock_init(bt_virt_clock *vc, uint64_t tb_numer, uint64_t tb_denom);
void bt_virt_clock_set_cancel(bt_virt_clock *vc, volatile int *flag);
void bt_virt_clock_force_wake(bt_virt_clock *vc, uint64_t at);
void bt_virt_clock_clear_wake(bt_virt_clock *vc);
void bt_virt_clock_set_now(bt_virt_clock *vc, uint64_t abs_ticks);
void bt_virt_clock_suspend_jump(bt_virt_clock *vc, uint64_t absolute_delta,
                                uint64_t continuous_delta);

#ifdef __APPLE__
typedef struct bt_darwin_clock {
        bt_clock base;
        uint64_t tb_numer;
        uint64_t tb_denom;
        volatile int *cancel_flag;
} bt_darwin_clock;

int bt_darwin_clock_init(bt_darwin_clock *dc);
void bt_darwin_clock_set_cancel(bt_darwin_clock *dc, volatile int *flag);
#endif

#endif /* BADTIME_CLOCK_H */
