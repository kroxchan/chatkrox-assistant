import importlib.util
from pathlib import Path
import unittest
import struct

spec = importlib.util.spec_from_file_location(
    "flash_plan", Path(__file__).parents[1] / "tools" / "flash_preserving_config.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class FlashPlanTests(unittest.TestCase):
    def layout(self):
        return {"nvsfactory": (1, 2, 0x9000, 0x32000),
                "nvs": (1, 2, 0x3B000, 0xD2000),
                "otadata": (1, 0, 0x10D000, 0x2000),
                "phy_init": (1, 1, 0x10F000, 0x1000),
                "model": (1, 0x82, 0x110000, 0xF0000),
                "factory": (0, 0, 0x200000, 0x800000),
                "storage": (1, 0x82, 0xA00000, 0x600000)}

    def binary(self, layout, prefix=b"", flags=0):
        return prefix + b"".join(
            struct.pack("<HBBII16sI", 0x50AA, *value, name.encode(),
                        flags if name == "nvs" else 0)
            for name, value in layout.items()) + b"\xff" * 32

    def test_five_allowed_regions(self):
        module.validate_regions([(0, 0x7000), (0x8000, 0xC00),
                                 (0x110000, 0xE0000), (0x200000, 0x700000),
                                 (0xA00000, 0x600000)])

    def test_configuration_and_ota_regions_are_never_writable(self):
        for offset in (0x9000, 0x3B000, 0x10D000, 0x10F000):
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                module.validate_regions([(offset, 4096)])

    def test_overflow_empty_and_misaligned_images_fail(self):
        for item in ((0x8000, 4097), (0x110000, 0xF0001),
                     (0x200000, 0x800001), (0xA00000, 0x600001),
                     (0x200000, 0), (0x200001, 16)):
            with self.subTest(item=item), self.assertRaises(ValueError):
                module.validate_regions([item])

    def test_duplicates_fail(self):
        with self.assertRaises(ValueError):
            module.validate_regions([(0x200000, 10), (0x200000, 20)])

    def test_only_resource_type_transition_is_allowed(self):
        before, after = self.layout(), self.layout()
        before["littlefs_data"] = (1, 0x83, 0xA00000, 0x600000)
        del before["storage"]
        module.check_layout(before, after)
        after["nvs"] = (1, 2, 0x40000, 0xD2000)
        with self.assertRaises(ValueError):
            module.check_layout(before, after)

    def test_extra_partition_is_rejected(self):
        before, after = self.layout(), self.layout()
        after["unexpected"] = (1, 2, 0x3B000, 4096)
        with self.assertRaises(ValueError):
            module.check_layout(before, after)

    def test_binary_duplicate_and_overlapping_partition_are_rejected(self):
        prefix = struct.pack("<HBBII16sI", 0x50AA, 1, 2, 0x200000, 4096, b"nvs", 0)
        with self.assertRaises(ValueError):
            module.partition_table(self.binary(self.layout(), prefix))

    def test_binary_readonly_or_unknown_flags_are_rejected(self):
        for flag in (1, 2, 4):
            with self.subTest(flag=flag), self.assertRaises(ValueError):
                module.partition_table(self.binary(self.layout(), flags=flag))

    def test_matching_wrong_subtype_is_rejected(self):
        wrong = self.layout()
        wrong["nvs"] = (1, 1, 0x3B000, 0xD2000)
        with self.assertRaises(ValueError):
            module.check_layout(wrong, wrong)

    def test_binary_expected_layout_is_accepted(self):
        actual = module.partition_table(self.binary(self.layout()))
        module.check_layout(actual, actual)


if __name__ == "__main__":
    unittest.main()
