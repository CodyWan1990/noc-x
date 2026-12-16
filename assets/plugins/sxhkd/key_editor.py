#!/usr/bin/env python3
"""List and edit the main sxhkd config, and reload the daemon on this display."""
from collections import Counter
from contextlib import contextmanager, ExitStack
import fcntl
import getopt
import hashlib
from itertools import product
import json
from math import prod
import os
from pathlib import Path
import re
import runpy
import signal
import stat
import sys
import tempfile

GENERAL = 'General'
SPACE = ' \t\r\v\f'
ACTION_LABEL = '# Action: '
SIMPLE_CHORD = re.compile(
    r'(?:(?:super|hyper|meta|alt|control|ctrl|shift|mode_switch|lock|mod[1-5]|any)\s*\+\s*)*'
    r'~?@?[A-Za-z0-9_]+'
)
SEQUENCE_TOKEN = re.compile(r'\\.|[{}]')
ASCII_RANGE = re.compile(r'[0-9]-[0-9]|[a-z]-[a-z]|[A-Z]-[A-Z]')
WINDOW_DIRECTION = re.compile(
    r'bspc\s+node\s+(-f|--focus|-s|--swap|-n|--to-node)\s+([\'"]?)'
    r'(west|south|north|east)(?:\.[!A-Za-z0-9_]+)*\2(?:\s+--follow)?'
)
DIRECTION_LAYOUTS = {
    'Arrow keys': {'west': 'Left', 'south': 'Down', 'north': 'Up', 'east': 'Right'},
    'Vim keys': {'west': 'h', 'south': 'j', 'north': 'k', 'east': 'l'},
}


def default_config(env):
    return Path(env.get('XDG_CONFIG_HOME', Path(env.get('HOME') or Path.home()) / '.config')) / 'sxhkd/sxhkdrc'


def display_name(value):
    return re.sub(r'\.\d+$', '', value.removeprefix('unix/'))


@contextmanager
def active_config():
    display = display_name(os.environ.get('DISPLAY', ''))
    with ExitStack() as stack:
        matches = []
        for proc in Path('/proc').iterdir() if display else ():
            if not proc.name.isdecimal():
                continue
            try:
                if proc.stat().st_uid != os.getuid() or (proc / 'comm').read_text().strip() != 'sxhkd':
                    continue
                pidfd = os.pidfd_open(int(proc.name))
                stack.callback(os.close, pidfd)
                if Path(os.readlink(proc / 'exe')).name != 'sxhkd':
                    continue
                env = dict(value.split('=', 1) for value in os.fsdecode((proc / 'environ').read_bytes()).split('\0')
                           if value.startswith(('DISPLAY=', 'XDG_CONFIG_HOME=', 'HOME=')))
                if display_name(env.get('DISPLAY', '')) != display:
                    continue
                args = os.fsdecode((proc / 'cmdline').read_bytes()).rstrip('\0').split('\0')[1:]
                opts, _ = getopt.gnu_getopt(args, 'hvm:t:c:r:s:a:')
                configs = [Path(arg) for opt, arg in opts if opt == '-c']
                path = configs[-1] if configs else default_config(env)
                if not path.is_absolute():
                    path = (proc / 'cwd').resolve(strict=True) / path
                matches.append((path.resolve(), pidfd))
            except (FileNotFoundError, ProcessLookupError, PermissionError):
                continue
        if len(matches) > 1:
            raise ValueError('More than one sxhkd daemon is running on this display.')
        yield matches[0] if matches else (default_config(os.environ).resolve(), None)


def heading(lines, index):
    line = lines[index].rstrip(SPACE + '\n')
    if lines[index].startswith(ACTION_LABEL):
        return ''
    if line.startswith('##'):
        return line.lstrip('#').strip(' \t─-')
    if (line.startswith('#') and (index == 0 or not lines[index - 1].strip())
            and (index + 1 == len(lines) or not lines[index + 1].startswith('#')
                 or lines[index + 1].startswith(ACTION_LABEL))):
        return line[1:].strip()
    return ''


