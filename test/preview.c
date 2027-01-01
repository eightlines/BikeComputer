// Draws the navigation screens to PPM files, with no board: see test/run.sh.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../main/nav_demo.h"
#include "../main/ui.h"

static void save(const ui_model_t *m, const char *path)
{
    static uint16_t px[UI_WIDTH * UI_HEIGHT];
    for (int y = 0; y < UI_HEIGHT; y += 60)  // in strips, as the board does
        ui_render(m, px + y * UI_WIDTH, y, UI_HEIGHT - y < 60 ? UI_HEIGHT - y : 60);
    FILE *f = fopen(path, "wb");
    if (!f) exit(1);
    fprintf(f, "P6 %d %d 255\n", UI_WIDTH, UI_HEIGHT);
    for (int i = 0; i < UI_WIDTH * UI_HEIGHT; i++) {
        const uint16_t v = (uint16_t)(px[i] << 8 | px[i] >> 8);
        fputc((v >> 11) * 255 / 31, f);
        fputc((v >> 5 & 63) * 255 / 63, f);
        fputc((v & 31) * 255 / 31, f);
    }
    fclose(f);
}

// preview DIR SECONDS...: the demo rider's screen at each of those times.
int main(int argc, char **argv)
{
    static nav_demo_t rider;
    static ui_model_t m;
    nav_t nav;
    const nav_settings_t set = { 25, 60, map_data.roads ? 1000 : 300, 200, 3.3f };
    nav_demo_init(&rider, &map_data, nav_demo_start(&map_data));
    nav_init(&nav, &map_data, &set);
    m.page = getenv("TUBE") ? UI_PAGE_TUBE : UI_PAGE_NAV;
    m.miles = getenv("MILES") != NULL;
    m.heading_up = getenv("HEADING_UP") != NULL;
    const float speed = map_data.roads ? 8 : 5;
    int arg = 2;
    for (int t = 0; arg < argc; t++) {
        const nav_fix_t f = nav_demo_move(&rider, t ? speed : 0, speed);
        nav_update(&nav, &f, t * 1000LL, &m.nav);
        if (getenv("LIST")) printf("%4d mode %d %-16s next %-16s %4d end %5d t %3u exits %d warn %s seg %s goal %s\n", t, m.nav.mode,
                                   m.nav.trail, m.nav.next ? m.nav.next : "-", (int)m.nav.next_m, (int)m.nav.end_m,
                                   (unsigned)m.nav.seconds, m.nav.exit_count, m.nav.warning ? m.nav.warning : "-",
                                   m.nav.segment ? m.nav.segment : "-", m.nav.goal ? m.nav.goal : "-");
        if (t != atoi(argv[arg])) continue;
        char path[200];
        snprintf(path, sizeof(path), "%s/%04d.ppm", argv[1], t);
        if (getenv("NO_FIX")) {
            m.nav.mode = NAV_NO_FIX;
            m.nav.edge = -1;
        }
        save(&m, path);
        arg++;
    }
    return 0;
}
