#!/usr/bin/env python3
"""Downloads trails or roads from OpenStreetMap and writes main/map_data.c.

    python tools/make_map.py --hydrocut
    python tools/make_map.py --hilton-falls --page-only
    python tools/make_map.py --place "Kelso Conservation Area" --page-only --heights --terrain
    python tools/make_map.py --bbox 43.40 -80.60 43.45 -80.55 --title "My trails"
    python tools/make_map.py --roads --bbox 43.44 -80.54 43.48 -80.48 --title "Kitchener"
    python tools/make_map.py --hydrocut --heights --terrain

Needs only Python 3.8, plus rasterio and contourpy for --heights and --terrain. Map data (c) OpenStreetMap contributors, ODbL.
"""
import argparse, collections, csv, heapq, html, json, math, pathlib, re, subprocess, sys, time, unicodedata
import urllib.parse, urllib.request

import gallery, heights, terrain, tube

HERE = pathlib.Path(__file__).resolve().parent
SERVER = "https://overpass-api.de/api/interpreter"
PLACES = "https://nominatim.openstreetmap.org/search"
LARGEST = 30000  # metres across; more than that is probably the wrong place
HYDROCUT = (43.403, -80.612, 43.448, -80.545)  # south, west, north, east
HILTON_FALLS = (43.497, -80.015, 43.548, -79.952)
TRAILS = "path|track|cycleway|bridleway|footway"
ROADS = ("trunk|primary|secondary|tertiary|unclassified|residential|living_street|"
         "trunk_link|primary_link|secondary_link|tertiary_link")
MAJOR = {"trunk", "primary", "secondary", "tertiary"}
MAX_WARN_FROM_TRAIL = 25  # metres


def ask_server(request, patience):
    """Downloads JSON. The free servers are often busy for a moment, so it tries three times."""
    for wait in (10, 30, 0):
        try:
            with urllib.request.urlopen(request, timeout=patience) as reply:
                return json.load(reply)
        except (OSError, ValueError) as err:
            if not wait:
                raise OSError(err) from err
            print(f"  No luck ({err}). Trying again in {wait} seconds...", flush=True)
            time.sleep(wait)


def fetch(box, roads):
    area = ",".join(str(v) for v in box)
    query = (f'[out:json][timeout:90];way["highway"~"^({ROADS if roads else TRAILS})$"]({area});'
             "out body;>;out body qt;")
    request = urllib.request.Request(SERVER, urllib.parse.urlencode({"data": query}).encode(),
                                     {"User-Agent": "BikeComputer make_map.py"})
    return ask_server(request, 120)


def find_place(name, match, wider):
    """Looks a place up by name. Returns the area to download."""
    ask = urllib.parse.urlencode({"q": name, "format": "jsonv2", "limit": 6})
    request = urllib.request.Request(f"{PLACES}?{ask}", headers={"User-Agent": "BikeComputer make_map.py"})
    found = ask_server(request, 60)
    if not found:
        sys.exit(f"OpenStreetMap has nothing called '{name}'. Try a shorter name, add the town or province, "
                 "or use --bbox.")
    spots = []
    for i, place in enumerate(found, 1):
        south, north, west, east = (float(v) for v in place["boundingbox"])
        high, wide = metres((south, west), (north, west)), metres((south, west), (south, east))
        spots.append((south, west, north, east, high, wide))
        size = f"{wide / 1000:.1f} x {high / 1000:.1f} km" if max(high, wide) > 300 else "a single spot"
        print(f"  {i}. {place['display_name']} ({place['type'].replace('_', ' ')}, {size})")
    if not 1 <= match <= len(found):
        sys.exit(f"Choose a --match from 1 to {len(found)}.")
    south, west, north, east, high, wide = spots[match - 1]
    if max(high, wide) > LARGEST:
        sys.exit(f"Number {match} is too big to be one trail system. Choose another with --match, or use --bbox.")
    # Trails often run past a park's edge, and a single spot says nothing about its size
    more = lambda size: max(300, (3000 - size) / 2)
    down, across = (more(high) + wider * 1000) / 111319.5, (more(wide) + wider * 1000) / 111319.5 / math.cos(math.radians(south))
    print(f"Using number {match}. If that's the wrong one, add --match and its number. "
          "If trails are cut off, add --wider 2 for 2 km more on every side.")
    if max(high, wide) + 2000 * wider > 12000:
        print("That's a big area, so this may take a while and the page may be slow. A park's name gives a smaller one.")
    return (south - down, west - across, north + down, east + across)


