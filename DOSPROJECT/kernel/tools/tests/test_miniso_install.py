import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


SCRIPT = Path(__file__).resolve().parents[1] / "miniso_install.py"
SECTOR_SIZE = 512
APP_BASE = 0x40000000


def sample_elf():
    image = bytearray(0x101)
    ident = b"\x7fELF\x01\x01\x01" + b"\0" * 9
    struct.pack_into(
        "<16sHHIIIIIHHHHHH", image, 0, ident, 2, 3, 1, APP_BASE,
        52, 0, 0, 52, 32, 1, 40, 0, 0,
    )
    struct.pack_into(
        "<IIIIIIII", image, 52, 1, 0x100, APP_BASE, APP_BASE, 1, 1, 5, 0x1000,
    )
    image[0x100] = 0xC3
    return bytes(image)


class MiniSOInstallTests(unittest.TestCase):
    def setUp(self):
        self.temporary_directory = tempfile.TemporaryDirectory()
        self.root = Path(self.temporary_directory.name)
        self.disk = self.root / "miniso.disk"
        self.app = self.root / "hello.elf"
        self.disk.write_bytes(b"\0" * (4 * 1024 * 1024))
        self.app.write_bytes(sample_elf())

    def tearDown(self):
        self.temporary_directory.cleanup()

    def run_importer(self, *arguments):
        return subprocess.run(
            [sys.executable, str(SCRIPT), "--disk", str(self.disk),
             "--app", str(self.app), *arguments],
            capture_output=True, text=True, check=False,
        )

    def test_imports_app_and_creates_expected_filesystem_entries(self):
        result = self.run_importer()
        self.assertEqual(result.returncode, 0, result.stderr)

        disk = self.disk.read_bytes()
        self.assertEqual(len(disk), 4 * 1024 * 1024)
        self.assertEqual(
            struct.unpack_from("<8sIIII", disk),
            (b"MINISOF1", 1, 8192, 64, 9),
        )
        entries = [
            struct.unpack_from("<IIIIB44s3s", disk, 512 + index * 64)
            for index in range(3)
        ]
        self.assertEqual(entries[0][5].split(b"\0", 1)[0], b"PROGRAMS")
        self.assertEqual(entries[1][5].split(b"\0", 1)[0], b"INSTALL")
        self.assertEqual(entries[2][:5], (3, 2, 9, len(sample_elf()), 0))
        offset = entries[2][2] * SECTOR_SIZE
        self.assertEqual(disk[offset:offset + len(sample_elf())], sample_elf())

    def test_rejects_duplicate_package_without_changing_disk(self):
        first = self.run_importer()
        self.assertEqual(first.returncode, 0, first.stderr)
        original = self.disk.read_bytes()

        second = self.run_importer()
        self.assertNotEqual(second.returncode, 0)
        self.assertEqual(self.disk.read_bytes(), original)

    def test_rejects_invalid_elf_without_formatting_disk(self):
        self.app.write_bytes(b"not an ELF")
        result = self.run_importer()
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(self.disk.read_bytes(), b"\0" * (4 * 1024 * 1024))


if __name__ == "__main__":
    unittest.main()