def parse(lines):
    sections = [(GENERAL, 0)]
    bindings = []
    hotkey = None
    parts = []
    for index, line in enumerate(lines):
        value = line.strip(SPACE + '\n')
        if not value or line.startswith('#'):
            name = heading(lines, index) if not parts and hotkey is None else ''
            if name:
                sections.append((name, index + 1))
            continue
        parts.append((index, value))
        if value.endswith('\\'):
            continue
        logical = ''.join(text[:-1] for _, text in parts[:-1]) + value
        positions = [position for position, _ in parts]
        parts = []
        if line[0] not in SPACE:
            hotkey = (logical, positions)
        elif hotkey is not None:
            keys, key_lines = hotkey
            before_key = key_lines[0] - 1
            label_line = before_key if before_key >= 0 and lines[before_key].startswith(ACTION_LABEL) else None
            label = lines[label_line][len(ACTION_LABEL):].strip() if label_line is not None else ''
            bindings.append(dict(line=key_lines[0], section=sections[-1][0], keys=keys, command=logical,
                                 label=label, label_line=label_line, key_lines=key_lines, command_lines=positions))
            hotkey = None
    return sections, bindings


def read_config(path):
    fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW)
    with os.fdopen(fd, 'rb') as stream:
        info = os.fstat(fd)
        if not stat.S_ISREG(info.st_mode):
            raise ValueError('The sxhkd config must be a regular file.')
        return info, stream.read()


def split_lines(source):
    lines = source.decode('utf-8').split('\n')
    return [line + '\n' for line in lines[:-1]] + ([lines[-1]] if lines[-1] else [])


def insert_binding(lines, sections, bindings, name, block, newline):
    starts = [index for index, (section, _) in enumerate(sections) if section == name]
    if starts:
        section_index = starts[-1]
        start = sections[section_index][1]
        limit = sections[section_index + 1][1] - 1 if section_index + 1 < len(sections) else len(lines)
        end = max((bind['command_lines'][-1] + 1 for bind in bindings if start <= bind['line'] < limit), default=start)
    else:
        end = len(lines)
        block = [f'## {name}{newline}', *block]
    if end and not lines[end - 1].endswith('\n'):
        lines[end - 1] += newline
    if end and lines[end - 1].strip() and (not starts or end > start):
        block.insert(0, newline)
    if end < len(lines) and lines[end].strip():
        block.append(newline)
    lines[end:end] = block


def chord_key(keys):
    if not SIMPLE_CHORD.fullmatch(keys):
        return keys
    *modifiers, key = re.split(r'\s*\+\s*', keys)
    return '+'.join([*sorted('ctrl' if name == 'control' else name for name in modifiers), key])


def sequence_options(group):
    choices = []
    for value in group.split(','):
        if not value:
            return []
        if len(value.encode()) == 3 and value[1:2] == '-':
            if not ASCII_RANGE.fullmatch(value) or value[0] > value[2]:
                return []
            choices.extend(chr(code) for code in range(ord(value[0]), ord(value[2]) + 1))
        else:
            choices.append('' if value == '_' else value)
    return choices


def expand_sequences(expression):
    chunks = []
    start = 0
    in_group = False
    for match in SEQUENCE_TOKEN.finditer(expression):
        token = match[0]
        if token == '{' and not in_group:
            chunks.append([expression[start:match.start()]])
            start, in_group = match.end(), True
        elif token == '}' and in_group:
            choices = sequence_options(expression[start:match.start()])
            if not choices:
                return [], True
            chunks.append(choices)
            start, in_group = match.end(), False
        elif in_group or token == '}':
            # shortcut: keep nested or escaped alternatives grouped until their full sxhkd syntax can be preserved.
            return [], True
    if in_group:
        return [], True
    grouped = bool(chunks)
    chunks.append([expression[start:]])
    if prod(map(len, chunks)) > 256:
        return [], True
    # sxhkd advances the leftmost sequence first.
    return [''.join(reversed(parts)) for parts in product(*reversed(chunks))], grouped


def split_pairs(keys, command):
    if '{' not in keys:
        return []
    hotkeys, _ = expand_sequences(keys)
    hotkeys = [hotkey.strip() for hotkey in hotkeys]
    if len(hotkeys) < 2 or any(not SIMPLE_CHORD.fullmatch(chord.strip())
                              for hotkey in hotkeys for chord in re.split(r'[;:]', hotkey)):
        return []
    # sxhkd can cycle commands on repeated keys. Separate bindings lose that behavior.
    if len({chord_key(hotkey) for hotkey in hotkeys}) != len(hotkeys):
        return []
    commands, grouped = expand_sequences(command)
    if not grouped:
        commands *= len(hotkeys)
    if len(commands) != len(hotkeys) or any(not cmd.strip() or cmd != cmd.strip() or cmd.endswith('\\') for cmd in commands):
        return []
    return list(zip(hotkeys, commands))


