#!/usr/bin/env python3
"""Local Buddy+ presentation bridge. Explicit connection; no recording or uploads."""
import argparse
import copy
import json
import math
import os
from pathlib import Path
import queue
import signal
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from sos_pair import Board, NAMES, discover, fields

WEB = Path(__file__).with_name('web')


def number(value):
    try:
        result = float(value)
        return result if math.isfinite(result) else None
    except (ValueError, TypeError):
        return None


class DemoBoard(Board):
    def __init__(self, connection, port, emit, clock=time.monotonic):
        super().__init__(connection, port)
        self.emit, self.clock = emit, clock
        self.demo, self.updated, self.sent = {}, 0, {}
        self.synthetic_rx, self.synthetic_rx_at = None, None
        self.view = dict(press='waiting', buzzer=False, sound='silent', last_ack=None,
                         last_sos=None, peer_low=False, oxygen_received=False, oxygen_recovered=False)

    def observe(self, row):
        if row.startswith('GLOVE v1 ') and self.node:
            raise RuntimeError('Board reset; reconnect before enabling alerts')
        super().observe(row)
        f = fields(row)
        event = None
        if row.startswith('DEMO_STATUS '):
            self.demo, self.updated = f, self.clock()
        elif row.startswith('PRESS_RESET '):
            self.view['press'] = 'learning'
        elif row.startswith('PRESS '):
            self.view['press'] = f.get('event', 'waiting')
            if f.get('event') == 'sos':
                event = ('manual', 'Press detected · manual SOS requested')
        elif row.startswith('TX '):
            self.sent[f.get('seq')] = f.get('type')
            if len(self.sent) > 128:
                self.sent.pop(next(iter(self.sent)))
        elif row.startswith('ACK '):
            kind = self.sent.pop(f.get('seq'), None)
            if kind in ('1', '2'):
                self.view['last_ack'] = dict(sequence=f.get('seq'),
                    source='manual' if kind == '2' else 'status', at=self.clock())
                if kind == '2':
                    event = ('delivery', 'Manual SOS packet acknowledged')
        elif row.startswith('BUDDY_SOS event='):
            self.view['last_sos'] = dict(source='manual', event=f.get('event'), at=self.clock())
            event = ('manual', 'Received buddy manual SOS')
        elif row.startswith('BUDDY_ESTIMATE ') and 'low_confirmed' in f:
            # 'unavailable; no recovery inferred' must never become recovery.
            synthetic = 'SYNTHETIC' in row
            if synthetic:
                self.synthetic_rx, self.synthetic_rx_at = number(f.get('spo2')), self.clock()
            low = f.get('low_confirmed') == '1'
            if synthetic and low:
                self.view['oxygen_received'] = True
            if synthetic and not low and self.view['oxygen_received']:
                self.view['oxygen_recovered'] = True
            if low != self.view['peer_low']:
                self.view['last_sos'] = dict(source='synthetic oxygen' if synthetic else 'live oxygen',
                                            low=low, at=self.clock())
                event = ('oxygen', ('Synthetic ' if synthetic else 'Live ') +
                         ('buddy low oxygen confirmed' if low else 'buddy oxygen recovered'))
            self.view['peer_low'] = low
        elif row.startswith('BUZZER '):
            self.view['buzzer'] = row.startswith('BUZZER ON ')
            self.view['sound'] = {'6': ('synthetic oxygen' if self.demo.get('mode') == 'oxygen' else 'live oxygen'), '7': 'manual', '1': 'sent feedback',
                                 '2': 'ack feedback'}.get(f.get('reason'), 'silent')
            event = ('buzzer', ('Buzzer ON · ' + self.view['sound']) if self.view['buzzer'] else 'Buzzer OFF')
        elif row.startswith('DEMO phase='):
            event = ('oxygen', 'Synthetic phase: ' + f.get('phase', '?') + ' · ' + f.get('spo2', '?') + '%')
        elif row.startswith(('RADIO_TX_IRQ_TIMEOUT', 'RADIO_UNAVAILABLE', 'DELIVERY_UNCONFIRMED')):
            self.view['radio_error'] = row
            if self.last_error != row:
                event = ('error', row)
                self.last_error = row
        if event and self.node:
            self.emit(NAMES[self.node], *event)

    def snapshot(self):
        age = self.clock() - self.updated if self.updated else None
        fresh = age is not None and age < 3
        live = fresh and self.demo.get('source') == 'live'
        return dict(live_controls=self.demo.get('live_controls') == '1',
                    manual_enabled=fresh and self.status.get('alerts_enabled') == '1' and self.demo.get('mode') != 'oxygen' and self.demo.get('manual_enabled') == '1',
                    oxygen_enabled=fresh and self.status.get('alerts_enabled') == '1' and self.demo.get('mode') != 'oxygen' and self.demo.get('oxygen_enabled') == '1',
                    local_oxygen_state=self.demo.get('local_oxygen_state') if live else None,
                    simulation_received_spo2=self.synthetic_rx if self.synthetic_rx_at is not None and self.clock() - self.synthetic_rx_at < 3 else None,
                    live_fresh=live, simulation_spo2=number(self.status.get('spo2')) if fresh and self.demo.get('source') == 'synthetic' and self.demo.get('oxygen_valid') == '1' else None,
                    node=self.node, name=NAMES.get(self.node, 'Identifying'), port=self.port,
                    fresh=fresh, age=age, mode=self.demo.get('mode'),
                    source=self.demo.get('source'), phase=self.demo.get('phase'),
                    bpm=number(self.status.get('bpm')) if live and self.demo.get('heart_valid') == '1' else None,
                    spo2=number(self.status.get('spo2')) if live and self.demo.get('oxygen_valid') == '1' else None,
                    alerts=self.status.get('alerts_enabled') == '1',
                    radio=self.status.get('radio') == '1', contact=(self.status.get('contact') == '1') if live else None,
                    **self.view)


