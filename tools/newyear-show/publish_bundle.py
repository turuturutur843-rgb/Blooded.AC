#!/usr/bin/env python3
"""Copy a freshly built New Year bundle into server/events/newyear and rewrite quest.json.

Usage:  python publish_bundle.py [path/to/quest-1.bundle]
(default: ./out/quest-1.bundle, which NewYearBuild.Build produces for Android/Quest)
"""
import hashlib
import json
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
EVENT = HERE.parents[1] / "server" / "events" / "newyear"


def main():
    source = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE / "out" / "quest-1.bundle"
    if not source.is_file():
        sys.exit(f"Bundle not found: {source}\nBuild it first (see tools/newyear-show/README-NEWYEAR.md).")
    data = source.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    name = f"quest-{digest[:8]}.bundle"
    EVENT.mkdir(parents=True, exist_ok=True)
    for old in EVENT.glob("quest-*.bundle"):
        old.unlink()
    (EVENT / name).write_bytes(data)
    info = {"file": name, "size": len(data), "sha256": digest, "format": 1, "words": "newyear.lrc"}
    (EVENT / "quest.json").write_text(json.dumps(info, separators=(",", ":")), encoding="utf-8")
    print(f"Published {name} ({len(data):,} bytes) to {EVENT}")
    print("Restart is not needed; players download it the next time the event starts.")


if __name__ == "__main__":
    main()
