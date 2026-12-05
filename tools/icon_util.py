#!/usr/bin/env python3
"""Asphalt 6 icon builder (from APK icon_big.png) and PE checksum helper."""
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent


def build_clean_icon(ico_path: Path) -> None:
    """Generate a multi-size Windows icon from the shipped Asphalt 6 icon_big.png."""
    ico_path.parent.mkdir(parents=True, exist_ok=True)
    src_png = ROOT / "analysis" / "apk_extract" / "res" / "drawable" / "icon_big.png"
    if src_png.exists():
        img = Image.open(src_png).convert("RGBA")
        # Normalize to crisp 256x256 square before saving multi-resolution ICO frames
        if img.size != (256, 256):
            img = img.resize((256, 256), Image.LANCZOS)
        img.save(ico_path, format="ICO", sizes=[(16, 16), (32, 32), (48, 48), (64, 64), (256, 256)])
        return

    size = 256
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    draw.rounded_rectangle(
        [16, 16, 240, 240], radius=44,
        fill=(18, 28, 44, 255), outline=(224, 52, 168, 255), width=8,
    )
    draw.rounded_rectangle([32, 32, 224, 224], radius=32, fill=(24, 38, 60, 255))
    draw.text((88, 72), "6", fill=(245, 72, 196, 255))
    img.save(ico_path, format="ICO", sizes=[(16, 16), (32, 32), (48, 48), (64, 64), (256, 256)])


def apply_pe_checksum(exe_path: Path, os_major: int = 0) -> None:
    """Write an accurate PE optional header checksum (and optional OS version) in place."""
    import pefile

    pe = pefile.PE(str(exe_path))
    if os_major > 0:
        pe.OPTIONAL_HEADER.MajorOperatingSystemVersion = os_major
        pe.OPTIONAL_HEADER.MinorOperatingSystemVersion = 0
    pe.OPTIONAL_HEADER.CheckSum = pe.generate_checksum()
    data = pe.write()
    pe.close()
    exe_path.write_bytes(data)
