// A small map of trails or roads. tools/make_map.py writes the data in map_data.c.
// Plain C with no ESP-IDF dependencies.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { int32_t lat, lon; } map_point_t;  // degrees x 10,000,000

// The stretch of one trail or road between two nodes.
typedef struct {
    uint16_t from, to;      // nodes
    uint16_t name;          // 0 = no name
    uint8_t oneway;         // only allowed from -> to
    uint8_t major;          // a main road; never set for trails
    uint32_t first;         // its points, including both ends
    uint16_t points;
    uint32_t length_dm;     // tenths of a metre
    int32_t south, west, north, east;
} map_edge_t;

typedef struct {
    map_point_t at;
    uint32_t first_link;
    uint16_t links;
} map_node_t;

// Something to look out for, measured from the start of its edge.
typedef struct {
    uint16_t edge, label;
    uint32_t at_dm;
} map_feature_t;

// The start of a timed stretch, which only counts in one direction.
typedef struct {
    uint16_t edge, name;
    uint8_t backwards;      // ridden to -> from
    uint32_t at_dm;
} map_segment_t;

// A way out of a node: the edge number times two, plus one if it's followed backwards.
typedef uint32_t map_link_t;
#define LINK_EDGE(l)     ((l) >> 1)
#define LINK_REVERSED(l) ((l) & 1)

// The same trails drawn like an underground map, for the Tube page. Positions are in
// sixteenths of a grid square, with y going down.
#define TUBE_UNIT 16
typedef struct { int16_t x, y; } tube_point_t;

typedef struct {
    uint16_t first;         // its points
    uint8_t points;
    uint8_t level;          // difficulty: 0 easiest to 4 hardest, 255 = not rated
    uint16_t name;
    int8_t oneway;          // 1 = in the order of its points, -1 = against it
} tube_line_t;

typedef enum { TUBE_STATION, TUBE_INTERCHANGE, TUBE_END, TUBE_HIDDEN } tube_kind_t;

typedef struct {
    int16_t x, y;
    uint8_t kind, level;
    int8_t dx, dy;          // for an end, the way its line leaves
} tube_stop_t;

typedef struct {
    int16_t x, y;           // left and middle
    uint16_t name;
} tube_label_t;

// Where a map edge is on the diagram.
#define TUBE_NOWHERE (-1)
#define TUBE_AT_STOP (-2)
typedef struct {
    int16_t line;           // or one of the two above
    uint16_t from, to;      // how far along, out of 65535; for TUBE_AT_STOP, `from` is the stop
} tube_place_t;

typedef struct {
    const tube_point_t *points;
    const tube_line_t *lines;
    const tube_stop_t *stops;
    const tube_label_t *labels;
    const tube_place_t *places;  // one for each map edge
    int line_count, stop_count, label_count;
    int16_t west, north, east, south;
} tube_t;

typedef struct {
    const char *title;
    bool roads;             // roads rather than trails
    const char *const *names;
    const map_point_t *points;
    const map_node_t *nodes;
    const map_edge_t *edges;
    const map_link_t *links;
    const map_feature_t *features;
    const map_segment_t *segments;
    const tube_t *tube;     // NULL = none
    int node_count, edge_count, feature_count, segment_count;
} map_t;

extern const map_t map_data;
