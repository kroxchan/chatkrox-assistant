"""Validate a factory build and write only its five non-configuration regions."""
from pathlib import Path
import argparse
import hashlib
import importlib.util
import json
import os
import time

PROJECT = Path(__file__).resolve().parents[1]
WORKSPACE = PROJECT.parents[1]
REGIONS = {0: 0x8000, 0x8000: 0x1000, 0x110000: 0xF0000,
           0x200000: 0x800000, 0xA00000: 0x600000}
PROTECTED_START, PROTECTED_END = 0x9000, 0x110000
PRESERVED = ("nvsfactory", "nvs", "otadata", "phy_init")


def validate_regions(regions):
    seen = set()
    for address, size in regions:
        if address not in REGIONS or address in seen:
            raise ValueError(f"Unapproved or duplicate write address {address:#x}")
        if size <= 0 or size > REGIONS[address]:
            raise ValueError(f"Image at {address:#x} exceeds its region")
        end_sector = (address + size + 4095) & ~4095
        if address < PROTECTED_END and end_sector > PROTECTED_START:
            raise ValueError("Image erase sector intersects saved configuration")
        seen.add(address)


def partition_table(binary):
    # This product uses no partition flags. Check the raw word too: the IDF
    # parser warns about unknown bits but otherwise discards them.
    for offset in range(0, len(binary) - 31, 32):
        entry = binary[offset:offset + 32]
        if entry[:2] == b"\xaa\x50" and int.from_bytes(entry[28:32], "little") != 0:
            raise ValueError("Partition flags differ from the approved unencrypted layout")
    idf_path = os.environ.get("IDF_PATH")
    if not idf_path:
        raise ValueError("Activate the ESP-IDF v5.5.5 environment first")
    path = Path(idf_path) / "components/partition_table/gen_esp32part.py"
    spec = importlib.util.spec_from_file_location("gen_esp32part", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    try:
        table = module.PartitionTable.from_binary(binary)
        table.verify()  # Check duplicate names, overlaps, alignment and sizes.
    except Exception as error:
        raise ValueError("Invalid partition table") from error
    return {p.name: (p.type, p.subtype, p.offset, p.size) for p in table}


def check_layout(before, after):
    expected = {
        "nvsfactory": (1, 2, 0x9000, 0x32000), "nvs": (1, 2, 0x3B000, 0xD2000),
        "otadata": (1, 0, 0x10D000, 0x2000), "phy_init": (1, 1, 0x10F000, 0x1000),
        "model": (1, 0x82, 0x110000, 0xF0000), "factory": (0, 0, 0x200000, 0x800000),
    }
    if set(after) != set(expected) | {"storage"}:
        raise ValueError("Unexpected target partition")
    if set(before) not in (set(expected) | {"storage"},
                           set(expected) | {"littlefs_data"}):
        raise ValueError("Unexpected current partition")
    for name, definition in expected.items():
        if name not in before or name not in after:
            raise ValueError(f"Required partition missing: {name}")
        if before[name] != definition or after[name] != definition:
            raise ValueError(f"Incompatible partition: {name}")
    if after.get("storage") != (1, 0x82, 0xA00000, 0x600000):
        raise ValueError("New font resource partition must be 6MiB SPIFFS")
    resource = before.get("storage", before.get("littlefs_data"))
    if resource not in ((1, 0x82, 0xA00000, 0x600000),
                        (1, 0x83, 0xA00000, 0x600000)):
        raise ValueError("Current resource partition does not match the migration plan")


def read_build(build):
    manifest = json.loads((build / "flasher_args.json").read_text())
    mapping = manifest.get("flash_files")
    if not isinstance(mapping, dict) or not mapping:
        raise ValueError("Missing flash_files mapping")
    images = []
    for offset, relative in mapping.items():
        address = int(offset, 0)
        path = (build / relative).resolve()
        # ESP-IDF optionally includes ota_data_initial.bin. It must never be
        # included in this migration: the existing boot selection is retained.
        if address == 0x10D000 and path.name == "ota_data_initial.bin":
            continue
        data = path.read_bytes()
        images.append((address, path, data))
    images.sort(key=lambda image: image[0])
    validate_regions([(address, len(data)) for address, _, data in images])
    if {address for address, _, _ in images} != set(REGIONS):
        raise ValueError("Expected bootloader, table, model, application and storage")
    return images


def private_write(path, data):
    with path.open("xb") as output:
        path.chmod(0o600)
        output.write(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("/tmp/chatkrox-factory-build"))
    parser.add_argument("--port", default="/dev/cu.usbmodem101")
    parser.add_argument("--backup-metadata", type=Path, required=True)
    parser.add_argument("--write", action="store_true",
                        help="Write the validated regions; omitted means inspection only")
    args = parser.parse_args()
    images = read_build(args.build.resolve())
    backup_info = json.loads(args.backup_metadata.read_text())
    backup_file = args.backup_metadata.parent / backup_info["file"]
    backup = backup_file.read_bytes()
    if not backup_info.get("verified") or len(backup) != 0x1000000:
        raise ValueError("A verified full 16MiB backup is required")
    if hashlib.sha256(backup).hexdigest() != backup_info["sha256"]:
        raise ValueError("Backup file does not match its verified metadata")
    new_table = next(data for address, _, data in images if address == 0x8000)
    new_layout = partition_table(new_table)
    check_layout(partition_table(backup[0x8000:0x9000]), new_layout)
    record = {
        "project": "chatkrox-factory", "erase_all": False,
        "preserved": list(PRESERVED),
        "images": [
            {"address": hex(address), "path": str(path), "bytes": len(data),
             "sha256": hashlib.sha256(data).hexdigest()}
            for address, path, data in images],
    }
    print(json.dumps(record, indent=2))
    if not args.write:
        return

    from esptool.cmds import detect_chip, run_stub, write_flash, verify_flash
    stamp = time.strftime("%Y%m%d-%H%M%S")
    with detect_chip(args.port, baud=115200) as rom:
        if rom.CHIP_NAME != "ESP32-S3":
            raise ValueError("Unexpected chip")
        esp = run_stub(rom)
        esp.change_baud(460800)
        check_layout(partition_table(esp.read_flash(0x8000, 0x1000)), new_layout)
        preserved = esp.read_flash(PROTECTED_START, PROTECTED_END - PROTECTED_START)
        preserved_md5 = hashlib.md5(preserved).hexdigest()
        if esp.flash_md5sum(PROTECTED_START, len(preserved)) != preserved_md5:
            raise ValueError("Pre-write configuration readback mismatch")
        checkpoint = WORKSPACE / "backups" / f"factory-config-checkpoint-{stamp}.bin"
        private_write(checkpoint, preserved)
        # Freeze bytes before entering the loader: a concurrent build cannot
        # substitute another image between plan inspection and writing.
        payloads = [(address, data) for address, _, data in images]
        write_flash(esp, payloads, flash_mode="keep", flash_freq="keep",
                    flash_size="keep", erase_all=False, compress=True)
        verify_flash(esp, payloads)
        if esp.flash_md5sum(PROTECTED_START, len(preserved)) != preserved_md5:
            raise ValueError("Configuration changed during flash; device left in loader")
        record["write_verified"] = True
        record["configuration_bytes_preserved"] = True
        record["configuration_sha256"] = hashlib.sha256(preserved).hexdigest()
        record["timestamp"] = stamp
        releases = PROJECT / "releases"
        releases.mkdir(exist_ok=True)
        report = releases / f"flash-verification-{stamp}.json"
        report.write_text(json.dumps(record, indent=2) + "\n")
        esp.hard_reset()
        print("Verified all written images and unchanged configuration:", report)


if __name__ == "__main__":
    main()
