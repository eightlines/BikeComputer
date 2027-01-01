// Reads position, speed and course from a GPS receiver's NMEA RMC sentences.
// Plain C with no ESP-IDF dependencies.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "nav.h"

typedef struct {
    char line[100];
    int len;
    unsigned sentences;     // good ones of any kind, to tell a wiring fault from no signal
} gps_t;

// ddmm.mmmm to degrees x 10,000,000, without losing precision to floats.
static inline int32_t gps_degrees(const char *s, char side)
{
    const char *dot = strchr(s, '.');
    const int whole = atoi(s);
    int64_t frac = 0, unit = 10000000;
    if (dot)
        for (const char *p = dot + 1; *p >= '0' && *p <= '9' && unit > 1; p++) {
            unit /= 10;
            frac += (*p - '0') * unit;
        }
    const int64_t minutes = (int64_t)(whole % 100) * 10000000 + frac;
    const int32_t v = (int32_t)((int64_t)(whole / 100) * 10000000 + (minutes + 30) / 60);
    return side == 'S' || side == 'W' ? -v : v;
}

static inline bool gps_line(gps_t *g, char *s, nav_fix_t *fix, bool *valid)
{
    char *star = strchr(s, '*');
    if (s[0] != '$' || !star) return false;
    uint8_t sum = 0;
    for (const char *p = s + 1; p < star; p++) sum ^= (uint8_t)*p;
    if (sum != (uint8_t)strtoul(star + 1, NULL, 16)) return false;
    g->sentences++;
    *star = 0;
    if (strlen(s) < 6 || strncmp(s + 3, "RMC", 3) != 0) return false;

    const char *field[10] = { 0 };
    int n = 0;
    for (char *p = s; p && n < 10; n++) {
        field[n] = p;
        p = strchr(p, ',');
        if (p) *p++ = 0;
    }
    if (n < 9) return false;
    *valid = field[2][0] == 'A' && field[3][0] && field[5][0];
    if (*valid) {
        fix->lat = gps_degrees(field[3], field[4][0]);
        fix->lon = gps_degrees(field[5], field[6][0]);
        fix->speed = strtof(field[7], NULL) * 0.514444f;
        fix->course = strtof(field[8], NULL);
        if (!field[8][0]) fix->speed = 0;  // no course is given when standing still
    }
    return true;
}

// Returns true when a position report is complete; `valid` says if it has a fix.
static inline bool gps_feed(gps_t *g, char c, nav_fix_t *fix, bool *valid)
{
    if (c == '$') g->len = 0;
    if (c == '\n' || c == '\r') {
        g->line[g->len] = 0;
        const bool got = g->len > 0 && gps_line(g, g->line, fix, valid);
        g->len = 0;
        return got;
    }
    if (g->len < (int)sizeof(g->line) - 1) g->line[g->len++] = c;
    return false;
}