def plain(text):
    """The screen's font only has ASCII."""
    text = text.replace("\u2019", "'").replace("\u2013", "-").replace("\u2014", "-")
    text = unicodedata.normalize("NFKD", text).encode("ascii", "ignore").decode()
    return " ".join(text.split())


def tidy(text):
    """The same, but keeping accents, for the web page. Some mappers put symbols like a blue square in names."""
    for curly, flat in (("\u2019", "'"), ("\u2018", "'"), ("\u2013", "-"), ("\u2014", "-")):
        text = text.replace(curly, flat)
    text = unicodedata.normalize("NFC", text)
    text = "".join(c for c in text if ord(c) < 128 or unicodedata.category(c)[0] in "LMNPZ")
    return " ".join(re.sub("[\ufe00-\ufe0f\u20e3]", "", text).split())


def metres(a, b):
    k = 111319.5
    return math.hypot((b[0] - a[0]) * k, (b[1] - a[1]) * k * math.cos(math.radians(a[0])))


def wanted(tags, roads):
    if tags.get("area") == "yes":
        return False
    if roads:
        return tags.get("bicycle") != "no" and tags.get("access") not in ("no", "private")
    if tags.get("footway") in ("sidewalk", "crossing"):
        return False
    # Hiking-only paths stay out, unless they're marked for bikes.
    return tags.get("bicycle") != "no" and tags.get("access") != "no"


def oneway(tags):
    """1 along the way as drawn, -1 against it, 0 both."""
    value = tags.get("oneway:bicycle") or tags.get("oneway", "")
    if tags.get("junction") in ("roundabout", "circular") and not value:
        value = "yes"
    return {"yes": 1, "true": 1, "1": 1, "-1": -1, "reverse": -1}.get(value, 0)


def difficulty(tags):
    """0 easiest, 1 green, 2 blue, 3 black, 4 double black, or None if nobody has rated it.

    Uses the trail-sign rating if there is one, otherwise the technical scale, which runs 0 to 6.
    """
    for key in ("mtb:scale:imba", "mtb:scale"):
        value = tags.get(key, "").strip()
        if value[:1].isdigit():
            return min(int(value[0]), 4)
    return None


def warning(tags):
    """What to call something worth warning about, or None."""
    if tags.get("railway") in ("level_crossing", "crossing"):
        return "Railway crossing"
    if tags.get("highway") == "stop":
        return "Stop sign"
    if tags.get("highway") == "traffic_signals":
        return "Traffic lights"
    if tags.get("hazard"):
        return tags["hazard"].replace("_", " ").capitalize()
    if tags.get("obstacle"):
        return tags["obstacle"].replace("_", " ").capitalize()
    if tags.get("ford") not in (None, "no"):
        return "Ford"
    if tags.get("traffic_calming"):
        return "Speed bump"
    barrier = tags.get("barrier")
    if barrier and barrier not in ("kerb", "entrance", "no"):
        return barrier.replace("_", " ").capitalize()
    return None


