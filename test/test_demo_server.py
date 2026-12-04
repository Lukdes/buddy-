"""Fake serial and loopback HTTP checks; never opens physical ports."""
import http.client
import json
from pathlib import Path
import sys
import threading
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import demo_server as demo
from test_sos_pair import Clock, Serial


class DemoSerial(Serial):
    def __init__(self, *args, demo_image=True, **kwargs):
        super().__init__(*args, **kwargs)
        self.demo_image, self.mode, self.source = demo_image, 'manual', 'live'
        self.manual, self.oxygen = True, False

    def status(self):
        if self.demo_image:
            self.pending.append((f'DEMO_STATUS node={self.node} mode={self.mode} source={self.source} '
                f'phase=idle heart_valid=1 oxygen_valid=1 live_controls=1 manual_enabled={int(self.manual)} oxygen_enabled={int(self.oxygen)}\n').encode())
        super().status()

    def write(self, data):
        for cmd in data.decode().strip().splitlines():
            if cmd.startswith('live manual '):
                self.manual = cmd.endswith(' on')
                self.mode = 'manual'
            elif cmd.startswith('live oxygen '):
                self.oxygen = cmd.endswith(' on')
                self.mode = 'manual'
            elif cmd == 'stop':
                self.mode, self.source, self.alerts = 'manual', 'live', 0
            elif cmd in ('demo manual', 'demo oxygen'):
                self.mode, self.source = cmd.split()[1], 'live'
            elif cmd == 'demo run':
                self.mode, self.source = 'oxygen', 'synthetic'
        return super().write(data)


