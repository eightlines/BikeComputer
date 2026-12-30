#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "bike.h"
#include "font.h"

#define RGB(r, g, b) ((uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (b))

#define COL_TEXT   RGB(255, 255, 255)
#define COL_MUTED  RGB(150, 156, 165)
#define COL_TRACK  RGB(52, 56, 62)
#define COL_ACCENT RGB(255, 92, 40)
#define COL_WARN   RGB(255, 190, 60)
#define COL_BAD    RGB(255, 80, 80)
#define COL_GOOD   RGB(70, 210, 120)

#define MARGIN     14
#define STATUS_Y   40   // baselines, top to bottom
#define GEAR_Y     284
#define COMBO_Y    352
#define BARS_Y     (UI_HEIGHT - 22)
#define BARS_H     140  // height of the largest chainring

#define BAR_W      11
#define BAR_GAP    3
#define RINGS_GAP  22   // between the chainrings and the cassette

#define COUNT(a)   ((int)(sizeof(a) / sizeof((a)[0])))
static const uint8_t rings[] = { BIKE_CHAINRINGS };
static const uint8_t cogs[] = { BIKE_CASSETTE };

typedef struct {
    uint16_t *px;
    int y0, rows;
} canvas_t;

static uint16_t pack(uint32_t c)
{
    uint16_t v = (uint16_t)((c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x001F));
    return (uint16_t)(v << 8 | v >> 8);
}

// Text and shapes are only ever drawn on black, so blending is just scaling.
static uint32_t scale(uint32_t c, int a, int max)
{
    return RGB((c >> 16 & 255) * a / max, (c >> 8 & 255) * a / max, (c & 255) * a / max);
}

static void fill(canvas_t *c, int x, int y, int w, int h, uint32_t color)
{
    uint16_t v = pack(color);
    for (int j = y; j < y + h; j++) {
        if (j < c->y0 || j >= c->y0 + c->rows) continue;
        uint16_t *row = c->px + (j - c->y0) * UI_WIDTH;
        for (int i = x < 0 ? 0 : x; i < x + w && i < UI_WIDTH; i++) row[i] = v;
    }
}

static const glyph_t *find(const font_t *f, char ch)
{
    for (int i = 0; i < f->count; i++)
        if (f->glyphs[i].ch == (uint8_t)ch) return &f->glyphs[i];
    return NULL;
}

static int text_width(const font_t *f, const char *s)
{
    int w = 0;
    for (; *s; s++) {
        const glyph_t *g = find(f, *s);
        if (g) w += g->advance;
    }
    return w;
}

// Draws with the baseline at y. Returns the x position after the text.
static int text(canvas_t *c, const font_t *f, int x, int y, const char *s, uint32_t color)
{
    uint16_t shade[16];
    for (int a = 0; a < 16; a++) shade[a] = pack(scale(color, a, 15));
    for (; *s; s++) {
        const glyph_t *g = find(f, *s);
        if (!g) continue;
        const int stride = (g->w + 1) / 2;
        for (int j = 0; j < g->h; j++) {
            int py = y + g->y + j;
            if (py < c->y0 || py >= c->y0 + c->rows) continue;
            const uint8_t *src = f->data + g->offset + j * stride;
            uint16_t *row = c->px + (py - c->y0) * UI_WIDTH;
            for (int i = 0; i < g->w; i++) {
                int px = x + g->x + i;
                int a = i & 1 ? src[i / 2] & 15 : src[i / 2] >> 4;
                if (a && px >= 0 && px < UI_WIDTH) row[px] = shade[a];
            }
        }
        x += g->advance;
    }
    return x;
}

static void centered(canvas_t *c, const font_t *f, int y, const char *s, uint32_t color)
{
    text(c, f, (UI_WIDTH - text_width(f, s)) / 2, y, s, color);
}

// The top line stays empty unless there's something worth knowing.
static void status_line(canvas_t *c, const ui_model_t *m)
{
    static const char *const parts[] = { "Battery", "FD battery", "RD battery", "Left battery",
                                         "Right battery" };
    char s[40] = "";
    uint32_t color = COL_WARN;
    if (m->note[0]) {
        snprintf(s, sizeof(s), "%s", m->note);
        color = COL_TEXT;
    } else if (m->demo) {
        snprintf(s, sizeof(s), "Demo");
        color = COL_MUTED;
    } else if (m->refused) {
        snprintf(s, sizeof(s), m->refused == 2 ? "No harder gear" : "No easier gear");
    } else if (!m->live) {
        snprintf(s, sizeof(s), "Signal lost");
        color = COL_MUTED;
    } else if (m->battery.status == 4 || m->battery.status == 5) {
        const int part = m->battery.component;
        snprintf(s, sizeof(s), "%s %s", parts[part >= 0 && part <= 4 ? part : 0],
                 m->battery.status == 4 ? "low" : "critical");
    }
    centered(c, &font_small, STATUS_Y, s, color);
}

