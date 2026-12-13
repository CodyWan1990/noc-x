#!/usr/bin/env python3
"""Read and apply bspwm settings and colors for Noc-X."""
from collections import Counter
import fcntl
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile


OPTIONS = {
    'window_gap': int,
    'border_width': int,
    'automatic_scheme': str,
    'initial_polarity': str,
    'split_ratio': float,
    'single_monocle': bool,
    'gapless_monocle': bool,
    'borderless_monocle': bool,
    'focus_follows_pointer': bool,
}

def bspc(*args):
    result = subprocess.run(['bspc', *args], capture_output=True, text=True, timeout=3)
    if result.returncode:
        raise ValueError(result.stderr.strip() or f'BSPWM did not accept the {args[0]} request.')
    return result.stdout.strip()


def config(key, value=None):
    if value is None:
        return bspc('config', key)
    return bspc('config', key, str(value).lower() if isinstance(value, bool) else str(value))


def read_options():
    values = {}
    for key, kind in OPTIONS.items():
        value = config(key)
        values[key] = value == 'true' if kind is bool else kind(value)
    return values


def validate_options(changes):
    if not isinstance(changes, dict) or changes.keys() - OPTIONS.keys():
        raise ValueError('Unknown BSPWM option.')
    for key, value in changes.items():
        kind = OPTIONS[key]
        valid = type(value) is kind
        if key == 'window_gap':
            valid = valid and -1000 <= value <= 1000
        elif key == 'border_width':
            valid = valid and 0 <= value <= 1000
        elif key == 'split_ratio':
            valid = type(value) in (int, float) and 0 < value < 1
        elif key == 'automatic_scheme':
            valid = value in ('longest_side', 'alternate', 'spiral')
        elif key == 'initial_polarity':
            valid = value in ('first_child', 'second_child')
        if not valid:
            raise ValueError(f'Invalid value for {key}.')


def apply_options(changes):
    validate_options(changes)
    values = read_options()
    applied, errors = {}, []
    for key, value in changes.items():
        try:
            if values[key] != value:
                config(key, value)
            values[key] = applied[key] = value
        except (OSError, ValueError, subprocess.SubprocessError) as error:
            errors.append(str(error))
    return {'values': values, 'applied': applied, 'warning': '\n'.join(errors)}


def xset(*args):
    result = subprocess.run(['xset', *args], env=dict(os.environ, LC_ALL='C'),
                            capture_output=True, text=True, timeout=3)
    if result.returncode:
        raise ValueError(result.stderr.strip() or 'Could not change X11 screen blanking.')
    return result.stdout


def read_blanking():
    query = xset('q')
    timeout = re.search(r'timeout:\s+(\d+)', query)
    dpms = re.search(r'DPMS is (Enabled|Disabled)', query)
    if not timeout or (not dpms and 'does not have the DPMS Extension' not in query):
        raise ValueError('Could not read X11 screen blanking settings.')
    return {'timeout': int(timeout[1]), 'dpms': dpms[1] == 'Enabled' if dpms else None}


def set_blanking(settings):
    timeout, dpms = settings['timeout'], settings['dpms']
    args = ['s', str(timeout) if timeout else 'off']
    if dpms is not None:
        args.append('+dpms' if dpms else '-dpms')
    xset(*args)


def update_blanking(state, prevent):
    saved = state.get('blanking')
    if 'blanking' in state and (
            not isinstance(saved, dict) or type(saved.get('timeout')) is not int
            or not 0 <= saved['timeout'] <= 32767 or 'dpms' not in saved
            or (saved['dpms'] is not None and type(saved['dpms']) is not bool)):
        raise ValueError('Invalid saved screen blanking settings.')
    if not prevent and saved is None:
        return
    current = read_blanking()
    target = dict(timeout=0, dpms=False) if prevent else saved.copy()
    if current['dpms'] is None or target['dpms'] is None:
        target['dpms'] = current['dpms']
    if current != target:
        try:
            set_blanking(target)
            if read_blanking() != target:
                raise ValueError('X11 did not apply the screen blanking settings.')
        except (OSError, ValueError, subprocess.SubprocessError):
            set_blanking(current)
            raise
    if prevent:
        state.setdefault('blanking', current)
    else:
        del state['blanking']
    return current


