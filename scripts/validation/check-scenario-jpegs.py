"""Fully decode the four JPEGs from a standard simulator run."""

import argparse
from pathlib import Path

from PIL import Image


IMAGES = ("transverse.jpg", "barchan.jpg", "yardangs.jpg", "nabkha.jpg")


def validate(path: Path) -> None:
    with Image.open(path) as image:
        if image.format != "JPEG" or image.size != (256, 256):
            raise ValueError(f"expected a 256×256 JPEG, got {image.format} {image.size}")
        image.verify()
    with Image.open(path) as image:
        image.load()
        if not any(low < high for low, high in image.convert("RGB").getextrema()):
            raise ValueError("image is blank (all pixels have the same color)")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="simulator output directory")
    args = parser.parse_args()
    for filename in IMAGES:
        path = args.directory / filename
        try:
            validate(path)
        except (OSError, ValueError, SyntaxError) as error:
            parser.exit(1, f"{path}: {error}\n")
        print(f"PASS: {filename}: fully decoded nonblank 256×256 JPEG ({path.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
