#!/usr/bin/env python3
"""Build a self-contained browser view of a production wall-graph replay."""

import argparse
import base64
import json
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("graph", type=Path, help="*-visual-graph.jsonl from the wall seam capture probe")
    parser.add_argument("output", type=Path)
    parser.add_argument("--title", default="ALTTP wall solver")
    parser.add_argument("--height-png", type=Path, help="Native 256×224 Height view of the original capture")
    parser.add_argument("--viewport", type=int, nargs=2, metavar=("X", "Y"),
                        help="Room-local pixel origin of the Height view")
    args = parser.parse_args()
    if bool(args.height_png) != bool(args.viewport):
        parser.error("--height-png and --viewport must be supplied together")
    records = {kind: [] for kind in ("node", "contact", "datum", "owner", "floor")}
    with args.graph.open() as stream:
        for line in stream:
            kind, *values = json.loads(line)
            if kind in records:
                records[kind].append(values)
    if not records["node"]:
        parser.error("graph has no wall nodes")
    records["title"] = args.title
    records["viewport"] = args.viewport
    records["image"] = (base64.b64encode(args.height_png.read_bytes()).decode("ascii")
                        if args.height_png else None)
    payload = json.dumps(records, separators=(",", ":")).replace("<", "\\u003c")
    template = Path(__file__).with_name("alttp_wall_graph_view.html").read_text()
    args.output.write_text(template.replace("/* GRAPH DATA */", payload, 1))


if __name__ == "__main__":
    main()
