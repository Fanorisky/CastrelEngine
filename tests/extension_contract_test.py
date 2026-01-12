#!/usr/bin/env python3
"""Small negative fixtures for the Rook/native extension contract checker."""
import tempfile
import unittest
from pathlib import Path

import extension_contract


class ExtensionContractTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.lib = self.root / "lib"
        self.lib.mkdir()
        self.table = self.root / "extensions.inc"

    def tearDown(self):
        self.temp.cleanup()

    def check(self, rook, native):
        (self.lib / "api.rook").write_text(rook, encoding="utf-8")
        self.table.write_text(native, encoding="utf-8")
        return extension_contract.check(self.lib, self.table)

    def test_matching_array_and_scalar_contract(self):
        errors = self.check(
            "extern fn draw(points: [Float], enabled: Bool) -> [Int]\n",
            'EXT(draw, "ab", CV_ARRAY, cv_array(c, 0, nullptr), '
            '"arg0:[Float];result:[Int]")\n',
        )
        self.assertEqual(errors, [])

    def test_argument_mismatch_is_reported(self):
        errors = self.check(
            "extern fn draw(points: [Float], enabled: Bool)\n",
            'EXT(draw, "ai", CV_VOID, cv_void())\n',
        )
        self.assertTrue(any("parameter types differ" in error for error in errors))

    def test_return_mismatch_is_reported(self):
        errors = self.check(
            "extern fn ready(id: Int) -> Bool\n",
            'EXT(ready, "i", CV_INT, cv_int(1))\n',
        )
        self.assertTrue(any("return type differs" in error for error in errors))

    def test_argument_array_element_mismatch_is_reported(self):
        errors = self.check(
            "extern fn draw(points: [Float])\n",
            'EXT(draw, "a", CV_VOID, cv_void(), "arg0:[Int]")\n',
        )
        self.assertTrue(any("array element types differ" in error for error in errors))

    def test_return_array_element_mismatch_is_reported(self):
        errors = self.check(
            "extern fn model() -> [Int]\n",
            'EXT(model, "", CV_ARRAY, cv_array(c, 0, nullptr), "result:[Float]")\n',
        )
        self.assertTrue(any("array element types differ" in error for error in errors))

    def test_missing_and_extra_bindings_are_reported(self):
        errors = self.check(
            "extern fn ready() -> Bool\n",
            'EXT(unused, "", CV_VOID, cv_void())\n',
        )
        self.assertTrue(any("missing native extension" in error for error in errors))
        self.assertTrue(any("has no public Rook extern" in error for error in errors))


if __name__ == "__main__":
    unittest.main()