def simplify(points, tolerance=1.5):
    """Drops points that the line passes within `tolerance` metres of."""
    if len(points) < 3:
        return points
    keep, stack = {0, len(points) - 1}, [(0, len(points) - 1)]
    while stack:
        a, b = stack.pop()
        k = math.cos(math.radians(points[a][0]))
        flat = [((p[1] - points[a][1]) * k * 111319.5, (p[0] - points[a][0]) * 111319.5)
                for p in points[a:b + 1]]
        ex, ey = flat[-1]
        size, worst, at = ex * ex + ey * ey, 0, None
        for i, (x, y) in enumerate(flat[1:-1], 1):
            t = max(0, min(1, (x * ex + y * ey) / size)) if size else 0
            d = math.hypot(x - t * ex, y - t * ey)
            if d > worst:
                worst, at = d, a + i
        if at is not None and worst > tolerance:
            keep.add(at)
            stack += [(a, at), (at, b)]
    return [points[i] for i in sorted(keep)]


def nearest_on(points, spot):
    """Distance from a line, and how far along it."""
    best, along = (1e9, 0), 0
    k = math.cos(math.radians(spot[0]))
    for a, b in zip(points, points[1:]):
        ax, ay = (a[1] - spot[1]) * k * 111319.5, (a[0] - spot[0]) * 111319.5
        dx, dy = (b[1] - a[1]) * k * 111319.5, (b[0] - a[0]) * 111319.5
        size = dx * dx + dy * dy
        t = max(0, min(1, -(ax * dx + ay * dy) / size)) if size else 0
        best = min(best, (math.hypot(ax + t * dx, ay + t * dy), along + t * math.sqrt(size)))
        along += math.sqrt(size)
    return best


def drop_scraps(ways):
    """Leaves out networks where nothing has a name, such as paths across a park."""
    parent = {}

    def root(x):
        parent.setdefault(x, x)
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    for way in ways:
        for r in way["nodes"]:
            parent[root(r)] = root(way["nodes"][0])
    named = {root(w["nodes"][0]) for w in ways if w.get("tags", {}).get("name")}
    return [w for w in ways if root(w["nodes"][0]) in named]


def place_segment(edges, start, end):
    """Finds the ride between two spots. Returns its edge, direction, start and length, or None."""
    def near(spot):
        found = [(*nearest_on(e["line"], spot), i) for i, e in enumerate(edges)]
        return [f for f in found if f[0] <= MAX_WARN_FROM_TRAIL]

    leaving = collections.defaultdict(list)
    for i, e in enumerate(edges):
        leaving[e["from"]].append((i, e["to"]))
        if not e["oneway"]:
            leaving[e["to"]].append((i, e["from"]))
    ends, best = near(end), None
    for off, at, i in near(start):
        for back in (0, 1):
            e = edges[i]
            if back and e["oneway"]:
                continue
            # A poor fit counts against a route, in case the start is by a junction.
            costs = [(off * 3 + off_end * 3 + (at - at_end if back else at_end - at))
                     for off_end, at_end, j in ends if j == i and (at_end < at if back else at_end > at)]
            queue, done = [(off * 3 + (at if back else e["length"] - at), e["from" if back else "to"])], set()
            while queue:
                gone, node = heapq.heappop(queue)
                if node in done or gone > 60000:
                    continue
                done.add(node)
                for off_end, at_end, j in ends:
                    if edges[j]["from"] == node:
                        costs.append(gone + at_end + off_end * 3)
                    if edges[j]["to"] == node and not edges[j]["oneway"]:
                        costs.append(gone + edges[j]["length"] - at_end + off_end * 3)
                for j, other in leaving[node]:
                    if other not in done:
                        heapq.heappush(queue, (gone + edges[j]["length"], other))
            if costs and (best is None or min(costs) < best[3]):
                best = (i, back, at, min(costs))
    return best


