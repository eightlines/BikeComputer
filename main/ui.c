#include "ui.h"

#include <math.h>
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

// Mixes a colour over what's already there; `a` is out of 255.
static uint16_t mix(uint16_t under, uint32_t c, int a)
{
    under = (uint16_t)(under << 8 | under >> 8);
    const int r = (under >> 8 & 0xF8), g = (under >> 3 & 0xFC), b = (under << 3 & 0xF8);
    return pack(RGB((uint32_t)(r + ((int)(c >> 16 & 255) - r) * a / 255),
                    (uint32_t)(g + ((int)(c >> 8 & 255) - g) * a / 255),
                    (uint32_t)(b + ((int)(c & 255) - b) * a / 255)));
}

// Text is only ever drawn on black, so blending is just scaling.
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

// "850 m", "1.2 km", "300 ft" or "0.8 mi", in two parts so the unit can be smaller.
static const char *distance_text(char *s, size_t size, int metres, bool miles)
{
    if (miles) {
        const int feet = (int)(metres * 3.28084f + 0.5f), tenths = (int)(metres / 160.9344f + 0.5f);
        if (feet < 1000) {
            snprintf(s, size, "%d", feet < 100 ? feet : feet / 10 * 10);
            return "ft";
        }
        if (tenths < 1000) snprintf(s, size, "%d.%d", tenths / 10, tenths % 10);
        else snprintf(s, size, "%d", tenths / 10);
        return "mi";
    }
    if (metres < 1000) {
        snprintf(s, size, "%d", metres < 100 ? metres : metres / 10 * 10);
        return "m";
    }
    if (metres < 99950) snprintf(s, size, "%d.%d", (metres + 50) / 1000, (metres + 50) % 1000 / 100);
    else snprintf(s, size, "%d", (metres + 500) / 1000);
    return "km";
}

// Copies as much of `from` as fits in `width`, breaking at a space. Returns the rest.
static const char *take_line(const font_t *f, const char *from, int width, char *line, int size)
{
    int fits = 0, space = 0;
    while (from[fits] && fits < size - 1) {
        line[fits] = from[fits];
        line[fits + 1] = 0;
        if (text_width(f, line) > width) break;
        fits++;
        if (from[fits] == ' ') space = fits;
    }
    const int n = !from[fits] || !space ? fits : space;
    memcpy(line, from, (size_t)n);
    line[n] = 0;
    from += n;
    while (*from == ' ') from++;
    return from;
}

// One line, cut short with dots if it doesn't fit.
static void fitted(canvas_t *c, const font_t *f, int x, int y, int width, const char *s, uint32_t color)
{
    char line[64];
    snprintf(line, sizeof(line), "%s", s);
    for (int n = (int)strlen(line); n > 2 && text_width(f, line) > width; n--)
        snprintf(line + n - 2, sizeof(line) - (size_t)n + 2, "..");
    text(c, f, x, y, line, color);
}

// A line with round ends. Dashed if `dash` is more than 0.
static void line(canvas_t *c, float x0, float y0, float x1, float y1, float width, float dash,
                 uint32_t color)
{
    const float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy, len = sqrtf(len2);
    const float r = width / 2;
    const int left = (int)((x0 < x1 ? x0 : x1) - r - 1), right = (int)((x0 > x1 ? x0 : x1) + r + 2);
    const int top = (int)((y0 < y1 ? y0 : y1) - r - 1), bottom = (int)((y0 > y1 ? y0 : y1) + r + 2);
    for (int y = top > c->y0 ? top : c->y0; y < bottom && y < c->y0 + c->rows; y++) {
        uint16_t *row = c->px + (y - c->y0) * UI_WIDTH;
        int from = left > 0 ? left : 0, to = right < UI_WIDTH ? right : UI_WIDTH;
        if (fabsf(dy) > 1) {  // skip most of the empty space beside a slope
            const float middle = x0 + ((float)y - y0) * dx / dy, reach = (r + 1.5f) * len / fabsf(dy);
            if (middle - reach > (float)from) from = (int)(middle - reach);
            if (middle + reach + 1 < (float)to) to = (int)(middle + reach + 1);
        }
        for (int x = from; x < to; x++) {
            const float px = (float)x - x0, py = (float)y - y0;
            float t = len2 > 0 ? (px * dx + py * dy) / len2 : 0;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            if (dash > 0 && fmodf(t * len, dash * 2) > dash) continue;
            const float a = r + 0.5f - hypotf(px - t * dx, py - t * dy);
            if (a >= 1) row[x] = pack(color);
            else if (a > 0) row[x] = mix(row[x], color, (int)(a * 255));
        }
    }
}