def window_directions(pairs):
    if len(pairs) != 4:
        return []
    matches = [WINDOW_DIRECTION.fullmatch(command) for _, command in pairs]
    if not all(matches):
        return []
    actions = {'--focus': '-f', '--swap': '-s', '--to-node': '-n'}
    if len({actions.get(match[1], match[1]) for match in matches}) != 1:
        return []
    directions = [match[3] for match in matches]
    return directions if len(set(directions)) == 4 else []


def direction_keys(keys, command, layout):
    pairs = split_pairs(keys, command)
    directions = window_directions(pairs)
    if not directions or layout not in DIRECTION_LAYOUTS:
        raise ValueError('Choose a layout for a four-way window shortcut.')
    prefixes = [re.sub(r'\w+$', '', keys) for keys, _ in pairs]
    targets = [DIRECTION_LAYOUTS[layout][direction] for direction in directions]
    if len(set(prefixes)) == 1:
        return prefixes[0] + '{' + ','.join(targets) + '}'
    return '{' + ','.join(prefix + target for prefix, target in zip(prefixes, targets)) + '}'


def separate_lines(pairs, label, indent, newline):
    block, locations = [], []
    for keys, command in pairs:
        block.extend(label)
        locations.append(len(block))
        block.extend([keys + newline, indent + command + newline, newline])
    return block[:-1], locations


def separate_binding(lines, bindings, selected, pairs, newline):
    label_line = selected['label_line']
    label = [lines[label_line]] if label_line is not None else []
    positions = ([label_line] if label else []) + selected['key_lines'] + selected['command_lines']
    start = positions[0]
    first_command = lines[selected['command_lines'][0]]
    indent = first_command[:len(first_command) - len(first_command.lstrip(SPACE))]
    block, locations = separate_lines(pairs, label, indent, newline)
    for index in reversed(positions):
        del lines[index]
    lines[start:start] = block
    expected = binding_contents(bind for bind in bindings if bind is not selected)
    expected.update((selected['section'], keys, command, selected['label']) for keys, command in pairs)
    return expected, [start + index for index in locations]


def shortcut_keys(keys, command):
    pairs = split_pairs(keys, command)
    return {chord_key(variant) for variant, _ in pairs} if pairs else {chord_key(keys)}


