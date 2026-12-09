import csv
import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]


def number(value):
    if not value:
        return None
    if value.endswith("M"):
        return int(value[:-1]) * 1024 * 1024
    return int(value, 0)


class PartitionTests(unittest.TestCase):
    def test_nvs_keeps_existing_data_offset_and_supports_atomic_recipe_rewrite(self):
        with (PROJECT / "partitions.csv").open(newline="", encoding="utf-8") as source:
            rows = [row for row in csv.reader(source) if row and not row[0].startswith("#")]
        partitions = {row[0].strip(): [value.strip() for value in row] for row in rows}

        nvs = partitions["nvs"]
        phy = partitions["phy_init"]
        factory = partitions["factory"]
        nvs_offset = number(nvs[3])
        nvs_size = number(nvs[4])
        phy_offset = number(phy[3])
        phy_size = number(phy[4])
        factory_offset = number(factory[3])

        self.assertEqual(0x9000, nvs_offset)
        self.assertGreaterEqual(nvs_size, 0xF000)
        self.assertEqual(0x18000, phy_offset)
        self.assertEqual(0x20000, factory_offset)
        self.assertLessEqual(nvs_offset + nvs_size, phy_offset)


    def test_factory_has_twelve_mebibytes_for_the_network_stack(self):
        with (PROJECT / "partitions.csv").open(newline="", encoding="utf-8") as source:
            rows = [row for row in csv.reader(source) if row and not row[0].startswith("#")]
        partitions = {row[0].strip(): [value.strip() for value in row] for row in rows}

        self.assertEqual(12 * 1024 * 1024, number(partitions["factory"][4]))


if __name__ == "__main__":
    unittest.main()
