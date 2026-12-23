"""Put the web installer page together with the firmware it installs.

  python tools/build_installer.py --esptool <unpacked esptool-js> --out site \
      [--tag v13.8.0-lite.1 --date 2026-12-23 --images <folder with BE_<tag>_<board>.*.bin>] [--source <url>]

Without --tag the page says that there is no version yet. GitHub Pages serves the result, see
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
    if not image.is_file():
        raise SystemExit(f"Missing firmware file: {image}")
    folder = out / "firmware"
    folder.mkdir(exist_ok=True)
    shutil.copy(image, folder / image.name)
    return {"file": f"firmware/{image.name}", "sha256": hashlib.sha256(image.read_bytes()).hexdigest()}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--esptool", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--tag")
    parser.add_argument("--date")
    parser.add_argument("--images", type=Path)
    parser.add_argument("--source")
    args = parser.parse_args()
    if args.tag and not (args.date and args.images):
        parser.error("--tag needs --date and --images")

    args.out.mkdir(parents=True)
    for name in ("index.html", "installer.js", "flash.js"):
        shutil.copy(PAGE / name, args.out / name)
    shutil.copy(args.esptool / "bundle.js", args.out / "esptool.js")
    shutil.copy(args.esptool / "LICENSE", args.out / "esptool.LICENSE.txt")

    firmware = {"source": args.source}
    if args.tag:
        firmware["tag"] = args.tag
        firmware["date"] = args.date
        firmware["boards"] = {
            board: {kind: add(args.images / f"BE_{args.tag}_{board}.{kind}.bin", args.out) for kind in ("factory", "ota")}
            for board in BOARDS
        }
    (args.out / "firmware.json").write_text(json.dumps(firmware, indent=1) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
