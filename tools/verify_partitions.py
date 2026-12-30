"""Check generated partition tables, image bounds and PlatformIO's upload map."""
import hashlib
import pathlib
import struct
import subprocess
import sys

EXPECTED = [
    ("nvs", 1, 2, 0x9000, 0x7000),
    ("factory", 0, 0, 0x10000, 0x280000),
    ("spiffs", 1, 0x82, 0x290000, 0x160000),
    ("coredump", 1, 3, 0x3f0000, 0x10000),
]


def verify(env, directory):
    raw = (directory / "partitions.bin").read_bytes()
    end = 0x9000
    for index, entry in enumerate(EXPECTED):
        magic, kind, subtype, start, length, label, flags = struct.unpack_from(
            "<HBBII16sI", raw, index * 32)
        assert magic == 0x50aa and flags == 0
        assert (label.rstrip(b"\0").decode(), kind, subtype, start, length) == entry
        assert start == end and start % (0x10000 if kind == 0 else 0x1000) == 0
        end = start + length
    assert end == 0x400000
    assert raw[128:144] == b"\xeb\xeb" + b"\xff" * 14
    assert raw[144:160] == hashlib.md5(raw[:128]).digest()
    assert raw[160:] == b"\xff" * (len(raw) - 160)
    size = (directory / "firmware.bin").stat().st_size
    assert size <= 0x280000
    assert (directory / "bootloader.bin").stat().st_size <= 0x7000
    print(env, size, "bytes, partition table verified")


def check_upload(env):
    dump = subprocess.check_output(["pio", "run", "-e", env, "-t", "envdump"], text=True)
    assert "boot_app0.bin" not in dump and "'0xe000'" not in dump
    assert "'ESP32_APP_OFFSET': '0x10000'" in dump
    assert "'0x1000'" in dump and "'0x8000'" in dump
    print(env, "factory upload map verified")


if __name__ == "__main__":
    for env in sys.argv[1:] or ["baseline", "headless", "cyd", "cyd-ha", "compat"]:
        verify(env, pathlib.Path(".pio/build") / env)
        check_upload(env)
