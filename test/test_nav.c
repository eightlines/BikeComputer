// Checks the navigation with a made-up rider and with noisy GPS: see test/run.sh.
#include <stdio.h>
#include <stdlib.h>
#include "../main/gps.h"
#include "../main/nav_demo.h"

static int failed;
#define CHECK(ok, ...) do { if (!(ok)) { failed++; printf("FAILED line %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

static float gauss(void)
{
    float s = 0;
    for (int i = 0; i < 12; i++) s += (float)rand() / (float)RAND_MAX;
    return s - 6;
}

// Rides for an hour. GPS error drifts slowly, as it really does, with a little jitter on top.
static void ride(float drift_m, float jitter_m)
{
    static nav_demo_t rider;
    nav_t nav;
    nav_view_t v;
    const nav_settings_t set = { 25, 60, 300, 200, 3.3f };
    nav_demo_init(&rider, &map_data, nav_demo_start(&map_data));
    nav_init(&nav, &map_data, &set);
    float ex = 0, ey = 0;
    int wrong = 0, trail_time = 0, short_trails = 0, junctions = 0, off = 0, last_name = -1;
    int last_mode = -1, back = 0, reversed = 0, flicker = 0, last_change = -100;
    uint32_t seconds = 0;
    srand(1);
    for (int t = 0; t < 3600; t++) {
        nav_fix_t f = nav_demo_move(&rider, t ? 5 : 0, 5);
        ex = 0.95f * ex + 0.312f * drift_m * gauss();
        ey = 0.95f * ey + 0.312f * drift_m * gauss();
        f.lat += (int32_t)((ey + jitter_m * gauss()) / 0.0111319f);
        f.lon += (int32_t)((ex + jitter_m * gauss()) / 0.0111319f / 0.73f);
        f.course += 6 * gauss() * (jitter_m > 0);
        nav_update(&nav, &f, t * 1000LL, &v);
        CHECK(v.end_m >= 0 && v.next_m <= v.end_m, "distances %d %d", (int)v.next_m, (int)v.end_m);
        if (v.mode == NAV_OFF_MAP) { off++; continue; }
        if (last_mode >= 0 && (int)v.mode != last_mode) {
            if (t - last_change < 4) flicker++;
            last_change = t;
            if (v.mode == NAV_JUNCTION) junctions++;
        }
        last_mode = v.mode;
        if (v.mode == NAV_TRAIL) {
            trail_time++;
            if (map_data.edges[rider.edge].name != nav.name) wrong++;
            else if (nav.edge == rider.edge && nav.dir != rider.dir) reversed++;
        } else {
            CHECK(v.exit_count == map_data.nodes[nav.hub].links, "exits");
            for (int i = 0; i < v.exit_count; i++) back += v.exits[i].back;
        }
        if (nav.name != last_name && last_name >= 0 && seconds < 5) short_trails++;
        last_name = nav.name;
        seconds = v.seconds;
    }
    printf("drift %.0f m, jitter %.1f m: %d junctions, wrong trail %.1f%%, wrong way %.1f%%, "
           "off map %d s, flickers %d, trails under 5 s %d\n", (double)drift_m, (double)jitter_m, junctions,
           100.0 * wrong / trail_time, 100.0 * reversed / trail_time, off, flicker, short_trails);
    CHECK(junctions > 10 && back > 0, "junctions");
    CHECK(wrong * 100 < trail_time * (drift_m > 5 ? 10 : 2), "wrong trail too often");
    CHECK(reversed * (drift_m > 6 ? 20 : 50) < trail_time, "wrong way too often");
}

// Rides east along Long Road in test/roads.json, slowing down in one place.
static void roads(void)
{
    nav_t nav;
    nav_view_t v;
    const nav_settings_t set = { 25, 60, 1000, 200, 3.3f };
    int road = 0, side_fast = 0, side_slow = 0, mains = 0, sprint = 0, others = 0, last_seconds = 0, resets = 0;
    while (map_data.points[map_data.edges[road].first].lat != 434500000 ||
           map_data.points[map_data.edges[road].first + 1].lat != 434500000) road++;
    const map_point_t west = map_data.points[map_data.edges[road].first];
    nav_init(&nav, &map_data, &set);
    int t = 0;
    for (float x = 60; x < 1400; t++) {
        const float speed = x > 270 && x < 310 ? 2 : 8;  // slow at the second side street
        x += speed;
        const nav_fix_t f = { west.lat, west.lon + (int32_t)(x / 0.0111319f / 0.72597f), speed, 90 };
        nav_update(&nav, &f, t * 1000LL, &v);
        if (v.mode == NAV_JUNCTION) {
            const bool main_road = fabsf(x - 600) < 70 || fabsf(x - 1200) < 70;
            if (main_road) mains++;
            else if (fabsf(x - 300) < 40) side_slow++;
            else side_fast++;
        }
        if (x < 590) CHECK(v.goal && !strcmp(v.goal, "Main Road 4") && abs(v.end_m - (int)(600 - x)) < 4,
                           "goal %s in %d at %d", v.goal ? v.goal : "-", (int)v.end_m, (int)x);
        if (x > 1210) CHECK(!v.goal && abs(v.end_m - (int)(1500 - x)) < 4, "road's end in %d at %d", (int)v.end_m, (int)x);
        if ((int)v.seconds < last_seconds) resets++;
        last_seconds = (int)v.seconds;
        if (v.segment && !strcmp(v.segment, "Test Sprint")) sprint++;
        else if (v.segment) others++;
    }
    printf("roads: main junctions %d s, side streets %d s when slow and %d s when not, segment shown %d s, "
           "timer restarts %d\n", mains, side_slow, side_fast, sprint, resets);
    CHECK(mains > 10 && side_slow > 5 && !side_fast, "junction views");
    CHECK(sprint > 20 && !others, "segments: %d for the other direction", others);
    CHECK(resets == 2, "timer");
}

