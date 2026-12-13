"""Capture one shortcut in the focused X11 window."""
import ctypes
import select
import time

MODIFIERS = ('Shift', 'Lock', 'Ctrl', 'Mod1', 'Mod2', 'Mod3', 'Mod4', 'Mod5')


def capture(window_title=None, ignored_symbols=('Num_Lock',)):
    try:
        from Xlib import X, XK, display, error
    except ImportError as exc:
        raise ValueError('Recording shortcuts needs python-xlib.') from exc

    try:
        connection = display.Display()
    except error.DisplayError as exc:
        raise ValueError('Could not connect to X11 to record a shortcut.') from exc
    grabbed = False
    try:
        x11 = ctypes.CDLL('libX11.so.6')
        x11.XKeysymToString.argtypes = [ctypes.c_ulong]
        x11.XKeysymToString.restype = ctypes.c_char_p
        modifier_keys = {}
        symbols = {}
        for name, keycodes in zip(MODIFIERS, connection.get_modifier_mapping()):
            modifier_keys.update({code: name for code in keycodes if code})
            symbols[name] = {connection.keycode_to_keysym(keycode, 0) for keycode in keycodes if keycode}
        lock_keysyms = {XK.string_to_keysym(name) for name in ignored_symbols}
        ignored = {name for name, keysyms in symbols.items() if keysyms & lock_keysyms} | {'Lock'}

        screen = connection.screen()
        x, y = screen.width_in_pixels // 2, screen.height_in_pixels // 2
        if connection.has_extension('XINERAMA'):
            pointer = screen.root.query_pointer()
            for box in connection.xinerama_query_screens().screens:
                if (box.x <= pointer.root_x < box.x + box.width and box.y <= pointer.root_y < box.y + box.height):
                    x, y = box.x + box.width // 2, box.y + box.height // 2
                    break
        focused = screen.root.create_window(
            max(0, x - 200), max(0, y - 68), 400, 136, 1, screen.root_depth, override_redirect=True,
            background_pixel=0x171829, border_pixel=0xb4befe,
            event_mask=X.KeyPressMask | X.KeyReleaseMask | X.ExposureMask)
        focused.set_wm_name(window_title)
        focused.map()
        gc = focused.create_gc(foreground=0xfbe8a1, background=0x171829)
        muted = focused.create_gc(foreground=0xb4befe, background=0x171829)
        preview = 'Waiting for keys...'

        def draw():
            focused.clear_area()
            focused.draw_text(muted, 22, 28, 'noc-x    /    Press a shortcut')
            focused.draw_text(gc, 22, 71, preview)
            focused.draw_text(muted, 22, 114, 'Escape to cancel  |  Times out after 10 seconds')
            connection.flush()

        connection.sync()
        status = focused.grab_keyboard(False, X.GrabModeAsync, X.GrabModeAsync, X.CurrentTime)
        for _ in range(20):
            if status == X.GrabSuccess:
                break
            time.sleep(0.025)
            status = focused.grab_keyboard(False, X.GrabModeAsync, X.GrabModeAsync, X.CurrentTime)
        if status != X.GrabSuccess:
            raise ValueError('Could not grab the keyboard. Close any open menu and try again.')
        grabbed = True
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline:
            if not connection.pending_events():
                select.select([connection.fileno()], [], [], max(0, deadline - time.monotonic()))
                continue
            event = connection.next_event()
            if event.type == X.Expose:
                draw()
                continue
            if event.type not in (X.KeyPress, X.KeyRelease):
                continue
            held = [name for name in ('Ctrl', 'Shift', *MODIFIERS[3:])
                    if name not in ignored and event.state & (1 << MODIFIERS.index(name))]
            modifier = modifier_keys.get(event.detail)
            if modifier:
                if event.type == X.KeyPress and modifier not in ignored and modifier not in held:
                    held.append(modifier)
                elif event.type == X.KeyRelease and modifier in held:
                    held.remove(modifier)
                names = {'Mod1': 'Alt', 'Mod4': 'Super'}
                preview = ' + '.join([*(names.get(name, name) for name in held), '...'])
                draw()
                continue
            if event.type != X.KeyPress:
                continue
            symbol = x11.XKeysymToString(connection.keycode_to_keysym(event.detail, 0))
            if not symbol:
                continue
            key = symbol.decode('ascii')
            if key == 'Escape' and not held:
                return None
            return key, held, symbols
        return None
    except error.XError as exc:
        raise ValueError('The Settings window became unavailable while recording.') from exc
    finally:
        if grabbed:
            connection.ungrab_keyboard(X.CurrentTime)
        connection.close()