def build(data, roads, extra, segments=(), keep_all=False):
    spots, node_tags, ways = {}, {}, []
    for item in data["elements"]:
        if item["type"] == "node":
            spots[item["id"]] = (item["lat"], item["lon"])
            if item.get("tags"):
                node_tags[item["id"]] = item["tags"]
        elif item["type"] == "way" and wanted(item.get("tags", {}), roads):
            ways.append(item)

    if not roads and not keep_all:
        ways = drop_scraps(ways) or ways

    uses = collections.Counter()
    for way in ways:
        way["refs"] = [r for i, r in enumerate(way["nodes"])
                       if r in spots or sys.exit(f"Way {way['id']} is missing a node")]
        uses.update(way["refs"])
        for end in (way["refs"][0], way["refs"][-1]):
            uses[end] += 1  # an end is always a node of the network

    names, name_ids = [""], {"": 0}

    def name_id(text):
        key, full = plain(text), tidy(text)
        if key not in name_ids:
            name_ids[key] = len(names)
            names.append(full if key else "")
        elif key and full != key:  # some mappers leave the accents out, so keep the one that has them
            names[name_ids[key]] = full
        return name_ids[key]

    nodes, edges, features = {}, [], []
    for way in ways:
        tags, refs = way.get("tags", {}), way["refs"]
        direction = oneway(tags)
        if direction < 0:
            refs = refs[::-1]
        name = name_id(tags.get("name") or (tags.get("ref", "") if roads else ""))
        start = 0
        for i in range(1, len(refs)):
            if uses[refs[i]] < 2:
                continue
            piece, start = refs[start:i + 1], i
            line = simplify([spots[r] for r in piece])
            size = sum(metres(a, b) for a, b in zip(line, line[1:]))
            if size < 0.5:
                continue
            ends = [nodes.setdefault(r, len(nodes)) for r in (piece[0], piece[-1])]
            for r in piece[:-1]:
                label = warning(node_tags.get(r, {}))
                if label:
                    features.append((len(edges), name_id(label), nearest_on(line, spots[r])[1]))
            edges.append({"from": ends[0], "to": ends[1], "name": name, "oneway": abs(direction),
                          "level": difficulty(tags), "major": int(roads and tags.get("highway") in MAJOR),
                          "line": line, "length": size,
                          "span": any(tags.get(t, "no") != "no" for t in ("bridge", "tunnel"))})
    if not edges:
        sys.exit("No trails or roads were found in that area.")

    for lat, lon, label in extra:
        found = min(((*nearest_on(e["line"], (lat, lon)), i) for i, e in enumerate(edges)))
        if found[0] > MAX_WARN_FROM_TRAIL:
            print(f"  Skipped '{label}': {found[0]:.0f} m from the nearest trail")
            continue
        features.append((found[2], name_id(label), found[1]))

    starts = []
    for name, start, end in segments:
        found = place_segment(edges, start, end)
        if not found:
            print(f"  Skipped segment '{name}': no way through from its start to its end on this map")
            continue
        print(f"  Segment '{name}': about {found[3]:.0f} m, on {names[edges[found[0]]['name']] or 'an unnamed one'}")
        starts.append((found[0], name_id(name), found[1], found[2]))
    return names, [spots[r] for r in nodes], edges, sorted(features), sorted(starts)


