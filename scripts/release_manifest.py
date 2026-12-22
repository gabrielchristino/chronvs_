"""Writes the release manifest of a Chronvs firmware image (docs/ota.md).

python scripts/release_manifest.py FIRMWARE.bin OUT.json [--expect-version vX.Y.Z]

Checks that the file is an ESP32-C3 application image, reads the version
(git describe of the build) from esp_app_desc_t and records size and SHA-256,
which the Gadgetbridge Chronvs fork checks before sending the image.
"""
import argparse
import hashlib
import json
import struct
import sys

parser = argparse.ArgumentParser()
parser.add_argument("firmware")
parser.add_argument("out")
parser.add_argument("--expect-version")
args = parser.parse_args()

image = open(args.firmware, "rb").read()
if len(image) < 256 or image[0] != 0xE9 or struct.unpack_from("<H", image, 12)[0] != 5:
    sys.exit("not an ESP32-C3 application image")
if struct.unpack_from("<I", image, 32)[0] != 0xABCD5432:
    sys.exit("no esp_app_desc_t")


def text(offset, size):
    return image[32 + offset:32 + offset + size].split(b"\0")[0].decode("ascii")


manifest = {
    "version": text(16, 32),
    "project": text(48, 32),
    "time": text(80, 16),
    "date": text(96, 16),
    "size": len(image),
    "sha256": hashlib.sha256(image).hexdigest(),
    "asset": "chronvs-firmware.bin",
}
if args.expect_version and manifest["version"] != args.expect_version:
    sys.exit(f"image version {manifest['version']} is not {args.expect_version}")
json.dump(manifest, open(args.out, "w"), indent=2)
print(json.dumps(manifest, indent=2))