def plan_placement(locations, targets):
    current = locations.copy()
    if set(current.values()) != set((current | targets).values()):
        raise ValueError('Keep at least one workspace on each monitor.')
    commands = []
    while (pending := {desk: target for desk, target in targets.items() if current[desk] != target}):
        counts = Counter(current.values())
        desk = next((desk for desk in pending if counts[current[desk]] > 1), None)
        if desk is not None:
            commands.append(('desktop', hex(desk), '--to-monitor', hex(pending[desk]), '--follow'))
        else:
            # Every remaining source has one desktop, so the remaining moves form cycles.
            desk = next(iter(pending))
            other = next(other for other in pending if current[other] == pending[desk])
            commands.append(('desktop', hex(desk), '--swap', hex(other), '--follow'))
            current[other] = current[desk]
        current[desk] = pending[desk]
    return commands


def read_monitors():
    return json.loads(bspc('wm', '-d'))['monitors']


def placement_state():
    monitors = read_monitors()
    outputs = {monitor['name']: monitor['id'] for monitor in monitors}
    names = Counter(desk['name'] for monitor in monitors for desk in monitor['desktops'])
    desks = {desk['name']: desk['id'] if names[desk['name']] == 1 else None
             for monitor in monitors for desk in monitor['desktops']}
    locations = {desk['id']: monitor['id'] for monitor in monitors for desk in monitor['desktops']}
    return outputs, desks, locations


def validate_placement(changes):
    if not isinstance(changes, list) or any(
            not isinstance(row, dict) or row.keys() - {'workspace', 'output', 'created', 'renamedFrom'}
            or not all(isinstance(row.get(key), str) and row[key] for key in ('workspace', 'output'))
            or ('renamedFrom' in row and not isinstance(row['renamedFrom'], str))
            or type(row.get('created', False)) is not bool for row in changes):
        raise ValueError('Invalid BSPWM workspace placement.')
    if len({row['workspace'] for row in changes}) != len(changes):
        raise ValueError('Each workspace can be assigned only once.')


def validate_workspace_name(name):
    if not name.strip():
        raise ValueError('Enter a workspace name or number.')
    # BSPWM stores names in a 32-byte buffer and includes them verbatim in its JSON state.
    if len(name.encode('utf-8')) > 31:
        raise ValueError('Workspace names can use up to 31 UTF-8 bytes.')
    if '..' in name or re.search(r'[\x00-\x1f\x7f"\\#:]', name):
        raise ValueError('Use a name without control characters, quotes, backslashes, #, : or two consecutive dots.')


def create_workspace(name, monitor):
    validate_workspace_name(name)
    bspc('monitor', hex(monitor), '--add-desktops', name)


def confirm_placement(changes, outputs, desks, locations):
    return [row for row in changes if row['output'] in outputs
            and locations.get(desks.get(row['workspace'])) == outputs[row['output']]]


def add_workspace(row):
    validate_placement([row])
    outputs, desks, _ = placement_state()
    name, output = row['workspace'], row['output']
    if name in desks:
        raise ValueError(f'Workspace {name} already exists.')
    if output not in outputs:
        raise ValueError(f'Monitor {output} is unavailable.')
    create_workspace(name, outputs[output])
    applied = confirm_placement([dict(row, created=True)], *placement_state())
    if not applied:
        raise ValueError('BSPWM did not report the new workspace on the selected monitor.')
    return {'applied': applied, 'warning': ''}


def edit_workspace(edit):
    if (not isinstance(edit, dict) or edit.keys() - {'id', 'workspace', 'name'}
            or type(edit.get('id')) is not int or not isinstance(edit.get('workspace'), str)
            or ('name' in edit and not isinstance(edit['name'], str))):
        raise ValueError('Invalid BSPWM workspace edit.')
    desk_id, old = edit['id'], edit['workspace']
    name = edit.get('name')
    monitors = read_monitors()
    monitor = next((monitor for monitor in monitors if any(
        desk['id'] == desk_id and desk['name'] == old for desk in monitor['desktops'])), None)
    if monitor is None:
        raise ValueError('The workspace has changed. Select it again.')
    if name is None:
        if len(monitor['desktops']) <= 1:
            raise ValueError('Keep at least one workspace on each monitor.')
        if any(d['id'] == desk_id and d['root'] is not None for d in monitor['desktops']):
            raise ValueError('Move windows to another workspace before removing it.')
        bspc('desktop', hex(desk_id), '--remove')
    else:
        validate_workspace_name(name)
        if any(desk['name'] == name for monitor in monitors for desk in monitor['desktops']):
            raise ValueError(f'Workspace {name} already exists.')
        bspc('desktop', hex(desk_id), '--rename', name)
    outputs, desks, locations = placement_state()
    if (desk_id in locations if name is None else desks.get(name) != desk_id):
        raise ValueError('BSPWM did not confirm the workspace change.')
    return {'workspace': old, 'name': name, 'lastWithName': old not in desks,
            'output': next((output for output, ident in outputs.items() if ident == locations.get(desk_id)),
                           monitor['name'])}


