import importlib.util
import io
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest

TOOLS = Path(__file__).resolve().parents[1] / 'tools'
sys.path.insert(0, str(TOOLS))
import sos_pair as pair


class Clock:
    now = 0

    def __call__(self):
        return self.now

    def sleep(self, duration):
        self.now += duration


class Serial:
    def __init__(self, node, clock, *, locked=False, fail_open=False,
                 enable=True, identify=True):
        self.node, self.clock = node, clock
        self.locked, self.fail_open = locked, fail_open
        self.enable, self.identify = enable, identify
        self.alerts, self.resets, self.closed = 0, 0, False
        self.writes, self.pending = [], []

    @property
    def in_waiting(self):
        return len(self.pending[0]) if self.pending else 0

    def open(self):
        if self.fail_open:
            raise OSError('port busy')

    def status(self):
        if self.identify:
            self.pending.append((f'STATUS node={self.node} radio=1 output_locked={int(self.locked)} '
                                 f'alerts_enabled={self.alerts} buzzer=0 local_online=1 contact=1\n').encode())

    def write(self, data):
        self.writes.append(data)
        for command in data.decode().strip().splitlines():
            if command == 'alerts on':
                self.alerts = int(self.enable and not self.locked)
            elif command == 'alerts off':
                self.alerts = 0
            elif command == 'status':
                self.status()
            elif command == 'press-reset':
                self.resets += 1
                self.pending.append(b'PRESS_RESET learning\nPRESS event=ready\n')
                if self.resets == 2:
                    self.pending.append(b'PRESS event=sos\nTX type=2 seq=4 event=1\n'
                                        b'ACK seq=4 elapsed_ms=200\nBUDDY_SOS event=1 duration_ms=6000\n'
                                        b'BUZZER ON reason=7\nBUZZER OFF reason=0\n'
                                        b'BUZZER ON reason=6\nBUZZER OFF reason=0\n')
        return len(data)

    def flush(self):
        pass

    def read(self, size):
        self.clock.now += .05
        return self.pending.pop(0) if self.pending else b''

    def close(self):
        self.closed = True


class PairTests(unittest.TestCase):
    def run_boards(self, **kwargs):
        clock, output, errors = Clock(), io.StringIO(), io.StringIO()
        options = kwargs.pop('options', [{}, {}])
        # Deliberately reverse identities compared with the sorted port order.
        boards = [Serial(n, clock, **o) for n, o in zip([2, 1], options)]
        remaining = iter(boards)
        code = pair.run_pair(lambda **args: next(remaining), ['port-a', 'port-b'],
                             duration=1, output=output, messages=errors,
                             clock=clock, sleep=clock.sleep, **kwargs)
        return code, boards, output.getvalue(), errors.getvalue()

    def test_discovery_requires_exactly_two_matching_usb_bridges(self):
        port = lambda name, vid, pid: SimpleNamespace(device=name, vid=vid, pid=pid)
        a, b = port('a', 0x10C4, 0xEA60), port('b', 0x1A86, 0x7523)
        unrelated = port('other', 123, 456)
        self.assertEqual(pair.discover([b, unrelated, a]), ['a', 'b'])
        for ports in [[], [a], [a, b, port('c', 0x10C4, 0xEA60)]]:
            with self.assertRaises(RuntimeError):
                pair.discover(ports)

    def test_both_directions_use_firmware_identity_and_silence_on_exit(self):
        code, boards, out, errors = self.run_boards()
        self.assertEqual(code, 0, errors)
        self.assertIn('[Lite] port-a', out)
        self.assertIn('[Feather] port-b', out)
        for name in ['Feather', 'Lite']:
            self.assertIn(f'[{name}] PRESS DETECTED', out)
            self.assertIn(f'[{name}] SOS DELIVERY ACKNOWLEDGED', out)
            self.assertIn(f'[{name}] RECEIVED SOS', out)
            self.assertIn(f'[{name}] MANUAL SOS BUZZER ON', out)
            self.assertIn(f'[{name}] OXYGEN SOS BUZZER ON', out)
        self.assertIn('Both buzzers OFF (confirmed)', out)
        for board in boards:
            self.assertTrue(board.closed)
            commands=b''.join(board.writes)
            self.assertIn(b'alerts on', commands)
            self.assertIn(b'alerts off', commands)
            self.assertNotIn(b'\nsos\n', commands)
            self.assertNotIn(b'sim ', commands)

    def test_busy_second_port_closes_first_without_enabling_output(self):
        code, boards, out, errors = self.run_boards(options=[{}, {'fail_open': True}])
        self.assertEqual(code, 2)
        self.assertIn('port busy', errors)
        self.assertTrue(all(b.closed for b in boards))
        self.assertFalse(any(b'alerts on' in b''.join(b.writes) for b in boards))

    def test_silent_profile_refused_before_enablement(self):
        code, boards, out, errors = self.run_boards(options=[{}, {'locked': True}])
        self.assertEqual(code, 2)
        self.assertIn('silent/test firmware', errors)
        self.assertFalse(any(b'alerts on' in b''.join(b.writes) for b in boards))

    def test_missing_firmware_identity_times_out_without_enabling(self):
        code, boards, out, errors = self.run_boards(options=[{}, {'identify': False}])
        self.assertEqual(code, 2)
        self.assertIn('Could not identify', errors)
        self.assertFalse(any(b'alerts on' in b''.join(b.writes) for b in boards))

    def test_partial_enable_failure_still_silences_both(self):
        code, boards, out, errors = self.run_boards(options=[{}, {'enable': False}])
        self.assertEqual(code, 2)
        self.assertIn('not confirmed', errors)
        self.assertIn('Both buzzers OFF (confirmed)', out)
        self.assertTrue(all(b.alerts == 0 and b.closed for b in boards))

    def test_oversized_or_partial_lines_do_not_invent_status(self):
        clock = Clock()
        serial = Serial(1, clock)
        board = pair.Board(serial, 'a')
        serial.pending = [b'x' * 9000, b'\nSTATUS node=1 radio=1', b'\n']
        self.assertEqual(board.lines(), [])
        self.assertEqual(board.lines(), [])
        self.assertEqual(board.lines(), ['STATUS node=1 radio=1'])

    def test_invalid_duration_rejected_without_opening_hardware(self):
        with self.assertRaises(SystemExit):
            pair.main(['--duration', 'nan'])


if __name__ == '__main__':
    unittest.main()
