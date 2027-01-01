#!/usr/bin/env python3
"""Writes tools/sample_map.json: invented trails for trying the display with no download."""
import json, math, pathlib

LAT, LON = 43.0, -80.0
K = math.cos(math.radians(LAT))
nodes, ids, ways = [], {}, []


def node(x, y, tags=None):
    key = (round(x, 1), round(y, 1))
    if key not in ids:
        ids[key] = len(ids) + 1
        nodes.append({"type": "node", "id": ids[key], "lat": LAT + y / 111319.5,
                      "lon": LON + x / 111319.5 / K})
    if tags:
        nodes[ids[key] - 1]["tags"] = tags
    return ids[key]


def trail(name, points, wiggle=0, oneway=False, features=()):
    """A curvy line through `points`; features are (fraction of the way, tags)."""
    line = [points[0]]
    for a, b in zip(points, points[1:]):
        size = math.dist(a, b)
        steps = max(2, int(size / 12))
        nx, ny = -(b[1] - a[1]) / size, (b[0] - a[0]) / size
        for i in range(1, steps + 1):
            t = i / steps
            w = wiggle * math.sin(t * math.pi * max(1, round(size / 90))) if i < steps else 0
            line.append((a[0] + t * (b[0] - a[0]) + nx * w, a[1] + t * (b[1] - a[1]) + ny * w))
    refs = [node(*p) for p in line]
    for t, tags in features:
        node(*line[int(t * (len(line) - 1))], tags)
    ways.append({"type": "way", "id": 1000 + len(ways), "nodes": refs,
                 "tags": {"highway": "path", "name": name, **({"oneway": "yes"} if oneway else {})}})


A, B, C, D, E, F = (0, 0), (180, 260), (-160, 330), (60, 560), (330, 520), (-320, 80)
trail("Sample Climb", [A, B, D], 14, features=[(.35, {"obstacle": "rock_garden"})])
trail("Pine Loop", [B, E, D], 18, True, [(.5, {"obstacle": "log_pile"}), (.8, {"barrier": "gate"})])
trail("Long Way Round", [A, F, C, D], 20, True, [(.3, {"obstacle": "bridge"}), (.6, {"obstacle": "drop"})])
trail("Shortcut", [C, B], 8)
trail("Hydro Line", [F, (-150, 150), A], 3)
trail("Exit Trail", [E, (420, 300), (300, 40), A], 12, True)
out = pathlib.Path(__file__).with_name("sample_map.json")
out.write_text(json.dumps({"elements": nodes + ways}), encoding="utf-8")
