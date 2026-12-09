import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]


def source(name):
    path = PROJECT / name
    return path.read_text(encoding="utf-8") if path.is_file() else ""


class ReleaseVersionTests(unittest.TestCase):
    def test_release_version_file_declares_0_9(self):
        self.assertEqual("0.9", source("version.txt").strip())

    def test_version_file_triggers_cmake_reconfiguration(self):
        cmake = source("CMakeLists.txt")
        self.assertIn("CMAKE_CONFIGURE_DEPENDS", cmake)
        self.assertIn('${CMAKE_CURRENT_LIST_DIR}/version.txt', cmake)

    def test_cmake_uses_the_release_version_before_creating_idf_components(self):
        cmake = source("CMakeLists.txt")
        self.assertIn(
            'file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/version.txt" PROJECT_VER',
            cmake,
        )
        definition = r'add_compile_definitions(BOCHOY_FIRMWARE_VERSION=\"${PROJECT_VER}\")'
        self.assertIn(definition, cmake)
        self.assertLess(
            cmake.index(definition),
            cmake.index('include($ENV{IDF_PATH}/tools/cmake/project.cmake)'),
        )

    def test_ui_uses_the_shared_version_instead_of_a_hardcoded_release(self):
        ui = source("components/ui_controller/ui_controller.c")
        self.assertIn('"v" BOCHOY_FIRMWARE_VERSION', ui)
        self.assertNotIn('"v0.8"', ui)
        self.assertNotIn('"v0.9"', ui)


if __name__ == "__main__":
    unittest.main()
