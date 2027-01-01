#!/usr/bin/env python3
"""Copies the trail maps into the website's folder, ready to deploy.

    python tools/publish_maps.py
    python tools/publish_maps.py --to C:/path/to/Portfolio

The website shows every map in maps/maps.json on its Trail Maps page, so a new map needs nothing else.
"""
import argparse, pathlib, shutil, sys

import gallery


def main():
    ask = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    ask.add_argument("--to", help="the website's folder (default: Portfolio, next to this project)")
    a = ask.parse_args()
    site = pathlib.Path(a.to) if a.to else gallery.MAPS.parent.parent / "Portfolio"
    if not (site / "src" / "app.js").exists():
        sys.exit(f"{site} doesn't look like the website. Say where it is with --to.")
    out = site / "trailmaps"
    (out / "pictures").mkdir(parents=True, exist_ok=True)
    maps = gallery.listed()
    files = ["trail-map.css", "trail-map.js", "maps.json"]
    for m in maps:
        files += [f"{m['slug']}.html", f"pictures/{m['slug']}.svg"]
    changed = 0
    for name in files:
        source, target = gallery.MAPS / name, out / name
        if not target.exists() or target.read_bytes() != source.read_bytes():
            shutil.copyfile(source, target)
            print(f"  {name}")
            changed += 1
    for old in [*out.glob("*.html"), *out.glob("pictures/*.svg")]:
        if old.relative_to(out).as_posix() not in files:
            print(f"  {old.name} isn't in the list of maps any more. Delete it from {out} if you don't want it.")
    print(f"{changed} of {len(files)} files were new or changed.")
    if changed:
        print(f'''To put them online, from {site}:
    git add trailmaps
    git commit -m "Update trail maps"
    git push
    npm run deploy''')


if __name__ == "__main__":
    main()