// Whether something joined to a node is on the diagram.
static bool on_diagram(const tube_t *t, int node)
{
    const map_node_t *n = &map_data.nodes[node];
    for (int i = 0; i < n->links; i++)
        if (t->places[LINK_EDGE(map_data.links[n->first_link + i])].line != TUBE_NOWHERE) return true;
    return false;
}

// Trails that meet on the map have to meet at the same spot on the Tube diagram.
static void tube(void)
{
    const tube_t *t = map_data.tube;
    if (!t) return;
    int shown = 0, stops = 0, nowhere = 0, main_missing = 0;
    for (int n = 0; n < map_data.node_count; n++) {
        const map_node_t *node = &map_data.nodes[n];
        float fx = 0, fy = 0;
        int seen = 0;
        for (int i = 0; i < node->links; i++) {
            const map_link_t l = map_data.links[node->first_link + i];
            const tube_place_t *p = &t->places[LINK_EDGE(l)];
            float x, y;
            if (p->line == TUBE_NOWHERE) continue;
            if (p->line == TUBE_AT_STOP) {
                x = t->stops[p->from].x;
                y = t->stops[p->from].y;
            } else {
                const tube_line_t *line = &t->lines[p->line];
                const tube_point_t *q = t->points + line->first;
                float total = 0, left;
                for (int j = 0; j + 1 < line->points; j++) total += hypotf(q[j + 1].x - q[j].x, q[j + 1].y - q[j].y);
                left = total * (LINK_REVERSED(l) ? p->to : p->from) / 65535;
                int j = 0;
                for (float d; j + 2 < line->points && left > (d = hypotf(q[j + 1].x - q[j].x, q[j + 1].y - q[j].y)); j++) left -= d;
                const float len = hypotf(q[j + 1].x - q[j].x, q[j + 1].y - q[j].y);
                x = q[j].x + (q[j + 1].x - q[j].x) * left / len;
                y = q[j].y + (q[j + 1].y - q[j].y) * left / len;
            }
            if (seen++) CHECK(hypotf(x - fx, y - fy) < 2, "node %d is in two places on the diagram", n);
            fx = x;
            fy = y;
        }
    }
    for (int i = 0; i < map_data.edge_count; i++) {
        const int l = t->places[i].line;
        if (l >= 0) shown++;
        else if (l == TUBE_AT_STOP) stops++;
        else {
            nowhere++;
            main_missing += map_data.edges[i].name && on_diagram(t, map_data.edges[i].from);
        }
    }
    printf("tube: %d stretches on lines, %d inside stations, %d left out\n", shown, stops, nowhere);
    CHECK(!main_missing, "%d stretches of trails on the diagram have no place on it", main_missing);
    CHECK(shown > 0, "nothing on the diagram");
}

int main(void)
{
    tube();
    if (map_data.roads) {
        roads();
        puts(failed ? "FAILED" : "All passed");
        return failed != 0;
    }
    gps_t g = { 0 };
    nav_fix_t f = { 0 };
    bool valid = false, got = false;
    for (const char *s = "junk$GNRMC,123519.00,A,4325.55094,N,08034.90536,W,10.0,084.4,301226,,,A*"; *s; s++)
        got |= gps_feed(&g, *s, &f, &valid);
    uint8_t sum = 0;
    for (const char *s = "GNRMC,123519.00,A,4325.55094,N,08034.90536,W,10.0,084.4,301226,,,A"; *s; s++) sum ^= (uint8_t)*s;
    char end[8];
    snprintf(end, sizeof(end), "%02X\r\n", sum);
    for (const char *s = end; *s; s++) got |= gps_feed(&g, *s, &f, &valid);
    CHECK(got && valid && abs(f.lat - 434258490) < 3 && abs(f.lon + 805817560) < 3, "GPS %d %d", (int)f.lat, (int)f.lon);
    CHECK(f.speed > 5.1f && f.speed < 5.2f && f.course > 84 && f.course < 85, "GPS speed");
    got = false;
    for (const char *s = "$GNRMC,123519.00,A,4325.55094,N*00\r\n"; *s; s++) got |= gps_feed(&g, *s, &f, &valid);
    CHECK(!got, "a bad checksum was accepted");

    ride(0, 0);
    ride(3, .5f);
    ride(6, 1);
    ride(10, 1);
    puts(failed ? "FAILED" : "All passed");
    return failed != 0;
}
