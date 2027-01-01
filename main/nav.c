#include "nav.h"

#include <math.h>
#include <string.h>

#define METRES_PER_UNIT 0.0111319f  // one ten-millionth of a degree of latitude
#define DEG             57.29578f

#define MAX_OFF_M    35.0f  // further than this from everything is off the map
#define SWITCH_M     5.0f   // how much better another edge must fit
#define SWITCH_FIXES 3
#define JUMP_M       10.0f  // more is needed for one that doesn't connect to this one,
#define JUMP_FIXES   6      // as the trail beside you is often close
#define REACH_M      25.0f  // how far along the edge to look, beyond how far you can have ridden
#define AGAINST      4      // fixes facing the other way before the direction flips
#define MOVING       1.2f   // m/s; below this a GPS course is noise
#define TURN_BACK_M  12.0f  // ride back this far before the direction flips
#define BEARING_M    15.0f  // judge a trail's direction by its first few metres
#define MAX_STEPS    300
#define ROAD_NOTICE  6.0f   // seconds of warning before a junction, as roads are faster
#define PASSED_M     45.0f  // a main road this close when the next one takes over was passed

typedef struct { float dist, along, bearing; } match_t;

float nav_angle(float d)
{
    while (d > 180) d -= 360;
    while (d <= -180) d += 360;
    return d;
}

static float east(int32_t lon, int32_t from, int32_t lat)
{
    return (float)(lon - from) * METRES_PER_UNIT * cosf((float)lat * 1e-7f / DEG);
}

static float distance(map_point_t a, map_point_t b)
{
    return hypotf(east(b.lon, a.lon, a.lat), (float)(b.lat - a.lat) * METRES_PER_UNIT);
}

static float bearing(map_point_t a, map_point_t b)
{
    return atan2f(east(b.lon, a.lon, a.lat), (float)(b.lat - a.lat) * METRES_PER_UNIT) * DEG;
}

static float length(const map_edge_t *e)
{
    return (float)e->length_dm / 10;
}

map_point_t nav_point_along(const map_t *map, int edge, float metres)
{
    const map_edge_t *e = &map->edges[edge];
    const map_point_t *p = map->points + e->first;
    for (int i = 0; i + 1 < e->points; i++) {
        const float d = distance(p[i], p[i + 1]);
        if (metres <= d && d > 0) {
            const float t = metres > 0 ? metres / d : 0;
            return (map_point_t){ p[i].lat + (int32_t)(t * (float)(p[i + 1].lat - p[i].lat)),
                                  p[i].lon + (int32_t)(t * (float)(p[i + 1].lon - p[i].lon)) };
        }
        metres -= d;
    }
    return p[e->points - 1];
}

float nav_link_bearing(const map_t *map, map_link_t link)
{
    const int edge = (int)LINK_EDGE(link);
    const map_edge_t *e = &map->edges[edge];
    const float len = length(e), step = len < BEARING_M ? len / 2 : BEARING_M;
    const map_point_t start = map->nodes[LINK_REVERSED(link) ? e->to : e->from].at;
    return bearing(start, nav_point_along(map, edge, LINK_REVERSED(link) ? len - step : step));
}

// The nearest place on an edge, looking only between two distances along it.
static match_t match(const map_t *map, int edge, const nav_fix_t *f, float from, float to)
{
    const map_edge_t *e = &map->edges[edge];
    const map_point_t *p = map->points + e->first;
    match_t best = { 1e9f, 0, 0 };
    float along = 0;
    const float scale = METRES_PER_UNIT * cosf((float)f->lat * 1e-7f / DEG);
    for (int i = 0; i + 1 < e->points; i++) {
        const float ax = (float)(p[i].lon - f->lon) * scale;
        const float ay = (float)(p[i].lat - f->lat) * METRES_PER_UNIT;
        const float dx = (float)(p[i + 1].lon - p[i].lon) * scale;
        const float dy = (float)(p[i + 1].lat - p[i].lat) * METRES_PER_UNIT;
        const float len2 = dx * dx + dy * dy, len = sqrtf(len2);
        float t = len2 > 0 ? -(ax * dx + ay * dy) / len2 : 0;
        const float low = len > 0 ? (from - along) / len : 0, high = len > 0 ? (to - along) / len : 1;
        if (high < 0 || low > 1) {
            along += len;
            continue;
        }
        t = t < low ? low : t > high ? high : t;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        const float d = hypotf(ax + t * dx, ay + t * dy);
        if (d < best.dist) best = (match_t){ d, along + t * len, atan2f(dx, dy) * DEG };
        along += len;
    }
    return best;
}

