from pathlib import Path
import runpy
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, call, patch


helper = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'assets/plugins/bspwm/bspwm_config.py'))


class BspwmConfigTest(unittest.TestCase):
    def test_unsupported_options_are_skipped_without_hiding_connection_errors(self):
        read = helper['read_options']
        options = {'borderless_singleton': bool, 'ignore_ewmh_fullscreen': str}
        unknown = Mock(returncode=1, stderr='', stdout="config: Unknown setting: 'borderless_singleton'.")
        with patch.dict(read.__globals__, OPTIONS=options), patch('subprocess.run', side_effect=[
                unknown, Mock(returncode=0, stdout='enter,exit'), Mock(returncode=1, stderr='No socket')]):
            self.assertEqual(read(), {'ignore_ewmh_fullscreen': 'all'})
            with self.assertRaisesRegex(ValueError, 'No socket'):
                read()

    def test_extended_settings_validate_before_applying(self):
        validate = helper['validate_options']
        validate({'pointer_modifier': 'mod4', 'pointer_action2': 'focus', 'pointer_motion_interval': 16,
                  'top_monocle_padding': 20, 'bottom_padding': 4, 'ignore_ewmh_fullscreen': 'all',
                  'normal_border_color': '#Aa0011', 'merge_overlapping_monitors': True})
        for key, value in [('click_to_focus', 'left'), ('pointer_action1', 'shell'), ('left_padding', True),
                           ('pointer_motion_interval', -1), ('normal_border_color', '#555'),
                           ('external_rules_command', '/bin/true')]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                validate({key: value})

    def test_rule_changes_reject_invalid_stale_or_ambiguous_requests(self):
        change = helper['change_rule']
        rule = {'class': 'Example', 'state': 'floating'}
        live = Mock(return_value='Example:* => state=floating\nExample:* => state=floating')
        with patch.dict(change.__globals__, bspc=live):
            for invalid in [{}, {'class': 'Example'}, dict(rule, desktop='Web', monitor='main'),
                            dict(rule, instance='x:y'), dict(rule, desktop='1 focus=off'),
                            dict(rule, center='yes'), dict(rule, state='fullscreen border=off')]:
                with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                    change([], {'new': invalid})
            with self.assertRaisesRegex(ValueError, 'changed'):
                change([], {'old': rule})
            live.assert_not_called()
            with self.assertRaisesRegex(ValueError, 'identical'):
                change([rule], {'old': rule})
            live.assert_called_once_with('rule', '-l')

    def test_rule_restore_handles_title_wildcards_and_one_shot_rules(self):
        restore = helper['restore_rules']
        live = Mock(return_value='Editor:*:* => state=tiled\nBrowser:*:* -> desktop=Web')
        with patch.dict(restore.__globals__, bspc=live):
            warning = restore([{'class': 'Editor', 'state': 'tiled'}, {'class': 'Browser', 'desktop': 'Web'}])
        self.assertEqual(warning, '')
        self.assertEqual([c for c in live.call_args_list if c.args[1] == '-a'],
                         [call('rule', '-a', 'Browser:*', 'desktop=Web')])

    def test_workspace_details_count_windows_and_collect_app_classes(self):
        node = {'client': {'className': 'Terminal'}}
        desks, apps = helper['workspace_rows']([{'name': 'main', 'focusedDesktopId': 2, 'desktops': [
            {'id': 1, 'name': 'one', 'root': None},
            {'id': 2, 'name': 'two', 'root': {'firstChild': node, 'secondChild': node}},
        ]}])
        self.assertEqual([(d['windows'], d['visible']) for d in desks], [(0, False), (2, True)])
        self.assertEqual(apps, ['Terminal'])

    def test_blanking_restores_original_dpms_after_restart(self):
        main = helper['main']
        original = 'timeout:  600    cycle:  60\n  DPMS is Enabled'
        disabled = 'timeout:  0    cycle:  60\n  DPMS is Disabled'
        xset = Mock(side_effect=[original, '', disabled, disabled, disabled, '', original])
        with TemporaryDirectory() as directory, patch.dict(main.__globals__, xset=xset,
                                                           read_options=dict, read_monitors=list):
            self.assertFalse(main(['list', directory])['values']['prevent_blanking'])
            main(['restore', directory])
            xset.assert_not_called()
            self.assertTrue(main(['apply', directory, '{"prevent_blanking":true}'])['values']['prevent_blanking'])
            self.assertEqual(main(['restore', directory])['warning'], '')
            self.assertFalse(main(['apply', directory, '{"prevent_blanking":false}'])['values']['prevent_blanking'])
            main(['restore', directory])
        self.assertEqual(xset.call_args_list, [
            call('q'), call('s', 'off', '-dpms'), call('q'), call('q'),
            call('q'), call('s', '600', '+dpms'), call('q')])

    def test_blanking_rejection_rolls_back_and_leaves_option_off(self):
        main = helper['main']
        original = 'timeout:  300    cycle:  60\n  DPMS is Disabled'
        xset = Mock(side_effect=[original, '', original, ''])
        with TemporaryDirectory() as directory, patch.dict(main.__globals__, xset=xset,
                                                           read_options=dict, read_monitors=list):
            with self.assertRaises(ValueError):
                main(['apply', directory, '{"prevent_blanking":1}'])
            xset.assert_not_called()
            result = main(['apply', directory, '{"prevent_blanking":true}'])
            self.assertIn('did not apply', result['warning'])
            self.assertFalse(result['values']['prevent_blanking'])
            xset.assert_called_with('s', '300', '-dpms')

    def test_stale_options_do_not_block_workspace_restore(self):
        restore = helper['main']
        placement = Mock(return_value={'warning': ''})
        with TemporaryDirectory() as directory, patch.dict(restore.__globals__, apply_placement=placement):
            (Path(directory) / 'settings.json').write_text(
                '{"options":{"unknown":42},"placement":[{"workspace":"1","output":"main"}]}')
            result = restore(['restore', directory])
        placement.assert_called_once_with([{'workspace': '1', 'output': 'main'}], restoring=True, removed=[])
        self.assertEqual(result['warning'], 'Unknown BSPWM option.')

    def test_workspace_add_rejects_duplicate_and_invalid_names(self):
        add = helper['add_workspace']
        state = ({'main': 100}, {'taken': None}, {})
        with patch.dict(add.__globals__, {'bspc': lambda *_: self.fail('Unexpected WM command'),
                                         'placement_state': lambda: state}):
            for name in ('taken', '  ', 'bad"quote', 'line\nbreak', 'é' * 16):
                with self.subTest(name=name), self.assertRaises(ValueError):
                    add({'workspace': name, 'output': 'main'})

    def test_restore_creates_only_saved_additions_for_available_monitors(self):
        apply = helper['apply_placement']
        outputs = {'main': 100}
        before = (outputs, {'1': 1}, {1: 100})
        after = (outputs, {'1': 1, 'Chat notes': 10}, {1: 100, 10: 100})
        added = {'workspace': 'Chat notes', 'output': 'main', 'created': True}
        commands = []
        with patch.dict(apply.__globals__, {'bspc': lambda *args: commands.append(args),
                                           'placement_state': iter([before, after]).__next__}):
            result = apply([added, {'workspace': 'old', 'output': 'main'},
                            {'workspace': '10', 'output': 'unplugged', 'created': True}], restoring=True)
        self.assertEqual(commands, [('monitor', '0x64', '--add-desktops', 'Chat notes')])
        self.assertEqual(result, {'applied': [added], 'warning': ''})

    def test_edit_checks_the_exact_workspace_and_protects_its_monitor(self):
        edit = helper['edit_workspace']
        edit_request = {'id': 1, 'workspace': '1'}
        monitors = [{'id': 100, 'name': 'main', 'desktops': [{'id': 1, 'name': '1'}]}]
        no_command = lambda *_: self.fail('Unexpected WM command')
        with patch.dict(edit.__globals__, {'read_monitors': lambda: monitors, 'bspc': no_command}):
            with self.assertRaisesRegex(ValueError, 'at least one'):
                edit(edit_request)
            with self.assertRaisesRegex(ValueError, 'has changed'):
                edit(dict(edit_request, workspace='stale'))
        commands = []
        after = ({'main': 100}, {'Inbox': 1}, {1: 100})
        with patch.dict(edit.__globals__, {'read_monitors': lambda: monitors, 'placement_state': lambda: after,
                                           'bspc': lambda *args: commands.append(args)}):
            self.assertEqual(edit(dict(edit_request, name='Inbox')),
                             {'workspace': '1', 'name': 'Inbox', 'lastWithName': True, 'output': 'main'})
        self.assertEqual(commands, [('desktop', '0x1', '--rename', 'Inbox')])

    def test_restore_keeps_a_rename_origin_if_its_target_monitor_is_missing(self):
        apply = helper['apply_placement']
        state = ({'main': 100}, {'1': 1, '2': 2, '3': 3}, {1: 100, 2: 100, 3: 100})
        moved = {'workspace': 'Inbox', 'output': 'unplugged', 'created': True, 'renamedFrom': '1'}
        reused = {'workspace': '2', 'output': 'main', 'created': True}
        commands = []
        with patch.dict(apply.__globals__, {'placement_state': lambda: state,
                                           'bspc': lambda *args: commands.append(args)}):
            apply([moved, reused], restoring=True, removed=['1', '2', '3'])
        self.assertEqual(commands, [('desktop', '0x3', '--remove')])

    def test_placement_keeps_a_workspace_on_every_monitor(self):
        plan = helper['plan_placement']
        with self.assertRaisesRegex(ValueError, 'at least one workspace'):
            plan({1: 10, 2: 20}, {1: 20})
        self.assertEqual(plan({1: 10, 2: 20}, {1: 20, 2: 10}),
                         [('desktop', '0x1', '--swap', '0x2', '--follow')])
        self.assertEqual(plan({1: 10, 2: 20, 3: 30}, {1: 20, 2: 30, 3: 10}), [
            ('desktop', '0x1', '--swap', '0x2', '--follow'),
            ('desktop', '0x2', '--swap', '0x3', '--follow')])

    def test_placement_reports_only_assignments_confirmed_by_readback(self):
        apply = helper['apply_placement']
        outputs = {'main': 10, 'side': 20}
        names = {'1': 1, '2': 2, '3': 3, '4': 4}
        before = (outputs, names, {1: 10, 2: 10, 3: 10, 4: 20})
        after = (outputs, names, {1: 10, 2: 20, 3: 10, 4: 20})
        requested = [{'workspace': '2', 'output': 'side'}, {'workspace': '3', 'output': 'side'}]

        def command(*args):
            if args[1] == '0x3':
                raise ValueError('Monitor disappeared.')

        with patch.dict(apply.__globals__, {'bspc': command, 'placement_state': iter([before, after]).__next__}):
            result = apply(requested)
        self.assertEqual(result, {'applied': requested[:1], 'warning': 'Monitor disappeared.'})

    def test_invalid_batch_sends_no_commands(self):
        apply_options = helper['apply_options']
        with patch.dict(apply_options.__globals__, {'config': lambda *_: self.fail('Unexpected WM command')}):
            for edits in ({'window_gap': 12, 'border_width': -1}, {'split_ratio': True}, {'unknown': 42}):
                with self.subTest(edits=edits), self.assertRaises(ValueError):
                    apply_options(edits)

    def test_partial_apply_reports_only_confirmed_options(self):
        apply_options = helper['apply_options']
        reads = {'window_gap': 10, 'border_width': 3}

        def config(key, value):
            if key == 'border_width':
                raise ValueError('BSPWM rejected the border request.')
            self.assertEqual((key, value), ('window_gap', 17))

        with patch.dict(apply_options.__globals__, {'config': config, 'read_options': lambda: reads}):
            result = apply_options({'window_gap': 17, 'border_width': 4})
        self.assertEqual(result['applied'], {'window_gap': 17})
        self.assertEqual(result['values'], {'window_gap': 17, 'border_width': 3})
        self.assertIn('rejected the border request', result['warning'])


if __name__ == "__main__":
    unittest.main()
