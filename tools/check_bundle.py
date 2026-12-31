"""Check a local BabyBox 0.2 development bundle. Does not verify authorship or install it."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
from zipfile import ZipFile

from install_guide import LAYOUT as PARTITIONS

LAYOUT = {
    "partition-table.bin": ("partition_table", 0x8000, 0x1000),
    "ota_0.bin": ("application", 0x210000, 0x470000),
    "ui_apps.bin": ("data", 0xf00000, 0x100000),
    "model.bin": ("data", 0x680000, 0x300000),
    "library.bin": ("data", 0x980000, 0x380000),
}


def check_entry(archive, entry, name, index, version):
    kind, offset, capacity = LAYOUT[name]
    size = archive.getinfo(name).file_size
    if not 0 < size <= capacity:
        raise ValueError(f"Invalid size for {name}")
    payload = archive.read(name)
    fingerprint = sha256(payload).hexdigest()
    if entry != dict(file=name, id=index, kind=kind, target_offset=offset, size=size, sha256=fingerprint):
        raise ValueError(f"Invalid target or payload for {name}")
    if kind == 'partition_table' and fingerprint != PARTITIONS:
        raise ValueError("Unexpected partition layout")
    if kind == 'application':
        app = payload[80:112].split(b'\0')[0]
        label = payload[48:80].split(b'\0')[0]
        if app != b'babybox' or label != version.encode('ascii'):
            raise ValueError("Firmware version mismatch")
    return capacity - size


def validate(path, version):
    with ZipFile(path) as z:
        if sorted(z.namelist()) != sorted(["manifest.json", *LAYOUT]):
            raise ValueError("Expected only application, table, UI, model, library and manifest")
        if z.getinfo("manifest.json").file_size > 16384:
            raise ValueError("Manifest too large")
        m = json.loads(z.read("manifest.json"))
        if (not isinstance(m, dict) or m.get("target_layout_sha256") != PARTITIONS or
                m.get("schema") != "esp-iris-system-update/0.2" or m.get("release") != version or
                m.get("target") != dict(chip_id=32,flash_size=16777216) or
                m.get("minimum_recovery_version") != "0.2.0" or
                not isinstance(m.get("components"), list) or len(m["components"]) != len(LAYOUT)):
            raise ValueError("Wrong target or incomplete update")
        return {name: check_entry(z,m["components"][i-1],name,i,version)
                for i,name in enumerate(LAYOUT,1)}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle",type=Path)
    parser.add_argument("--version",required=True)
    args = parser.parse_args()
    for filename, free in validate(args.bundle,args.version).items():
        print(f"{filename:<22} {free:>8,} B available")
    print(sha256(args.bundle.read_bytes()).hexdigest(), args.bundle.name)