def tube_lines(edges, nodes, names):
    """The C tables for the bike computer's Tube page, or None if there can't be one."""
    try:
        lines, stops, group_of = tube.layout(edges, nodes)
    except ValueError as err:
        print(f"  No Tube page: {err}")
        return None
    labels = tube.labels(lines, stops, names, tube.widths(HERE.parent / "main" / "font_nav.c"))
    unit = lambda v: round(v * 16)
    level = lambda l: 255 if l.level is None else l.level
    around = [[] for _ in nodes]
    for e in edges:
        around[e["from"]].append(e["name"])
        around[e["to"]].append(e["name"])

    places = [(-1, 0, 0)] * len(edges)
    points, line_rows = [], []
    for n, l in enumerate(lines):
        line_rows.append(f"{{ {len(points)}, {len(l.points)}, {level(l)}, {l.name}, {l.one} }}")
        points += l.points
        total, gone = sum(size for _, _, size in l.parts), 0
        for edge, back, size in l.parts:
            ends = [round(65535 * gone / total), round(65535 * (gone + size) / total)]
            gone += size
            places[edge] = (n, *(ends[::-1] if back else ends))
    stop_rows, kept = [], []
    for x, y, group in stops:
        touching = [(l, end) for l in lines for end in (0, -1) if math.dist(l.points[end], (x, y)) < 1e-6]
        real = any(len(around[i]) != 2 or around[i][0] != around[i][1] for i in group)
        if len(touching) == 1:
            l, end = touching[0]
            to = l.points[1 if end == 0 else -2]
            row = (2, level(l), tube.sign(to[0] - x), tube.sign(to[1] - y))
        elif not real and len(touching) == 2:
            row = (3, 255, 0, 0)  # only a change of difficulty
        else:
            row = (int(len({l.name for l, _ in touching}) > 2), 255, 0, 0)
        for i, e in enumerate(edges):
            if places[i][0] == -1 and e["from"] in group and e["to"] in group:
                places[i] = (-2, len(stop_rows), 0)
        stop_rows.append(f"{{ {unit(x)}, {unit(y)}, {', '.join(map(str, row))} }}")
    # A short piece whose station turned out to be just part of a line: use that spot on the line.
    spot = {}
    for i, e in enumerate(edges):
        if places[i][0] >= 0:
            line, start, end = places[i]
            spot.setdefault(group_of[e["from"]], (line, start, start))
            spot.setdefault(group_of[e["to"]], (line, end, end))
    for i, e in enumerate(edges):
        if places[i][0] == -1 and group_of[e["from"]] == group_of[e["to"]]:
            places[i] = spot.get(group_of[e["from"]], places[i])
    left, top = min(p[0] for p in points), min(p[1] for p in points)
    right, bottom = max(p[0] for p in points), max(p[1] for p in points)
    table = lambda kind, name, rows: [f"static const {kind} {name}[] = {{", *[f"    {r}," for r in rows], "};", ""]
    out = table("tube_point_t", "tube_points", [f"{{{unit(x)},{unit(y)}}}" for x, y in points])
    out += table("tube_line_t", "tube_lines", line_rows)
    out += table("tube_stop_t", "tube_stops", stop_rows)
    out += table("tube_label_t", "tube_labels", [f"{{ {unit(x)}, {unit(y)}, {n} }}" for n, x, y in labels])
    out += table("tube_place_t", "tube_places", [f"{{ {a}, {b}, {c} }}" for a, b, c in places])
    return out + ["static const tube_t tube = {", "    .points = tube_points,", "    .lines = tube_lines,",
                  "    .stops = tube_stops,", "    .labels = tube_labels,", "    .places = tube_places,",
                  f"    .line_count = {len(lines)},", f"    .stop_count = {len(stop_rows)},",
                  f"    .label_count = {len(labels)},", f"    .west = {unit(left)},", f"    .north = {unit(top)},",
                  f"    .east = {unit(right)},", f"    .south = {unit(bottom)},", "};", ""]


