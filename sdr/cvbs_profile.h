/* AArch64 virtual counter. Profile-only, no clock syscalls per row. */
#ifndef ODJI_CVBS_PROFILE_H
#define ODJI_CVBS_PROFILE_H
#include <stdint.h>
extern uint64_t cvbs_line_ticks, cvbs_pixel_ticks, cvbs_lines, cvbs_fast, cvbs_full_color;
/* The batch timer has one writer, sampled after the final drain. Worker
 * execution overlaps the producer, including some of its wait time. */
extern uint64_t cvbs_batch_ticks, cvbs_wait_ticks, cvbs_batches, cvbs_jobs, cvbs_simd_rows, cvbs_history_rows, cvbs_sync_fast;
static inline uint64_t cvbs_ticks(void)
{
    uint64_t ticks;
    __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(ticks) :: "memory");
    return ticks;
}
static inline uint64_t cvbs_us(uint64_t ticks)
{
    uint64_t hz;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz));
    return ticks * 1000000ULL / hz;
}
#endif