static void disc(canvas_t *c, float x, float y, float r, uint32_t color)
{
    line(c, x, y, x, y, r * 2, 0, color);
}

// In the large font if it fits, otherwise the small one.
static void shrunk(canvas_t *c, int x, int y, int width, const char *s, uint32_t color)
{
    fitted(c, text_width(&font_name, s) <= width ? &font_name : &font_small, x, y, width, s, color);
}

static const char *trail_name(const nav_view_t *v, const char *name)
{
    return name && name[0] ? name : v->roads ? "Unnamed road" : "Unnamed trail";
}

#define WARN_H   86
#define WARN_TOP (UI_HEIGHT - 22 - WARN_H)

static void warning_box(canvas_t *c, const ui_model_t *m)
{
    const nav_view_t *v = &m->nav;
    if (!v->warning && !v->segment) return;
    // A hazard matters more than a segment.
    const char *what = v->warning ? v->warning : v->segment;
    const int metres = v->warning ? v->warning_m : v->segment_m;
    const uint32_t color = v->warning ? COL_WARN : COL_GOOD;
    char s[40], n[12];
    fill(c, 0, WARN_TOP - 8, UI_WIDTH, WARN_H + 12, 0);
    for (int i = 0; i < 4; i++)  // a thick frame, so the text stays on black
        outline(c, 4 + i, WARN_TOP + i, UI_WIDTH - 8 - 2 * i, WARN_H - 2 * i, color);
    shrunk(c, MARGIN + 2, WARN_TOP + 40, UI_WIDTH - 2 * MARGIN - 4, what, color);
    const char *unit = distance_text(n, sizeof(n), metres, m->miles);
    if (metres < 8) snprintf(s, sizeof(s), v->warning ? "Now" : "Segment starts now");
    else snprintf(s, sizeof(s), v->warning ? "in %s %s" : "Segment in %s %s", n, unit);
    text(c, &font_small, MARGIN + 2, WARN_TOP + 69, s, COL_TEXT);
}

#define LINE_X      44
#define LINE_TOP    146
#define LINE_BOTTOM 396
#define INFO_X      92

