"""Optional LittleFS host simulation. Install littlefs-python and run directly."""
import binascii
import datetime as dt
import struct

from littlefs import LittleFS, UserContext, LittleFSError

BLOCK = 4096
BLOCKS = 352
DAYS = 31
EPOCH = dt.date(1970, 1, 1)


class Flash(UserContext):
    def __init__(self):
        super().__init__(BLOCK * BLOCKS)
        self.erases = [0] * BLOCKS
        self.bytes_programmed = 0
        self.snapshots = None

    def prog(self, cfg, block, off, data):
        self.bytes_programmed += len(data)
        result = super().prog(cfg, block, off, data)
        if self.snapshots is not None:
            self.snapshots.append(bytes(self.buffer))
        return result

    def erase(self, cfg, block):
        self.erases[block] += 1
        return super().erase(cfg, block)


def mount(flash):
    return LittleFS(context=flash, block_size=BLOCK, block_count=BLOCKS,
                    read_size=128, prog_size=128, cache_size=512,
                    lookahead_size=128, block_cycles=512, mount=False)


def checked(data):
    return data + struct.pack("<H", binascii.crc_hqx(data, 0xffff))


def path(day):
    return f"/history/{EPOCH + dt.timedelta(days=day):%Y%m%d}.bin"


def test_power_loss():
    flash = Flash()
    fs = mount(flash)
    fs.format()
    fs.mount()
    fs.mkdir("/history")
    name = path(20000)
    payload = bytes(range(20))
    original = bytes(32) + 180 * payload
    with fs.open(name, "wb") as handle:
        handle.write(original)
    flash.snapshots = []
    with fs.open(name, "ab", buffering=0) as handle:
        handle.write(payload)
    snapshots = flash.snapshots
    flash.snapshots = None
    for snapshot in snapshots:
        recovered = mount(UserContext(buffer=bytearray(snapshot)))
        recovered.mount()
        with recovered.open(name, "rb") as handle:
            assert handle.read() in (original, original + payload)
        recovered.unmount()
    print("Power cuts after each program operation:", len(snapshots))


def simulate():
    flash = Flash()
    fs = mount(flash)
    fs.format()
    fs.mount()
    fs.mkdir("/history")
    first = (dt.date(2026, 12, 1) - EPOCH).days
    record = checked(bytes([0, 0, 0, 0] + [255] * 8 + [128, 255, 0, 100, 0, 0]))
    peak = 0
    for day in range(first, first + DAYS + 3):
        if day > first + DAYS:
            fs.remove(path(day - DAYS - 1))
        header = checked(struct.pack("<4sBBBBI4B14x", b"ONDA", 1, 1, 32, 20,
                                     day, 3, 2, 3, 1))
        for minute in range(1440):
            with fs.open(path(day), "ab" if minute else "wb", buffering=0) as handle:
                if minute == 0:
                    handle.write(header)
                handle.write(record)
                handle.flush()
            if minute % 180 == 179:
                peak = max(peak, fs.used_block_count)
        assert fs.stat(path(day)).size == 28832
        if day == first + DAYS:
            assert len(fs.listdir("/history")) == 32
            print("32 complete files:", fs.used_block_count, "blocks")
    assert peak < BLOCKS and len(fs.listdir("/history")) == 32
    print("peak blocks", peak, "free bytes", (BLOCKS - peak)*BLOCK)
    print("erases", sum(flash.erases), "max per block", max(flash.erases),
          "programmed bytes", flash.bytes_programmed, "per minute",
          round(flash.bytes_programmed/((DAYS+3)*1440), 1))
    fs.unmount()
    fs = mount(flash)
    fs.mount()
    with fs.open(path(day), "rb") as handle:
        assert handle.read() == header + 1440 * record
    try:
        with fs.open("/full", "wb") as handle:
            for _ in range(BLOCKS):
                handle.write(bytes(BLOCK))
    except LittleFSError as error:
        assert error.code == -28
    else:
        raise AssertionError("Expected full filesystem")
    fs.unmount()
    fs = mount(flash)
    fs.mount()
    with fs.open(path(day), "rb") as handle:
        assert handle.read() == header + 1440 * record
    print("remount and full filesystem recovery passed")


if __name__ == "__main__":
    test_power_loss()
    simulate()
