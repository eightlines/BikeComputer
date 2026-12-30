// Decodes raw ANT+ shifting frames, including damaged ones.
// Plain C with no ESP-IDF dependencies.
//
// Frame, without its preamble (17 bytes):
//   a6 c5 | device hi, lo | device type | trans type | control | page[8] | crc hi, lo
//
// Captures from a SRAM AXS derailleur show one kind of damage: zeros turn into
// ones, mostly inside long runs of zeros. ANT+ doesn't scramble its data, so the
// gear page, which is mostly zeros, is hit in nearly every frame. Because ones
// always survive, a damaged frame still contains every one of the original, and
// that plus the checksum is enough to work the original out.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define ANT_FRAME_LEN    17
#define ANT_FRAME_DATA   15  // bytes covered by the CRC
#define ANT_FRAME_PAGE   7

typedef struct {
    uint16_t device;
    uint8_t type, trans;
} ant_sensor_t;

typedef enum {
    ANT_FRAME_OTHER,     // a different device
    ANT_FRAME_BAD,       // probably ours, but not decodable
    ANT_FRAME_OK,
    ANT_FRAME_REPAIRED,
} ant_frame_result_t;

#define ANT_RECENT      4
#define ANT_RECENT_MS   8000
#define ANT_GEAR_AGE_MS 60000
#define ANT_KNOWN       16

typedef struct {
    uint8_t recent[ANT_RECENT][ANT_FRAME_LEN];
    int64_t recent_at[ANT_RECENT];
    int next;
    bool have_gear;
    uint8_t gear[8];  // last gear page
    int64_t gear_at;
    // The gear page's fixed parts, such as the number of gears. Worth saving, as
    // they make the first gear after a restart much quicker to find.
    bool have_shape;
    uint8_t shape[8];
    uint8_t known[ANT_KNOWN][8];  // other pages seen so far; most never change
    int known_count, known_next;
} ant_decoder_t;

// CRC-16/CCITT-FALSE
static inline uint16_t ant_crc(const uint8_t *p, size_t n)
{
    uint16_t crc = 0xFFFF;
    while (n--) {
        crc ^= (uint16_t)(*p++ << 8);
        for (int i = 0; i < 8; i++) crc = (uint16_t)(crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1);
    }
    return crc;
}

static inline uint16_t ant_frame_crc(const uint8_t *f)
{
    return (uint16_t)(f[ANT_FRAME_DATA] << 8 | f[ANT_FRAME_DATA + 1]);
}

static inline bool ant_frame_crc_ok(const uint8_t *f)
{
    return ant_crc(f, ANT_FRAME_DATA) == ant_frame_crc(f);
}

// True if every one-bit of `part` is also set in `whole`.
static inline bool ant_within(uint8_t part, uint8_t whole)
{
    return (part & ~whole) == 0;
}

// Could this page have come from a real drivetrain?
static inline bool ant_page_plausible(const uint8_t *p)
{
    if (p[0] == 0x01) {
        const int rear = p[3] & 0x1F, front = p[3] >> 5, rears = p[4] & 0x1F, fronts = p[4] >> 5;
        return rears >= 7 && rears <= 14 && fronts >= 1 && fronts <= 3 && rear < rears && front < fronts;
    }
    if (p[0] == 0x52) return (p[7] & 0x0F) <= 9 && (p[7] >> 4 & 7) >= 1 && (p[7] >> 4 & 7) <= 5;
    return p[0] == 0x4E || p[0] == 0x4F;
}

