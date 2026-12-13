"""Exercise the private compositor profile and the noc-x blur mask under Xvfb."""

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

    for attempt in range(2):
        panel.change_property(hint, Xatom.CARDINAL, 32, [32, 0, 64, 64])
        panel.map()
        db.sync()
        with subprocess.Popen([binary], env=env) as proc:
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
                bg.destroy()
                db.sync()
            finally:
                proc.terminate()
                proc.wait(timeout=5)
        if not attempt:
            edited = profile.read_bytes() + b"\n# Preserve user changes\n"
            profile.write_bytes(edited)
    db.close()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        check(sys.argv[1], Path(directory))