static void trail_view(canvas_t *c, const ui_model_t *m)
{
    const nav_view_t *v = &m->nav;
    char s[64];
    // The next trail to cross
    char n[12], at[24];
    const char *unit = distance_text(n, sizeof(n), v->next ? v->next_m : v->end_m, m->miles);
    snprintf(at, sizeof(at), "%s %s", n, unit);
    text(c, &font_small, MARGIN, STATUS_Y, v->next ? "Next" : "Ends", COL_MUTED);
    text(c, &font_small, UI_WIDTH - MARGIN - text_width(&font_small, at), STATUS_Y, at, COL_TEXT);
    if (v->next) {
        const char *rest = take_line(&font_name, trail_name(v, v->next), UI_WIDTH - 2 * MARGIN, s, sizeof(s));
        text(c, &font_name, MARGIN, 78, s, COL_ACCENT);
        fitted(c, &font_name, MARGIN, 112, UI_WIDTH - 2 * MARGIN, rest, COL_ACCENT);
    }

    // The trail, to scale, with you at the bottom
    const float px = (float)(LINE_BOTTOM - LINE_TOP) / (float)(v->window_m > 0 ? v->window_m : 1);
    const float top = v->end_m < v->window_m ? LINE_BOTTOM - (float)v->end_m * px : LINE_TOP;
    for (int i = v->crossing_count - 1; i >= 0; i--) {
        if (v->crossings[i].ahead_m > v->end_m) continue;
        const float y = LINE_BOTTOM - v->crossings[i].ahead_m * px;
        float turn = v->crossings[i].turn;  // kept clear of the line, so it can be seen
        const float side = turn < 0 ? -1 : 1;
        turn = fabsf(turn) < 40 ? 40 * side : fabsf(turn) > 140 ? 140 * side : turn;
        const float a = turn / 57.29578f;
        line(c, LINE_X, y, LINE_X + 26 * sinf(a), y - 26 * cosf(a), 7, 0, i ? COL_MUTED : COL_ACCENT);
    }
    line(c, LINE_X, LINE_BOTTOM, LINE_X, top, 10, 0, COL_TEXT);
    if (v->end_m < v->window_m) line(c, LINE_X - 14, top, LINE_X + 14, top, 7, 0, COL_TEXT);
    if (v->warning) {
        const float y = LINE_BOTTOM - v->warning_m * px;
        disc(c, LINE_X, y, 10, 0);
        disc(c, LINE_X, y, 8, COL_WARN);
    }
    disc(c, LINE_X, LINE_BOTTOM, 15, 0);
    disc(c, LINE_X, LINE_BOTTOM, 12, COL_ACCENT);

    // Distance left and time so far
    const int width = UI_WIDTH - 6 - INFO_X;
    unit = distance_text(s, sizeof(s), v->end_m, m->miles);
    snprintf(at, sizeof(at), v->goal ? "%s to" : "%s to end", unit);
    text(c, &font_nav, INFO_X, 218, s, COL_TEXT);
    fitted(c, &font_small, INFO_X, 248, width, at, COL_MUTED);
    if (v->goal) fitted(c, &font_small, INFO_X, 272, width, v->goal, COL_TEXT);
    const int time_y = v->goal ? 354 : 338;
    const unsigned t = v->seconds;
    if (t < 3600) snprintf(s, sizeof(s), "%u:%02u", t / 60, t % 60);
    else snprintf(s, sizeof(s), "%u:%02u", t / 3600, t / 60 % 60);
    text(c, &font_nav, INFO_X, time_y, s, COL_TEXT);
    fitted(c, &font_small, INFO_X, time_y + 30, width, t >= 3600 ? "hours" : v->roads ? "on this stretch"
                                                       : "on this trail", COL_MUTED);
    if (!v->warning && !v->segment) {
        const char *rest = take_line(&font_name, trail_name(v, v->trail), UI_WIDTH - 2 * MARGIN, s, sizeof(s));
        text(c, &font_name, MARGIN, *rest ? 474 : 490, s, COL_TEXT);
        fitted(c, &font_name, MARGIN, 506, UI_WIDTH - 2 * MARGIN, rest, COL_TEXT);
    }
}

#define HUB_X 120
#define HUB_Y 150
#define SPOKE 74