def edit(lines, sections, bindings, operation, args, newline):
    line, separator, member = args[0].partition(':')
    position = int(line)
    selected = next((bind for bind in bindings if bind['line'] == position), None)
    if selected is None and (position != -1 or operation != 'save' or separator):
        raise ValueError('The shortcut has changed. Refresh from disk and select it again.')
    if operation == 'split' or separator:
        pairs = split_pairs(selected['keys'], selected['command'])
        if not pairs:
            raise ValueError('This group cannot be split into distinct shortcuts safely.')
        if separator and (operation == 'split' or not member.isascii() or not member.isdecimal()
                          or int(member) >= len(pairs) or window_directions(pairs)):
            raise ValueError('The shortcut has changed. Refresh from disk and select it again.')
        expected, locations = separate_binding(lines, bindings, selected, pairs, newline)
        if not separator:
            return expected
        sections, bindings = parse(lines)
        if binding_contents(bindings) != expected:
            raise ValueError('This edit would change how sxhkd reads the config. Check the surrounding lines.')
        return edit(lines, sections, bindings, operation, [str(locations[int(member)]), *args[1:]], newline)
    expected = binding_contents(bind for bind in bindings if bind is not selected)
    label_line = selected['label_line'] if selected else None
    existing_label = [label_line] if label_line is not None else []
    if operation == 'remove':
        for index in reversed(existing_label + selected['key_lines'] + selected['command_lines']):
            del lines[index]
        return expected
    first_command = lines[selected['command_lines'][0]] if selected else '    '
    indent = first_command[:len(first_command) - len(first_command.lstrip(SPACE))]
    name, keys, command, *labels = (value.strip() for value in args[1:])
    label = labels[0] if labels else selected['label'] if selected else ''
    if not all((name, keys, command)) or any(re.search(r'[\x00-\x08\x0a-\x1f\x7f]', value)
                                             for value in (name, keys, command, label)):
        raise ValueError('Enter a section, hotkey, and command. Use one line per field.')
    if name not in dict(sections) and name != name.strip('─-# \t'):
        raise ValueError('Choose a section name without leading or trailing heading markers.')
    if keys.startswith('#') or keys.endswith('\\') or command.endswith('\\'):
        raise ValueError('Enter a complete sxhkd hotkey and command.')
    # shortcut: sxhkd validates expansions and keysyms on reload, until it offers a parse-only command.
    used_keys = shortcut_keys(selected['keys'], selected['command']) if selected else set()
    new_keys = shortcut_keys(keys, command) - used_keys
    if new_keys and any(new_keys & shortcut_keys(bind['keys'], bind['command']) for bind in bindings if bind is not selected):
        raise ValueError('That hotkey is already in this config.')
    label_block = [ACTION_LABEL + label + newline] if label else []
    if not selected:
        pairs = split_pairs(keys, command)
        if not pairs or window_directions(pairs):
            pairs = [(keys, command)]
        block, _ = separate_lines(pairs, label_block, indent, newline)
        insert_binding(lines, sections, bindings, name, block, newline)
        expected.update((name, key, cmd, label) for key, cmd in pairs)
        return expected
    expected[name, keys, command, label] += 1
    new_parts = [[keys + newline], [indent + command + newline]]
    if selected:
        parts = [selected['key_lines'], selected['command_lines']]
        for index, field in enumerate(('keys', 'command')):
            if selected[field] == (keys, command)[index]:
                new_parts[index] = [lines[line] for line in parts[index]]
        if name == selected['section']:
            for indexes, block in reversed(list(zip(parts, new_parts))):
                if [lines[index] for index in indexes] != block:
                    lines[indexes[0]] = block[0]
                    for index in reversed(indexes[1:]):
                        del lines[index]
            if label != selected['label']:
                lines[label_line if existing_label else position:position] = label_block
            return expected
        if existing_label and label == selected['label']:
            label_block = [lines[label_line]]
        for index in reversed(existing_label + parts[0] + parts[1]):
            del lines[index]
        sections, bindings = parse(lines)
    block = label_block + new_parts[0] + new_parts[1]
    if not block[-1].endswith('\n'):
        block[-1] += newline
    insert_binding(lines, sections, bindings, name, block, newline)
    return expected


def binding_contents(bindings):
    return Counter((bind['section'], bind['keys'], bind['command'], bind['label']) for bind in bindings)


def write_config(path, info, original, updated):
    if info.st_uid != os.getuid() or info.st_nlink != 1:
        raise ValueError('The sxhkd config must be owned by you and have a single file link.')
    with tempfile.NamedTemporaryFile(dir=path.parent, prefix='.sxhkd-', delete=False) as stream:
        staged = Path(stream.name)
        try:
            stream.write(updated)
            stream.flush()
            os.fchmod(stream.fileno(), stat.S_IMODE(info.st_mode))
            current, content = read_config(path)
            if (current.st_dev, current.st_ino, current.st_ctime_ns) != (info.st_dev, info.st_ino, info.st_ctime_ns) or content != original:
                raise ValueError('The sxhkd config changed during the write. Refresh from disk and try again.')
            staged.replace(path)
        finally:
            staged.unlink(missing_ok=True)


ACTION_TITLES = {
    'dmenu_run': 'Open app launcher', 'rofi -show drun': 'Open app launcher',
    'rofi -show run': 'Run a command', 'rofi -show window': 'Switch windows',
    'pkill -USR1 -x sxhkd': 'Reload keyboard shortcuts',
    'playerctl play-pause': 'Play or pause media', 'playerctl next': 'Next track',
    'playerctl previous': 'Previous track', 'playerctl stop': 'Stop playback',
    'wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle': 'Toggle sound',
    'wpctl set-mute @DEFAULT_AUDIO_SOURCE@ toggle': 'Toggle microphone',
    'pactl set-sink-mute @DEFAULT_SINK@ toggle': 'Toggle sound',
    'bspc node -k': 'Force close window', 'bspc node -s biggest': 'Swap with largest window',
    'bspc node -f next.local': 'Focus next window', 'bspc node -f prev.local': 'Focus previous window',
    'bspc node -f last': 'Focus last window',
}