def apply_placement(changes, *, restoring=False, removed=()):
    validate_placement(changes)
    if not isinstance(removed, (list, tuple)) or any(not isinstance(name, str) for name in removed):
        raise ValueError('Invalid list of removed BSPWM workspaces.')
    outputs, desks, locations = placement_state()
    warnings = []
    kept_names = {row['workspace'] for row in changes}
    if restoring:
        missing = [row for row in changes if row.get('created')
                   and row['workspace'] not in desks and row['output'] in outputs]
        for row in missing:
            try:
                name, origin = row['workspace'], row.get('renamedFrom')
                if origin in removed and origin not in kept_names and desks.get(origin) is not None:
                    validate_workspace_name(name)
                    bspc('desktop', hex(desks[origin]), '--rename', name)
                    desks.pop(origin)
                else:
                    create_workspace(name, outputs[row['output']])
            except (OSError, ValueError, subprocess.SubprocessError) as error:
                warnings.append(str(error))
        if missing:
            outputs, desks, locations = placement_state()
    targets = {}
    for row in changes:
        workspace, output = row['workspace'], row['output']
        if desks.get(workspace) is not None and output in outputs:
            targets[desks[workspace]] = outputs[output]
        elif not restoring:
            raise ValueError(f'Workspace {workspace} is missing or ambiguous, or monitor {output} is unavailable.')
    commands = plan_placement(locations, targets)
    try:
        for command in commands:
            bspc(*command)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        warnings.append(str(error))
    if commands:
        outputs, desks, locations = placement_state()
    applied = confirm_placement(changes, outputs, desks, locations)
    if restoring:
        kept_names.update(row['renamedFrom'] for row in changes
                          if row.get('renamedFrom') and row not in applied)
        counts = Counter(locations.values())
        for name in dict.fromkeys(removed):
            desk = desks.get(name)
            if name in kept_names or desk is None or counts[locations[desk]] < 2:
                continue
            try:
                bspc('desktop', hex(desk), '--remove')
                counts[locations[desk]] -= 1
            except (OSError, ValueError, subprocess.SubprocessError) as error:
                warnings.append(str(error))
    if not restoring and len(applied) != len(changes) and not warnings:
        warnings.append('BSPWM did not report all requested workspace moves.')
    return {'applied': applied, 'warning': '\n'.join(warnings)}


COLOR_KEYS = ('normal_border_color', 'active_border_color', 'focused_border_color', 'presel_feedback_color')


def checked_colors(values):
    if not isinstance(values, dict) or set(values) != set(COLOR_KEYS) or any(
            not isinstance(value, str) or not re.fullmatch(r'#[0-9a-fA-F]{6}', value) for value in values.values()):
        raise ValueError('Invalid bspwm colors.')
    return values


def update_colors(operation):
    directory = Path(os.getenv('XDG_CONFIG_HOME') or Path.home() / '.config') / 'noc-x/bspwm'
    palette = directory / 'colors.conf'
    state = directory / 'colors.json'
    if operation != 'colors-apply' and not state.exists():
        return
    with (directory / 'colors.lock').open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        saved = json.loads(state.read_text()) if state.exists() else None
        if saved is not None:
            if not isinstance(saved, dict):
                raise ValueError('Invalid saved bspwm colors.')
            original = checked_colors(saved.get('original'))
            applied = checked_colors(saved.get('applied'))
        elif operation != 'colors-apply':
            return
        if operation != 'colors-undo':
            lines = palette.read_text().splitlines()
            if len(lines) != len(COLOR_KEYS):
                raise ValueError('Expected four bspwm colors.')
            colors = checked_colors(dict(line.split() for line in lines))
            if operation == 'colors-restore' and colors != applied:
                raise ValueError('Saved bspwm colors were edited. Reapply the template.')
        current = checked_colors({key: config(key) for key in COLOR_KEYS})
        if operation == 'colors-undo':
            colors = {key: original[key] for key in COLOR_KEYS if current[key].lower() == applied[key].lower()}
        changed = []
        try:
            for key, value in colors.items():
                if current[key].lower() != value.lower():
                    config(key, value)
                    changed.append(key)
            if operation == 'colors-undo':
                state.unlink()
            elif operation == 'colors-apply':
                with tempfile.NamedTemporaryFile('w', dir=directory, delete=False) as staged:
                    json.dump(dict(original=original if saved else current, applied=colors), staged)
                os.replace(staged.name, state)
        except (OSError, ValueError, subprocess.SubprocessError):
            for key in reversed(changed):
                config(key, current[key])
            raise


