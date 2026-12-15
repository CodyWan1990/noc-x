"""Exercise the private compositor profile, blur, shadows and motion under Xvfb."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from Xlib import X, Xatom, display


def wait_for(process, predicate):
    deadline = time.monotonic() + 5
    while not predicate():
        assert process.poll() is None, "nx-picom exited"
        assert time.monotonic() < deadline, "Timed out waiting for nx-picom"
        time.sleep(0.05)


def check(binary, home):
    config = home / "xdg"
    config.mkdir()
    (config / "picom.conf").write_text("invalid! This profile belongs to system picom.")
    profile = config / "nx-picom/nx-picom.conf"
    env = dict(os.environ, HOME=str(home), XDG_CONFIG_HOME=str(config), LIBGL_ALWAYS_SOFTWARE="1")
    db = display.Display()
    screen = db.screen()
    root = screen.root
    hint = db.intern_atom("_NX_PICOM_BLUR_REGION")
    selection = db.intern_atom("_NX_PICOM_BLUR_S0")
    depth = next(d for d in screen.allowed_depths if d.depth == 32)
    visual = depth.visuals[0].visual_id
    colormap = root.create_colormap(visual, X.AllocNone)
    panel = root.create_window(32, 32, 128, 64, 0, 32, X.InputOutput, visual,
                               colormap=colormap, background_pixel=0, border_pixel=0, override_redirect=True)
    panel.set_wm_class("noctalia", "Noctalia")

    def contrast(x):
        data = root.get_image(x, 64, 8, 1, X.ZPixmap, 0xffffffff).data[::4]
        return max(data) - min(data)

    def pixel(x):
        return root.get_image(x, 64, 1, 1, X.ZPixmap, 0xffffffff).data[0]

    for attempt in range(2):
        panel.change_property(hint, Xatom.CARDINAL, 32, [32, 0, 64, 64])
        panel.map()
        db.sync()
        args = [binary]
        if attempt:
            args += ["--shadow", "--shell-shadows", "--shadow-radius", "12",
                     "--shadow-offset-x", "-12", "--shadow-offset-y", "-10"]
        with subprocess.Popen(args, env=env) as proc:
            try:
                wait_for(proc, lambda: db.get_selection_owner(selection))
                assert profile.is_file()
                if attempt:
                    assert profile.read_bytes() == edited
                bg = root.create_window(0, 0, 256, 128, 0, screen.root_depth,
                                        override_redirect=True, background_pixel=0)
                bg.map()
                bg.configure(sibling=panel, stack_mode=X.Below)
                gc = bg.create_gc(foreground=0xffffff)
                for x in range(0, 256, 8):
                    bg.fill_rectangle(gc, x, 0, 4, 128)
                db.sync()
                wait_for(proc, lambda: contrast(40) > 220 and contrast(80) < 40)
                panel.change_property(hint, Xatom.CARDINAL, 32, [])
                db.sync()
                wait_for(proc, lambda: contrast(80) > 220)
                if attempt:
                    # Sample the white stripes at the right edges of the shell shape and app.
                    assert pixel(128) == pixel(224) == 255
                    app = root.create_window(192, 32, 32, 64, 0, screen.root_depth, background_pixel=0xffffff)
                    app.map()
                    shadow = db.intern_atom("_NX_PICOM_SHADOW_REGION")
                    panel.change_property(shadow, Xatom.CARDINAL, 32, [52428, 32, 8, 64, 48])
                    db.sync()
                    wait_for(proc, lambda: pixel(224) < 200 and pixel(128) < 200)
                    # Only the visible shape casts a shadow, leaving the padding and interior clear.
                    assert pixel(160) == pixel(64) == 255
                    panel.change_property(shadow, Xatom.CARDINAL, 32, [13107, 32, 8, 64, 48])
                    wait_for(proc, lambda: 215 < pixel(128) < 250)
                    panel.change_property(shadow, Xatom.CARDINAL, 32, [])
                    wait_for(proc, lambda: pixel(128) == 255)
                    app.destroy()
                bg.destroy()
                db.sync()
            finally:
                proc.terminate()
                proc.wait(timeout=5)
        if not attempt:
            edited = profile.read_bytes() + b"\n# Preserve user changes\n"
            profile.write_bytes(edited)
    panel.destroy()
    db.sync()
    profile.write_text('backend = "xrender"; vsync = false;\n'
                       'animations = ({ triggers = ["size", "position"]; '
                       'preset = "geometry-change"; duration = 0.4; });\n')

    # The easing curve can reach the last visible pixel before the script ends.
    for speed, earliest, latest in (("0.5", 0.45, 1.2), ("2", 0.05, 0.3), ("0", 0, 0.12)):
        tile = root.create_window(0, 0, 64, 128, 0, screen.root_depth, background_pixel=0xffffff)
        with subprocess.Popen([binary, "--animation-speed", speed], env=env) as proc:
            try:
                wait_for(proc, lambda: db.get_selection_owner(selection))
                tile.map()
                db.sync()
                wait_for(proc, lambda: pixel(32) > 240 and pixel(191) <= 240)
                for edge, change in ((191, {"x": 128}), (255, {"width": 128})):
                    start = time.monotonic()
                    tile.configure(**change)
                    db.sync()
                    wait_for(proc, lambda: pixel(edge) > 240)
                    elapsed = time.monotonic() - start
                    assert earliest <= elapsed < latest, (speed, change, elapsed)
            finally:
                proc.terminate()
                proc.wait(timeout=5)
                tile.destroy()
                db.sync()
    db.close()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        check(sys.argv[1], Path(directory))
