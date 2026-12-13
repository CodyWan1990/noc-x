import os
from pathlib import Path
import runpy
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch


helper = runpy.run_path(str(Path(__file__).resolve().parents[1] / "assets/plugins/bspwm/bspwm_config.py"))


class BspwmColorsTest(unittest.TestCase):
    def setUp(self):
        home = TemporaryDirectory()
        self.addCleanup(home.cleanup)
        self.enterContext(patch.dict(os.environ, XDG_CONFIG_HOME=home.name))
        self.palette = Path(home.name) / "noc-x/bspwm/colors.conf"
        self.palette.parent.mkdir(parents=True)
        self.original = dict.fromkeys(helper["COLOR_KEYS"], "#111111")
        self.current = self.original.copy()
        self.update = helper["update_colors"]
        self.enterContext(patch.dict(self.update.__globals__, config=self.config))
        self.write_colors("#abcd00")

    def config(self, key, value=None):
        if value is None:
            return self.current[key]
        if key == "focused_border_color" and value == "#ff0000":
            raise ValueError("refused")
        self.current[key] = value

    def write_colors(self, color):
        self.palette.write_text("".join(f"{key} {color}\n" for key in self.current))

    def test_rollback_and_edited_palette(self):
        self.update("colors-apply")
        themed = self.current.copy()
        self.write_colors("#ff0000")
        with self.assertRaisesRegex(ValueError, "refused"):
            self.update("colors-apply")
        self.assertEqual(self.current, themed)
        with self.assertRaisesRegex(ValueError, "edited"):
            self.update("colors-restore")
        self.palette.write_text("border_width 9\n" * 4)
        with self.assertRaises(ValueError):
            self.update("colors-apply")
        self.assertEqual(self.current, themed)

    def test_restore_and_selective_undo(self):
        self.update("colors-apply")
        self.write_colors("#ddccbb")
        self.update("colors-apply")
        self.current.update(self.original)
        self.update("colors-restore")
        self.assertEqual(set(self.current.values()), {"#ddccbb"})
        self.current["normal_border_color"] = "#123456"
        self.update("colors-undo")
        self.update("colors-restore")
        self.assertEqual(self.current, dict(self.original, normal_border_color="#123456"))


if __name__ == "__main__":
    unittest.main()
