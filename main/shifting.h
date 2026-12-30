// Decoder for the ANT+ Shifting profile (device type 34).
// Plain C with no ESP-IDF dependencies, so it can be tested on a PC.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SHIFTING_DEVICE_TYPE 34
#define SHIFTING_PERIOD      8192  // 4 messages a second

typedef struct {
    int rear, front;              // 1-based gear, 0 = unknown
    int rear_total, front_total;  // 0 = unknown
    int refused_easier, refused_harder;  // rolling counts, 0-15, seen from SRAM AXS
} shifting_status_t;

// Page 1: current gears.
static inline bool shifting_decode_status(const uint8_t p[8], shifting_status_t *s)
{
    if (p[0] != 0x01) return false;
    int rear = p[3] & 0x1F, front = p[3] >> 5;
    s->rear = rear == 31 ? 0 : rear + 1;
    s->front = front == 7 ? 0 : front + 1;
    s->rear_total = p[4] & 0x1F;
    s->front_total = p[4] >> 5;
    s->refused_easier = p[5] & 0x0F;
    s->refused_harder = p[5] >> 4;
    return true;
}

typedef struct {
    uint8_t count;  // changes with every new event
    uint8_t id;     // 1-8 = function set
    uint8_t type;   // 0 single, 1 double, 2 long, 3 system
} shifting_event_t;

// Page 2: the most recent button event. Only newer shifting systems send it.
static inline bool shifting_decode_event(const uint8_t p[8], shifting_event_t *e)
{
    if (p[0] != 0x02) return false;
    e->count = p[1];
    e->id = p[2] & 0x0F;
    e->type = (p[2] >> 4) & 0x03;
    return true;
}

typedef struct {
    int component;   // 1 front mech, 2 rear mech, 3 left shifter, 4 right shifter
    int millivolts;  // -1 = not reported
    int status;      // 1 new, 2 good, 3 ok, 4 low, 5 critical
} shifting_battery_t;

// Page 82: battery status for one component.
static inline bool shifting_decode_battery(const uint8_t p[8], shifting_battery_t *b)
{
    if (p[0] != 0x52) return false;
    int coarse = p[7] & 0x0F;
    b->component = p[2] == 0xFF ? 0 : p[2] >> 4;
    b->millivolts = coarse == 0x0F ? -1 : coarse * 1000 + p[6] * 1000 / 256;
    b->status = (p[7] >> 4) & 0x07;
    return true;
}