static void junction_view(canvas_t *c, const ui_model_t *m)
{
    const nav_view_t *v = &m->nav;
    const float up = m->heading_up && v->have_heading ? v->heading : 0;
    char s[12];

    // North marker, on a ring outside the numbers
    const float north = -up / 57.29578f;
    const float nx = sinf(north), ny = -cosf(north);
    line(c, HUB_X + nx * (SPOKE + 20), HUB_Y + ny * (SPOKE + 20), HUB_X + nx * (SPOKE + 25),
         HUB_Y + ny * (SPOKE + 25), 5, 0, COL_BAD);
    text(c, &font_small, (int)(HUB_X + nx * (SPOKE + 38)) - text_width(&font_small, "N") / 2,
         (int)(HUB_Y + ny * (SPOKE + 38)) + 9, "N", COL_BAD);

    int number = 0, y = 334;
    const int step = v->exit_count > 6 ? 29 : 36;
    for (int pass = 0; pass < 2; pass++)  // the way back goes underneath the others
        for (int i = 0; i < v->exit_count; i++) {
            const nav_exit_t *x = &v->exits[i];
            if (x->back != (pass == 0)) continue;
            const float a = ((float)x->bearing - up) / 57.29578f;
            const float ex = HUB_X + SPOKE * sinf(a), ey = HUB_Y - SPOKE * cosf(a);
            if (x->back) {
                line(c, HUB_X, HUB_Y, ex, ey, 8, 0, COL_TRACK);
                continue;
            }
            const uint32_t color = x->no_entry ? COL_BAD : COL_ACCENT;
            line(c, HUB_X, HUB_Y, ex, ey, x->no_entry ? 5 : 10, x->no_entry ? 9 : 0, color);
            disc(c, ex, ey, 18, 0);
            snprintf(s, sizeof(s), "%d", ++number);
            text(c, &font_name, (int)ex - text_width(&font_name, s) / 2, (int)ey + 12, s,
                 x->no_entry ? COL_BAD : COL_TEXT);
            // With a warning up, the list stops above it.
            if (y > (v->warning || v->segment ? WARN_TOP - 12 : UI_HEIGHT - 20)) continue;
            text(c, &font_name, MARGIN, y, s, color);
            int width = UI_WIDTH - 2 * MARGIN - 24;
            if (x->no_entry) {
                disc(c, UI_WIDTH - MARGIN - 13, y - 12, 13, COL_BAD);
                fill(c, UI_WIDTH - MARGIN - 21, y - 14, 17, 5, 0);
                width -= 32;
            }
            shrunk(c, MARGIN + 24, y, width, trail_name(v, x->name),
                   x->no_entry ? COL_MUTED : COL_TEXT);
            y += step;
        }
    disc(c, HUB_X, HUB_Y, 17, 0);
    disc(c, HUB_X, HUB_Y, 13, COL_TEXT);
}

static void nav_page(canvas_t *c, const ui_model_t *m)
{
    const nav_view_t *v = &m->nav;
    if (v->mode == NAV_NO_FIX || v->mode == NAV_OFF_MAP) {
        fitted(c, &font_small, MARGIN, STATUS_Y, UI_WIDTH - 2 * MARGIN, v->title ? v->title : "", COL_MUTED);
        centered(c, &font_name, 240, v->mode == NAV_NO_FIX ? "Waiting for GPS"
                                     : v->roads ? "No road nearby" : "No trail nearby", COL_TEXT);
        if (v->mode == NAV_NO_FIX) {
            centered(c, &font_small, 284, "Hold BOOT for a", COL_MUTED);
            centered(c, &font_small, 312, "second for the demo", COL_MUTED);
        }
        return;
    }
    if (v->mode == NAV_JUNCTION) junction_view(c, m);
    else trail_view(c, m);
    warning_box(c, m);
}

#define TUBE_NEAR   24      // pixels in a grid square. make_map.py places the names for this size.
#define TUBE_TOP    58
#define TUBE_FOOT   424
#define TUBE_MID    ((TUBE_TOP + TUBE_FOOT) / 2)
#define COL_PALE    RGB(244, 236, 216)

typedef struct {
    const tube_t *t;
    const map_t *map;
    float zoom, x, y;       // pixels to a grid square, and where the diagram's origin is
    int name, line;         // the trail you're on, -1 = none
} tube_view_t;

static float tube_x(const tube_view_t *v, float x) { return v->x + x * v->zoom / TUBE_UNIT; }
static float tube_y(const tube_view_t *v, float y) { return v->y + y * v->zoom / TUBE_UNIT; }