def write(path, title, roads, names, nodes, edges, features, segments):
    names = [plain(n) for n in names]
    if max(len(nodes), len(edges), len(names)) > 65535:
        sys.exit("That area is too big. Choose a smaller one.")
    e7 = lambda v: round(v * 1e7)
    text = lambda s: '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("?", "\\?") + '"'
    links = [[] for _ in nodes]
    for i, e in enumerate(edges):
        links[e["from"]].append(i * 2)
        links[e["to"]].append(i * 2 + 1)
    out = ["// Written by tools/make_map.py. Don't edit: run the tool again.",
           "// Map data (c) OpenStreetMap contributors, ODbL: https://www.openstreetmap.org/copyright",
           '#include <stddef.h>', "", '#include "map.h"', "", "static const char *const names[] = {"]
    out += [f"    {text(n)}," for n in names]
    out += ["};", "", "static const map_point_t points[] = {"]
    first = []
    count = 0
    for e in edges:
        first.append(count)
        count += len(e["line"])
        out.append("    " + " ".join(f"{{{e7(a)},{e7(b)}}}," for a, b in e["line"]))
    out += ["};", "", "static const map_node_t nodes[] = {"]
    at = 0
    for spot, l in zip(nodes, links):
        out.append(f"    {{ {{{e7(spot[0])},{e7(spot[1])}}}, {at}, {len(l)} }},")
        at += len(l)
    out += ["};", "", "static const map_link_t links[] = {",
            "    " + ",".join(str(v) for l in links for v in l), "};", "",
            "static const map_edge_t edges[] = {"]
    for e, f in zip(edges, first):
        lats, lons = [e7(p[0]) for p in e["line"]], [e7(p[1]) for p in e["line"]]
        out.append(f"    {{ {e['from']}, {e['to']}, {e['name']}, {e['oneway']}, {e['major']}, {f}, {len(e['line'])}, "
                   f"{round(e['length'] * 10)}, {min(lats)}, {min(lons)}, {max(lats)}, {max(lons)} }},")
    out += ["};", "", "static const map_feature_t features[] = {"]
    out += [f"    {{ {e}, {n}, {round(d * 10)} }}," for e, n, d in features] or ["    { 0 },"]
    out += ["};", "", "static const map_segment_t segments[] = {"]
    out += [f"    {{ {e}, {n}, {b}, {round(d * 10)} }}," for e, n, b, d in segments] or ["    { 0 },"]
    drawn = None if roads else tube_lines(edges, nodes, names)
    out += ["};", ""] + (drawn or [])
    out += ["const map_t map_data = {", f"    .title = {text(plain(title))},",
            f"    .roads = {'true' if roads else 'false'},", "    .names = names,",
            "    .points = points,", "    .nodes = nodes,", "    .edges = edges,",
            "    .links = links,", "    .features = features,", "    .segments = segments,", f"    .tube = {'&tube' if drawn else 'NULL'},", f"    .node_count = {len(nodes)},",
            f"    .edge_count = {len(edges)},", f"    .feature_count = {len(features)},", f"    .segment_count = {len(segments)},", "};", ""]
    path.write_text("\n".join(out), encoding="ascii", newline="\n")
    return count


def write_page(path, slug, title, roads, names, nodes, edges, features, segments, land=None, rough=0, lands=("ca",)):
    """A map to look at in a browser."""
    near = lambda p: [round(p[0], 6), round(p[1], 6)]
    data = {"title": tidy(title), "roads": bool(roads), "names": names, "nodes": [near(n) for n in nodes],
            "edges": [[e["from"], e["to"], e["name"], e["oneway"], round(e["length"], 1),
                       [near(p) for p in e["line"]], e["level"], e.get("heights")] for e in edges],
            "features": features, "segments": segments, "land": land, "rough": round(rough, 2)}
    countries = sorted({*lands, *(land.get("from", ["ca"]) if land else [])})
    if countries != ["ca"]:
        data["from"] = countries
    data = json.dumps(data, separators=(",", ":"))
    if not path:  # one more trail system for maps/map.html
        (gallery.MAPS / "data").mkdir(parents=True, exist_ok=True)
        (gallery.MAPS / "data" / f"{slug}.js").write_text(f"TRAIL_DATA={data}\n", encoding="utf-8", newline="\n")
        gallery.add(slug, tidy(title), roads, names, edges, land)
        return
    # A page that works by itself, with everything inside
    page = (gallery.MAPS / "map.html").read_text(encoding="utf-8")
    css = (gallery.MAPS / "trail-map.css").read_text(encoding="utf-8")
    code = (gallery.MAPS / "trail-map.js").read_text(encoding="utf-8")
    named = {e["name"] for e in edges if e["name"]}
    about = (f"An interactive map of {len(named)} {'roads' if roads else 'trails'} at {tidy(title)}, drawn as a tube map, "
             "a network, ridgelines and more. From OpenStreetMap data.")
    for old, new in (("<title>Trail map</title>", f"<title>{html.escape(tidy(title))} trail map</title>"),
                     ("<!--about-->", f'<meta name="description" content="{html.escape(about)}">'),
                     ('<link href="trail-map.css" rel="stylesheet">', f"<style>\n{css}</style>"),
                     ('<script src="maps.js"></script>',
                      '<script id="data" type="application/json">' + data.replace("<", "\\u003c") + "</script>"),
                     ('<script src="trail-map.js"></script>', f"<script>\n{code}</script>")):
        if old not in page:
            sys.exit(f"maps/map.html has lost its {old} line, which --page needs.")
        page = page.replace(old, new)
    path.write_text(page, encoding="utf-8", newline="\n")