// How badly an edge fits: metres away, plus a penalty for crossing it at an angle.
// Going the wrong way down a one-way trail is possible, but unlikely.
static float cost(const map_t *map, int edge, const match_t *m, const nav_fix_t *f)
{
    if (f->speed < MOVING) return m->dist;
    const float off = fabsf(nav_angle(f->course - m->bearing));
    if (map->edges[edge].oneway && off > 90) return m->dist + 12.0f + 8.0f * sinf((off - 90) / DEG);
    return m->dist + 12.0f * sinf((off > 90 ? 180 - off : off) / DEG);
}

static int find_edge(const map_t *map, const nav_fix_t *f, match_t *found, float *found_cost)
{
    const int32_t margin = (int32_t)(MAX_OFF_M / METRES_PER_UNIT), wide = margin * 2;
    int best = -1;
    *found_cost = 1e9f;
    for (int i = 0; i < map->edge_count; i++) {
        const map_edge_t *e = &map->edges[i];
        if (f->lat < e->south - margin || f->lat > e->north + margin ||
            f->lon < e->west - wide || f->lon > e->east + wide) continue;
        const match_t m = match(map, i, f, 0, 1e9f);
        if (m.dist > MAX_OFF_M) continue;
        const float c = cost(map, i, &m, f);
        if (c < *found_cost) {
            best = i;
            *found = m;
            *found_cost = c;
        }
    }
    return best;
}

// A place where there's a choice, a trail ends, or its name changes.
static bool is_junction(const map_t *map, int node)
{
    const map_node_t *n = &map->nodes[node];
    if (n->links != 2) return true;
    const map_link_t *l = map->links + n->first_link;
    return map->edges[LINK_EDGE(l[0])].name != map->edges[LINK_EDGE(l[1])].name;
}

void nav_init(nav_t *n, const map_t *map, const nav_settings_t *set)
{
    memset(n, 0, sizeof(*n));
    n->map = map;
    n->set = *set;
    n->edge = n->name = n->rival = n->hub = n->goal = -1;
    n->hub_from = -1;
}

static void enter_edge(nav_t *n, int edge, const match_t *m, const nav_fix_t *f)
{
    n->edge = edge;
    n->along = n->turn_ref = m->along;
    n->rival_seen = n->against = 0;
    if (f->speed >= MOVING)
        n->dir = fabsf(nav_angle(f->course - m->bearing)) <= 90 ? 1 : -1;
    else
        n->dir = m->along <= length(&n->map->edges[edge]) / 2 ? 1 : -1;
}

static bool connected(const map_t *map, int a, int b)
{
    const map_edge_t *x = &map->edges[a], *y = &map->edges[b];
    return x->from == y->from || x->from == y->to || x->to == y->from || x->to == y->to;
}

static void follow_edge(nav_t *n, const match_t *m, const nav_fix_t *f)
{
    n->along = m->along;
    const float moved = (n->along - n->turn_ref) * (float)n->dir;
    if (moved > 0) n->turn_ref = n->along;
    if (f->speed >= MOVING) {
        const float off = fabsf(nav_angle(f->course - m->bearing));
        n->against = (n->dir > 0 ? off > 110 : off < 70) ? n->against + 1 : 0;
    }
    if (moved < -TURN_BACK_M && (n->against >= 2 || f->speed < MOVING)) n->against = AGAINST;
    if (n->against >= AGAINST) {
        n->against = 0;
        n->dir = -n->dir;
        n->turn_ref = n->along;
    }
}

static bool locate(nav_t *n, const nav_fix_t *f, float seconds)
{
    match_t m = { 0 }, now = { 0 };
    float c, now_cost = 1e9f;
    const int best = find_edge(n->map, f, &m, &c);
    if (best < 0) {
        // Keep the last trail through a brief bad patch.
        if (n->edge < 0 || ++n->lost > 5) n->edge = -1;
        return n->edge >= 0;
    }
    n->lost = 0;
    if (n->edge >= 0) {
        // Switchbacks pass close to themselves, so stay near where you were.
        const float reach = REACH_M + f->speed * seconds * 1.5f;
        now = match(n->map, n->edge, f, n->along - reach, n->along + reach);
        now_cost = now.dist > MAX_OFF_M ? 1e9f : cost(n->map, n->edge, &now, f);
    }
    if (n->edge < 0) {
        enter_edge(n, best, &m, f);
        return true;
    }
    // Change edge only when another has fitted clearly better for a few fixes.
    const bool joined = best != n->edge && connected(n->map, best, n->edge);
    // Past the end of this edge, so there's nothing to wait for.
    const bool passed = joined && (n->dir > 0 ? now.along > length(&n->map->edges[n->edge]) - 1 : now.along < 1);
    const int needed = passed ? 1 : joined ? SWITCH_FIXES : JUMP_FIXES;
    if (c + (joined ? SWITCH_M : JUMP_M) < now_cost) n->rival_seen = best == n->rival ? n->rival_seen + 1 : 1;
    else n->rival_seen = 0;
    n->rival = best;
    if (n->rival_seen >= needed) enter_edge(n, best, &m, f);
    else if (now_cost < 1e9f) follow_edge(n, &now, f);
    return true;
}

