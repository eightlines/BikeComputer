// Decides what the radio listens for: the derailleur, or the heart-rate strap.
// Plain C with no ESP-IDF dependencies. Times are ANT ticks, 32768 a second.
//
// The radio can only wait for one start pattern at a time, and the derailleur
// needs its own. Both sensors send about four times a second on a steady beat,
// so the radio stays with the derailleur and hops over to the strap about once
// a second, choosing a beat that doesn't clash. The two beats drift, so about
// every 17 seconds they clash for a few seconds. Then the bike wins, unless
// prefer_strap is set.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define TICKS(ms)     ((uint32_t)(ms) * 32768u / 1000u)
#define BIKE_PERIOD   8192u
#define STRAP_PERIOD  8070u

#define PLAN_GUARD       TICKS(3)     // allowance for timing error
#define PLAN_LIVE        TICKS(6000)  // timing is trusted for this long
#define PLAN_STRAP_EVERY TICKS(900)
#define PLAN_SEARCH      TICKS(270)   // just over one beat
#define PLAN_SEARCH_ANY  TICKS(520)
#define PLAN_SOON        TICKS(3000)  // gap between searches at first
#define PLAN_LATER       TICKS(10000) // ... and after a couple of minutes
#define PLAN_PATIENCE    TICKS(120000)

typedef enum { LISTEN_ANY, LISTEN_BIKE, LISTEN_STRAP } listen_t;

typedef struct {
    bool bike_known, strap_known, strap_hinted;  // hinted = only the printed ID is known
    bool prefer_strap;           // which one wins when their messages clash
    bool bike_heard, strap_heard;
    uint32_t bike_at, strap_at;  // last message from each
    uint32_t switch_time;        // how long changing pattern takes
    bool away;                   // currently listening for the strap
    bool searching, search_any;
    uint32_t away_until, next_search, search_since;
} plan_t;

static inline int32_t ticks_since(uint32_t now, uint32_t then) { return (int32_t)(now - then); }

static inline void plan_init(plan_t *p, uint32_t now)
{
    *p = (plan_t){ .switch_time = TICKS(6), .next_search = now, .search_since = now };
}

static inline void plan_heard(plan_t *p, listen_t from, uint32_t at)
{
    if (from == LISTEN_BIKE) {
        p->bike_heard = true;
        p->bike_at = at;
    } else {
        p->strap_heard = true;
        p->strap_at = at;
        p->away = false;  // got what we came for
    }
}

// Call every millisecond. Returns what to listen for now.
static inline listen_t plan_next(plan_t *p, uint32_t now)
{
    if (!p->bike_known) return LISTEN_ANY;  // this pattern can hear both

    if (p->bike_heard && ticks_since(now, p->bike_at) > (int32_t)PLAN_LIVE) p->bike_heard = false;
    if (p->strap_heard && ticks_since(now, p->strap_at) > (int32_t)PLAN_LIVE) {
        p->strap_heard = false;
        p->search_since = p->next_search = now;
    }

    if (p->away) {
        if (ticks_since(now, p->away_until) < 0)
            return p->searching && p->search_any ? LISTEN_ANY : LISTEN_STRAP;
        p->away = false;
    }

    if (p->strap_heard) {
        const uint32_t since = now - p->strap_at;
        if (since < PLAN_STRAP_EVERY) return LISTEN_BIKE;
        const uint32_t due = p->strap_at + (since / STRAP_PERIOD + 1) * STRAP_PERIOD;
        const int32_t left = ticks_since(due, now);
        const int32_t lead = (int32_t)(p->switch_time + PLAN_GUARD);
        if (left > lead || left < lead - (int32_t)TICKS(3)) return LISTEN_BIKE;

        const uint32_t back = due + PLAN_GUARD + p->switch_time;
        if (p->bike_heard && !p->prefer_strap) {
            const uint32_t from = now - TICKS(1);
            const uint32_t next =
                p->bike_at + ((from - p->bike_at) / BIKE_PERIOD + 1) * BIKE_PERIOD;
            if (ticks_since(next, back + TICKS(1)) <= 0) return LISTEN_BIKE;  // clash
        }
        p->away = true;
        p->searching = false;
        p->away_until = due + PLAN_GUARD;
        return LISTEN_STRAP;
    }

    // The strap hasn't been heard, so its timing is unknown.
    if (ticks_since(now, p->next_search) < 0) return LISTEN_BIKE;
    p->away = p->searching = true;
    p->search_any = !p->strap_known && (!p->strap_hinted || !p->search_any);
    p->away_until = now + p->switch_time + (p->search_any ? PLAN_SEARCH_ANY : PLAN_SEARCH);
    p->next_search = p->away_until +
        (ticks_since(now, p->search_since) > (int32_t)PLAN_PATIENCE ? PLAN_LATER : PLAN_SOON);
    return p->search_any ? LISTEN_ANY : LISTEN_STRAP;
}