def capitals(place):
    """"charlemont, ma" as "Charlemont, MA". Leaves anything that already has capitals."""
    if place != place.lower():
        return place
    words = re.sub(r"(^|[\s-])(\w)", lambda m: m[1] + m[2].upper(), place)
    return re.sub(r", (\w\w)$", lambda m: ", " + m[1].upper(), words)


def refresh():
    """Makes every map in the maps folder again from its saved download."""
    for m in gallery.listed():
        command = [sys.executable, __file__, "--page-only", "--title", m["title"],
                   "--input", str(HERE / "downloads" / f"{m['slug']}.json")]
        if subprocess.run(command + ["--roads"] * m["roads"], stdout=subprocess.DEVNULL).returncode:
            sys.exit(f"Stopped at {m['title']}.")
        print(f"  {m['title']}")


def main():
    ask = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    ask.add_argument("--hydrocut", action="store_true", help="the Hydrocut, Kitchener")
    ask.add_argument("--hilton-falls", action="store_true", help="Hilton Falls, Milton")
    ask.add_argument("--place", help="look an area up by name, such as a park or conservation area")
    ask.add_argument("--match", type=int, default=1, help="which of the places found to use (default: 1)")
    ask.add_argument("--wider", type=float, default=0, metavar="KM", help="with --place, go this much further on every side")
    ask.add_argument("--bbox", nargs=4, type=float, metavar=("SOUTH", "WEST", "NORTH", "EAST"))
    ask.add_argument("--roads", action="store_true", help="roads instead of trails")
    ask.add_argument("--title")
    ask.add_argument("--input", help="use a saved Overpass JSON file instead of downloading")
    ask.add_argument("--save", help="where to keep the download (default: tools/downloads)")
    ask.add_argument("--page-only", action="store_true",
                     help="only write the browser map, and leave the bike computer's map alone")
    ask.add_argument("--features", default=str(HERE / "features.csv"),
                     help="your own things to look out for: lat,lon,label")
    ask.add_argument("--segments", default=str(HERE / "segments.csv"),
                     help="your own segments: name,start lat,start lon,end lat,end lon")
    ask.add_argument("--keep-all", action="store_true",
                     help="keep separate groups of trails that have no names")
    ask.add_argument("--heights", action="store_true",
                     help="look up how high the ground is along each one (Canada and the United States, needs rasterio).\n"
                     "They're saved, and used again next time without asking")
    ask.add_argument("--terrain", action="store_true",
                     help="put contour lines and shaded hills on the browser map (Canada and the United\n"
                     "States, needs rasterio and contourpy). Saved for next time, like the heights")
    ask.add_argument("--heights-file", help="where to keep them (default: tools/downloads/TITLE-heights.json)")
    ask.add_argument("--output", default=str(HERE.parent / "main" / "map_data.c"))
    ask.add_argument("--page", help="write a browser map that's one file and works by itself, instead of adding\n"
                     "the trails to maps/map.html")
    ask.add_argument("--refresh", action="store_true",
                     help="make all the browser maps again from their saved downloads")
    a = ask.parse_args()
    if a.refresh:
        return refresh()
    box = a.bbox or (HYDROCUT if a.hydrocut else HILTON_FALLS if a.hilton_falls else None)
    if a.place and not box:
        print(f"Looking for '{a.place}'...")
        try:
            box = find_place(a.place, a.match, a.wider)
        except OSError as err:
            sys.exit(f"The search failed ({err}). Try again in a minute.")
        a.title = a.title or capitals(a.place)
        print("  --bbox " + " ".join(f"{v:.4f}" for v in box))
    title = a.title or ("Hydrocut" if a.hydrocut else "Hilton Falls" if a.hilton_falls else "Map")
    slug = re.sub(r"[^a-z0-9]+", "-", plain(title).lower()).strip("-") or "area"
    if not a.input and not box:
        ask.error("choose --place, --hydrocut, --hilton-falls, --bbox or --input")

    if a.input:
        data = json.loads(pathlib.Path(a.input).read_text(encoding="utf-8"))
    else:
        print("Downloading from OpenStreetMap...")
        try:
            data = fetch(box, a.roads)
        except OSError as err:
            sys.exit(f"The download failed ({err}). The server is often busy, so try again in a minute.")
        save = pathlib.Path(a.save or HERE / "downloads" / f"{slug}.json")
        save.parent.mkdir(parents=True, exist_ok=True)
        save.write_text(json.dumps(data), encoding="utf-8")

    extra = []
    if pathlib.Path(a.features).exists():
        with open(a.features, encoding="utf-8-sig", newline="") as f:
            for row in csv.reader(f):
                if row and not row[0].lstrip().startswith("#"):
                    extra.append((float(row[0]), float(row[1]), ",".join(row[2:]).strip()))

    segments = []
    if pathlib.Path(a.segments).exists():
        with open(a.segments, encoding="utf-8-sig", newline="") as f:
            for row in csv.reader(f):
                if row and not row[0].lstrip().startswith("#"):
                    v = [float(x) for x in row[-4:]]
                    segments.append((",".join(row[:-4]).strip(), tuple(v[:2]), tuple(v[2:])))

    names, nodes, edges, features, segments = build(data, a.roads, extra, segments, a.keep_all)
    try:
        known, rough, lands = heights.add(edges, pathlib.Path(a.heights_file or HERE / "downloads" / f"{slug}-heights.json"), a.heights)
    except OSError as err:
        sys.exit(f"Couldn't look up the heights ({err}). Try again in a minute, or leave out --heights.")
    if known or a.heights:
        print(f"  Heights for {known} of {len(edges)} stretches"
              + (f", {100 * rough:.0f}% of the length from a rougher map" if rough > 0.005 else ""))
    try:
        land = terrain.get(edges, HERE / "downloads" / f"{slug}-terrain.json", a.terrain)
    except OSError as err:
        sys.exit(f"Couldn't download the terrain ({err}). Try again in a minute, or leave out --terrain.")
    if land:
        print(f"  Terrain from {land['low']} to {land['high']} m, {len(land['lines'])} contour lines")
    if not a.page_only:
        points = write(pathlib.Path(a.output), title, a.roads, names, nodes, edges, features, segments)
        print(f"Wrote {a.output}: about {(points * 8 + len(edges) * 44 + len(nodes) * 16) / 1024:.0f} KB of flash")
    write_page(pathlib.Path(a.page) if a.page else None, slug, title, a.roads, names, nodes, edges, features, segments, land, rough, lands)

    totals = collections.defaultdict(float)
    for e in edges:
        totals[names[e["name"]] or "(no name)"] += e["length"]
    for name, size in sorted(totals.items()):
        print(f"  {size:7.0f} m  {name}")
    oneways = sum(e["length"] for e in edges if e["oneway"])
    print(f"{title}: {sum(totals.values()) / 1000:.1f} km, {len(edges)} stretches, {len(nodes)} junctions "
          f"and ends, {oneways / 1000:.1f} km one-way, {len(features)} things to look out for")
    print(f"Open {a.page} in a browser to see it" if a.page else
          f"Open {gallery.MAPS / 'index.html'} in a browser and choose {title}")


if __name__ == "__main__":
    main()
