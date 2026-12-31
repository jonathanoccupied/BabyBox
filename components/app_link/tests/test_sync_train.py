"""Produce real local /sync responses for the C cache regression."""
import json
from pathlib import Path
import subprocess
import sys

PROJECT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(PROJECT / "tools/studio"))
from catalog import Catalog


def run(binary, scratch):
    catalog = Catalog(Path(scratch) / "catalog")
    entry = catalog.add(PROJECT / "tools/library/fixtures/train.mp4", "小火车旅行", "蒸汽机车 过山洞")
    snapshot = catalog.sync_snapshot(fast=True)
    item, = snapshot
    assert item["id"] == entry["id"] and item["kind"] == 2
    path = catalog.sync_asset(item["id"], item["asset"],fast=True)
    with path.open("rb") as media:
        assert int.from_bytes(media.read(4),"little")>>31
    assert path.stat().st_size == item["bytes"] > 0
    route = f'/sync/{item["id"]}/{item["asset"]}'

    # Match the parent editor's publication toggle without deleting the original.
    catalog.update(item["id"], item["name"], item["tags"], enabled=False)
    paused = catalog.sync_snapshot()
    assert paused == []
    try:
        catalog.sync_asset(item["id"], item["asset"])
    except KeyError:
        pass
    else:
        raise AssertionError("A paused train must be absent from sync")

    subprocess.run([binary, json.dumps(snapshot, ensure_ascii=False), route,
                    str(path), json.dumps(paused, ensure_ascii=False)], check=True)


if __name__ == "__main__":
    run(*sys.argv[1:])