class DemoController:
    def __init__(self, factory=None, ports=None, clock=time.monotonic):
        self.factory, self.port_list, self.clock = factory, ports, clock
        self.lock, self.jobs, self.quit = threading.RLock(), queue.Queue(maxsize=8), threading.Event()
        self.boards, self.events = [], []
        self.connected, self.busy, self.error, self.message = False, False, '', 'Connect both gloves to begin'
        self.last_client, self.active, self.event_id = clock(), False, 0
        self.sim_source, self.last_result = None, None
        self.run_low, self.run_recovered = False, False
        self.pending_directions, self.direction_results, self.two_way = [], {}, False
        self.thread = threading.Thread(target=self.run, daemon=True)

    def emit(self, board, kind, text):
        with self.lock:
            self.event_id += 1
            self.events.append(dict(id=self.event_id, at=self.clock(), board=board, kind=kind, text=text))
            self.events = self.events[-200:]

    def snapshot(self):
        with self.lock:
            self.last_client = self.clock()
            return copy.deepcopy(dict(connected=self.connected, busy=self.busy,
                error=self.error, message=self.message, active=self.active, result=self.last_result, direction_results=self.direction_results,
                two_way=self.two_way, simulation_source=self.sim_source,
                boards=[b.snapshot() for b in self.boards if b.node], events=self.events,
                now=self.clock()))

    def submit(self, action, source=None, manual=None, oxygen=None):
        if action not in ('connect', 'manual', 'oxygen', 'oxygen-both', 'live', 'stop', 'disconnect'):
            raise ValueError('Unknown demo action')
        if action == 'live':
            if type(manual) is not bool or type(oxygen) is not bool:
                raise ValueError('Manual and oxygen settings must be booleans')
            source = dict(manual=manual, oxygen=oxygen)
        if action == 'oxygen' and (type(source) is not int or source not in (1, 2)):
            raise ValueError('Choose Feather (1) or Lite (2) as the synthetic source')
        with self.lock:
            if self.busy:
                # Stop remains available while connection/confirmation is in progress.
                if action not in ('stop', 'disconnect'):
                    raise ValueError('Wait for the current action to finish')
            if action not in ('connect', 'stop', 'disconnect') and not self.connected:
                raise ValueError('Connect both demo gloves first')
            self.jobs.put_nowait((action, source))

    def observe(self, board, row):
        board.observe(row)
        if self.sim_source and board.node != self.sim_source and row.startswith('BUDDY_ESTIMATE ') and 'SYNTHETIC' in row:
            source = next(b for b in self.boards if b.node == self.sim_source)
            low = fields(row).get('low_confirmed')
            if source.demo.get('phase') == 'low' and low == '1':
                self.run_low = True
            if source.demo.get('phase') == 'recovery' and low == '0' and self.run_low:
                self.run_recovered = True

    def pump(self):
        with self.lock:
            for board in self.boards:
                for row in board.lines():
                    self.observe(board, row)
        time.sleep(.01)

    def wait_for(self, predicate, seconds, description):
        deadline = self.clock() + seconds
        while self.clock() < deadline and not self.quit.is_set():
            self.pump()
            if predicate():
                return
        raise RuntimeError(description + ' was not confirmed')

    def send_all(self, command):
        for board in self.boards:
            board.send(command)

    def stop_both(self):
        if not self.boards:
            self.active = False
            return
        for board in self.boards:
            board.status, board.demo = {}, {}
        self.send_all('debug on\nstop\nstatus')
        self.wait_for(lambda: len(self.boards) == 2 and all(
            b.status.get('alerts_enabled') == '0' and b.status.get('buzzer') == '0' and
            b.demo.get('mode') == 'manual' for b in self.boards), 4, 'Both buzzers OFF')
        self.active, self.sim_source = False, None
        self.message = 'Both buzzers OFF · confirmed'
        self.emit('Both', 'stop', self.message)

    def close_ports(self):
        for board in self.boards:
            try:
                board.send('debug off')
            except Exception:
                pass
            try:
                board.connection.close()
            except Exception:
                pass
        self.boards, self.connected, self.active = [], False, False

    def connect(self):
        if self.connected:
            return
        if self.factory is None:
            import serial
            from serial.tools import list_ports
            self.factory, self.port_list = serial.Serial, list_ports.comports
        ports = discover(self.port_list())
        for port in ports:
            connection = self.factory(port=None, baudrate=115200, timeout=.03,
                                      **({'exclusive': True} if os.name == 'posix' else {}))
            board = DemoBoard(connection, port, self.emit, self.clock)
            self.boards.append(board)
            connection.dtr = connection.rts = False
            connection.port = port
            connection.open()
        deadline, next_query = self.clock() + 12, 0
        while self.clock() < deadline:
            if self.clock() >= next_query:
                self.send_all('debug on\nalerts off\nstatus')
                next_query = self.clock() + 2
            self.pump()
            if {b.node for b in self.boards} == {1, 2} and all(b.demo for b in self.boards):
                break
        if {b.node for b in self.boards} != {1, 2} or not all(b.demo for b in self.boards):
            raise RuntimeError('Expected one Feather and one Lite running the new _demo firmware')
        problems = []
        for board in self.boards:
            if board.status.get('output_locked') != '0':
                problems.append(NAMES[board.node] + ' output is locked')
            if board.status.get('radio') != '1':
                problems.append(NAMES[board.node] + ' radio is not initialized')
        if problems:
            raise RuntimeError('; '.join(problems))
        self.stop_both()
        self.connected, self.message = True, 'Connected · outputs off · choose a demo mode'
        self.emit('Both', 'connection', self.message)

    def select_mode(self, action, source):
        if not all(b.snapshot()['fresh'] and b.status.get('radio') == '1' for b in self.boards):
            raise RuntimeError('Both radios must be online with fresh telemetry before starting')
        self.stop_both()
        self.last_result = None
        self.run_low, self.run_recovered = False, False
        for board in self.boards:
            board.demo, board.status = {}, {}
            board.synthetic_rx, board.synthetic_rx_at = None, None
            board.view.update(peer_low=False, oxygen_received=False, oxygen_recovered=False)
        mode = 'manual' if action == 'manual' else 'oxygen'
        self.send_all('demo ' + mode + '\nstatus')
        self.wait_for(lambda: all(b.demo.get('mode') == mode for b in self.boards), 3, 'Both modes')
        for board in self.boards:
            board.status = {}
        self.send_all('alerts on\nstatus')
        self.wait_for(lambda: all(b.status.get('alerts_enabled') == '1' for b in self.boards),
                      3, 'Both alert enablements')
        if action == 'oxygen':
            self.direction_results.pop(str(source), None)
            self.sim_source = source
            for board in self.boards:
                if board.node == source:
                    board.send('demo run')
            self.message = f'Synthetic oxygen · {NAMES[source]} → {NAMES[3-source]} · 30 seconds'
        else:
            self.message = 'Manual demo · keep light contact, wait for READY, then press and release'
        self.active = True
        self.emit('Both', 'mode', self.message)

    def apply_live(self, policies):
        if not all(b.demo.get('live_controls') == '1' and b.snapshot()['fresh'] and
                   b.status.get('radio') == '1' for b in self.boards):
            raise RuntimeError('Both radios must be online and running firmware with live SOS controls')
        self.stop_both()
        manual, oxygen = policies['manual'], policies['oxygen']
        for board in self.boards:
            board.demo, board.status = {}, {}
        self.send_all('live manual ' + ('on' if manual else 'off') +
                      '\nlive oxygen ' + ('on' if oxygen else 'off') + '\nstatus')
        self.wait_for(lambda: all(b.demo.get('mode') == 'manual' and
            b.demo.get('manual_enabled') == str(int(manual)) and
            b.demo.get('oxygen_enabled') == str(int(oxygen)) for b in self.boards),
            4, 'Both live SOS policies')
        enabled = manual or oxygen
        for board in self.boards:
            board.status = {}
        self.send_all(('alerts on' if enabled else 'alerts off') + '\nstatus')
        self.wait_for(lambda: all(b.status.get('alerts_enabled') == str(int(enabled)) and
            b.status.get('output_locked') == '0' for b in self.boards), 4, 'Live outputs')
        self.active = enabled
        self.message = f'Live SOS confirmed on both · manual={manual} · oxygen={oxygen}'
        self.emit('Both', 'mode', self.message)

    def finish_direction(self):
        source = self.sim_source
        receiver = next(b for b in self.boards if b.node != source)
        result = dict(source=NAMES[source], receiver=NAMES[receiver.node],
                      low_received=self.run_low, recovery_received=self.run_recovered)
        self.last_result = result
        self.direction_results[str(source)] = result
        recovered = result['low_received'] and result['recovery_received']
        self.stop_both()
        self.message = ('Sequence ended · low + recovery received · outputs off' if recovered else
                        'Sequence ended · recovery NOT confirmed · outputs off')
        self.emit('Both', 'result', f"{result['source']} → {result['receiver']}: {self.message}")
        with self.jobs.mutex:
            stopping = any(job[0] in ('stop', 'disconnect') for job in self.jobs.queue)
        if self.pending_directions and not stopping and self.clock() - self.last_client <= 8:
            next_source = self.pending_directions.pop(0)
            self.select_mode('oxygen', next_source)
        else:
            self.pending_directions, self.two_way = [], False

    def run(self):
        try:
            while not self.quit.is_set():
                try:
                    action, source = self.jobs.get_nowait()
                except queue.Empty:
                    action = None
                try:
                    if action:
                        self.busy, self.error = True, ''
                        self.pending_directions, self.two_way = [], False
                        if action == 'oxygen-both':
                            self.direction_results = {}
                            self.pending_directions, self.two_way = [2], True
                            self.select_mode('oxygen', 1)
                        elif action == 'live':
                            self.apply_live(source)
                        elif action == 'connect':
                            self.connect()
                        elif action in ('stop', 'disconnect'):
                            self.stop_both()
                            if action == 'disconnect':
                                self.close_ports()
                        else:
                            self.select_mode(action, source)
                        self.busy = False
                    if self.connected:
                        self.pump()
                        if self.active and any(self.clock() - b.updated > 4 for b in self.boards):
                            raise RuntimeError('Glove telemetry stopped; output status is unknown')
                        if self.sim_source and all(b.demo.get('mode') == 'manual' for b in self.boards):
                            self.busy = True
                            try:
                                self.finish_direction()
                            finally:
                                self.busy = False
                        if self.active and self.clock() - self.last_client > 8:
                            self.pending_directions, self.two_way = [], False
                            self.stop_both()
                            self.message = 'Browser inactive · both outputs stopped'
                    else:
                        time.sleep(.05)
                except Exception as error:
                    self.pending_directions, self.two_way = [], False
                    self.error = str(error)
                    self.emit('System', 'error', self.error)
                    try:
                        self.stop_both()
                    except Exception as cleanup:
                        self.error += '; silence NOT confirmed: ' + str(cleanup)
                    self.close_ports()
                    self.busy = False
        finally:
            # Allow cleanup polling even though the worker exit was requested.
            self.quit.clear()
            try:
                self.stop_both()
            except Exception as error:
                print('Shutdown: silence NOT confirmed:', error, flush=True)
            self.close_ports()

    def shutdown(self):
        self.quit.set()
        self.thread.join(timeout=8)


