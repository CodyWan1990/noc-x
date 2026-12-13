from pathlib import Path
import runpy
import unittest

helper = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'assets/plugins/displays/display.py'))
parse = helper['parse']
layout_args = helper['layout_args']


class DisplaysTest(unittest.TestCase):
    def setUp(self):
        self.outputs = parse("""Screen 0: minimum 8 x 8, current 4520 x 1920, maximum 16384 x 16384
DisplayPort-0 connected primary 3440x1440+0+0 (normal left inverted right x axis y axis) 797mm x 333mm
   3440x1440    165.00*+  100.00   60.00
DP-1 connected 1080x1920+3440+0 left (normal left inverted right x axis y axis)
   1920x1080     60.00*+
HDMI-1 disconnected (normal left inverted right x axis y axis)
DP-2 connected (normal left inverted right x axis y axis)
   1280x720      60.00+
""")

    def test_round_trip(self):
        self.assertEqual(layout_args(self.outputs, self.outputs), [
            '--output', 'DisplayPort-0', '--mode', '3440x1440', '--rate', '165.00',
            '--pos', '0x0', '--rotate', 'normal', '--primary',
            '--output', 'DP-1', '--mode', '1920x1080', '--rate', '60.00',
            '--pos', '3440x0', '--rotate', 'left', '--output', 'DP-2', '--off'])
        self.assertEqual(self.outputs[2]['mode'], '1280x720')

    def test_refuses_invalid_or_stale_layout(self):
        for change in [{'x': -10}, {'y': 2.5}, {'rotation': 'unknown'}, {'rate': '1234'}, {'name': 'DP-3'}]:
            layout = [dict(self.outputs[0], **change), *self.outputs[1:]]
            with self.subTest(change=change), self.assertRaises(ValueError):
                layout_args(self.outputs, layout)
        with self.assertRaises(ValueError):
            layout_args(self.outputs, [dict(row, enabled=False) for row in self.outputs])
        with self.assertRaises(ValueError):
            layout_args(self.outputs, [dict(row, primary=True) for row in self.outputs])

    def test_restore_matches_connectors_even_if_order_changes(self):
        saved = [{k: v for k, v in row.items() if k != 'modes'} for row in self.outputs]
        current = list(reversed(self.outputs))
        self.assertEqual(layout_args(current, saved), layout_args(current, current))
        for stale in (saved[:-1], [saved[0], saved[0], saved[2]], [None, *saved[1:]]):
            with self.assertRaises(ValueError):
                layout_args(current, stale)

    def test_unrotated_virtual_output(self):
        outputs = parse("screen connected 1280x800+0+0 0mm x 0mm\n   1280x800      0.00*")
        self.assertEqual(outputs[0]['rotation'], 'normal')
        self.assertIn('--noprimary', layout_args(outputs, outputs))


if __name__ == '__main__':
    unittest.main()