def action_title(command):
    if command in ACTION_TITLES:
        return ACTION_TITLES[command]
    if command in ('kitty', 'alacritty', 'urxvt', 'xterm', 'wezterm', 'ghostty', 'xfce4-terminal'):
        return 'Open terminal'
    if match := re.fullmatch(r'set -- (\d+);\s*if \[ "\$\(bspc query -D -d focused --names\)" = "\$1" \];\s*'
                             r'then bspc desktop -f last;\s*else bspc desktop -f "\$1";\s*fi', command):
        return f'Switch to workspace {match[1]} (press again to go back)'
    if match := re.fullmatch(r'bspc (desktop -f|node -d) ([\'"]?)\^?(\d+)\2(?: --follow)?', command):
        action = 'Switch to' if match[1] == 'desktop -f' else 'Move window to'
        return f'{action} workspace {match[3]}'
    if match := re.fullmatch(r'bspc node -t (tiled|pseudo_tiled|floating|fullscreen)', command):
        return 'Set window to ' + match[1].replace('_', '-')
    if match := re.fullmatch(r'bspc node -g (marked|locked|sticky|private|hidden)', command):
        return f'Toggle {match[1]} window flag'
    if match := re.fullmatch(r'bspc node -f @(parent|brother|first|second)', command):
        return f'Focus {match[1]} node'
    if match := re.fullmatch(r'bspc node -v (-?\d+) (-?\d+)', command):
        x, y = map(int, match.groups())
        if bool(x) != bool(y):
            direction = ('left' if x < 0 else 'right') if x else ('up' if y < 0 else 'down')
            return f'Move window {direction} by {abs(x or y)} px'
    if match := re.fullmatch(r'bspc node -z (left|right|top|bottom) (-?\d+) (-?\d+)', command):
        edge = match[1]
        offset = int(match[2] if edge in ('left', 'right') else match[3])
        action = 'Expand' if (offset < 0) == (edge in ('left', 'top')) else 'Shrink'
        return f'{action} window from {edge} by {abs(offset)} px'
    if match := re.fullmatch(r'bspc node -o (0\.\d+)', command):
        return f'Preselect {float(match[1]):.0%} split'
    if match := re.fullmatch(r'(?:wpctl set-volume @DEFAULT_AUDIO_SINK@ (\d+)%([+-])|'
                             r'pactl set-sink-volume @DEFAULT_SINK@ ([+-])(\d+)%)', command):
        action = 'Increase' if (match[2] or match[3]) == '+' else 'Decrease'
        return f'{action} volume by {match[1] or match[4]}%'
    if match := re.fullmatch(r'gtk-launch ([\w.+-]+)', command):
        return 'Open ' + match[1].removesuffix('.desktop').split('.')[-1]
    if match := re.fullmatch(r'(?:python3?|bash|sh) ([\w./+][\w./+-]*)', command):
        return 'Run ' + Path(match[1]).name
    if re.fullmatch(r'[\w./+-]+', command):
        return 'Run ' + Path(command).name
    return ''


def result(path, source, running):
    lines = split_lines(source)
    sections, bindings = parse(lines)
    rows = []
    banner = ''
    start = 0
    for bind in bindings:
        row = {key: bind[key] for key in ('line', 'section', 'keys', 'command', 'label')}
        # The stock bspwm config surrounds section names with single # lines.
        for i in range(start, bind['line']):
            if lines[i].startswith('##'):
                banner = ''
            elif i and lines[i].startswith('# ') and lines[i - 1].strip() == lines[i + 1].strip() == '#':
                banner = lines[i][2:].strip()
        start = bind['command_lines'][-1] + 1
        if banner:
            row['category'] = banner[0].upper() + banner[1:]
        before = lines[bind['line'] - 1] if bind['line'] else ''
        if before.startswith('# ') and bind['label_line'] is None:
            comment = before[2:].strip()
            if comment and (banner or comment != bind['section']):
                row['comment'] = comment[0].upper() + comment[1:]
        pairs = split_pairs(bind['keys'], bind['command'])
        directions = window_directions(pairs)
        row.update(splitCount=len(pairs), directional=bool(directions))
        if directions:
            action = WINDOW_DIRECTION.fullmatch(pairs[0][1])[1]
            verb = 'Focus' if action in ('-f', '--focus') else 'Swap' if action in ('-s', '--swap') else 'Move'
            row['title'] = f'{verb} windows by direction'
            keysyms = [re.search(r'\w+$', keys)[0] for keys, _ in pairs]
            row['layout'] = next((name for name, layout in DIRECTION_LAYOUTS.items()
                                  if keysyms == [layout[direction] for direction in directions]), '')
        elif pairs:
            row['members'] = [dict(keys=keys, command=command, title=action_title(command)) for keys, command in pairs]
        else:
            row['title'] = action_title(bind['command'])
        rows.append(row)
    return dict(path=str(path), revision=hashlib.sha256(source).hexdigest(), running=running,
                sections=list(dict.fromkeys(name for name, _ in sections)), bindings=rows)


