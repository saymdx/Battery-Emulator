"""Put the web installer page together with the firmware it installs.

  python tools/build_installer.py --esptool <unpacked esptool-js> --out site --source <url of the releases page> \
      [--releases releases.json --images <folder with <tag>/BE_<tag>_<board>.*.bin>]

releases.json is what "gh release list --json tagName,publishedAt,isPrerelease,isDraft" prints. Without
any release the page says that there is no version yet. GitHub Pages serves the result, see
.github/workflows/web-installer.yml.
"""

import argparse
import hashlib
import json
import shutil
from pathlib import Path

PAGE = Path(__file__).resolve().parent.parent / "web_data" / "installer"
BOARDS = ("T-CAN485", "T-2CAN")


def add(image, out):
    folder = out / "firmware"
    folder.mkdir(exist_ok=True)
    shutil.copy(image, folder / image.name)
    return {"file": f"firmware/{image.name}", "sha256": hashlib.sha256(image.read_bytes()).hexdigest()}


def collect(releases, images, out):
    """The releases that have all of their files, newest first."""
    found = []
    for release in sorted(releases, key=lambda r: r["publishedAt"] or "", reverse=True):
        tag = release["tagName"]
        files = {b: {k: images / tag / f"BE_{tag}_{b}.{k}.bin" for k in ("factory", "ota")} for b in BOARDS}
        missing = [f.name for kinds in files.values() for f in kinds.values() if not f.is_file()]
        if release["isDraft"] or missing:
            print(f"Leaving out {tag}: {'draft' if release['isDraft'] else 'no ' + ', '.join(missing)}")
            continue
        found.append({
            "tag": tag,
            "date": release["publishedAt"][:10],
            "test": release["isPrerelease"],
            "boards": {b: {k: add(f, out) for k, f in kinds.items()} for b, kinds in files.items()},
        })
    return found


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--esptool", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--source", required=True)
    parser.add_argument("--releases", type=Path)
    parser.add_argument("--images", type=Path)
    args = parser.parse_args()
    if args.releases and not args.images:
        parser.error("--releases needs --images")

    args.out.mkdir(parents=True)
    for name in ("index.html", "installer.js", "flash.js"):
        shutil.copy(PAGE / name, args.out / name)
    shutil.copy(args.esptool / "bundle.js", args.out / "esptool.js")
    shutil.copy(args.esptool / "LICENSE", args.out / "esptool.LICENSE.txt")

    releases = json.loads(args.releases.read_text(encoding="utf-8")) if args.releases else []
    firmware = {"source": args.source, "releases": collect(releases, args.images, args.out)}
    (args.out / "firmware.json").write_text(json.dumps(firmware, indent=1) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
