// Ride statistics, worked out from the derailleur's gear pages.
// Plain C with no ESP-IDF dependencies.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "shifting.h"

#define RIDE_MAX_RINGS 3
#define RIDE_MAX_COGS  14
#define RIDE_ZONES     5

typedef struct {
    int shifts, front_shifts, refused;
    uint32_t seconds;                    // time the bike has been awake
    uint32_t cog_seconds[RIDE_MAX_COGS]; // by sprocket, gear 1 first
    int bpm_average, bpm_max;            // 0 = no heart rate yet
    uint32_t zone_seconds[RIDE_ZONES];   // by heart-rate zone, zone 1 first
    int top_front, top_rear;             // most used combination, 1-based, 0 = none yet
} ride_stats_t;

typedef struct {
    bool started;
    uint8_t count;
    shifting_status_t gear;
    uint32_t bpm_sum, bpm_count;
    uint32_t ms[RIDE_MAX_RINGS][RIDE_MAX_COGS];
} ride_t;

// Smallest signed step between two 4-bit counts.
static inline int ride_step4(int from, int to)
{
    const int d = (to - from) & 15;
    return d >= 8 ? d - 16 : d;
}

// The derailleur numbers every shift, so shifts missed while the signal was
// lost still count. Steps are signed: a misread corrects itself on the next page.
static inline void ride_gear_page(ride_t *r, ride_stats_t *s, uint8_t count,
                                  const shifting_status_t *g)
{
    if (r->started) {
        const int refused = ride_step4(r->gear.refused_easier, g->refused_easier) +
                            ride_step4(r->gear.refused_harder, g->refused_harder);
        s->refused += refused;
        s->shifts += (int8_t)(count - r->count) - refused;
        if (g->front && r->gear.front && g->front != r->gear.front) s->front_shifts++;
    }
    r->started = true;
    r->count = count;
    r->gear = *g;
}

// Call regularly while the signal is live.
static inline void ride_add_time(ride_t *r, uint32_t ms)
{
    const int f = r->gear.front, g = r->gear.rear;
    if (f >= 1 && f <= RIDE_MAX_RINGS && g >= 1 && g <= RIDE_MAX_COGS) r->ms[f - 1][g - 1] += ms;
}

// Call once a second while the heart rate is known. `zone` is 1 to 5, or 0.
static inline void ride_add_bpm(ride_t *r, ride_stats_t *s, int bpm, int zone)
{
    r->bpm_sum += (uint32_t)bpm;
    r->bpm_count++;
    s->bpm_average = (int)((r->bpm_sum + r->bpm_count / 2) / r->bpm_count);
    if (bpm > s->bpm_max) s->bpm_max = bpm;
    if (zone >= 1 && zone <= RIDE_ZONES) s->zone_seconds[zone - 1]++;
}

static inline void ride_sum_up(const ride_t *r, ride_stats_t *s)
{
    uint32_t total = 0, top = 0;
    s->top_front = s->top_rear = 0;
    for (int g = 0; g < RIDE_MAX_COGS; g++) {
        uint32_t sum = 0;
        for (int f = 0; f < RIDE_MAX_RINGS; f++) {
            sum += r->ms[f][g];
            if (r->ms[f][g] > top) {
                top = r->ms[f][g];
                s->top_front = f + 1;
                s->top_rear = g + 1;
            }
        }
        s->cog_seconds[g] = sum / 1000;
        total += sum;
    }
    s->seconds = total / 1000;
}