// Colours for a difficulty: the line, its outline and its centre. 0 = none.
static void tube_colors(int level, uint32_t *color, uint32_t *rim, uint32_t *core)
{
    static const uint32_t colors[] = { COL_TEXT, RGB(95, 211, 90), RGB(74, 168, 255) };
    *color = level < 3 ? colors[level] : level < 5 ? 0 : RGB(143, 166, 155);
    *rim = level == 3 || level == 4 ? COL_PALE : 0;
    *core = level == 4 ? COL_BAD : 0;
}

static void tube_line(canvas_t *c, const tube_view_t *v, int i, bool lit)
{
    const tube_line_t *l = &v->t->lines[i];
    const tube_point_t *p = v->t->points + l->first;
    uint32_t color, rim, core;
    tube_colors(l->level, &color, &rim, &core);
    float w = v->zoom * 0.38f;
    if (w < 2.4f) w = 2.4f;
    if (!l->name) {
        color = COL_TRACK;
        rim = core = 0;
        w *= 0.5f;
    }
    if (lit && v->name >= 0) w *= 1.25f;
    const int fade = lit ? 100 : 50;
    // A black gap where it crosses others, then the outline, the line and its centre
    const bool near = v->zoom >= 14;
    const float widths[] = { w + 7, near ? w + 4 : w + 1, near ? w : w * 0.5f, w * 0.36f };
    const uint32_t shades[] = { 0, rim, color, core };
    for (int pass = 0; pass < 4; pass++) {
        if ((pass == 0 && (!near || !l->name)) || (pass == 1 && !rim) || (pass == 3 && !core)) continue;
        for (int j = 0; j + 1 < l->points; j++) {
            const float y0 = tube_y(v, p[j].y), y1 = tube_y(v, p[j + 1].y);
            if ((y0 < c->y0 - 12 && y1 < c->y0 - 12) ||
                (y0 > c->y0 + c->rows + 12 && y1 > c->y0 + c->rows + 12)) continue;
            line(c, tube_x(v, p[j].x), y0, tube_x(v, p[j + 1].x), y1, widths[pass], 0,
                 scale(shades[pass], fade, 100));
        }
    }
    if (!l->oneway || !l->name || v->zoom < 14) return;
    for (int j = 0; j + 1 < l->points; j++) {  // arrows, for one-way trails
        const float x0 = tube_x(v, p[j].x), y0 = tube_y(v, p[j].y);
        const float dx = tube_x(v, p[j + 1].x) - x0, dy = tube_y(v, p[j + 1].y) - y0, len = hypotf(dx, dy);
        if (len < v->zoom * 1.3f) continue;
        const float ux = dx / len * l->oneway, uy = dy / len * l->oneway;
        const float tx = x0 + dx / 2 + ux * 2, ty = y0 + dy / 2 + uy * 2;
        const uint32_t ink = rim ? scale(COL_TEXT, fade, 100) : 0;
        line(c, tx, ty, tx - ux * 4 - uy * 3.5f, ty - uy * 4 + ux * 3.5f, 2, 0, ink);
        line(c, tx, ty, tx - ux * 4 + uy * 3.5f, ty - uy * 4 - ux * 3.5f, 2, 0, ink);
    }
}

static bool tube_lit(const tube_view_t *v, int i)
{
    return v->name < 0 || (v->name ? v->t->lines[i].name == v->name : i == v->line);
}

