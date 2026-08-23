import pathlib
import unittest

from check_portable_boundary import scan_files, scan_tree


class PortableBoundaryTest(unittest.TestCase):
    def test_rejects_platform_headers_and_lifecycle_calls(self):
        fixture = pathlib.Path(__file__).parent / "fixtures" / "boundary_bad.c"

        violations = scan_files([fixture])
        rules = {violation.rule for violation in violations}

        self.assertIn("platform-header", rules)
        self.assertIn("lvgl-platform-lifecycle", rules)

    def test_current_shared_tree_is_portable(self):
        root = pathlib.Path(__file__).parents[1]
        self.assertEqual([], scan_tree(root))


if __name__ == "__main__":
    unittest.main()
