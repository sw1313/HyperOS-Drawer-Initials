"""Replay the built arm64 module and the target launcher's append loop. Needs lief and unicorn."""
from pathlib import Path
import hashlib
import lzma
import struct
import sys
import zipfile

import lief
from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM, UC_HOOK_CODE
from unicorn import arm64_const as reg

ROOT = Path(__file__).resolve().parents[1]
with zipfile.ZipFile(sys.argv[1]) as apk:
    host = apk.read("lib/arm64-v8a/libapp.so")
module = next((ROOT / "app/build/intermediates/cxx/Debug").rglob("libdrawer_initials.so"))
elf = lief.parse(str(module))
with zipfile.ZipFile(ROOT / "app/build/outputs/apk/debug/app-debug.apk") as apk:
    packaged = lief.parse(apk.read("lib/arm64-v8a/libdrawer_initials.so"))
assert bytes(elf.get_section(".text").content) == bytes(packaged.get_section(".text").content)
assert bytes(elf.get_section(".rodata").content) == bytes(packaged.get_section(".rodata").content)
# Use the OEM's symbol table as an independent oracle for the resolver.
host_elf = lief.parse(host)
debug = lief.parse(lzma.decompress(bytes(host_elf.get_section(".gnu_debugdata").content)))
methods = {sym.name: sym.value for sym in debug.symbols if sym.value}
controller = methods["AllAppsSearchGetXController.getTitleMatchResult"]
laptop = methods["LaptopSearchController.getTitleMatchResult"]
symbols = {s.name: s.value for s in elf.symbols}
BASE, HEAP, STACK = 0x20000000, 0x100000000, 0x40000000
FINISH, APPEND = controller + 0x250, controller + 0x1ac
GROW = methods["List._growToNextCapacity"]
STOP = STACK + 0xf000
MIDDLE = STACK + 0x8000