class DemoTests(unittest.TestCase):
    def make_controller(self, **options):
        clock = Clock(); clock.now = 1
        boards = [DemoSerial(n, clock, **options) for n in (2, 1)]
        remaining = iter(boards)
        ports = [SimpleNamespace(device='a', vid=0x10c4, pid=0xea60),
                 SimpleNamespace(device='b', vid=0x1a86, pid=0x7523)]
        controller = demo.DemoController(lambda **_: next(remaining), lambda: ports, clock)
        return controller, boards, clock

    @patch('demo_server.time.sleep')
    def test_mode_commands_target_firmware_identity_and_stop_both(self, _):
        controller, boards, clock = self.make_controller()
        controller.connect()
        self.assertTrue(controller.connected)
        self.assertTrue(all(b.alerts == 0 for b in boards))
        for node in (1, 2):
            controller.select_mode('oxygen', node)
            source = next(b for b in boards if b.node == node)
            receiver = next(b for b in boards if b.node != node)
            self.assertEqual(source.source, 'synthetic')
            self.assertEqual(receiver.source, 'live')
            self.assertTrue(all(b.mode == 'oxygen' and b.alerts == 1 for b in boards))
            controller.stop_both()
            self.assertTrue(all(b.alerts == 0 and b.mode == 'manual' for b in boards))
        controller.select_mode('manual', None)
        self.assertTrue(all(b.mode == 'manual' and b.alerts == 1 for b in boards))
        controller.stop_both()
        controller.close_ports()
        self.assertTrue(all(b.closed for b in boards))
        self.assertFalse(any(b'\nsos\n' in b''.join(b.writes) for b in boards))

    @patch('demo_server.time.sleep')
    def test_non_demo_and_silent_images_cannot_enable(self, _):
        for options in ({'demo_image': False}, {'locked': True}):
            controller, boards, clock = self.make_controller(**options)
            with self.assertRaises(RuntimeError):
                controller.connect()
            self.assertFalse(any(b'alerts on' in b''.join(b.writes) for b in boards))
            controller.close_ports()

    def test_snapshot_preserves_invalid_stale_and_synthetic_labels(self):
        clock = Clock(); clock.now = 1
        board = demo.DemoBoard(None, 'port', lambda *_: None, clock)
        board.observe('STATUS node=1 bpm=65 spo2=99 radio=1 contact=1 alerts_enabled=1')
        board.observe('DEMO_STATUS mode=manual source=live heart_valid=1 oxygen_valid=0')
        self.assertEqual(board.snapshot()['bpm'], 65)
        self.assertIsNone(board.snapshot()['spo2'])
        board.observe('DEMO_STATUS mode=oxygen source=synthetic phase=low heart_valid=0 oxygen_valid=1')
        board.observe('STATUS node=1 spo2=97 bpm=unavailable')
        self.assertEqual(board.snapshot()['source'], 'synthetic')
        self.assertIsNone(board.snapshot()['spo2'])
        self.assertEqual(board.snapshot()['simulation_spo2'], 97)
        self.assertFalse(board.snapshot()['live_fresh'])
        self.assertIsNone(board.snapshot()['contact'])
        self.assertIsNone(board.snapshot()['bpm'])
        clock.now += 4
        self.assertFalse(board.snapshot()['fresh'])
        self.assertIsNone(board.snapshot()['spo2'])
        self.assertIsNone(board.snapshot()['simulation_spo2'])

    def test_delivery_receipt_and_buzzer_are_distinct_events(self):
        events = []; clock = Clock()
        board = demo.DemoBoard(None, 'p', lambda *e: events.append(e), clock)
        board.observe('STATUS node=2')
        for row in ['PRESS event=sos', 'TX type=2 seq=9 event=1', 'ACK seq=9 elapsed_ms=200',
                    'BUDDY_SOS event=4', 'BUZZER ON reason=7', 'BUZZER OFF reason=0',
                    'BUDDY_ESTIMATE low_confirmed=1 SYNTHETIC',
                    'BUDDY_ESTIMATE low_confirmed=0 SYNTHETIC']:
            board.observe(row)
        self.assertEqual(board.view['last_ack']['source'], 'manual')
        self.assertFalse(board.view['buzzer'])
        self.assertTrue(any('acknowledged' in e[2] for e in events))
        self.assertTrue(any('recovered' in e[2] for e in events))
        board.observe('BUDDY_ESTIMATE low_confirmed=1 SYNTHETIC')
        count = len(events)
        board.observe('BUDDY_ESTIMATE unavailable; no recovery inferred')
        self.assertTrue(board.view['peer_low'])
        self.assertEqual(len(events), count)
        board.observe('RADIO_TX_IRQ_TIMEOUT check G0 wiring; resetting radio')
        self.assertEqual(events[-1][1], 'error')
        with self.assertRaises(RuntimeError):
            board.observe('GLOVE v1 node=2')

    def test_sequence_result_requires_low_then_recovery_in_matching_phases(self):
        c = demo.DemoController()
        source = demo.DemoBoard(None, 'a', lambda *_: None)
        receiver = demo.DemoBoard(None, 'b', lambda *_: None)
        source.node, receiver.node = 1, 2
        c.boards, c.sim_source = [source, receiver], 1
        source.demo = {'phase': 'normal'}
        c.observe(receiver, 'BUDDY_ESTIMATE low_confirmed=1 SYNTHETIC')
        c.observe(receiver, 'BUDDY_ESTIMATE low_confirmed=0 SYNTHETIC')
        self.assertFalse(c.run_low or c.run_recovered)
        source.demo['phase'] = 'low'
        c.observe(receiver, 'BUDDY_ESTIMATE low_confirmed=1 SYNTHETIC')
        self.assertTrue(c.run_low)
        c.observe(receiver, 'BUDDY_ESTIMATE unavailable; no recovery inferred')
        self.assertFalse(c.run_recovered)
        source.demo['phase'] = 'recovery'
        c.observe(receiver, 'BUDDY_ESTIMATE low_confirmed=0')
        self.assertFalse(c.run_recovered)
        c.observe(receiver, 'BUDDY_ESTIMATE low_confirmed=0 SYNTHETIC')
        self.assertTrue(c.run_recovered)

    @patch('demo_server.time.sleep')
    def test_live_toggles_are_independent_and_confirmed_on_both(self, _):
        c, boards, clock = self.make_controller()
        c.connect()
        for manual, oxygen in [(True, False), (False, True), (True, True), (False, False)]:
            c.apply_live(dict(manual=manual, oxygen=oxygen))
            for b in c.snapshot()['boards']:
                self.assertEqual(b['manual_enabled'], manual)
                self.assertEqual(b['oxygen_enabled'], oxygen)
            self.assertTrue(all(b.alerts == int(manual or oxygen) for b in boards))
        c.close_ports()

    def test_live_request_requires_two_explicit_boolean_settings(self):
        c = demo.DemoController(); c.connected = True
        for flags in [dict(manual=1, oxygen=False), dict(manual=True), dict(manual=False, oxygen='on')]:
            with self.assertRaises(ValueError):
                c.submit('live', **flags)
        c.submit('live', manual=True, oxygen=False)
        self.assertEqual(c.jobs.get_nowait(), ('live', {'manual': True, 'oxygen': False}))

    def test_both_directions_run_in_sequence_and_retain_independent_results(self):
        c = demo.DemoController()
        c.boards = [SimpleNamespace(node=1), SimpleNamespace(node=2)]
        c.sim_source, c.pending_directions, c.two_way = 1, [2], True
        c.run_low = c.run_recovered = True
        def stop():
            c.sim_source = None
        def select(action, source):
            self.assertEqual((action, source), ('oxygen', 2))
            c.sim_source = source
        with patch.object(c, 'stop_both', side_effect=stop), patch.object(c, 'select_mode', side_effect=select) as selected:
            c.finish_direction()
            selected.assert_called_once()
            self.assertTrue(c.direction_results['1']['recovery_received'])
            self.assertEqual(c.sim_source, 2)
            c.run_low, c.run_recovered = True, False
            c.finish_direction()
        self.assertFalse(c.two_way)
        self.assertEqual(set(c.direction_results), {'1', '2'})
        self.assertFalse(c.direction_results['2']['recovery_received'])
        self.assertTrue(c.direction_results['1']['recovery_received'])

    def test_stop_or_inactive_browser_prevents_queued_reverse_test(self):
        for pending_stop in (True, False):
            clock = Clock(); clock.now = 20
            c = demo.DemoController(clock=clock)
            c.boards = [SimpleNamespace(node=1), SimpleNamespace(node=2)]
            c.sim_source, c.pending_directions, c.two_way = 1, [2], True
            if pending_stop:
                c.submit('stop')
            else:
                c.last_client = 0
            with patch.object(c, 'stop_both'), patch.object(c, 'select_mode') as selected:
                c.finish_direction()
                selected.assert_not_called()
            self.assertFalse(c.two_way)
            self.assertEqual(c.pending_directions, [])

    def test_received_simulation_values_are_separate_and_expire(self):
        clock = Clock(); clock.now = 1
        board = demo.DemoBoard(None, 'p', lambda *_: None, clock)
        board.observe('STATUS node=2 spo2=99')
        board.observe('DEMO_STATUS mode=oxygen source=live heart_valid=0 oxygen_valid=1')
        board.observe('BUDDY_ESTIMATE spo2=97 low_confirmed=1 SYNTHETIC')
        self.assertEqual(board.snapshot()['simulation_received_spo2'], 97)
        self.assertEqual(board.snapshot()['spo2'], 99)
        clock.now += 4
        self.assertIsNone(board.snapshot()['simulation_received_spo2'])

    def test_action_validation_and_bounded_history(self):
        c = demo.DemoController()
        for action, source in [('oxygen', 3), ('oxygen', True), ('sos', None), ('manual', None)]:
            with self.assertRaises(ValueError):
                c.submit(action, source)
        for n in range(220):
            c.emit('test', 'test', str(n))
        self.assertEqual(len(c.snapshot()['events']), 200)

    def test_http_controls_require_local_origin_and_json(self):
        c = demo.DemoController()
        server = demo.DemoServer(('127.0.0.1', 0), c)
        worker = threading.Thread(target=server.serve_forever, daemon=True); worker.start()
        host = f'127.0.0.1:{server.server_port}'
        def request(method, path, data=None, **headers):
            connection = http.client.HTTPConnection(host)
            connection.request(method, path, data, headers)
            response = connection.getresponse(); result = (response.status, response.read())
            connection.close(); return result
        try:
            self.assertEqual(request('GET', '/')[0], 200)
            status, body = request('GET', '/api/state')
            self.assertEqual(status, 200)
            self.assertFalse(json.loads(body)['connected'])
            self.assertEqual(request('GET', '/../../AGENTS.md')[0], 404)
            self.assertEqual(request('POST', '/api/action', '{"action":"connect"}',
                **{'Content-Type': 'application/json', 'Origin': 'https://other.example'})[0], 403)
            self.assertEqual(request('POST', '/api/action', 'action=connect',
                **{'Content-Type': 'application/x-www-form-urlencoded'})[0], 415)
            self.assertEqual(request('POST', '/api/action', '[]',
                **{'Content-Type': 'application/json'})[0], 400)
            self.assertEqual(request('POST', '/api/action', '{"action":"connect"}',
                **{'Content-Type': 'application/json', 'Origin': 'http://' + host})[0], 202)
            self.assertEqual(c.jobs.get_nowait(), ('connect', None))
        finally:
            server.shutdown(); server.server_close(); worker.join()


if __name__ == '__main__':
    unittest.main()
