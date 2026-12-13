import os
from pathlib import Path
import runpy
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch


HOOK = Path(__file__).resolve().parents[1] / "assets/templates/toolkit.py"


class ToolkitTest(unittest.TestCase):
    def setUp(self):
        home = TemporaryDirectory()
        self.addCleanup(home.cleanup)
        self.root = Path(home.name)
        self.config = self.root / "config dir"
        for theme in ("adw-gtk3", "adw-gtk3-dark"):
            (self.root / ".themes" / theme).mkdir(parents=True)

    def run_hook(self, name, mode="dark", check=True):
        return subprocess.run([sys.executable, HOOK, name, mode], check=check, capture_output=True,
                              env={"HOME": str(self.root), "XDG_CONFIG_HOME": str(self.config), "PATH": ""})

    def put(self, name, text):
        path = self.config / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        return path

    def test_gtk_independent_and_reversible(self):
        original = 'Net/IconThemeName "Icons"\nNet/ThemeName "Old"\n'
        settings = self.put("xsettingsd/xsettingsd.conf", original)
        for version in ("4", "3"):
            folder = f"gtk-{version}.0"
            css = self.put(folder + "/gtk.css", "/* existing */\n")
            colors = self.put(folder + "/noctalia.css", "")
            name = "gtk" + version
            self.run_hook(name)
            self.run_hook(name)
            self.assertEqual(css.read_text(), '/* existing */\n@import url("noctalia.css");\n')
            self.assertEqual(settings.read_text(), original.replace("Old", "adw-gtk3-dark") if version == "3" else original)
            self.run_hook(name, "light")
            if version == "3":
                self.assertIn('"adw-gtk3"', settings.read_text())
            self.run_hook(name, "undo")
            self.assertEqual(settings.read_text(), original)
            self.assertEqual(css.read_text(), "/* existing */\n")
            self.assertFalse(colors.exists())

    def test_gtk_without_settings_daemon(self):
        self.put("gtk-3.0/noctalia.css", "")
        settings = self.put("gtk-3.0/settings.ini", "[Settings]\ngtk-icon-theme-name=Icons\n")
        self.run_hook("gtk3")
        self.assertIn("gtk-theme-name=adw-gtk3-dark", settings.read_text())
        self.run_hook("gtk3", "undo")
        self.assertEqual(settings.read_text(), "[Settings]\ngtk-icon-theme-name=Icons\n")

    def test_same_mode_switch_uses_reloadable_theme(self):
        self.enterContext(patch.dict(os.environ, HOME=str(self.root), XDG_CONFIG_HOME=str(self.config), XDG_DATA_HOME=""))
        gtk = runpy.run_path(str(HOOK))["gtk"]
        self.enterContext(patch.dict(gtk.__globals__, reload_xsettings=lambda path: True, sync_gsettings=lambda *_: None))
        for version in ("3", "4"):
            base = self.root / f".themes/adw-gtk3-dark/gtk-{version}.0"
            base.mkdir()
            (base / "gtk.css").write_text("/* base */")
        settings = self.put("xsettingsd/xsettingsd.conf", 'Net/ThemeName "Old"\n')
        css = self.put("gtk-3.0/gtk.css", '/* mine */\n@import url("noctalia.css");\n')
        colors = self.put("gtk-3.0/noctalia.css", "/* first */")
        gtk("3", "dark")
        self.assertEqual(css.read_text(), "/* mine */\n")
        self.assertIn('"Noc-X-A"', settings.read_text())
        colors.write_text("/* second */")
        gtk("3", "dark")
        self.assertIn('"Noc-X-B"', settings.read_text())
        themes = self.root / ".local/share/themes"
        for slot in ("A", "B"):
            for leaf in ("gtk.css", "gtk-dark.css"):
                self.assertIn(colors.as_uri(), (themes / f"Noc-X-{slot}/gtk-3.0" / leaf).read_text())
        self.put("gtk-4.0/noctalia.css", ":root { --window-bg-color: var(--noc-x-window-bg-color, #abcdef); }")
        gtk("4", "dark")
        self.assertIn("--noc-x-window-bg-color: #abcdef;", (themes / "Noc-X-A/gtk-4.0/gtk.css").read_text())
        gtk("3", "undo")
        self.assertEqual(settings.read_text(), 'Net/ThemeName "Old"\n')
        self.assertIn("noctalia.css", (self.config / "gtk-4.0/gtk.css").read_text())

    def test_qt_preserves_sections_and_manual_override(self):
        original = "[Appearance]\nstyle=Fusion\ncolor_scheme_path=old\ncustom_palette=false\n[Other]\ncustom_palette=false\n"
        for name in ("qt5ct", "qt6ct"):
            self.put(f"{name}/colors/noctalia.conf", "palette")
            self.put(f"{name}/{name}.conf", original)
        self.run_hook("qt")
        self.run_hook("qt", "light")
        for name in ("qt5ct", "qt6ct"):
            path = self.config / name / f"{name}.conf"
            palette = path.parent / "colors/noctalia.conf"
            self.assertEqual(path.read_text(), original.replace("old", str(palette)).replace("false", "true", 1))
        path.write_text(path.read_text().replace(str(palette), "manual") + "keep=1\n")
        self.run_hook("qt", "undo")
        self.assertEqual((self.config / "qt5ct/qt5ct.conf").read_text(), original)
        self.assertIn("color_scheme_path=manual\n", path.read_text())
        self.assertIn("custom_palette=true\n", path.read_text())
        self.assertIn("keep=1", path.read_text())
        self.assertFalse(palette.exists())

    def test_qt_fresh_config_and_duplicate_keys(self):
        for name in ("qt5ct", "qt6ct"):
            self.put(f"{name}/colors/noctalia.conf", "palette")
        path = self.put("qt5ct/qt5ct.conf", "[Appearance]\ncustom_palette=true\ncustom_palette=false\n")
        self.assertNotEqual(self.run_hook("qt", check=False).returncode, 0)
        self.assertEqual(path.read_text().count("custom_palette"), 2)
        path.unlink()
        self.run_hook("qt")
        self.assertIn("[Appearance]\n", path.read_text())
        self.run_hook("qt", "undo")
        self.assertFalse(path.exists())


if __name__ == "__main__":
    unittest.main()