static void outline(canvas_t *c, int x, int y, int w, int h, uint32_t color)
{
    fill(c, x, y, w, 2, color);
    fill(c, x, y + h - 2, w, 2, color);
    fill(c, x, y, 2, h, color);
    fill(c, x + w - 2, y, 2, h, color);
}

// Chainrings, then sprockets, to scale by number of teeth.
static void drivetrain(canvas_t *c, const ui_model_t *m, uint32_t active)
{
    int largest = 1;
    for (int i = 0; i < COUNT(rings); i++)
        if (rings[i] > largest) largest = rings[i];

    const int bars = COUNT(rings) + COUNT(cogs);
    const int width = bars * BAR_W + (bars - 2) * BAR_GAP + RINGS_GAP;
    int x = (UI_WIDTH - width) / 2;

    for (int i = 0; i < COUNT(rings); i++) {
        const int h = BARS_H * rings[i] / largest;
        fill(c, x, BARS_Y - h, BAR_W, h, i + 1 == m->gear.front ? active : COL_TRACK);
        x += BAR_W + (i + 1 < COUNT(rings) ? BAR_GAP : RINGS_GAP);
    }
    for (int i = 0; i < COUNT(cogs); i++) {
        const int h = BARS_H * cogs[i] / largest;
        const bool blocked = BIKE_BLOCKS_SMALL_SMALL && COUNT(rings) > 1 && m->gear.front == 1 &&
                             i == COUNT(cogs) - 1;
        const bool end = (m->refused == 1 && i == 0) || (m->refused == 2 && i == COUNT(cogs) - 1);
        if (i + 1 == m->gear.rear) fill(c, x, BARS_Y - h, BAR_W, h, end ? COL_WARN : active);
        else if (end) outline(c, x, BARS_Y - h, BAR_W, h, COL_WARN);
        else if (blocked) outline(c, x, BARS_Y - h, BAR_W, h, COL_MUTED);
        else fill(c, x, BARS_Y - h, BAR_W, h, COL_TRACK);
        x += BAR_W + BAR_GAP;
    }
}

static void gears_page(canvas_t *c, const ui_model_t *m)
{
    if (!m->found && !m->demo) {
        centered(c, &font_small, 230, m->note[0] ? m->note : "Listening", COL_MUTED);
        centered(c, &font_small, 272, "Shift to wake the", COL_TEXT);
        centered(c, &font_small, 304, "derailleur", COL_TEXT);
        return;
    }
    status_line(c, m);

    const bool fresh = m->live || m->demo;
    const uint32_t main_color = fresh ? COL_TEXT : COL_MUTED;
    const int rear = m->gear.rear, front = m->gear.front;
    char s[16] = "-";
    if (rear) snprintf(s, sizeof(s), "%d", rear);
    centered(c, &font_big, GEAR_Y, s, main_color);

    // Teeth are only shown if bike.h agrees with what the bike reports.
    const bool known = rear >= 1 && rear <= COUNT(cogs) && front >= 1 && front <= COUNT(rings) &&
                       m->gear.rear_total == COUNT(cogs) && m->gear.front_total == COUNT(rings);
    if (known) {
        const int ring = rings[front - 1], cog = cogs[rear - 1];
        const int ratio = (ring * 100 + cog / 2) / cog;
        snprintf(s, sizeof(s), "%d \xD7 %d", ring, cog);
        text(c, &font_mid, MARGIN, COMBO_Y, s, main_color);
        snprintf(s, sizeof(s), "%d.%02d", ratio / 100, ratio % 100);
        text(c, &font_ratio, UI_WIDTH - MARGIN - text_width(&font_ratio, s), COMBO_Y, s, COL_MUTED);
    }
    drivetrain(c, m, fresh ? COL_ACCENT : COL_MUTED);
}