def main(args):
    operation, directory, *values = args
    path = Path(directory) / 'settings.json'
    with (path.parent / 'settings.lock').open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        state = json.loads(path.read_text()) if path.exists() else {}
        options = state.setdefault('options', {})
        placement = state.setdefault('placement', [])
        removed = state.setdefault('removed', [])
        if operation == 'restore':
            warnings = []
            if 'blanking' in state:
                try:
                    update_blanking(state, True)
                except (ValueError, OSError, subprocess.SubprocessError) as error:
                    warnings.append(str(error))
            if options:
                try:
                    warnings.append(apply_options(options)['warning'])
                except (ValueError, OSError, subprocess.SubprocessError) as error:
                    warnings.append(str(error))
            if placement or removed:
                warnings.append(apply_placement(placement, restoring=True, removed=removed)['warning'])
            return {'warning': '\n'.join(filter(None, warnings))}
        warning = ''
        previous_blanking = None
        if operation == 'apply':
            changes = json.loads(values[0])
            if isinstance(changes, dict) and 'prevent_blanking' in changes:
                prevent = changes.pop('prevent_blanking')
                if type(prevent) is not bool:
                    raise ValueError('Invalid value for prevent_blanking.')
            else:
                prevent = None
            result = apply_options(changes)
            options.update(result['applied'])
            warning = result['warning']
            if prevent is not None:
                try:
                    previous_blanking = update_blanking(state, prevent)
                except (ValueError, OSError, subprocess.SubprocessError) as error:
                    warning = '\n'.join(filter(None, (warning, str(error))))
        elif operation in ('place', 'add'):
            changes = json.loads(values[0])
            result = add_workspace(changes) if operation == 'add' else apply_placement(changes)
            warning = result['warning']
            for row in result['applied']:
                saved = next((p for p in placement if p['workspace'] == row['workspace']), None)
                if saved:
                    saved.update(row)
                else:
                    placement.append(row)
                if row['workspace'] in removed:
                    removed.remove(row['workspace'])
        elif operation == 'edit':
            result = edit_workspace(json.loads(values[0]))
            old, new = result['workspace'], result['name']
            if result['lastWithName']:
                previous = next((p for p in placement if p['workspace'] == old), {})
                placement[:] = [p for p in placement if p['workspace'] != old]
                if not previous.get('created') and old not in removed:
                    removed.append(old)
                if new:
                    if new in removed:
                        removed.remove(new)
                    placement.append(dict(workspace=new, output=result['output'], created=True,
                                          renamedFrom=previous.get('renamedFrom', old)))
        elif operation == 'forget':
            placement.clear()
            removed.clear()
        elif operation != 'list':
            raise ValueError('Unknown bspwm action.')
        if operation != 'list':
            try:
                with tempfile.NamedTemporaryFile('w', dir=path.parent, delete=False) as staged:
                    json.dump(state, staged)
                os.replace(staged.name, path)
            except OSError:
                if previous_blanking is not None:
                    set_blanking(previous_blanking)
                raise
        monitors = read_monitors()
        desks = [dict(id=d['id'], workspace=d['name'], output=m['name'], empty=d['root'] is None)
                 for m in monitors for d in m['desktops']]
        return dict(values=dict(read_options(), prevent_blanking='blanking' in state),
                    outputs=[m['name'] for m in monitors],
                    desktops=desks, warning=warning, saved=bool(placement or removed))


if __name__ == '__main__':
    try:
        if len(sys.argv) == 2 and sys.argv[1] in ('colors-apply', 'colors-restore', 'colors-undo'):
            update_colors(sys.argv[1])
            sys.exit(0)
        print(json.dumps(main(sys.argv[1:])))
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        if len(sys.argv) > 1 and sys.argv[1].startswith('colors-'):
            sys.exit(str(error))
        print(json.dumps({'error': str(error)}))