class DemoServer(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, address, controller):
        super().__init__(address, Handler)
        self.controller = controller


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def reply(self, code, body, content_type='application/json'):
        if not isinstance(body, bytes):
            body = json.dumps(body, allow_nan=False).encode()
        self.send_response(code)
        self.send_header('Content-Type', content_type)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('X-Content-Type-Options', 'nosniff')
        self.end_headers()
        self.wfile.write(body)

    def local_request(self):
        host = self.headers.get('Host', '')
        allowed = {f'127.0.0.1:{self.server.server_port}', f'localhost:{self.server.server_port}'}
        return host in allowed and self.headers.get('Origin', 'http://' + host) == 'http://' + host

    def do_GET(self):
        if not self.local_request():
            return self.reply(403, {'error': 'Local origin required'})
        if self.path == '/api/state':
            return self.reply(200, self.server.controller.snapshot())
        files = {'/': ('index.html', 'text/html; charset=utf-8'),
                 '/app.js': ('app.js', 'application/javascript'),
                 '/style.css': ('style.css', 'text/css')}
        if self.path not in files:
            return self.reply(404, {'error': 'Not found'})
        name, content_type = files[self.path]
        self.reply(200, (WEB / name).read_bytes(), content_type)

    def do_POST(self):
        if not self.local_request():
            return self.reply(403, {'error': 'Local origin required'})
        if self.path != '/api/action':
            return self.reply(404, {'error': 'Not found'})
        if self.headers.get('Content-Type', '').split(';')[0] != 'application/json':
            return self.reply(415, {'error': 'JSON required'})
        try:
            size = int(self.headers.get('Content-Length', '0'))
            if not 0 < size <= 1024:
                raise ValueError('Invalid request size')
            payload = json.loads(self.rfile.read(size))
            if not isinstance(payload, dict):
                raise ValueError('Expected an action object')
            self.server.controller.submit(payload.get('action'), payload.get('source'),
                                          payload.get('manual'), payload.get('oxygen'))
            self.reply(202, {'accepted': True})
        except (ValueError, queue.Full) as error:
            self.reply(400, {'error': str(error) or 'Command queue full'})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, default=8765)
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error('port must be 1..65535')
    controller = DemoController()
    server = DemoServer(('127.0.0.1', args.port), controller)
    controller.thread.start()
    def interrupt(*_):
        raise KeyboardInterrupt
    signal.signal(signal.SIGTERM, interrupt)
    print(f'Buddy+ demo: http://127.0.0.1:{args.port} · no recordings · Ctrl+C stops both', flush=True)
    try:
        server.serve_forever(poll_interval=.2)
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
        controller.shutdown()


if __name__ == '__main__':
    main()