def capture(window_title):
    read_keys = runpy.run_path(str(Path(__file__).with_name('x11_keys.py')))['capture']
    captured = read_keys(window_title, ignored_symbols=('Num_Lock', 'Scroll_Lock'))
    if captured is None:
        return {'cancelled': True}
    from Xlib import XK

    key, held, symbols = captured
    names = {name: name.lower() for name in held}
    for alias in ('Alt', 'Super'):
        keysyms = {XK.string_to_keysym(alias + side) for side in ('_L', '_R')}
        matching = [name for name, assigned in symbols.items() if assigned & keysyms]
        if len(matching) == 1 and matching[0] in names and matching[0].startswith('Mod'):
            names[matching[0]] = alias.lower()
    chord = ' + '.join([*names.values(), key])
    if not SIMPLE_CHORD.fullmatch(chord):
        raise ValueError('That key does not have a supported sxhkd name.')
    return {'chord': chord}


def main(args):
    operation, *values = args
    if operation == 'apps' and not values:
        try:
            from gi.repository import Gio
        except ImportError as error:
            raise ValueError('The application picker needs Python GObject bindings.') from error
        apps = [dict(name=app.get_display_name(), id=app.get_id()) for app in Gio.AppInfo.get_all()
                if app.should_show() and re.fullmatch(r'[a-zA-Z0-9_][a-zA-Z0-9_.+-]*\.desktop', app.get_id() or '')]
        return {'apps': sorted(apps, key=lambda app: app['name'].casefold())}
    if operation == 'capture' and len(values) == 1 and values[0]:
        return capture(values[0])
    if operation == 'direction' and len(values) == 3:
        return {'chord': direction_keys(*values), 'layout': values[2]}
    if len(values) not in {'list': (0,), 'reload': (1,), 'save': (6, 7), 'remove': (3,), 'split': (3,)}.get(operation, ()):
        raise ValueError('Expected an sxhkd configuration action.')
    with active_config() as (path, pidfd):
        if values and values[0] != str(path):
            raise ValueError('The active sxhkd config changed. Refresh from disk and try again.')
        if operation == 'list':
            return result(path, read_config(path)[1], pidfd is not None)
        if operation == 'reload':
            if pidfd is None:
                raise ValueError('No sxhkd daemon is running on this display.')
            snapshot = result(path, read_config(path)[1], True)
            signal.pidfd_send_signal(pidfd, signal.SIGUSR1)
            return snapshot
        directory = os.open(path.parent, os.O_RDONLY | os.O_DIRECTORY)
        try:
            fcntl.flock(directory, fcntl.LOCK_EX)
            info, source = read_config(path)
            if hashlib.sha256(source).hexdigest() != values[1]:
                raise ValueError('The sxhkd config changed on disk. Refresh from disk and try again.')
            lines = split_lines(source)
            sections, bindings = parse(lines)
            newline = '\r\n' if b'\r\n' in source else '\n'
            expected = edit(lines, sections, bindings, operation, values[2:], newline)
            updated = ''.join(lines).encode()
            snapshot = result(path, updated, pidfd is not None)
            if binding_contents(snapshot['bindings']) != expected:
                raise ValueError('This edit would change how sxhkd reads the config. Check the surrounding lines.')
            if updated != source:
                write_config(path, info, source, updated)
            return snapshot
        finally:
            os.close(directory)


if __name__ == '__main__':
    try:
        print(json.dumps(main(sys.argv[1:])))
    except (OSError, RuntimeError, ValueError, getopt.GetoptError) as error:
        print(json.dumps({'error': str(error)}))
