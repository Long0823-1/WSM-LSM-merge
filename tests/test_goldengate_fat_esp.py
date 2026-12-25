#!/usr/bin/env python3
"""Native FAT ESP access in the GoldenGate boot driver (parity item 31).

The driver used to shell out to mcopy/mtools to strip
amfi_force_policy from the assembled ESP's config.plist; Windows has
no system mtools and goldengate-install.ps1 never checked for it, so
the finalize step could not work there. The driver now carries a
pure-Python port of lsm/fat_esp.hpp (item 28) with the same safety
contract. These tests build synthetic FAT12/16/32 ESPs in-test (no
mkfs.vfat/mcopy needed, so they run on both OSes) and pin read,
same-size/grow/shrink/to-zero/regrow replace, FSInfo free-count
maintenance, FAT-mirror equality, and refusal-without-touching on
corrupt/insufficient volumes.
"""
import importlib.util
import pathlib
import plistlib
import struct
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
DRIVER = ROOT / "packaging" / "linux" / "goldengate-boot-install.py"

spec = importlib.util.spec_from_file_location("gg_boot", DRIVER)
gg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gg)

SECTOR = 512


def lfn_checksum(short11):
    total = 0
    for b in short11:
        total = (((total & 1) << 7) + (total >> 1) + b) & 0xFF
    return total


def lfn_entries(name, short11):
    """LFN directory entries for `name`, in on-disk order."""
    units = [ord(c) for c in name] + [0]
    while len(units) % 13:
        units.append(0xFFFF)
    parts = [units[i:i + 13] for i in range(0, len(units), 13)]
    out = []
    for idx in range(len(parts) - 1, -1, -1):
        e = bytearray(32)
        e[0] = (idx + 1) | (0x40 if idx == len(parts) - 1 else 0)
        e[11] = 0x0F
        e[13] = lfn_checksum(short11)
        for pos, ch in zip((1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30),
                           parts[idx]):
            struct.pack_into("<H", e, pos, ch)
        out.append(bytes(e))
    return out


def dir_entry(short11, attr, cluster, size):
    e = bytearray(32)
    e[0:11] = short11
    e[11] = attr
    struct.pack_into("<H", e, 20, cluster >> 16)
    struct.pack_into("<H", e, 26, cluster & 0xFFFF)
    struct.pack_into("<I", e, 28, size)
    return bytes(e)