static void batteries_page(canvas_t *c, const ui_model_t *m)
{
    static const char *const names[] = { "", "Front derailleur", "Rear derailleur", "Left shifter",
                                         "Right shifter" };
    static const char *const levels[] = { "Not reported yet", "New", "Good", "OK", "Low",
                                          "Critical", "Unknown", "Unknown" };
    centered(c, &font_small, STATUS_Y, "Batteries", COL_MUTED);
    for (int i = 1; i <= 4; i++) {
        const shifting_battery_t *b = &m->batteries[i];
        const int status = b->status & 7, y = 100 + (i - 1) * 110;
        const uint32_t color = status == 5 ? COL_BAD : status == 4 ? COL_WARN
                             : status >= 1 && status <= 3 ? COL_GOOD : COL_MUTED;
        text(c, &font_small, MARGIN, y, names[i], COL_TEXT);
        text(c, &font_small, MARGIN, y + 34, levels[status], color);
        if (status && b->millivolts >= 0) {
            char s[24];
            snprintf(s, sizeof(s), "%d.%d V", b->millivolts / 1000, b->millivolts % 1000 / 100);
            text(c, &font_small, UI_WIDTH - MARGIN - text_width(&font_small, s), y + 34, s, COL_MUTED);
        }
        const int filled = status >= 1 && status <= 5 ? 6 - status : 0;
        for (int k = 0; k < 5; k++)
            fill(c, MARGIN + k * 43, y + 46, 40, 8, k < filled ? color : COL_TRACK);
    }
}

static void row(canvas_t *c, int y, const char *label, const char *value)
{
    text(c, &font_small, MARGIN, y, label, COL_MUTED);
    text(c, &font_ratio, UI_WIDTH - MARGIN - text_width(&font_ratio, value), y, value, COL_TEXT);
}

// Zones 1 to 5, in the colours Garmin uses. Index 0 is below zone 1.
static const uint32_t zone_colors[] = { RGB(92, 98, 108), RGB(165, 172, 182), RGB(64, 148, 255),
                                        RGB(70, 210, 120), RGB(255, 150, 40), RGB(255, 70, 70) };

static void dashes(canvas_t *c, int x, int y, int w, uint32_t color)
{
    for (int i = 0; i < w; i += 8) fill(c, x + i, y, i + 4 > w ? w - i : 4, 1, color);
}

static void heart_graph(canvas_t *c, const ui_model_t *m, int top, int height)
{
    const heart_zone_t *z = &m->zone;
    const int from = z->floor[0] - 25, span = z->max + 5 - from, base = top + height;
    if (span <= 0) return;

    for (int i = 0; i < UI_HISTORY; i++) {
        const int bpm = m->bpm_history[i];
        if (!bpm) continue;
        int h = (bpm - from) * height / span;
        if (h < 2) h = 2;
        if (h > height) h = height;
        fill(c, MARGIN + i, base - h, 1, h, zone_colors[heart_zone_of(z, bpm)]);
    }
    fill(c, MARGIN, base, UI_HISTORY, 1, COL_TRACK);

    // One tick a minute, or every ten on long graphs. Now is on the right.
    const int minutes = m->history_minutes > 0 ? m->history_minutes : 1;
    for (int t = 0; t <= minutes; t += minutes > 30 ? 10 : 1)
        fill(c, MARGIN + UI_HISTORY - 1 - t * (UI_HISTORY - 1) / minutes, base + 1, 1, 5, COL_MUTED);

    const int marks[] = { z->low, z->target, z->high };
    for (int i = 0; i < COUNT(marks); i++) {
        const int y = base - (marks[i] - from) * height / span;
        char s[8];
        snprintf(s, sizeof(s), "%d", marks[i]);
        dashes(c, MARGIN, y, UI_HISTORY, COL_TEXT);
        text(c, &font_small, UI_WIDTH - 6 - text_width(&font_small, s), y + 9, s,
             i == 1 ? COL_TEXT : COL_MUTED);
    }
}

