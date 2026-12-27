#!/usr/bin/env python3
"""Package SkyrimVRFlightArmor into a clean Mod Organizer 2 ready .zip archive."""

from __future__ import annotations

import argparse
from pathlib import Path
import zipfile


EFFECT_ASSETS = (
    "Meshes/SkyrimVRFlightArmor/Wind.nif",
    "Meshes/SkyrimVRFlightArmor/WindB.nif",
    "Meshes/SkyrimVRFlightArmor/Shockwave.nif",
    "Meshes/SkyrimVRFlightArmor/Impact.nif",
    "Meshes/SkyrimVRFlightArmor/Pressure.nif",
    "Textures/SkyrimVRFlightArmor/White.dds",
    "Textures/SkyrimVRFlightArmor/FlatNormal.dds",
    "Sound/FX/SkyrimVRFlightArmor/Wind.wav",
    "Sound/FX/SkyrimVRFlightArmor/Gust.wav",
    "Sound/FX/SkyrimVRFlightArmor/Boom.wav",
    "Sound/FX/SkyrimVRFlightArmor/Impact.wav",
)

REQUIRED_ENTRIES = {
    "SkyrimVRFlightArmor.esp",
    "SKSE/Plugins/SkyrimVRFlightArmor.dll",
    "SKSE/Plugins/SkyrimVRFlightArmor.ini",
    *EFFECT_ASSETS,
}


def build_mo2_zip(esp_path: Path, dll_path: Path, ini_path: Path, output_zip: Path) -> None:
    data_dir = Path(__file__).resolve().parent.parent / "data"
    files = {
        "SkyrimVRFlightArmor.esp": esp_path,
        "SKSE/Plugins/SkyrimVRFlightArmor.dll": dll_path,
        "SKSE/Plugins/SkyrimVRFlightArmor.ini": ini_path,
        **{asset: data_dir / asset for asset in EFFECT_ASSETS},
    }

    for arcname, src in files.items():
        if not src.is_file():
            raise FileNotFoundError(f"Missing required build output for '{arcname}': {src}")
        if src.stat().st_size == 0:
            raise ValueError(f"Required build output for '{arcname}' is empty: {src}")

    output_zip.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for arcname in sorted(files):
            src = files[arcname]
            zf.write(src, arcname)
            print(f"  + {arcname} ({src.stat().st_size} bytes)")

    with zipfile.ZipFile(output_zip, "r") as zf:
        bad_member = zf.testzip()
        if bad_member is not None:
            raise AssertionError(f"Corrupt ZIP entry: {bad_member}")
        names = set(zf.namelist())
        missing = REQUIRED_ENTRIES - names
        if missing:
            raise AssertionError(f"Missing required MO2 entries: {missing}")

    print(f"Created and verified MO2 archive: {output_zip} ({output_zip.stat().st_size} bytes)")


def main() -> None:
    parser = argparse.ArgumentParser(description="Package Skyrim VR Flight Armor for MO2")
    parser.add_argument("--esp", type=Path, required=True, help="Path to SkyrimVRFlightArmor.esp")
    parser.add_argument("--dll", type=Path, required=True, help="Path to SkyrimVRFlightArmor.dll")
    parser.add_argument("--ini", type=Path, required=True, help="Path to SkyrimVRFlightArmor.ini")
    parser.add_argument("-o", "--output", type=Path, required=True, help="Output .zip path")
    args = parser.parse_args()

    build_mo2_zip(args.esp, args.dll, args.ini, args.output)


if __name__ == "__main__":
    main()
