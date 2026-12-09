import unittest
from pathlib import Path


PROJECT_DIR = Path(__file__).resolve().parents[1]


class HttpControllerBuildTest(unittest.TestCase):
    def test_main_target_compiles_the_http_controller_component(self):
        main_cmake = (PROJECT_DIR / "main" / "CMakeLists.txt").read_text(
            encoding="utf-8"
        )

        self.assertIn("        http_controller\n", main_cmake)


if __name__ == "__main__":
    unittest.main()