static void heart_page(canvas_t *c, const ui_model_t *m)
{
    static const char *const names[] = { "Below zone 1", "Zone 1  Warm up", "Zone 2  Easy",
                                         "Zone 3  Aerobic", "Zone 4  Threshold", "Zone 5  Maximum" };
    const ride_stats_t *r = &m->ride;
    const int zone = heart_zone_of(&m->zone, m->bpm);
    char s[24] = "-";

    if (m->bpm) snprintf(s, sizeof(s), "%d", m->bpm);
    centered(c, &font_bpm, 124, s, m->bpm ? COL_TEXT : COL_MUTED);
    centered(c, &font_small, 162, m->bpm ? names[zone] : "No strap heard",
             m->bpm ? zone_colors[zone] : COL_MUTED);
    heart_graph(c, m, 180, 150);

    if (r->bpm_max) snprintf(s, sizeof(s), "Avg %d", r->bpm_average);
    else snprintf(s, sizeof(s), "Avg -");
    text(c, &font_small, MARGIN, 366, s, COL_TEXT);
    if (r->bpm_max) snprintf(s, sizeof(s), "Max %d", r->bpm_max);
    else snprintf(s, sizeof(s), "Max -");
    text(c, &font_small, UI_WIDTH - MARGIN - text_width(&font_small, s), 366, s, COL_TEXT);

    // Time in each zone, hardest at the top.
    uint32_t most = 1;
    for (int i = 0; i < RIDE_ZONES; i++)
        if (r->zone_seconds[i] > most) most = r->zone_seconds[i];
    for (int i = 0; i < RIDE_ZONES; i++) {
        const int k = RIDE_ZONES - 1 - i, y = 402 + i * 27;
        snprintf(s, sizeof(s), "%d", k + 1);
        text(c, &font_small, MARGIN, y, s, zone_colors[k + 1]);
        fill(c, MARGIN + 22, y - 15, 120, 12, COL_TRACK);
        fill(c, MARGIN + 22, y - 15, (int)((uint64_t)r->zone_seconds[k] * 120 / most), 12,
             zone_colors[k + 1]);
        snprintf(s, sizeof(s), "%u:%02u", (unsigned)(r->zone_seconds[k] / 60),
                 (unsigned)(r->zone_seconds[k] % 60));
        text(c, &font_small, UI_WIDTH - MARGIN - text_width(&font_small, s), y, s, COL_TEXT);
    }
}

static void ride_page(canvas_t *c, const ui_model_t *m)
{
    const ride_stats_t *r = &m->ride;
    char s[24];
    centered(c, &font_small, STATUS_Y, "This ride", COL_MUTED);
    snprintf(s, sizeof(s), "%u:%02u", (unsigned)(r->seconds / 3600), (unsigned)(r->seconds / 60 % 60));
    centered(c, &font_mid, 106, s, COL_TEXT);

    snprintf(s, sizeof(s), "%d", r->shifts);
    row(c, 168, "Shifts", s);
    snprintf(s, sizeof(s), "%d", r->front_shifts);
    row(c, 212, "Front shifts", s);
    snprintf(s, sizeof(s), "%d", r->refused);
    row(c, 256, "Refused", s);
    if (r->top_front >= 1 && r->top_front <= COUNT(rings) && r->top_rear >= 1 &&
        r->top_rear <= COUNT(cogs))
        snprintf(s, sizeof(s), "%d \xD7 %d", rings[r->top_front - 1], cogs[r->top_rear - 1]);
    else snprintf(s, sizeof(s), "-");
    row(c, 300, "Most used", s);

    // Time on each sprocket, largest sprocket on the left.
    const int base = 486, tallest = 112, gap = 3;
    const int w = (UI_WIDTH - 2 * MARGIN + gap) / COUNT(cogs) - gap;
    const int x0 = (UI_WIDTH - COUNT(cogs) * (w + gap) + gap) / 2;
    uint32_t most = 1;
    text(c, &font_small, MARGIN, 352, "Time per sprocket", COL_MUTED);
    for (int i = 0; i < COUNT(cogs) && i < RIDE_MAX_COGS; i++)
        if (r->cog_seconds[i] > most) most = r->cog_seconds[i];
    for (int i = 0; i < COUNT(cogs) && i < RIDE_MAX_COGS; i++) {
        const int h = 2 + (int)((uint64_t)r->cog_seconds[i] * (uint32_t)(tallest - 2) / most);
        fill(c, x0 + i * (w + gap), base - h, w, h,
             r->cog_seconds[i] == most ? COL_ACCENT : r->cog_seconds[i] ? COL_MUTED : COL_TRACK);
    }
    snprintf(s, sizeof(s), "%d", cogs[0]);
    text(c, &font_small, x0, base + 25, s, COL_MUTED);
    snprintf(s, sizeof(s), "%d", cogs[COUNT(cogs) - 1]);
    text(c, &font_small, UI_WIDTH - x0 - text_width(&font_small, s), base + 25, s, COL_MUTED);
}

void ui_render(const ui_model_t *m, uint16_t *buf, int y0, int rows)
{
    canvas_t c = { buf, y0, rows };
    memset(buf, 0, (size_t)rows * UI_WIDTH * sizeof(*buf));
    switch (m->page) {
    case UI_PAGE_BATTERIES: batteries_page(&c, m); break;
    case UI_PAGE_HEART: heart_page(&c, m); break;
    case UI_PAGE_RIDE: ride_page(&c, m); break;
    default: gears_page(&c, m); break;
    }
    // Page marks
    for (int i = 0; i < UI_PAGES; i++)
        fill(&c, UI_WIDTH / 2 - UI_PAGES * 11 + 3 + i * 22, UI_HEIGHT - 8, 16, 3,
             i == (int)m->page ? COL_TEXT : COL_TRACK);
}