static void tube_draw(canvas_t *c, const tube_view_t *v)
{
    for (int lit = 0; lit < 2; lit++)
        for (int i = 0; i < v->t->line_count; i++)
            if (tube_lit(v, i) == (lit == 1)) tube_line(c, v, i, lit);
    if (v->zoom < 14) return;
    for (int i = 0; i < v->t->stop_count; i++) {
        const tube_stop_t *s = &v->t->stops[i];
        if (s->kind == TUBE_HIDDEN) continue;
        const float x = tube_x(v, s->x), y = tube_y(v, s->y);
        if (y < c->y0 - 14 || y > c->y0 + c->rows + 14 || x < -14 || x > UI_WIDTH + 14) continue;
        if (s->kind == TUBE_END) {
            uint32_t color, rim, core;
            tube_colors(s->level, &color, &rim, &core);
            const float len = hypotf(s->dx, s->dy), ux = s->dx / len, uy = s->dy / len;
            line(c, x - uy * 9, y + ux * 9, x + uy * 9, y - ux * 9, 6, 0, rim ? rim : color);
            continue;
        }
        const float r = s->kind == TUBE_INTERCHANGE ? 8.5f : 6.5f;
        disc(c, x, y, r + 2.5f, 0);
        disc(c, x, y, r, COL_PALE);
    }
    for (int i = 0; i < v->t->label_count; i++) {
        const tube_label_t *l = &v->t->labels[i];
        const int x = (int)tube_x(v, l->x), y = (int)tube_y(v, l->y) + font_map.cap_height / 2;
        if (y < c->y0 - 8 || y > c->y0 + c->rows + 24 || x > UI_WIDTH) continue;
        const char *s = v->map->names[l->name];
        for (int k = 0; k < 9; k++)  // a black edge, to stand clear of the lines
            text(c, &font_map, x + (k % 3 - 1) * 2, y + (k / 3 - 1) * 2, s, 0);
        text(c, &font_map, x, y, s, l->name == v->name ? COL_ACCENT : RGB(205, 210, 216));
    }
}

// Finds where you are on the diagram, and which way you're heading there.
static bool tube_locate(const nav_view_t *n, const tube_t *t, tube_view_t *v, float *x, float *y,
                        float *dx, float *dy)
{
    if (n->edge < 0) return false;
    const map_edge_t *e = &n->map->edges[n->edge];
    const tube_place_t *place = &t->places[n->edge];
    v->name = e->name;
    v->line = place->line;
    *dx = *dy = 0;
    if (place->line == TUBE_AT_STOP) {
        *x = t->stops[place->from].x;
        *y = t->stops[place->from].y;
        return true;
    }
    if (place->line < 0) return false;
    const tube_line_t *l = &t->lines[place->line];
    const tube_point_t *p = t->points + l->first;
    float part = e->length_dm ? (float)n->along_dm / (float)e->length_dm : 0, total = 0;
    part = part < 0 ? 0 : part > 1 ? 1 : part;
    for (int j = 0; j + 1 < l->points; j++) total += hypotf(p[j + 1].x - p[j].x, p[j + 1].y - p[j].y);
    float left = total * ((float)place->from + part * (float)(place->to - place->from)) / 65535;
    for (int j = 0; j + 1 < l->points; j++) {
        const float sx = p[j + 1].x - p[j].x, sy = p[j + 1].y - p[j].y, len = hypotf(sx, sy);
        if (left > len && j + 2 < l->points) {
            left -= len;
            continue;
        }
        const float k = len > 0 ? (left < len ? left / len : 1) : 0;
        const float way = (place->to >= place->from) != n->backwards ? 1 : -1;
        *x = p[j].x + sx * k;
        *y = p[j].y + sy * k;
        *dx = len > 0 ? sx / len * way : 0;
        *dy = len > 0 ? sy / len * way : 0;
        return true;
    }
    return false;
}

