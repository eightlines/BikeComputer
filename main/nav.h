// Works out which trail you're on, what's coming up, and the ways out of a junction.
// Plain C with no ESP-IDF dependencies.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "map.h"

#define NAV_EXITS     8
#define NAV_CROSSINGS 6

typedef struct {
    int32_t lat, lon;       // degrees x 10,000,000
    float speed;            // m/s
    float course;           // degrees clockwise from north, only trusted while moving
} nav_fix_t;

typedef struct {
    float junction_m;       // show the junction view this close to one
    float warn_m;           // warn about features this far ahead
    float window_m;         // length of trail drawn ahead
    float segment_m;        // announce segments this far ahead
    float slow;             // m/s; below this, side streets get the junction view too
} nav_settings_t;

typedef enum { NAV_NO_FIX, NAV_OFF_MAP, NAV_TRAIL, NAV_JUNCTION } nav_mode_t;

typedef struct {
    const char *name;       // "" = no name
    int16_t bearing;        // from north
    bool back;              // the way you came
    bool no_entry;          // one-way, against you
} nav_exit_t;

typedef struct {
    int16_t ahead_m;
    int16_t turn;           // -180 to 180, negative = left
} nav_crossing_t;

// Everything the screen needs. Compared with memcmp, so clear it before filling it.
typedef struct {
    nav_mode_t mode;
    bool roads;
    const char *title;
    const char *trail;      // the one you're on
    const char *next;       // the next one that crosses, NULL = none before the end
    const char *goal;       // roads: the main road that end_m measures to, NULL = the end
    int32_t next_m, end_m;
    uint32_t seconds;       // on this trail, or since the last main road
    bool have_heading;
    int16_t heading;
    int exit_count;
    nav_exit_t exits[NAV_EXITS];
    int crossing_count;
    nav_crossing_t crossings[NAV_CROSSINGS];
    const char *warning;    // NULL = nothing to look out for
    const char *segment;    // NULL = none coming up
    int16_t warning_m, segment_m, window_m;
    const map_t *map;       // for drawing where you are
    int16_t edge;           // -1 = nowhere
    bool backwards;         // riding from the end of the edge to its start
    int32_t along_dm;       // from the start of the edge
} nav_view_t;

typedef struct {
    const map_t *map;
    nav_settings_t set;
    int edge;               // -1 = not on the map
    int name;               // trail being timed, -1 = none
    float along;            // metres from the start of the edge
    int dir;                // 1 = from -> to, -1 = backwards
    float turn_ref;         // for noticing a change of direction
    int rival, rival_seen;  // another edge that fits better, and for how many fixes
    int lost;
    int against;            // fixes in a row that point the other way along the edge
    int64_t fix_at;
    int hub;                // junction being shown, -1 = none
    int64_t hub_from;       // link back the way you came, -1 = unknown
    float hub_nearest;      // closest you've been to it
    int goal;               // roads: node where the next main road crosses, -1 = none
    int64_t trail_since;
    float heading;
    bool have_heading;
} nav_t;

void nav_init(nav_t *n, const map_t *map, const nav_settings_t *set);
// Call for every position fix.
void nav_update(nav_t *n, const nav_fix_t *fix, int64_t now_ms, nav_view_t *view);

// Exposed for the demo and the tests.
map_point_t nav_point_along(const map_t *map, int edge, float metres);
float nav_link_bearing(const map_t *map, map_link_t link);
float nav_angle(float degrees);  // wraps to -180..180