// Follows the trail to its end, noting what crosses it and what to look out for.
// On roads, the distance stops at the first main road. Returns that junction, or -1.
static int look_ahead(const nav_t *n, nav_view_t *v)
{
    const map_t *map = n->map;
    int edge = n->edge, dir = n->dir;
    float at = n->along, gone = 0;
    bool looped = false;
    float warn = n->set.warn_m, segment = n->set.segment_m;
    int goal = -1;

    for (int step = 0; step < MAX_STEPS; step++) {
        const map_edge_t *e = &map->edges[edge];
        if (gone < warn)
            for (int i = 0; i < map->feature_count; i++) {
                const map_feature_t *f = &map->features[i];
                if (f->edge != edge) continue;
                const float ahead = gone + ((float)f->at_dm / 10 - at) * (float)dir;
                if (ahead < -3 || ahead > warn) continue;
                warn = ahead;
                v->warning = map->names[f->label];
                v->warning_m = (int16_t)(ahead > 0 ? ahead : 0);
            }

        if (gone < segment)
            for (int i = 0; i < map->segment_count; i++) {
                const map_segment_t *s = &map->segments[i];
                if (s->edge != edge || (dir > 0) == s->backwards) continue;
                const float ahead = gone + ((float)s->at_dm / 10 - at) * (float)dir;
                if (ahead < -10 || ahead > segment) continue;
                segment = ahead;
                v->segment = map->names[s->name];
                v->segment_m = (int16_t)(ahead > 0 ? ahead : 0);
            }

        gone += dir > 0 ? length(e) - at : at;
        const map_link_t came = (map_link_t)edge << 1 | (dir > 0 ? 1 : 0);
        const map_node_t *node = &map->nodes[dir > 0 ? e->to : e->from];
        const float facing = nav_link_bearing(map, came) + 180;

        int64_t onward = -1;
        float straightest = 1e9f;
        for (int i = 0; i < node->links; i++) {
            const map_link_t l = map->links[node->first_link + i];
            if (l == came) continue;
            const map_edge_t *o = &map->edges[LINK_EDGE(l)];
            const float turn = nav_angle(nav_link_bearing(map, l) - facing);
            if (o->name == e->name && (e->name || node->links == 2)) {
                const float score = fabsf(turn) + (o->oneway && LINK_REVERSED(l) ? 360 : 0);
                if (score < straightest) {
                    straightest = score;
                    onward = l;
                }
                continue;
            }
            if (goal < 0 && map->roads && o->major && o->name) {
                goal = dir > 0 ? e->to : e->from;
                v->goal = map->names[o->name];
                v->end_m = (int32_t)gone;
            }
            // A named trail is a better label than an unnamed one at the same place.
            if (!v->next || (!v->next[0] && o->name && (int32_t)gone == v->next_m)) {
                v->next = map->names[o->name];
                v->next_m = (int32_t)gone;
            }
            if (gone <= n->set.window_m && v->crossing_count < NAV_CROSSINGS)
                v->crossings[v->crossing_count++] = (nav_crossing_t){ (int16_t)gone, (int16_t)turn };
        }
        if (onward < 0) break;
        edge = (int)LINK_EDGE(onward);
        dir = LINK_REVERSED(onward) ? -1 : 1;
        at = dir > 0 ? 0 : length(&map->edges[edge]);
        if (edge == n->edge) {  // a loop ends where you are now
            looped = true;
            break;
        }
    }
    if (looped) gone += dir > 0 ? n->along : length(&map->edges[edge]) - n->along;
    if (goal < 0) v->end_m = (int32_t)gone;
    return goal;
}

// Trails always get the junction view. Roads get it at main roads, where the road
// ends, and anywhere once you slow down.
static bool wants_hub(const nav_t *n, int node, const nav_fix_t *f)
{
    const map_t *map = n->map;
    if (!is_junction(map, node)) return false;
    if (!map->roads || f->speed < n->set.slow) return true;
    bool carries_on = false;
    for (int i = 0; i < map->nodes[node].links; i++) {
        const int edge = (int)LINK_EDGE(map->links[map->nodes[node].first_link + i]);
        const map_edge_t *e = &map->edges[edge];
        if (edge == n->edge) continue;
        if (e->name == map->edges[n->edge].name) carries_on = true;
        else if (e->major && e->name) return true;
    }
    return !carries_on;
}

