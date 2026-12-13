"""Preview, confirm and restore XRandR layouts with an independent rollback deadline."""
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import subprocess
import sys
import tempfile
import time

ROTATIONS = ('normal', 'left', 'inverted', 'right')
TIMEOUT = 15


def xrandr(*args):
    result = subprocess.run(['xrandr', *args], env=dict(os.environ, LC_ALL='C'),
                            capture_output=True, text=True, timeout=6)
    if result.returncode:
        raise ValueError(result.stderr.strip() or 'XRandR rejected this layout.')
    return result.stdout


def parse(query):
    outputs = []
    current = None
    for line in query.splitlines():
        if not line.startswith((' ', '\t')):
            current = None
            match = re.match(r'(\S+) connected\b(.*)', line)
            if not match:
                continue
            name, details = match.groups()
            active = re.search(r'\b\d+x\d+([+-]\d+)([+-]\d+)(?:\s+(left|inverted|right|normal)\b)?', details)
            rotation = (active[3] if active else None) or 'normal'
            current = dict(name=name, primary=' primary ' in details, enabled=bool(active),
                           x=int(active[1]) if active else 0, y=int(active[2]) if active else 0,
                           rotation=rotation, modes={}, mode='', rate='')
            outputs.append(current)
        elif current:
            fields = line.split()
            if len(fields) < 2:
                continue
            for rate in fields[1:]:
                if not re.fullmatch(r'\d+(?:\.\d+)?[*+]*', rate):
                    continue
                value = rate.rstrip('*+')
                current['modes'].setdefault(fields[0], []).append(value)
                if '*' in rate or (not current['enabled'] and ('+' in rate or not current['mode'])):
                    current.update(mode=fields[0], rate=value)
    if not outputs:
        raise ValueError('No connected outputs found.')
    return outputs


def layout_args(outputs, layout):
    if not isinstance(layout, list) or len(outputs) != len(layout):
        raise ValueError('Displays changed. Refresh and try again.')
    by_name = {row['name']: row for row in layout if isinstance(row, dict) and isinstance(row.get('name'), str)}
    args = []
    active = primary = 0
    for output in outputs:
        row = by_name.get(output['name'])
        if not row:
            raise ValueError('Displays changed. Refresh and try again.')
        args += ['--output', output['name']]
        if row.get('enabled') is False:
            args += ['--off']
            continue
        mode, rate = row.get('mode'), row.get('rate')
        x, y = row.get('x'), row.get('y')
        if (row.get('enabled') is not True or type(row.get('primary')) is not bool
                or not isinstance(mode, str) or rate not in output['modes'].get(mode, [])
                or row.get('rotation') not in ROTATIONS
                or not all(type(n) is int and 0 <= n <= 32767 for n in (x, y))):
            raise ValueError('Check the mode, rotation and nonnegative position for ' + output['name'])
        active += 1
        args += ['--mode', mode, '--rate', rate, '--pos', f'{x}x{y}', '--rotate', row['rotation']]
        if row['primary']:
            args += ['--primary']
            primary += 1
    if not active or primary > 1:
        raise ValueError('Enable at least one display and choose at most one primary.')
    if not primary:
        args += ['--noprimary']
    return args


def save_layout(path, expected):
    outputs = parse(xrandr('--query'))
    if layout_args(outputs, outputs) != expected:
        raise ValueError('The display layout changed during preview.')
    for output in outputs:
        del output['modes']
    with tempfile.TemporaryDirectory(dir=path.parent) as staging:
        staged = Path(staging) / path.name
        staged.write_text(json.dumps(outputs))
        staged.replace(path)


def watch(directory, lock, token, original, changed, path):
    try:
        deadline = time.monotonic() + TIMEOUT
        while time.monotonic() < deadline:
            if (directory / f'{token}.keep').exists():
                try:
                    save_layout(path, changed)
                except (OSError, ValueError, subprocess.SubprocessError):
                    break
                (directory / 'pending').replace(directory / 'kept')
                return
            if (directory / f'{token}.revert').exists():
                break
            time.sleep(0.1)
        xrandr(*original)
    finally:
        (directory / 'pending').unlink(missing_ok=True)
        for action in ('keep', 'revert'):
            (directory / f'{token}.{action}').unlink(missing_ok=True)
        os.close(lock)


def main(operation, data_dir, value=''):
    path = Path(data_dir) / 'layout.json'
    key = hashlib.sha256(os.environ['DISPLAY'].encode()).hexdigest()[:16]
    directory = Path(os.environ['XDG_RUNTIME_DIR']) / ('noctalia-randr-' + key)
    directory.mkdir(mode=0o700, exist_ok=True)
    pending = directory / 'pending'
    if operation in ('keep', 'revert'):
        if not pending.exists() or not value or pending.read_text() != value:
            raise ValueError('The preview has expired. Refresh to see the current layout.')
        (directory / f'{value}.{operation}').touch()
        for _ in range(130):
            if not pending.exists():
                break
            time.sleep(0.1)
        else:
            raise ValueError('Display confirmation timed out. Refresh to check the layout.')
        kept = directory / 'kept'
        if operation == 'keep' and (not kept.exists() or kept.read_text() != value):
            raise ValueError('Could not save this preview. Refresh and try again.')
        return {'outputs': parse(xrandr('--query'))}

    with (directory / 'lock').open('a') as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            raise ValueError('Another preview is running. Wait for it to finish.')
        outputs = parse(xrandr('--query'))
        if operation == 'list':
            return {'outputs': outputs}
        if operation not in ('preview', 'restore'):
            raise ValueError('Unknown display action.')
        original = layout_args(outputs, outputs)
        changed = layout_args(outputs, json.loads(path.read_text() if operation == 'restore' else value))
        if operation == 'restore' and original == changed:
            return {}
        xrandr('--dryrun', *changed)
        if operation == 'restore':
            try:
                xrandr(*changed)
            except (OSError, ValueError, subprocess.SubprocessError):
                xrandr(*original)
                raise
            return {}
        token = secrets.token_hex(16)
        pending.write_text(token)
        subprocess.Popen([sys.executable, __file__, 'watch', str(directory), str(lock.fileno()),
                          token, json.dumps(original), json.dumps(changed), str(path)],
                         pass_fds=(lock.fileno(),), start_new_session=True,
                         stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            xrandr(*changed)
        except (OSError, ValueError, subprocess.SubprocessError):
            (directory / f'{token}.revert').touch()
            raise
        return {'token': token, 'seconds': TIMEOUT}


if __name__ == '__main__':
    if sys.argv[1] == 'watch':
        watch(Path(sys.argv[2]), int(sys.argv[3]), sys.argv[4], json.loads(sys.argv[5]),
              json.loads(sys.argv[6]), Path(sys.argv[7]))
    else:
        try:
            print(json.dumps(main(*sys.argv[1:])))
        except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
            print(json.dumps({'error': str(error)}))
