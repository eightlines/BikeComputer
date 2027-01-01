// A made-up rider who wanders round the map, for the demo and the tests.
#pragma once
#include <math.h>
#include <string.h>

#include "nav.h"

#define NAV_DEMO_EDGES 4096

typedef struct {
    const map_t *map;
    int edge, dir;
    float along, metres;
    uint8_t visits[NAV_DEMO_EDGES];
} nav_demo_t;

// A fairly short named stretch that leads to the junction with the most named ways out.
static inline int nav_demo_start(const map_t *map)
{
    int best = 0, most = -1;
    for (int i = 0; i < map->edge_count; i++) {
        const map_edge_t *e = &map->edges[i];
        if (!e->name || e->length_dm < 600 || e->length_dm > 3000) continue;
        const map_node_t *node = &map->nodes[e->to];
        int named = 0;
        for (int j = 0; j < node->links; j++)
            named += map->edges[LINK_EDGE(map->links[node->first_link + j])].name != 0;
        if (named > most) {
            most = named;
            best = i;
        }
    }
    return best;
}

static inline void nav_demo_init(nav_demo_t *d, const map_t *map, int edge)
{
    memset(d, 0, sizeof(*d));
    d->map = map;
    d->edge = edge;
    d->dir = 1;
}

// At a junction, takes the least ridden way that's allowed, preferring ones with names.
static inline void nav_demo_turn(nav_demo_t *d)
{
    const map_t *map = d->map;
    const map_edge_t *e = &map->edges[d->edge];
    const map_link_t came = (map_link_t)d->edge << 1 | (d->dir > 0 ? 1 : 0);
    const map_node_t *node = &map->nodes[d->dir > 0 ? e->to : e->from];
    const float facing = nav_link_bearing(map, came) + 180;
    map_link_t best = came;
    float best_score = 1e9f;
    for (int i = 0; i < node->links; i++) {
        const map_link_t l = map->links[node->first_link + i];
        const int o = (int)LINK_EDGE(l);
        float score = fabsf(nav_angle(nav_link_bearing(map, l) - facing));
        if (o < NAV_DEMO_EDGES) score += 200.0f * d->visits[o];
        if (!map->edges[o].name) score += 300;
        if (map->nodes[LINK_REVERSED(l) ? map->edges[o].from : map->edges[o].to].links < 2) score += 700;
        if (map->edges[o].oneway && LINK_REVERSED(l)) score += 1e6f;
        if (l == came) score += 1e5f;
        if (score < best_score) {
            best_score = score;
            best = l;
        }
    }
    d->edge = (int)LINK_EDGE(best);
    d->dir = LINK_REVERSED(best) ? -1 : 1;
    d->along = d->dir > 0 ? 0 : (float)map->edges[d->edge].length_dm / 10;
    if (d->edge < NAV_DEMO_EDGES && d->visits[d->edge] < 255) d->visits[d->edge]++;
}

static inline nav_fix_t nav_demo_move(nav_demo_t *d, float metres, float speed)
{
    d->metres += metres;
    for (int i = 0; i < 50 && metres > 0; i++) {
        const float len = (float)d->map->edges[d->edge].length_dm / 10;
        const float left = d->dir > 0 ? len - d->along : d->along;
        if (metres < left) {
            d->along += metres * (float)d->dir;
            break;
        }
        metres -= left;
        nav_demo_turn(d);
    }
    const map_point_t p = nav_point_along(d->map, d->edge, d->along);
    const float ahead = d->along + 2.0f * (float)d->dir, behind = d->along - 2.0f * (float)d->dir;
    const map_point_t a = nav_point_along(d->map, d->edge, behind);
    const map_point_t b = nav_point_along(d->map, d->edge, ahead);
    const float x = (float)(b.lon - a.lon) * cosf((float)p.lat * 1.745329e-9f);
    return (nav_fix_t){ p.lat, p.lon, speed, atan2f(x, (float)(b.lat - a.lat)) * 57.29578f };
}