// Clears up to `max` one-bits after the header so that the CRC matches. Succeeds
// only if the fewest changes that work give exactly one plausible page.
static inline bool ant_clear_bits(uint8_t f[ANT_FRAME_LEN], int max)
{
    static uint16_t effect[ANT_FRAME_LEN * 8];  // what flipping each bit does to the CRC check
    static bool ready = false;
    if (!ready) {
        uint8_t e[ANT_FRAME_LEN] = { 0 };
        const uint16_t base = ant_crc(e, ANT_FRAME_DATA);
        for (int b = 0; b < ANT_FRAME_LEN * 8; b++) {
            e[b / 8] = (uint8_t)(0x80 >> b % 8);
            effect[b] = (uint16_t)(ant_crc(e, ANT_FRAME_DATA) ^ base ^ ant_frame_crc(e));
            e[b / 8] = 0;
        }
        ready = true;
    }

    int bits[80], n = 0;
    for (int b = ANT_FRAME_PAGE * 8; b < ANT_FRAME_LEN * 8; b++)
        if (f[b / 8] & 0x80 >> b % 8) bits[n++] = b;
    const uint16_t want = ant_crc(f, ANT_FRAME_DATA) ^ ant_frame_crc(f);

    for (int count = 0; count <= max; count++) {
        uint8_t best[ANT_FRAME_LEN];
        int found = 0;
        // Unused loops run once, with index -1 meaning "no bit".
        for (int i = count > 0 ? 0 : -1; i < (count > 0 ? n : 0); i++)
            for (int j = count > 1 ? i + 1 : -1; j < (count > 1 ? n : 0); j++)
                for (int k = count > 2 ? j + 1 : -1; k < (count > 2 ? n : 0); k++) {
                    const int pick[3] = { i, j, k };
                    uint16_t got = 0;
                    for (int q = 0; q < count; q++) got ^= effect[bits[pick[q]]];
                    if (got != want) continue;
                    uint8_t g[ANT_FRAME_LEN];
                    memcpy(g, f, sizeof(g));
                    for (int q = 0; q < count; q++)
                        g[bits[pick[q]] / 8] ^= (uint8_t)(0x80 >> bits[pick[q]] % 8);
                    if (!ant_page_plausible(g + ANT_FRAME_PAGE)) continue;
                    memcpy(best, g, sizeof(g));
                    found++;
                }
        if (found == 1) memcpy(f, best, sizeof(best));
        if (found) return found == 1;
    }
    return false;
}

// True if `page`, with its own checksum, could have been damaged into `f`.
// `g` must already hold the header; it receives the page and checksum.
static inline bool ant_fits(uint8_t g[ANT_FRAME_LEN], const uint8_t page[8], const uint8_t *f)
{
    for (int i = 0; i < 8; i++)
        if (!ant_within(page[i], f[ANT_FRAME_PAGE + i])) return false;
    memcpy(g + ANT_FRAME_PAGE, page, 8);
    const uint16_t crc = ant_crc(g, ANT_FRAME_DATA);
    g[ANT_FRAME_DATA] = (uint8_t)(crc >> 8);
    g[ANT_FRAME_DATA + 1] = (uint8_t)crc;
    return ant_within(g[ANT_FRAME_DATA], f[ANT_FRAME_DATA]) &&
           ant_within(g[ANT_FRAME_DATA + 1], f[ANT_FRAME_DATA + 1]);
}

// How many ones would have to be damage for `g` to have become `f`.
static inline int ant_damage(const uint8_t *g, const uint8_t *f)
{
    int n = 0;
    for (int i = ANT_FRAME_PAGE; i < ANT_FRAME_LEN; i++)
        for (uint8_t x = f[i] & (uint8_t)~g[i]; x; x &= (uint8_t)(x - 1)) n++;
    return n;
}

// Keeps the candidate needing the least damage. Close calls are left undecided.
#define ANT_MARGIN 3
typedef struct {
    uint8_t frame[ANT_FRAME_LEN];
    int best, second;
} ant_choice_t;

static inline void ant_consider(ant_choice_t *c, const uint8_t *g, const uint8_t *f)
{
    const int n = ant_damage(g, f);
    if (n < c->best) {
        c->second = c->best;
        c->best = n;
        memcpy(c->frame, g, ANT_FRAME_LEN);
    } else if (n < c->second) {
        c->second = n;
    }
}

static inline bool ant_decide(const ant_choice_t *c, uint8_t *f)
{
    if (c->best == 999 || c->second - c->best < ANT_MARGIN) return false;
    memcpy(f, c->frame, ANT_FRAME_LEN);
    return true;
}

