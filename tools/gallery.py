"""Keeps track of the maps in the maps folder: the list, a small picture of each one, and index.html.

The list is in maps.json for the website and maps.js for the page, which can't read .json files on your computer."""
import html, json, math, pathlib, re

MAPS = pathlib.Path(__file__).resolve().parent.parent / "maps"
SITE = "https://brentmarshall.tech/experiments/trailmaps"  # where publish_maps.py puts them
WIDE, TALL = 640, 400  # the pictures' shape


def listed():
    path = MAPS / "maps.json"
    return json.loads(path.read_text(encoding="utf-8")) if path.exists() else []


def colours():
    """The pastel trail colours and background, from the shared style file."""
    css = (MAPS / "trail-map.css").read_text(encoding="utf-8")
    find = lambda name, other: (re.search(rf"--{name}:\s*(#[0-9a-fA-F]{{3,8}})", css) or [0, other])[1]
    return [find(f"trail-{i}", "#cccccc") for i in range(1, 9)], find("bg", "#212226"), find("line", "#45484f")


def picture(names, edges):
    """The trails' real shapes as a small SVG."""
    paint, back, faint = colours()
    # Frame the biggest connected network, not the odd trail far away from it
    up = {}

    def root(n):
        while up.setdefault(n, n) != n:
            up[n] = up[up[n]]
            n = up[n]
        return n

    for e in edges:
        up[root(e["from"])] = root(e["to"])
    size = {}
    for e in edges:
        size[root(e["from"])] = size.get(root(e["from"]), 0) + (e["length"] if e["name"] else 0)
    main = max(size, key=size.get)
    points = ([p for e in edges if e["name"] and root(e["from"]) == main for p in e["line"]]
              or [p for e in edges for p in e["line"]])
    squash = math.cos(math.radians(points[0][0]))
    xs, ys = [p[1] * squash for p in points], [-p[0] for p in points]
    scale = min((WIDE - 60) / max(1e-9, max(xs) - min(xs)), (TALL - 60) / max(1e-9, max(ys) - min(ys)))
    left = (WIDE - (max(xs) + min(xs)) * scale) / 2
    top = (TALL - (max(ys) + min(ys)) * scale) / 2
    # Neighbouring names in the alphabet rarely meet, so this spreads the colours well enough
    order = {n: i for i, n in enumerate(sorted({e["name"] for e in edges if e["name"]}, key=lambda n: names[n]))}
    lines = {}
    for e in edges:
        line = []
        for lat, lon in e["line"]:
            p = (round(lon * squash * scale + left, 1), round(-lat * scale + top, 1))
            if not line or math.dist(p, line[-1]) > 1.2:
                line.append(p)
        if len(line) > 1:
            colour = paint[order[e["name"]] % len(paint)] if e["name"] else faint
            lines.setdefault(colour, []).append("M" + "L".join(f"{x:g} {y:g}" for x, y in line))
    thin = 1.6 if len(order) > 200 else 2.6
    paths = "".join(f'<path d="{"".join(d)}" stroke="{c}"{"" if c != faint else f" stroke-width={chr(34)}{thin / 2:g}{chr(34)}"}/>'
                    for c, d in sorted(lines.items(), key=lambda i: i[0] != faint))
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {WIDE} {TALL}"><rect width="{WIDE}" height="{TALL}" '
            f'fill="{back}"/><g fill="none" stroke-width="{thin}" stroke-linecap="round" stroke-linejoin="round">{paths}</g></svg>\n')


def add(slug, title, roads, names, edges, land):
    """Adds a map to the list, or updates it."""
    (MAPS / "pictures").mkdir(parents=True, exist_ok=True)
    (MAPS / "pictures" / f"{slug}.svg").write_text(picture(names, edges), encoding="utf-8", newline="\n")
    used = {e["name"] for e in edges if e["name"]}
    entry = {"slug": slug, "title": title, "roads": bool(roads), "trails": len(used),
             "km": round(sum(e["length"] for e in edges) / 1000, 1)}
    if land:
        entry.update(low=land["low"], high=land["high"])
    maps = [m for m in listed() if m["slug"] != slug and (MAPS / "data" / f"{m['slug']}.js").exists()] + [entry]
    maps.sort(key=lambda m: m["title"].lower())
    (MAPS / "maps.json").write_text(json.dumps(maps, indent=2, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
    (MAPS / "maps.js").write_text("TRAIL_MAPS=" + json.dumps([{"slug": m["slug"], "title": m["title"]} for m in maps],
                                  ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
    write_index(maps)


def write_index(maps):
    cards = "\n".join(
        f'<li><a href="map.html?map={m["slug"]}"><img src="pictures/{m["slug"]}.svg" alt="" width="{WIDE}" height="{TALL}">'
        f'<b>{html.escape(m["title"])}</b><span>{m["trails"]} named {"roads" if m["roads"] else "trails"}, {m["km"]:g} km</span></a></li>'
        for m in maps)
    (MAPS / "index.html").write_text(f'''<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Trail maps</title>
<link href="https://fonts.googleapis.com/css2?family=Barlow+Condensed:wght@500;600&family=Barlow:wght@400;500&display=swap" rel="stylesheet">
<link href="trail-map.css" rel="stylesheet">
</head><body class="gallery">
<h1>Trail maps</h1>
<ul>
{cards}
</ul>
<p>Map data © <a href="https://www.openstreetmap.org/copyright">OpenStreetMap contributors</a>. Unofficial maps. Follow posted signs and closures.</p>
<p><a href="https://brentmarshall.tech">Brent Marshall</a></p>
</body></html>
''', encoding="utf-8", newline="\n")
