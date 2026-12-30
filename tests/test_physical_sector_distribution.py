import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class PhysicalSectorDistributionTests(unittest.TestCase):
    def test_each_logical_block_uses_a_distinct_64k_region(self):
        header = (ROOT / "firmware/include/aegismem_phys_hal.h").read_text(encoding="utf-8")
        stride = int(re.search(r"PHYS_NOR_SECTOR_STRIDE\s+(\d+)U", header).group(1))
        base = int(re.search(r"PHYS_NOR_BASE_SECTOR\s+(\d+)U", header).group(1))
        blocks = 16
        sectors_per_64k = 16
        regions = {(base + block * stride) // sectors_per_64k for block in range(blocks)}
        self.assertEqual(stride, sectors_per_64k)
        self.assertEqual(len(regions), blocks)

    def test_last_logical_sector_fits_the_2mib_nor(self):
        header = (ROOT / "firmware/include/aegismem_phys_hal.h").read_text(encoding="utf-8")
        stride = int(re.search(r"PHYS_NOR_SECTOR_STRIDE\s+(\d+)U", header).group(1))
        base = int(re.search(r"PHYS_NOR_BASE_SECTOR\s+(\d+)U", header).group(1))
        last_sector = base + 15 * stride
        self.assertLess(last_sector, 512)


if __name__ == "__main__":
    unittest.main()