static void find_hub(nav_t *n, const nav_fix_t *f)
{
    const map_t *map = n->map;
    const map_edge_t *e = &map->edges[n->edge];
    const map_point_t here = { f->lat, f->lon };
    const float d_from = distance(here, map->nodes[e->from].at);
    const float d_to = distance(here, map->nodes[e->to].at);
    const bool to_near = d_to < d_from || (d_to == d_from && n->dir > 0);
    const int near = to_near ? e->to : e->from;
    const float d = to_near ? d_to : d_from;
    float notice = n->set.junction_m;
    if (map->roads && f->speed * ROAD_NOTICE > notice) notice = f->speed * ROAD_NOTICE;

    if (n->hub >= 0) {
        const float hub_d = distance(here, map->nodes[n->hub].at);
        const bool other = near != n->hub && d + 5 < hub_d && d <= notice && wants_hub(n, near, f);
        if (hub_d < n->hub_nearest) n->hub_nearest = hub_d;
        const bool leaving = hub_d > n->hub_nearest + 10;
        if (!other && hub_d <= (leaving ? n->set.junction_m : notice) + 8) return;
        n->hub = -1;
        n->hub_from = -1;
    }
    const bool towards = (n->dir > 0) == to_near;
    if (d > (towards ? notice : n->set.junction_m) || !wants_hub(n, near, f)) return;
    n->hub = near;
    n->hub_nearest = d;
    // Only the way you came if you were heading for it.
    if (towards) n->hub_from = (int64_t)n->edge << 1 | (to_near ? 1 : 0);
}

static void list_exits(const nav_t *n, nav_view_t *v)
{
    const map_t *map = n->map;
    const map_node_t *node = &map->nodes[n->hub];
    for (int i = 0; i < node->links && v->exit_count < NAV_EXITS; i++) {
        const map_link_t l = map->links[node->first_link + i];
        const map_edge_t *e = &map->edges[LINK_EDGE(l)];
        nav_exit_t x;
        memset(&x, 0, sizeof(x));
        x.name = map->names[e->name];
        x.bearing = (int16_t)lroundf(nav_link_bearing(map, l));
        if (x.bearing < 0) x.bearing += 360;
        x.back = (int64_t)l == n->hub_from && node->links > 1;
        x.no_entry = e->oneway && LINK_REVERSED(l);
        int j = v->exit_count++;  // keep them clockwise from north
        for (; j > 0 && v->exits[j - 1].bearing > x.bearing; j--) v->exits[j] = v->exits[j - 1];
        memcpy(&v->exits[j], &x, sizeof(x));
    }
}

void nav_update(nav_t *n, const nav_fix_t *f, int64_t now_ms, nav_view_t *v)
{
    memset(v, 0, sizeof(*v));
    v->roads = n->map->roads;
    v->title = n->map->title;
    v->map = n->map;
    v->edge = -1;
    v->window_m = (int16_t)n->set.window_m;
    if (f->speed >= MOVING) {
        n->heading = f->course;
        n->have_heading = true;
    }
    v->have_heading = n->have_heading;
    v->heading = (int16_t)lroundf(n->heading);

    const float seconds = n->fix_at && now_ms > n->fix_at ? (float)(now_ms - n->fix_at) / 1000 : 1;
    n->fix_at = now_ms;
    if (!locate(n, f, seconds < 20 ? seconds : 20)) {
        n->name = n->hub = n->goal = -1;
        n->hub_from = -1;
        v->mode = NAV_OFF_MAP;
        return;
    }
    const int name = n->map->edges[n->edge].name;
    if (name != n->name) {
        n->name = name;
        n->trail_since = now_ms;
    }
    v->trail = n->map->names[name];
    const int goal = look_ahead(n, v);
    if (goal != n->goal) {
        const map_point_t here = { f->lat, f->lon };
        if (n->goal >= 0 && distance(here, n->map->nodes[n->goal].at) < PASSED_M) n->trail_since = now_ms;
        n->goal = goal;
    }
    v->seconds = (uint32_t)((now_ms - n->trail_since) / 1000);
    v->edge = (int16_t)n->edge;
    v->backwards = n->dir < 0;
    v->along_dm = (int32_t)(n->along * 10);
    find_hub(n, f);
    v->mode = n->hub >= 0 ? NAV_JUNCTION : NAV_TRAIL;
    if (n->hub >= 0) list_exits(n, v);
}
