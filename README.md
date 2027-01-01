# AXS gear and heart-rate display over ANT+

Shows the current gear of a SRAM AXS drivetrain, and heart rate from an ANT+ strap, on a
LILYGO T-Display-S3 AMOLED.
The ESP32-S3 receives ANT+ with its own radio, using
[esp32-ant](https://github.com/RaemondBW/esp32-ant). It only listens; it can't shift.

![The screens](screen-preview.png)

## Build

From an ESP-IDF 5.4 or 5.5 terminal:

    git clone https://github.com/eightlines/BikeComputer
    cd BikeComputer
    git clone https://github.com/RaemondBW/esp32-ant
    git -C esp32-ant checkout 1902cb8
    idf.py build
    idf.py -p PORT flash monitor

If the port doesn't appear, hold BOOT, tap RST, then release BOOT.

## Use

- Shake the bike or shift to wake the derailleur.
- Press BOOT for the next page: gears, batteries, heart rate, ride stats, trails, Tube map. On boards with a
  second button, that one goes back.
- Hold BOOT for one second to start or stop a demo that needs no bike.
- The radio can't always catch both sensors. On the heart-rate page it puts heart rate first;
  on the others, gears.
- Press RESET to start a new ride. Ride stats aren't kept when the power is off.
- The first derailleur and heart-rate strap found are remembered. To change either, hold BOOT for five
  seconds and let go.
- If nothing is found, run `idf.py menuconfig`, open "AXS ANT+ reader" and enter
  the sensor ID your Garmin shows. Search misses about 5% of IDs.
- Heart-rate zones and thresholds come from your birth year, set in `idf.py menuconfig`
  under "AXS ANT+ reader". The estimate is 220 minus age, so enter your measured
  maximum there if you know it. After changing the menu's options in the code,
  run `idf.py reconfigure`.
- Chainring and cassette sizes, and the strap's ID, are in `main/bike.h`. Gear 1 is the largest sprocket.
- An outlined sprocket is one AXS blocks in the current chainring.

## Trails and roads

![The trail page, on made-up trails](nav-preview.png)

The trail page shows a junction as a hub with its trails branching off, and the trail you're on as
a straight line. It starts with made-up trails. To use real ones, download them from OpenStreetMap
and rebuild:

    python tools/make_map.py --hydrocut
    python tools/make_map.py --roads --bbox SOUTH WEST NORTH EAST --title "My roads"
    idf.py build

`--place "Name"` finds an area by its name instead (see [Trail maps in the browser](#trail-maps-in-the-browser)).

- The map goes in `main/map_data.c`, and only one is built in at a time. To go back to the
  made-up trails, use `--input tools/sample_map.json --title "Sample trails"`.
- The Tube page shows the same trails like an underground map and follows you along it. Colours show
  difficulty, and black trails have a pale outline. Road maps don't have it.

  ![The Tube page, on made-up trails](tube-preview.png)

- Few trail features are in OpenStreetMap. Add your own to `tools/features.csv`.
- Units, warning distance, direction and the GPS pin are in `idf.py menuconfig` under
  "Trail navigation".
- Without a GPS, the page only has its demo: hold BOOT for one second.
- The distance to the end stops at the edge of the downloaded area.
- On roads, distance and time run to the next main road (trunk, primary, secondary or tertiary in
  OpenStreetMap). The junction view shows at main roads, and at side streets once you slow down.
- To be told when a segment is coming up, add its start and end to `tools/segments.csv`.
- Groups of trails where nothing has a name are left out. `--keep-all` keeps them.
- `sh test/run.sh` tests the navigation on Linux or WSL.

## Trail maps in the browser

`tools/make_map.py` also adds trail systems to one shared page in [`maps/`](maps). Open `maps/index.html` and pick one, or
see them on [brentmarshall.tech](https://brentmarshall.tech/experiments/trailmaps).

It shows the trails as a mesh, tree, sunburst, ridgeline, chord diagram, underground-style map or contour map, and
where you can ride next from each one. You can also copy coordinates from it for the two `.csv` files.

### Add a trail system

    python -m pip install rasterio contourpy
    python tools/make_map.py --place "Kelso Conservation Area" --page-only --heights --terrain

- `--place` lists what OpenStreetMap has and uses the first. `--match 2` picks the second, and `--wider 2` goes 2 km
  further on every side if trails are cut off. `--bbox` takes an exact area instead.
- `--page-only` leaves the bike computer's map alone.
- `--page mymap.html` makes one file that works by itself instead, with no menu.
- `--heights` adds climbs and descents, and `--terrain` adds contour lines and shaded hills. They work in
  Canada and the United States, from laser scans of the ground, or a rougher map where there are none (30 m in Canada,
  10 m in the U.S.). Tunnels and bridges get a straight slope. The bike computer doesn't use heights yet.
- Anywhere else, leave out `--heights` and `--terrain`. Everything but the ridgelines and contours still works.
- The U.S. search for laser scans is often busy. The tool tries five times, then asks you to try again later.
- Downloads are kept in `tools/downloads`, which isn't in Git.

### Change how the maps look

Every map uses the same page, so one change reaches all of them. Edit, then reload:

| File | What's in it |
|---|---|
| `maps/map.html` | The page. `map.html?map=hydrocut#tube` opens a map in a view |
| `maps/data/` | One file for each trail system |
| `maps/trail-map.css` | Colours (at the top), fonts, sizes and layout |
| `maps/trail-map.js` | The views and how they're drawn |

If you change the trail colours, `python tools/make_map.py --refresh` makes the small pictures in `maps/pictures` match.

### Put them on the website

    python tools/publish_maps.py

This copies the maps into the website's folder (`Portfolio`, next to this one) and says how to deploy it.

### Plot one on paper

In the Tube view, **SVG for plotter** saves the diagram for a pen plotter such as an AxiDraw: real paper sizes, strokes
only, and one numbered layer for each pen. To plot one pen at a time with the AxiDraw software:

    axicli hydrocut-tube-letter.svg --mode layers --layer 1

## Files

| File | Purpose |
|---|---|
| `main/main.c` | ANT+ messages, demo, main loop |
| `main/ant_frame.h` | Rebuilds damaged ANT+ frames |
| `main/shifting.h` | ANT+ Shifting decoder |
| `main/bike.h` | Your chainring and cassette sizes |
| `main/radio.c`, `main/radio_plan.h` | Shares the radio between the two sensors |
| `main/heart.h` | Heart-rate decoder |
| `main/heart_zone.h` | Heart-rate thresholds from age |
| `main/ride.h` | Ride statistics |
| `main/nav.c` | Finds the trail, junctions and warnings |
| `main/nav_demo.h` | The demo's rider |
| `main/location.c`, `main/gps.h` | GPS receiver |
| `main/map.h`, `main/map_data.c` | The map, written by `tools/make_map.py` |
| `maps/` | The trail maps for the browser |
| `tools/gallery.py` | Keeps the list of maps, their pictures and `maps/index.html` |
| `tools/publish_maps.py` | Copies the maps to the website |
| `tools/heights.py` | Looks up ground heights |
| `tools/terrain.py` | Draws contour lines and shaded hills for the browser map |
| `tools/tube.py` | Lays out the Tube page |
| `main/ui.c` | Screen layout |
| `main/display.c` | AMOLED driver |
| `main/font.c`, `main/font_nav.c` | Barlow Condensed, SIL OFL 1.1 (`FONT_LICENSE.txt`) |

## License

MIT, see `LICENSE`. Some parts have their own licenses: the font in `main/font.c` and `main/font_nav.c` is under the
SIL Open Font License 1.1 (`FONT_LICENSE.txt`), and esp32-ant, which you download separately,
is under Apache 2.0. Downloaded maps are
© OpenStreetMap contributors, under the [ODbL](https://www.openstreetmap.org/copyright). Canadian heights contain
information licensed under the [Open Government Licence – Canada](https://open.canada.ca/en/open-government-licence-canada).
U.S. heights are from the U.S. Geological Survey, and are in the public domain.