// Battery page with a zero running time, which is what AXS sends.
static inline bool ant_match_battery(uint8_t f[ANT_FRAME_LEN])
{
    uint8_t g[ANT_FRAME_LEN], p[8] = { 0x52, 0xFF };
    const uint8_t *seen = f + ANT_FRAME_PAGE;
    ant_choice_t choice = { .best = 999, .second = 999 };
    memcpy(g, f, sizeof(g));
    if (!ant_within(p[0], seen[0]) || !ant_within(p[1], seen[1])) return false;
    for (int part = 1; part <= 4; part++) {
        p[2] = (uint8_t)(part << 4 | 4);
        if (!ant_within(p[2], seen[2])) continue;
        for (int v = 0; v < 0x10000; v++) {
            p[6] = (uint8_t)v;
            p[7] = (uint8_t)(v >> 8);
            if (!ant_within(p[6], seen[6])) continue;
            if (!ant_within(p[7], seen[7])) {
                v |= 0xFF;  // no value of p[6] can help
                continue;
            }
            if (!ant_page_plausible(p) || (p[7] & 0x0F) < 5) continue;
            if (ant_fits(g, p, f)) ant_consider(&choice, g, f);
        }
    }
    return ant_decide(&choice, f);
}

// Between two gear pages only the shift counter, the gear and a pair of small
// "tried to shift past the end" counters change. Try every combination that
// could really have happened and see which one fits inside the damaged frame.
static inline bool ant_match_gear(uint8_t f[ANT_FRAME_LEN], const uint8_t last[8], int64_t age_ms)
{
    uint8_t g[ANT_FRAME_LEN], p[8];
    ant_choice_t choice = { .best = 999, .second = 999 };
    memcpy(g, f, sizeof(g));
    memcpy(p, last, 8);
    if (ant_fits(g, p, f)) {  // nothing has changed: by far the likeliest
        memcpy(f, g, sizeof(g));
        return true;
    }

    const uint8_t *seen = f + ANT_FRAME_PAGE;
    const int rears = last[4] & 0x1F, fronts = last[4] >> 5;
    const int rear = last[3] & 0x1F, front = last[3] >> 5;
    int max_shifts = 3 + (int)(age_ms / 250);
    if (max_shifts > 40) max_shifts = 40;
    if (!ant_within(p[0], seen[0]) || !ant_within(p[2], seen[2]) || !ant_within(p[4], seen[4]))
        return false;

    for (int shifts = 1; shifts <= max_shifts; shifts++) {
        p[1] = (uint8_t)(last[1] + shifts);
        if (!ant_within(p[1], seen[1])) continue;
        for (int to = 0; to < rears * fronts; to++) {
            const int moved = abs(to % rears - rear) + abs(to / rears - front);
            p[3] = (uint8_t)(to / rears << 5 | to % rears);
            if (moved > shifts || !ant_within(p[3], seen[3])) continue;
            for (int past = 0; past < 16; past++) {
                if ((past & 3) + (past >> 2) > shifts) continue;
                p[5] = (uint8_t)(((last[5] >> 4) + (past >> 2)) << 4 | ((last[5] + (past & 3)) & 15));
                if (ant_fits(g, p, f)) ant_consider(&choice, g, f);
            }
        }
    }
    return ant_decide(&choice, f);
}

// The first gear since starting. Only the page's fixed parts are known.
static inline bool ant_first_gear(uint8_t f[ANT_FRAME_LEN], const uint8_t shape[8])
{
    uint8_t g[ANT_FRAME_LEN], p[8];
    const uint8_t *seen = f + ANT_FRAME_PAGE;
    ant_choice_t choice = { .best = 999, .second = 999 };
    memcpy(g, f, sizeof(g));
    memcpy(p, shape, 8);
    if (!ant_within(p[0], seen[0]) || !ant_within(p[2], seen[2]) || !ant_within(p[4], seen[4]))
        return false;
    const int rears = shape[4] & 0x1F, fronts = shape[4] >> 5;
    for (int gear = 0; gear < rears * fronts; gear++) {
        p[3] = (uint8_t)(gear / rears << 5 | gear % rears);
        if (!ant_within(p[3], seen[3])) continue;
        for (int count = 0; count < 256; count++) {
            p[1] = (uint8_t)count;
            if (!ant_within(p[1], seen[1])) continue;
            for (int past = 0; past < 256; past++) {
                p[5] = (uint8_t)past;
                if (ant_within(p[5], seen[5]) && ant_fits(g, p, f)) ant_consider(&choice, g, f);
            }
        }
    }
    return ant_decide(&choice, f);
}

