// Decodes ANT+ heart-rate frames. Plain C with no ESP-IDF dependencies.
#pragma once
#include "ant_frame.h"

#define HEART_DEVICE_TYPE 120
#define HEART_BPM         (ANT_FRAME_PAGE + 7)

static inline bool heart_plausible(int bpm, int last)
{
    return bpm >= 30 && bpm <= 230 && (!last || abs(bpm - last) <= 20);
}

// Returns beats per minute, 0 if the strap has no reading, or -1 if the frame
// isn't usable. `last` is the previous reading, or 0. Repairs work as in
// ant_frame.h, but need a recent reading to compare with.
static inline int heart_decode(const uint8_t frame[ANT_FRAME_LEN], const ant_sensor_t *s, int last)
{
    const uint8_t header[ANT_FRAME_PAGE] = { 0xA6, 0xC5, (uint8_t)(s->device >> 8),
                                             (uint8_t)s->device, s->type, s->trans, 0x0A };
    uint8_t f[ANT_FRAME_LEN];
    memcpy(f, frame, sizeof(f));
    if (ant_frame_crc_ok(f)) return memcmp(f + 2, header + 2, 4) == 0 ? f[HEART_BPM] : -1;
    for (int i = 2; i < ANT_FRAME_PAGE; i++)
        if (!ant_within(header[i], f[i])) return -1;
    memcpy(f, header, sizeof(header));
    if (ant_frame_crc_ok(f)) return f[HEART_BPM];
    if (!last) return -1;

    // Clear one bit, or two, so that the checksum matches.
    int bpm = -1, found = 0;
    for (int pass = 1; pass <= 2 && !found; pass++) {
        for (int a = ANT_FRAME_PAGE * 8; a < ANT_FRAME_LEN * 8; a++) {
            const uint8_t bit_a = (uint8_t)(0x80 >> a % 8);
            if (!(f[a / 8] & bit_a)) continue;
            f[a / 8] ^= bit_a;
            for (int b = pass == 1 ? ANT_FRAME_LEN * 8 - 1 : a + 1; b < ANT_FRAME_LEN * 8; b++) {
                const uint8_t bit_b = pass == 1 ? 0 : (uint8_t)(0x80 >> b % 8);
                if (pass == 2 && !(f[b / 8] & bit_b)) continue;
                f[b / 8] ^= bit_b;
                if (ant_frame_crc_ok(f) && heart_plausible(f[HEART_BPM], last)) {
                    if (found && f[HEART_BPM] != bpm) found = 99;
                    else if (!found) found = 1;
                    bpm = f[HEART_BPM];
                }
                f[b / 8] ^= bit_b;
            }
            f[a / 8] ^= bit_a;
        }
    }
    return found == 1 ? bpm : -1;
}