class Replay:
    def __init__(self):
        self.cpu = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
        self.cpu.mem_map(BASE, 0x100000)
        for seg in elf.segments:
            if seg.type == lief.ELF.Segment.TYPE.LOAD:
                self.cpu.mem_write(BASE + seg.virtual_address, bytes(seg.content))
        for rel in elf.relocations:
            if rel.type == lief.ELF.Relocation.TYPE.AARCH64_RELATIVE:
                self.qword(BASE + rel.address, BASE + rel.addend)
        page = controller & ~0xfff
        length = ((controller + 644 + 4095) & ~4095) - page
        self.cpu.mem_map(page, length)
        self.cpu.mem_write(page, bytes(host_elf.get_content_from_virtual_address(page, length)))
        self.cpu.mem_map(GROW & ~0xfff, 0x1000)
        self.cpu.mem_map(HEAP, 0x40000)
        self.cpu.mem_map(STACK, 0x10000)
        self.free = HEAP + 0x100
        self.grows = 0
        self.qword(BASE + symbols["drawer_append"], APPEND)
        self.cpu.hook_add(UC_HOOK_CODE, self.intercept, begin=FINISH, end=FINISH)
        self.cpu.hook_add(UC_HOOK_CODE, self.intercept, begin=GROW, end=GROW)

    def intercept(self, cpu, pc, size, user):
        if pc == FINISH:
            cpu.reg_write(reg.UC_ARM64_REG_PC, BASE + symbols["drawer_results_ready"])
        elif pc == GROW:
            # Stub only the VM allocation. The launcher itself appends, advances and returns.
            owner = cpu.reg_read(reg.UC_ARM64_REG_X1)
            items = self.values(owner)
            self.word(owner - 1 + 16, self.array(items, 2 * len(items) + 1))
            self.grows += 1
            cpu.reg_write(reg.UC_ARM64_REG_PC, cpu.reg_read(reg.UC_ARM64_REG_LR))

    def word(self, address, value):
        self.cpu.mem_write(address, struct.pack("<I", value & 0xffffffff))

    def qword(self, address, value):
        self.cpu.mem_write(address, struct.pack("<Q", value))

    def read(self, address):
        return struct.unpack("<I", self.cpu.mem_read(address, 4))[0]

    def alloc(self, cid, length):
        start = self.free
        self.free += (length + 15) & ~15
        self.word(start, cid << 12)
        return start + 1

    def string(self, text):
        wide = any(ord(c) > 255 for c in text)
        raw = text.encode("utf-16le" if wide else "latin1")
        obj = self.alloc(0x5f if wide else 0x5e, 16 + len(raw))
        self.word(obj + 7, len(raw) if wide else 2 * len(raw))
        if raw:
            self.cpu.mem_write(obj + 15, raw)
        return obj

    def array(self, values, capacity):
        obj = self.alloc(0x5b, 16 + capacity * 4)
        self.word(obj + 11, 2 * capacity)
        for i, value in enumerate(values):
            self.word(obj + 15 + 4 * i, value)
        return obj

    def growable(self, values):
        obj = self.alloc(0x5d, 24)
        self.word(obj + 11, 2 * len(values))
        self.word(obj + 15, self.array(values, len(values)))
        return obj

    def values(self, obj):
        data = HEAP + self.read(obj + 15)
        return [HEAP + self.read(data + 15 + 4 * i) for i in range(self.read(obj + 11) // 2)]

    def run(self, query, native, expected):
        labels = ["淘宝", "幻梦轻小说", "QXS Reader", "手机淘宝", "Notes", "幻梦轻小说", "音乐", "轻X小说", "淘宝", "幻幻梦"]
        items = []
        for i, title in enumerate(labels):
            obj = self.alloc(0x829, 0x130)
            self.word(obj + 0x63, self.string(title))
            syllables = {0: ["tao", "bao"], 1: ["huan", "meng", "qing", "xiao", "shuo"],
                         6: ["yin", "yue"]}.get(i, [])
            self.word(obj + 0x11f, self.growable([self.string(s) for s in syllables]))
            items.append(obj)
        apps = self.growable(items)
        results = self.growable([items[i] for i in native])
        self.qword(MIDDLE - 8, self.string(query))
        self.qword(MIDDLE - 0x10, results)
        self.qword(MIDDLE - 0x30, len(items))
        self.qword(MIDDLE - 0x38, apps)
        self.qword(MIDDLE, 0)
        self.qword(MIDDLE + 8, STOP)
        for key, value in {"X0": apps, "X1": results, "X2": len(items), "X3": len(items),
                           "X15": MIDDLE - 0x58, "X28": 1, "FP": MIDDLE, "SP": STACK + 0x4000}.items():
            self.cpu.reg_write(getattr(reg, "UC_ARM64_REG_" + key), value)
        self.cpu.emu_start(FINISH, STOP, count=500000)
        assert self.cpu.reg_read(reg.UC_ARM64_REG_PC) == STOP
        assert self.cpu.reg_read(reg.UC_ARM64_REG_X0) == results
        assert self.cpu.reg_read(reg.UC_ARM64_REG_X15) == MIDDLE + 16
        actual = [items.index(obj) for obj in self.values(results)]
        assert actual == expected, (query, actual, expected)
        assert self.grows == 0 or len(expected) > len(native)
        if len(expected) > len(native):
            assert self.grows > 0


cases = [
    ("tb", [], [0, 3, 8]), ("qxs", [2], [2, 1, 5]), ("QXS", [2, 1], [2, 1, 5]),
    ("notes", [4], [4]), ("淘宝", [8, 0, 3], [8, 0, 3]), ("q1", [2], [2]),
    ("", [3, 2], [3, 2]), ("🙂", [], []), ("qy", [], []), ("yy", [], [6]),
    ("hm", [], [1, 5, 9]), ("q s", [], []), ("q", [2], [2, 1, 5, 7]),
    ("xqs", [], []), ("tb", [3, 8, 0], [3, 8, 0]), ("xs", [], [1, 5, 7]),
]
for case in cases:
    Replay().run(*case)


def check_image_gate():
    sim = Replay()
    cpu = sim.cpu
    host_base = 0x50000000
    cpu.mem_map(host_base, 0x1000)
    cpu.mem_write(host_base, host[:4096])
    for seg in host_elf.segments:
        if seg.type == lief.ELF.Segment.TYPE.LOAD and seg.flags & lief.ELF.Segment.FLAGS.X:
            cpu.mem_map(host_base + seg.virtual_address, (seg.virtual_size + 4095) & ~4095)
            cpu.mem_write(host_base + seg.virtual_address, bytes(seg.content))
    name, info, image = STACK + 0x100, STACK + 0x200, STACK + 0x300
    cpu.mem_write(name, b"/fixture/libapp.so\0")
    phoff = struct.unpack_from("<Q", host, 32)[0]
    phnum = struct.unpack_from("<H", host, 56)[0]
    cpu.mem_write(info, struct.pack("<QQQH", host_base, name, host_base + phoff, phnum))

    def cstring(ptr):
        data = bytearray()
        while (ch := cpu.mem_read(ptr + len(data), 1)[0]):
            data.append(ch)
        return bytes(data)

    def libc_call(cpu, pc, size, kind):
        left = cpu.reg_read(reg.UC_ARM64_REG_X0)
        right = cpu.reg_read(reg.UC_ARM64_REG_X1)
        if kind == "strrchr":
            offset = cstring(left).rfind(bytes([right]))
            result = 0 if offset < 0 else left + offset
        else:
            result = int(cstring(left) != cstring(right))
        cpu.reg_write(reg.UC_ARM64_REG_X0, result)
        cpu.reg_write(reg.UC_ARM64_REG_PC, cpu.reg_read(reg.UC_ARM64_REG_LR))

    for rel in elf.pltgot_relocations:
        if rel.symbol.name in ("strrchr", "strcmp"):
            target = STACK + (0x500 if rel.symbol.name == "strcmp" else 0x600)
            sim.qword(BASE + rel.address, target)
            cpu.hook_add(UC_HOOK_CODE, libc_call, rel.symbol.name, begin=target, end=target)

    def check(expected_count):
        cpu.mem_write(image, bytes(32))
        for key, val in {"X0": info, "X1": 64, "X2": image, "SP": MIDDLE, "LR": STOP}.items():
            cpu.reg_write(getattr(reg, "UC_ARM64_REG_" + key), val)
        cpu.emu_start(BASE + symbols["find_controller"], STOP, count=100000000)
        assert cpu.reg_read(reg.UC_ARM64_REG_PC) == STOP
        append, finish, count = struct.unpack("<QQI", cpu.mem_read(image, 20))
        assert count == expected_count, (count, expected_count)
        assert (append, finish) == ((host_base + APPEND, host_base + FINISH) if count == 1 else (0, 0))

    def change_getter(owner, target):
        pc = owner + 0x6c
        cpu.mem_write(host_base + pc, struct.pack("<I", 0x94000000 | (((target - pc) // 4) & 0x3ffffff)))

    check(1)
    note = next(n for n in host_elf.notes if n.type == lief.ELF.Note.TYPE.GNU_BUILD_ID)
    offset = host[:4096].index(bytes(note.description))
    cpu.mem_write(host_base + offset, bytes([host[offset] ^ 0xff]))
    check(1)  # A different ELF build ID is permitted.
    change_getter(laptop, methods["AllAppsDataRepository.getDrawerItems"])
    check(2)  # Two viable controllers must disable integration.
    change_getter(laptop, methods["AllAppsDataRepository.getAppList"])
    change_getter(controller, methods["AllAppsDataRepository.getAppList"])
    check(0)  # The laptop app list cannot stand in for drawer items.
    change_getter(controller, methods["AllAppsDataRepository.getDrawerItems"])
    addr = host_base + APPEND
    cpu.mem_write(addr, bytes([cpu.mem_read(addr, 1)[0] ^ 1]))
    check(0)  # Changed register in managed append path.


check_image_gate()
print(f"{len(cases)} drawer replay cases and 5 image checks passed. Host libapp.so SHA-256 {hashlib.sha256(host).hexdigest()}")
