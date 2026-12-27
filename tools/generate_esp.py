#!/usr/bin/env python3
"""Generate a clean Form 44 ESL-flagged Skyrim SE/VR plugin (.esp) for Skyrim VR Flight Armor.

The generated plugin defines three invisible clothing items on Biped Slot 60
(kModMisc2, bit 30 = 0x40000000):
  - 0x000800 (SVRFlightVR):   "Flight VR"    (1x flight speed)
  - 0x000801 (SVRFlightVRx2): "Flight VR x2" (2x flight speed)
  - 0x000802 (SVRFlightVRx5): "Flight VR x5" (5x flight speed, 8x sprint)

The ESP also provides x5 audio and a visual explosion template. It contains no
Papyrus scripts, quests, or magic effects.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
from pathlib import Path
import struct
from typing import Iterable

PLUGIN_VERSION = 1.70
FORM_VERSION = 44  # Skyrim SE / VR Form Version 44

# TES4 record flags
TES4_FLAG_ESL = 0x00000200  # Light plugin (ESL-flagged ESP; works with or without VR ESL Support)

# Biped Slot 60 = kModMisc2 (1 << 30), unused by vanilla gear, rings, cloaks, and VRIK
BIPED_SLOT_60_MISC2 = 1 << 30
ARMOR_TYPE_CLOTHING = 2

# Verified vanilla Skyrim.esm FormIDs
FORMID_DEFAULT_RACE = 0x00000019
FORMID_KW_ARMOR_JEWELRY = 0x0006BBE9
FORMID_KW_MAGIC_DISALLOW_ENCHANTING = 0x000C27BD

# Verified vanilla Skyrim.esm ring inventory/ground mesh
VANILLA_RING_WORLD_MODEL = r"Armor\AmuletsandRings\GoldRingGO.nif"


# Master index 0x00 is Skyrim.esm; new local records in this plugin use master index 0x01.
LOCAL_MASTER_PREFIX = 1 << 24


@dataclass(frozen=True)
class ArmorSpec:
    local_form_id: int
    editor_id: str
    full_name: str
    description: str
    world_model: str = VANILLA_RING_WORLD_MODEL
    biped_slot_mask: int = BIPED_SLOT_60_MISC2
    armor_type: int = ARMOR_TYPE_CLOTHING
    value: int = 0
    weight: float = 0.0
    armor_rating: int = 0

    @property
    def disk_form_id(self) -> int:
        return LOCAL_MASTER_PREFIX | self.local_form_id


FLIGHT_ITEMS: tuple[ArmorSpec, ...] = (
    ArmorSpec(
        local_form_id=0x000800,
        editor_id="SVRFlightVR",
        full_name="Flight VR",
        description=(
            "Equip to fly smoothly where you look in VR. Release the movement stick "
            "to hover in place. Crouch to slow down; sprint to boost speed."
        ),
    ),
    ArmorSpec(
        local_form_id=0x000801,
        editor_id="SVRFlightVRx2",
        full_name="Flight VR x2",
        description=(
            "Equip to fly at 2x speed where you look in VR. Release the movement stick "
            "to hover in place. Crouch to slow down; sprint to boost speed."
        ),
    ),
    ArmorSpec(
        local_form_id=0x000802,
        editor_id="SVRFlightVRx5",
        full_name="Flight VR x5",
        description=(
            "Equip to fly at 5x speed with rushing wind. Crouch to slow down "
            "or sprint to break into an 8x boost with a sonic boom."
        ),
    ),
)

SOUND_OUTPUT_ID = LOCAL_MASTER_PREFIX | 0x803
EXPLOSION_ID = LOCAL_MASTER_PREFIX | 0x808
SPATIAL_OUTPUT_ID = LOCAL_MASTER_PREFIX | 0x809
FLIGHT_SOUNDS = (
    (LOCAL_MASTER_PREFIX | 0x804, "Wind"),
    (LOCAL_MASTER_PREFIX | 0x805, "Gust"),
    (LOCAL_MASTER_PREFIX | 0x806, "Boom"),
    (LOCAL_MASTER_PREFIX | 0x807, "Impact"),
)


def encode_zstring(text: str) -> bytes:
    return text.encode("utf-8") + b"\x00"


def pack_subrecord(sig: bytes, payload: bytes) -> bytes:
    if len(sig) != 4:
        raise ValueError(f"Subrecord signature must be 4 bytes, got {sig!r}")
    if len(payload) > 0xFFFF:
        raise ValueError(f"Subrecord {sig!r} payload exceeds uint16 max: {len(payload)}")
    return sig + struct.pack("<H", len(payload)) + payload


def pack_record(
    sig: bytes,
    subrecords: Iterable[bytes],
    *,
    flags: int = 0,
    form_id: int = 0,
    form_version: int = FORM_VERSION,
) -> bytes:
    if len(sig) != 4:
        raise ValueError(f"Record signature must be 4 bytes, got {sig!r}")
    body = b"".join(subrecords)
    # TES5/SSE 24-byte record header:
    # char[4] type, uint32 dataSize, uint32 flags, uint32 id,
    # uint16 timestamp, uint16 vcInfo, uint16 formVersion, uint16 unknown
    header = struct.pack(
        "<4sIIIHHHH",
        sig,
        len(body),
        flags,
        form_id,
        0,  # timestamp
        0,  # version control info
        form_version,
        0,  # internal unknown
    )
    return header + body


def pack_top_grup(label: bytes, records: Iterable[bytes]) -> bytes:
    if len(label) != 4:
        raise ValueError(f"GRUP label must be 4 bytes, got {label!r}")
    body = b"".join(records)
    total_size = 24 + len(body)
    # TES5/SSE 24-byte GRUP header:
    # char[4] 'GRUP', uint32 groupSize (including 24-byte header),
    # char[4] label, int32 groupType (0 = Top), uint16 timestamp,
    # uint16 vcInfo, uint32 unknown
    header = struct.pack("<4sI4siHHI", b"GRUP", total_size, label, 0, 0, 0, 0)
    return header + body


def build_tes4_header(num_records: int, next_object_id: int) -> bytes:
    # HEDR: float version (1.70), int32 numRecords (includes GRUP headers), uint32 nextObjectId
    hedr = pack_subrecord(
        b"HEDR",
        struct.pack("<fiI", PLUGIN_VERSION, num_records, next_object_id),
    )
    cnam = pack_subrecord(b"CNAM", encode_zstring("SkyrimVRFlightArmor"))
    snam = pack_subrecord(
        b"SNAM",
        encode_zstring(
            "Smooth VR HMD-directed flight armor items (Flight VR, Flight VR x2 and Flight VR x5) "
            "using native SKSEVR physics with no invisible floor."
        ),
    )
    mast = pack_subrecord(b"MAST", encode_zstring("Skyrim.esm"))
    data = pack_subrecord(b"DATA", struct.pack("<Q", 0))
    return pack_record(
        b"TES4",
        [hedr, cnam, snam, mast, data],
        flags=TES4_FLAG_ESL,
        form_id=0,
    )


def build_armo_record(spec: ArmorSpec) -> bytes:
    # Strict MreArmo subrecord ordering (verified against Wrye Bash / xEdit / CK Form 44):
    # EDID -> OBND -> FULL -> MOD2 -> BOD2 -> RNAM -> KSIZ -> KWDA -> DESC -> DATA -> DNAM
    keywords = (FORMID_KW_ARMOR_JEWELRY, FORMID_KW_MAGIC_DISALLOW_ENCHANTING)

    subrecords = [
        pack_subrecord(b"EDID", encode_zstring(spec.editor_id)),
        pack_subrecord(b"OBND", struct.pack("<6h", -5, -5, -5, 5, 5, 5)),
        pack_subrecord(b"FULL", encode_zstring(spec.full_name)),
        pack_subrecord(b"MOD2", encode_zstring(spec.world_model)),
        pack_subrecord(b"BOD2", struct.pack("<II", spec.biped_slot_mask, spec.armor_type)),
        pack_subrecord(b"RNAM", struct.pack("<I", FORMID_DEFAULT_RACE)),
        pack_subrecord(b"KSIZ", struct.pack("<I", len(keywords))),
        pack_subrecord(b"KWDA", struct.pack(f"<{len(keywords)}I", *keywords)),
        pack_subrecord(b"DESC", encode_zstring(spec.description)),
        pack_subrecord(b"DATA", struct.pack("<if", spec.value, spec.weight)),
        pack_subrecord(b"DNAM", struct.pack("<i", spec.armor_rating)),
    ]
    return pack_record(b"ARMO", subrecords, flags=0, form_id=spec.disk_form_id)


def build_explosion() -> bytes:
    # EXPL DATA (TES5 Form 44). The DLL supplies the loaded Fireball model and
    # light. Zero native damage and force keep the filtered damage pass in charge.
    flags = (1 << 1) | (1 << 6) | (1 << 8)  # World orientation, no IMAD or vibration
    return pack_record(
        b"EXPL",
        [
            pack_subrecord(b"EDID", encode_zstring("SVRFlightImpactExplosion")),
            pack_subrecord(b"OBND", struct.pack("<6h", -1, -1, -1, 1, 1, 1)),
            pack_subrecord(b"DATA", struct.pack("<6I5f2I", *([0] * 6), 0, 0, 320, 0, 0, flags, 2)),
        ],
        form_id=EXPLOSION_ID,
    )


def build_spatial_output() -> bytes:
    return pack_record(
        b"SOPM",
        [
            pack_subrecord(b"EDID", encode_zstring("SVRFlightOutput3D")),
            pack_subrecord(b"NAM1", bytes((1, 0, 0, 12))),
            pack_subrecord(b"MNAM", struct.pack("<I", 0)),  # HRTF
            pack_subrecord(b"ANAM", struct.pack("<4xff5B3x", 256, 4096, 100, 80, 50, 20, 0)),
        ],
        form_id=SPATIAL_OUTPUT_ID,
    )


def sound_output_id(name: str) -> int:
    return SPATIAL_OUTPUT_ID if name in ("Boom", "Impact") else SOUND_OUTPUT_ID


def build_sound_descriptor(form_id: int, name: str) -> bytes:
    path = rf"Sound\FX\SkyrimVRFlightArmor\{name}.wav"
    return pack_record(
        b"SNDR",
        [
            pack_subrecord(b"EDID", encode_zstring(f"SVRFlight{name}Sound")),
            pack_subrecord(b"CNAM", struct.pack("<I", 0x1EEF540A)),  # Standard Sound
            pack_subrecord(b"ANAM", encode_zstring(path)),
            pack_subrecord(b"ONAM", struct.pack("<I", sound_output_id(name))),
            pack_subrecord(b"LNAM", bytes(4)),  # Finite one-shot
            pack_subrecord(b"BNAM", struct.pack("<bbBBH", 0, 0, 128, 0, 0)),
        ],
        form_id=form_id,
    )


def build_sound_output() -> bytes:
    # Defined speaker output. Play mono samples equally in both ears.
    mono = bytes((100, 100, 0, 0, 0, 0, 0, 0))
    left = bytes((100, 0, 0, 0, 0, 0, 0, 0))
    right = bytes((0, 100, 0, 0, 0, 0, 0, 0))
    return pack_record(
        b"SOPM",
        [
            pack_subrecord(b"EDID", encode_zstring("SVRFlightOutput2D")),
            pack_subrecord(b"NAM1", bytes(4)),  # No distance attenuation, reverb, or rumble
            pack_subrecord(b"MNAM", struct.pack("<I", 1)),
            pack_subrecord(b"ONAM", mono + left + right),
        ],
        form_id=SOUND_OUTPUT_ID,
    )


def generate_esp_bytes() -> bytes:
    groups = {
        b"ARMO": [build_armo_record(spec) for spec in FLIGHT_ITEMS],
        b"EXPL": [build_explosion()],
        b"SNDR": [build_sound_descriptor(*spec) for spec in FLIGHT_SOUNDS],
        b"SOPM": [build_sound_output(), build_spatial_output()],
    }
    num_records = sum(1 + len(records) for records in groups.values())
    tes4 = build_tes4_header(num_records=num_records, next_object_id=0x80A)
    return tes4 + b"".join(pack_top_grup(sig, records) for sig, records in groups.items())


def read_group(
    blob: bytes, offset: int, label: bytes
) -> tuple[list[tuple[int, dict[bytes, bytes]]], int]:
    sig, size, actual_label, group_type, _, _, _ = struct.unpack_from("<4sI4siHHI", blob, offset)
    assert sig == b"GRUP" and actual_label == label and group_type == 0
    group_end = offset + size
    assert size >= 24 and group_end <= len(blob)
    offset += 24

    records = []
    while offset < group_end:
        rsig, rsize, flags, form_id, _, _, version, _ = struct.unpack_from("<4sIIIHHHH", blob, offset)
        assert rsig == label and version == FORM_VERSION and flags == 0
        offset += 24
        rec_end = offset + rsize
        assert rec_end <= group_end, "Record overflows GRUP"
        subrecords = {}
        while offset < rec_end:
            sub_sig, sub_len = struct.unpack_from("<4sH", blob, offset)
            offset += 6
            subrecords[sub_sig] = blob[offset : offset + sub_len]
            offset += sub_len
        assert offset == rec_end, "Subrecord framing mismatch"
        records.append((form_id, subrecords))

    return records, group_end


def validate_esp_bytes(blob: bytes) -> None:
    """Parse and strictly validate every header, GRUP, record, and subrecord."""
    offset = 0
    if len(blob) < 24:
        raise AssertionError("ESP smaller than TES4 header")

    sig, data_size, flags, form_id, _, _, form_ver, _ = struct.unpack_from("<4sIIIHHHH", blob, offset)
    assert sig == b"TES4", f"Expected TES4, got {sig!r}"
    assert form_ver == FORM_VERSION, f"Expected form version {FORM_VERSION}, got {form_ver}"
    assert flags & TES4_FLAG_ESL, "Expected ESL flag on TES4"
    assert form_id == 0, f"TES4 form_id must be 0, got {form_id:#x}"

    offset += 24
    tes4_end = offset + data_size
    assert tes4_end <= len(blob), "TES4 extends past EOF"

    tes4_subs: dict[bytes, bytes] = {}
    while offset < tes4_end:
        sub_sig, sub_len = struct.unpack_from("<4sH", blob, offset)
        offset += 6
        tes4_subs[sub_sig] = blob[offset : offset + sub_len]
        offset += sub_len
    assert offset == tes4_end, "TES4 subrecord framing mismatch"

    hedr_ver, hedr_count, hedr_next_id = struct.unpack("<fiI", tes4_subs[b"HEDR"])
    assert abs(hedr_ver - PLUGIN_VERSION) < 1e-5, f"Unexpected HEDR version {hedr_ver}"
    assert hedr_count == 4 + len(FLIGHT_ITEMS) + len(FLIGHT_SOUNDS) + 3
    assert hedr_next_id == 0x80A, f"Unexpected nextObjectId {hedr_next_id:#x}"
    assert tes4_subs[b"MAST"] == b"Skyrim.esm\x00"

    found_records, offset = read_group(blob, offset, b"ARMO")
    explosions, offset = read_group(blob, offset, b"EXPL")
    assert len(explosions) == 1 and explosions[0][0] == EXPLOSION_ID
    explosion = struct.unpack("<6I5f2I", explosions[0][1][b"DATA"])
    assert explosion == (0,) * 8 + (320, 0, 0, 0x142, 2)
    sounds, offset = read_group(blob, offset, b"SNDR")
    outputs, offset = read_group(blob, offset, b"SOPM")
    assert offset == len(blob), "Unexpected data at EOF"

    assert len(found_records) == len(FLIGHT_ITEMS)
    for spec, (rfid, subs) in zip(FLIGHT_ITEMS, found_records):
        assert rfid == spec.disk_form_id, f"Expected FormID {spec.disk_form_id:#010x}, got {rfid:#010x}"
        assert subs[b"EDID"] == encode_zstring(spec.editor_id)
        assert subs[b"FULL"] == encode_zstring(spec.full_name)
        assert subs[b"DESC"] == encode_zstring(spec.description)
        assert subs[b"MOD2"] == encode_zstring(spec.world_model)
        slot_mask, armor_type = struct.unpack("<II", subs[b"BOD2"])
        assert slot_mask == spec.biped_slot_mask
        assert armor_type == spec.armor_type
        (race_id,) = struct.unpack("<I", subs[b"RNAM"])
        assert race_id == FORMID_DEFAULT_RACE
        (ksiz,) = struct.unpack("<I", subs[b"KSIZ"])
        assert ksiz == 2
        assert len(subs[b"KWDA"]) == 8
        val, weight = struct.unpack("<if", subs[b"DATA"])
        assert val == spec.value and weight == spec.weight
        (rating,) = struct.unpack("<i", subs[b"DNAM"])
        assert rating == spec.armor_rating

    assert len(outputs) == 2
    spatial_id, spatial = outputs[1]
    assert spatial_id == SPATIAL_OUTPUT_ID and spatial[b"MNAM"] == bytes(4)
    assert struct.unpack("<4xff5B3x", spatial[b"ANAM"]) == (256, 4096, 100, 80, 50, 20, 0)
    output_id, output = outputs[0]
    assert output_id == SOUND_OUTPUT_ID and output[b"MNAM"] == struct.pack("<I", 1)
    assert len(output[b"ONAM"]) == 24 and output[b"ONAM"][:2] == bytes((100, 100))
    assert len(sounds) == len(FLIGHT_SOUNDS)
    for (expected_id, name), (sound_id, sound) in zip(FLIGHT_SOUNDS, sounds):
        assert sound_id == expected_id
        assert sound[b"CNAM"] == struct.pack("<I", 0x1EEF540A)
        assert sound[b"ANAM"] == encode_zstring(rf"Sound\FX\SkyrimVRFlightArmor\{name}.wav")
        assert sound[b"ONAM"] == struct.pack("<I", sound_output_id(name))
        assert sound[b"LNAM"] == bytes(4)


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate SkyrimVRFlightArmor.esp")
    parser.add_argument(
        "-o",
        "--output",
        type=Path,
        default=Path("data/SkyrimVRFlightArmor.esp"),
        help="Output .esp file path",
    )
    args = parser.parse_args()

    blob = generate_esp_bytes()
    validate_esp_bytes(blob)

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(blob)
    print(f"Generated and validated {args.output} ({len(FLIGHT_ITEMS)} armor items, {len(FLIGHT_SOUNDS)} sounds)")


if __name__ == "__main__":
    main()