class EspBuilder:
    """Minimal synthetic FAT volume with EFI/OC/config.plist (LFN)."""

    def __init__(self, fat_type, total_sectors, sectors_per_cluster,
                 config=b""):
        self.fat_type = fat_type
        self.spc = sectors_per_cluster
        self.cluster_bytes = SECTOR * sectors_per_cluster
        self.reserved = 32 if fat_type == 32 else 1
        self.num_fats = 2
        self.root_entries = 0 if fat_type == 32 else 512
        root_secs = (self.root_entries * 32) // SECTOR
        # Iterate: FAT size depends on cluster count and vice versa.
        fat_secs = 1
        while True:
            data_secs = total_sectors - self.reserved \
                - self.num_fats * fat_secs - root_secs
            clusters = data_secs // sectors_per_cluster
            need = ((clusters + 2) * fat_type + 8 * SECTOR - 1) \
                // (8 * SECTOR)
            if need <= fat_secs:
                break
            fat_secs = need
        self.fat_secs = fat_secs
        self.total_sectors = total_sectors
        self.cluster_count = clusters
        self.image = bytearray(total_sectors * SECTOR)
        self.fat = bytearray(fat_secs * SECTOR)
        self._fat_set(0, {12: 0xFF8, 16: 0xFFF8, 32: 0x0FFFFFF8}[fat_type])
        self._fat_set(1, {12: 0xFFF, 16: 0xFFFF, 32: 0x0FFFFFFF}[fat_type])
        self.next_cluster = 2
        self.config = config
        self._build(config)

    def _fat_set(self, cluster, value):
        if self.fat_type == 12:
            off = cluster + cluster // 2
            cur = struct.unpack_from("<H", self.fat, off)[0]
            if cluster & 1:
                cur = (cur & 0x000F) | ((value & 0xFFF) << 4)
            else:
                cur = (cur & 0xF000) | (value & 0xFFF)
            struct.pack_into("<H", self.fat, off, cur)
        elif self.fat_type == 16:
            struct.pack_into("<H", self.fat, cluster * 2, value)
        else:
            cur = struct.unpack_from("<I", self.fat, cluster * 4)[0]
            struct.pack_into("<I", self.fat, cluster * 4,
                             (cur & 0xF0000000) | (value & 0x0FFFFFFF))

    def alloc(self, data):
        """Allocate a chain holding data (at least one cluster)."""
        needed = max(1, (len(data) + self.cluster_bytes - 1)
                     // self.cluster_bytes)
        chain = list(range(self.next_cluster,
                           self.next_cluster + needed))
        self.next_cluster += needed
        eoc = {12: 0xFFF, 16: 0xFFFF, 32: 0x0FFFFFFF}[self.fat_type]
        for i, c in enumerate(chain):
            self._fat_set(c, chain[i + 1] if i + 1 < len(chain) else eoc)
            chunk = data[i * self.cluster_bytes:
                         (i + 1) * self.cluster_bytes]
            off = self._cluster_offset(c)
            self.image[off:off + len(chunk)] = chunk
        return chain[0]

    def _cluster_offset(self, c):
        root_secs = (self.root_entries * 32) // SECTOR
        data_off = (self.reserved + self.num_fats * self.fat_secs
                    + root_secs) * SECTOR
        return data_off + (c - 2) * self.cluster_bytes

    def free_clusters(self):
        used = self.next_cluster - 2
        return self.cluster_count - used

    def _build(self, config):
        # config.plist chain first, then OC dir, EFI dir, root.
        cfg_cluster = self.alloc(config) if config else 0
        if not config:
            cfg_cluster = 0
        short = b"CONFIG~1PLI"
        oc_entries = b"".join(
            lfn_entries("config.plist", short)
            + [dir_entry(short, 0x20, cfg_cluster, len(config))])
        oc_cluster = self.alloc(oc_entries)
        efi_entries = dir_entry(b"OC         ", 0x10, oc_cluster, 0)
        efi_cluster = self.alloc(efi_entries)
        root_entries = dir_entry(b"EFI        ", 0x10, efi_cluster, 0)
        if self.fat_type == 32:
            root_cluster = self.alloc(root_entries)
        else:
            root_cluster = 0
            off = (self.reserved + self.num_fats * self.fat_secs) * SECTOR
            self.image[off:off + len(root_entries)] = root_entries
        # Boot sector / BPB.
        boot = bytearray(SECTOR)
        boot[0:3] = b"\xeb\x58\x90"
        boot[3:11] = b"MSWIN4.1"
        struct.pack_into("<H", boot, 11, SECTOR)
        boot[13] = self.spc
        struct.pack_into("<H", boot, 14, self.reserved)
        boot[16] = self.num_fats
        struct.pack_into("<H", boot, 17, self.root_entries)
        if self.total_sectors < 0x10000:
            struct.pack_into("<H", boot, 19, self.total_sectors)
        else:
            struct.pack_into("<I", boot, 32, self.total_sectors)
        boot[21] = 0xF8
        if self.fat_type == 32:
            struct.pack_into("<I", boot, 36, self.fat_secs)
            struct.pack_into("<I", boot, 44, root_cluster)
            struct.pack_into("<H", boot, 48, 1)  # FSInfo sector
        else:
            struct.pack_into("<H", boot, 22, self.fat_secs)
        boot[510], boot[511] = 0x55, 0xAA
        self.image[0:SECTOR] = boot
        if self.fat_type == 32:
            info = bytearray(SECTOR)
            struct.pack_into("<I", info, 0, 0x41615252)
            struct.pack_into("<I", info, 484, 0x61417272)
            struct.pack_into("<I", info, 488, self.free_clusters())
            struct.pack_into("<I", info, 492, self.next_cluster)
            info[510], info[511] = 0x55, 0xAA
            self.image[SECTOR:2 * SECTOR] = info
        for i in range(self.num_fats):
            off = (self.reserved + i * self.fat_secs) * SECTOR
            self.image[off:off + len(self.fat)] = self.fat

    def write(self, path):
        pathlib.Path(path).write_bytes(bytes(self.image))
        return path


def make_esp(fat_type, config):
    if fat_type == 32:
        return EspBuilder(32, 64 * 1024 * 1024 // SECTOR, 1, config)
    if fat_type == 16:
        return EspBuilder(16, 16 * 1024 * 1024 // SECTOR, 4, config)
    return EspBuilder(12, 1440 * 1024 // SECTOR, 1, config)


class FatEspTest(unittest.TestCase):
    def run_esp(self, fat_type, config, fn):
        with tempfile.TemporaryDirectory() as td:
            esp = pathlib.Path(td) / "esp.raw"
            builder = make_esp(fat_type, config)
            builder.write(esp)
            fn(esp, builder)

    def test_read_and_replace_all_fat_types(self):
        for fat_type in (12, 16, 32):
            with self.subTest(fat_type=fat_type):
                config = b"<plist>original</plist>" * 40
                def check(esp, builder, config=config):
                    self.assertEqual(
                        gg.fat_esp_read_file(esp, "EFI/OC/config.plist"),
                        config)
                    # Case-insensitive path, like FAT.
                    self.assertEqual(
                        gg.fat_esp_read_file(esp, "efi/oc/CONFIG.PLIST"),
                        config)
                    # Same size, grow, shrink, to zero, regrow.
                    for data in (b"X" * len(config),
                                 config + b"grow" * 5000,
                                 b"small",
                                 b"",
                                 b"regrown" * 300):
                        gg.fat_esp_write_file(
                            esp, "EFI/OC/config.plist", data)
                        self.assertEqual(
                            gg.fat_esp_read_file(
                                esp, "EFI/OC/config.plist"), data)
                    # Mirrored FATs still agree after every edit.
                    raw = esp.read_bytes()
                    fat_off = builder.reserved * SECTOR
                    fat_len = builder.fat_secs * SECTOR
                    self.assertEqual(
                        raw[fat_off:fat_off + fat_len],
                        raw[fat_off + fat_len:fat_off + 2 * fat_len])
                self.run_esp(fat_type, config, check)

    def test_fsinfo_free_count_tracks_grow_and_shrink(self):
        config = b"A" * 100
        def check(esp, builder):
            before = struct.unpack_from(
                "<I", esp.read_bytes(), SECTOR + 488)[0]
            self.assertEqual(before, builder.free_clusters())
            gg.fat_esp_write_file(esp, "EFI/OC/config.plist",
                                  b"B" * (builder.cluster_bytes * 3))
            after_grow = struct.unpack_from(
                "<I", esp.read_bytes(), SECTOR + 488)[0]
            self.assertEqual(after_grow, before - 2)
            gg.fat_esp_write_file(esp, "EFI/OC/config.plist", b"C")
            after_shrink = struct.unpack_from(
                "<I", esp.read_bytes(), SECTOR + 488)[0]
            self.assertEqual(after_shrink, before)
        self.run_esp(32, config, check)

    def test_mirror_disagreement_refused_unchanged(self):
        def check(esp, builder):
            raw = bytearray(esp.read_bytes())
            # Corrupt one byte of the second FAT copy.
            off = (builder.reserved + builder.fat_secs) * SECTOR + 40
            raw[off] ^= 0xFF
            esp.write_bytes(bytes(raw))
            with self.assertRaises(gg.FatEspError):
                gg.fat_esp_read_file(esp, "EFI/OC/config.plist")
            with self.assertRaises(gg.FatEspError):
                gg.fat_esp_write_file(esp, "EFI/OC/config.plist", b"x")
            self.assertEqual(esp.read_bytes(), bytes(raw))
        self.run_esp(32, b"cfg", check)

    def test_insufficient_space_refused_unchanged(self):
        def check(esp, builder):
            before = esp.read_bytes()
            huge = b"Z" * (builder.cluster_count
                           * builder.cluster_bytes + 1)
            with self.assertRaises(gg.FatEspError):
                gg.fat_esp_write_file(esp, "EFI/OC/config.plist", huge)
            self.assertEqual(esp.read_bytes(), before)
        self.run_esp(12, b"cfg", check)

    def test_missing_file_and_bad_volume(self):
        def check(esp, builder):
            with self.assertRaises(gg.FatEspError):
                gg.fat_esp_read_file(esp, "EFI/OC/missing.plist")
        self.run_esp(32, b"cfg", check)
        with tempfile.TemporaryDirectory() as td:
            esp = pathlib.Path(td) / "esp.raw"
            esp.write_bytes(b"\0" * 4096)
            with self.assertRaises(gg.FatEspError):
                gg.fat_esp_read_file(esp, "EFI/OC/config.plist")

    def test_strip_amfi_end_to_end(self):
        cfg = {"NVRAM": {"Add": {
            "7C436110-AB2A-4BBB-A880-FE41995C9F82": {
                "boot-args": "keepsyms=1 amfi_get_out_of_my_way=1 "
                             "amfi_force_policy=8 auxKCAtBoot=false"}}}}
        def check(esp, builder):
            with tempfile.TemporaryDirectory() as td:
                self.assertTrue(
                    gg.strip_amfi_force_policy(esp, pathlib.Path(td)))
                got = plistlib.loads(gg.fat_esp_read_file(
                    esp, "EFI/OC/config.plist"))["NVRAM"]["Add"][
                    "7C436110-AB2A-4BBB-A880-FE41995C9F82"]["boot-args"]
                self.assertNotIn("amfi_force_policy", got)
                self.assertIn("amfi_get_out_of_my_way=1", got)
                # Second run: nothing left to strip.
                self.assertFalse(
                    gg.strip_amfi_force_policy(esp, pathlib.Path(td)))
        self.run_esp(32, plistlib.dumps(cfg), check)

    def test_driver_never_shells_out_to_mcopy(self):
        source = DRIVER.read_text(encoding="utf-8")
        self.assertNotIn('"mcopy"', source)
        self.assertNotIn("'mcopy'", source)


if __name__ == "__main__":
    unittest.main()