static void tube_page(canvas_t *c, const ui_model_t *m)
{
    const nav_view_t *n = &m->nav;
    const map_t *map = n->map;
    if (!map || !map->tube) {
        centered(c, &font_name, 240, "No Tube map here", COL_TEXT);
        return;
    }
    const tube_t *t = map->tube;
    tube_view_t v = { t, map, 0, 0, 0, -1, -1 };
    float x = 0, y = 0, dx = 0, dy = 0;
    if (!tube_locate(n, t, &v, &x, &y, &dx, &dy)) {
        // The whole network, until there's somewhere to show
        const float wide = (float)(t->east - t->west) / TUBE_UNIT, high = (float)(t->south - t->north) / TUBE_UNIT;
        const float zx = (UI_WIDTH - 16) / wide, zy = (TUBE_FOOT - TUBE_TOP) / high;
        v.name = v.line = -1;
        v.zoom = zx < zy ? zx : zy;
        v.x = UI_WIDTH / 2 - (float)(t->west + t->east) / 2 * v.zoom / TUBE_UNIT;
        v.y = TUBE_MID - (float)(t->north + t->south) / 2 * v.zoom / TUBE_UNIT;
        tube_draw(c, &v);
        fitted(c, &font_name, MARGIN, STATUS_Y, UI_WIDTH - 2 * MARGIN, map->title, COL_TEXT);
        centered(c, &font_name, 456, n->mode == NAV_NO_FIX ? "Waiting for GPS" : n->edge < 0 ? "No trail nearby"
                                     : "Off the Tube map", COL_TEXT);
        if (n->mode == NAV_NO_FIX) centered(c, &font_small, 490, "Hold BOOT for demo", COL_MUTED);
        return;
    }
    v.zoom = TUBE_NEAR;
    v.x = UI_WIDTH / 2 - x * v.zoom / TUBE_UNIT;
    v.y = TUBE_MID - y * v.zoom / TUBE_UNIT;
    tube_draw(c, &v);

    // You, pointing the way you're riding
    const float cx = UI_WIDTH / 2, cy = TUBE_MID;
    disc(c, cx, cy, 16, 0);
    disc(c, cx, cy, 13, COL_ACCENT);
    if (dx != 0 || dy != 0) {
        const float tx = cx + dx * 6, ty = cy + dy * 6;
        line(c, tx, ty, tx - dx * 8 - dy * 7, ty - dy * 8 + dx * 7, 4, 0, COL_TEXT);
        line(c, tx, ty, tx - dx * 8 + dy * 7, ty - dy * 8 - dx * 7, 4, 0, COL_TEXT);
    }

    // The trail you're on, and the next one to cross
    fill(c, 0, 0, UI_WIDTH, TUBE_TOP, 0);
    fill(c, 0, TUBE_FOOT, UI_WIDTH, UI_HEIGHT - TUBE_FOOT, 0);
    shrunk(c, MARGIN, STATUS_Y, UI_WIDTH - 2 * MARGIN, trail_name(n, n->trail), COL_ACCENT);
    if (n->warning || n->segment) {
        warning_box(c, m);
        return;
    }
    char s[12], at[24];
    const char *unit = distance_text(s, sizeof(s), n->next ? n->next_m : n->end_m, m->miles);
    snprintf(at, sizeof(at), "%s %s", s, unit);
    text(c, &font_small, MARGIN, 462, n->next ? "Next" : "Ends", COL_MUTED);
    text(c, &font_name, UI_WIDTH - MARGIN - text_width(&font_name, at), 462, at, COL_TEXT);
    if (n->next) shrunk(c, MARGIN, 500, UI_WIDTH - 2 * MARGIN, trail_name(n, n->next), COL_TEXT);
}

void ui_render(const ui_model_t *m, uint16_t *buf, int y0, int rows)
{
    canvas_t c = { buf, y0, rows };
    memset(buf, 0, (size_t)rows * UI_WIDTH * sizeof(*buf));
    switch (m->page) {
    case UI_PAGE_BATTERIES: batteries_page(&c, m); break;
    case UI_PAGE_HEART: heart_page(&c, m); break;
    case UI_PAGE_RIDE: ride_page(&c, m); break;
    case UI_PAGE_NAV: nav_page(&c, m); break;
    case UI_PAGE_TUBE: tube_page(&c, m); break;
    default: gears_page(&c, m); break;
    }
    // Page marks
    for (int i = 0; i < UI_PAGES; i++)
        fill(&c, UI_WIDTH / 2 - UI_PAGES * 11 + 3 + i * 22, UI_HEIGHT - 8, 16, 3,
             i == (int)m->page ? COL_TEXT : COL_TRACK);
}