// Most other pages are repeated unchanged, so compare with those seen before.
static inline bool ant_match_known(uint8_t f[ANT_FRAME_LEN], const ant_decoder_t *d)
{
    // What AXS sends when no button is pressed, and a page it never explains.
    static const uint8_t idle[][8] = { { 0x02, 0x00, 0x30, 0x30, 0x30, 0x30, 0x30, 0x00 },
                                       { 0x05, 0x00, 0x01, 0x00, 0x00, 0x00, 0xFF, 0xFF } };
    uint8_t g[ANT_FRAME_LEN];
    memcpy(g, f, sizeof(g));
    for (int i = 0; i < d->known_count + 2; i++) {
        if (!ant_fits(g, i < 2 ? idle[i] : d->known[i - 2], f)) continue;
        memcpy(f, g, sizeof(g));
        return true;
    }
    return false;
}

static inline void ant_remember(ant_decoder_t *d, const uint8_t page[8])
{
    for (int i = 0; i < d->known_count; i++)
        if (memcmp(d->known[i], page, 8) == 0) return;
    memcpy(d->known[d->known_next], page, 8);
    d->known_next = (d->known_next + 1) % ANT_KNOWN;
    if (d->known_count < ANT_KNOWN) d->known_count++;
}

// Decodes a frame in place. `now` is in milliseconds.
static inline ant_frame_result_t ant_decode(ant_decoder_t *d, uint8_t f[ANT_FRAME_LEN],
                                            const ant_sensor_t *s, int64_t now)
{
    const uint8_t header[ANT_FRAME_PAGE] = { 0xA6, 0xC5, (uint8_t)(s->device >> 8),
                                             (uint8_t)s->device, s->type, s->trans, 0x0A };
    ant_frame_result_t result = ANT_FRAME_REPAIRED;

    if (ant_frame_crc_ok(f)) {
        if (memcmp(f + 2, header + 2, 4) != 0) return ANT_FRAME_OTHER;
        result = ANT_FRAME_OK;
    } else {
        for (int i = 2; i < ANT_FRAME_PAGE; i++)
            if (!ant_within(header[i], f[i])) return ANT_FRAME_OTHER;
        memcpy(f, header, sizeof(header));
        if (d->have_gear && now - d->gear_at > ANT_GEAR_AGE_MS) d->have_gear = false;

        uint8_t g[ANT_FRAME_LEN];
        memcpy(g, f, sizeof(g));
        bool ok = ant_frame_crc_ok(g);
        if (!ok) ok = ant_match_known(g, d);
        if (!ok) ok = ant_match_battery(g);
        if (!ok && d->have_gear) ok = ant_match_gear(g, d->gear, now - d->gear_at);
        // Compare with recent frames. Where two copies of one page differ, the
        // zero is right, so combining them removes most of the damage.
        for (int i = 0; !ok && i < ANT_RECENT; i++) {
            if (!d->recent_at[i] || now - d->recent_at[i] > ANT_RECENT_MS) continue;
            for (int b = 0; b < ANT_FRAME_LEN; b++) g[b] = f[b] & d->recent[i][b];
            ok = !d->have_gear && d->have_shape && ant_first_gear(g, d->shape);
            if (!ok) ok = ant_clear_bits(g, 3);
            if (ok && g[ANT_FRAME_PAGE] == 0x01 && d->have_gear &&
                g[ANT_FRAME_PAGE + 4] != d->gear[4]) ok = false;
        }
        // On its own, a frame needs to be nearly intact to be trusted.
        if (!ok) {
            memcpy(g, f, sizeof(g));
            ok = g[ANT_FRAME_PAGE] != 0x01 && ant_clear_bits(g, 2) && g[ANT_FRAME_PAGE] != 0x01;
        }
        if (!ok) {
            memcpy(d->recent[d->next], f, ANT_FRAME_LEN);
            d->recent_at[d->next] = now;
            d->next = (d->next + 1) % ANT_RECENT;
            return ANT_FRAME_BAD;
        }
        memcpy(f, g, sizeof(g));
    }

    if (f[ANT_FRAME_PAGE] == 0x01 && ant_page_plausible(f + ANT_FRAME_PAGE)) {
        memcpy(d->gear, f + ANT_FRAME_PAGE, 8);
        d->have_gear = true;
        d->gear_at = now;
        memcpy(d->shape, d->gear, 8);
        d->have_shape = true;
    } else {
        ant_remember(d, f + ANT_FRAME_PAGE);
    }
    return result;
}
