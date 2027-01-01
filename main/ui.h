// Draws the screens. Plain C with no ESP-IDF dependencies.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "heart_zone.h"
#include "nav.h"
#include "ride.h"
#include "shifting.h"

#define UI_WIDTH  240
#define UI_HEIGHT 536
#define UI_HISTORY 176  // points in the heart-rate graph

typedef enum { UI_PAGE_GEARS, UI_PAGE_BATTERIES, UI_PAGE_HEART, UI_PAGE_RIDE, UI_PAGE_NAV, UI_PAGE_TUBE,
               UI_PAGES } ui_page_t;

typedef struct {
    ui_page_t page;
    bool found;   // a shifting system has been heard since boot
    bool live;    // ... and within the last few seconds
    bool demo;    // showing made-up gears
    shifting_status_t gear;
    shifting_battery_t battery;  // the one to show; status 0 = none heard
    shifting_battery_t batteries[5];  // by component: 1 FD, 2 RD, 3-4 shifters
    ride_stats_t ride;
    int bpm;        // heart rate, 0 = none
    heart_zone_t zone;
    uint8_t bpm_history[UI_HISTORY];  // oldest first, 0 = no reading
    int history_minutes;
    int refused;    // just tried to shift past the end: 1 = easier, 2 = harder, 0 = no
    nav_view_t nav;
    bool miles;       // distances in miles and feet
    bool heading_up;  // turn the junction view to face the way you're going
    char note[24];  // short message such as a button press, or empty
} ui_model_t;

// Renders rows y0 .. y0+rows-1 into `buf` as big-endian RGB565.
void ui_render(const ui_model_t *m, uint16_t *buf, int y0, int rows);
