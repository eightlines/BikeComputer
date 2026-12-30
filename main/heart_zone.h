// Heart-rate zones from the rider's age. Plain C with no ESP-IDF dependencies.
#pragma once
#include <stdlib.h>

#define HEART_ZONES 5

typedef struct {
    int low, target, high, max;  // beats per minute
    int floor[HEART_ZONES];      // where zones 1 to 5 begin
} heart_zone_t;

// `build_date` is __DATE__, such as "Dec 29 2026". The board has no clock, so
// the year the firmware was built stands in for today's.
static inline int age_when_built(int birth_year, const char *build_date)
{
    return atoi(build_date + 7) - birth_year;
}

static inline int percent_of(int max, int percent)
{
    return (max * percent + 50) / 100;
}

// `measured_max` overrides the usual estimate of 220 minus age. 0 = not known.
static inline heart_zone_t heart_zone(int age, int measured_max, int low, int target, int high,
                                      const int floors[HEART_ZONES])
{
    const int max = measured_max ? measured_max : 220 - age;
    heart_zone_t z = { .low = percent_of(max, low), .target = percent_of(max, target),
                       .high = percent_of(max, high), .max = max };
    for (int i = 0; i < HEART_ZONES; i++) z.floor[i] = percent_of(max, floors[i]);
    return z;
}

// Returns 1 to 5, or 0 below zone 1.
static inline int heart_zone_of(const heart_zone_t *z, int bpm)
{
    int zone = 0;
    while (zone < HEART_ZONES && bpm >= z->floor[zone]) zone++;
    return zone;
}
