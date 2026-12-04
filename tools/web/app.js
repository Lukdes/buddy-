const $ = id => document.getElementById(id);
let state = null, request = false;
const labels = {
  waiting: 'Waiting for contact', learning: 'Learning · keep light contact',
  ready: 'READY · press and release', candidate: 'Confirming press…',
  sos: 'PRESS DETECTED · SOS requested', released: 'Released · relearning',
  canceled: 'No press confirmed', contact_lost: 'No contact'
};
function el(tag, cls, text) {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  if (text !== undefined) e.textContent = text;
  return e;
}
function board(node) {
  const b = state.boards.find(x => x.node === node);
  const card = $('board-' + node);
  card.replaceChildren();
  card.classList.toggle('alarming', !!(b?.fresh && b.buzzer));
  const head = el('div', 'board-head');
  head.append(el('h2', '', node === 1 ? 'Feather' : 'Lite'),
    el('span', 'tag', b?.fresh ? 'LIVE DEVICE' : 'OFFLINE'));
  card.append(head);
  const metrics = el('div', 'metrics');
  for (const [label, key, unit] of [['Heart rate', 'bpm', 'BPM'], ['Blood oxygen', 'spo2', '%']]) {
    const m = el('div', 'metric');
    m.append(el('label', '', label),
      el('strong', '', b?.live_fresh && b[key] !== null ? String(Math.round(b[key])) : '—'),
      el('small', '', unit));
    metrics.append(m);
  }
  card.append(metrics);
  const row = el('div', 'board-status');
  const press = !b?.fresh ? 'Waiting for live status' : b.mode === 'oxygen' || !b.manual_enabled ? 'Manual SOS off' :
    !b.contact ? 'No contact · place finger on sensor' : (labels[b.press] || b.press);
  row.append(el('span', 'press', press),
    el('span', 'buzz' + (b?.fresh && b.buzzer ? ' on' : ''),
      !b?.fresh ? 'Output unknown' : b.buzzer ? (b.sound === 'manual' ? 'SOS · manual' : b.sound === 'live oxygen' ? 'SOS · low oxygen' : b.sound === 'synthetic oxygen' ? 'SOS · simulation' : 'Buzzer feedback') : 'Buzzer off'));
  card.append(row);
  const detail = el('div', 'board-detail');
  detail.append(el('span', '', !b?.fresh ? 'Not connected' : b.radio ? 'Radio online' : 'Radio unavailable'),
    el('span', '', !b?.fresh ? '' : b.source === 'synthetic' ? 'Live readings unavailable during test' :
      b.alerts ? 'Alerts enabled' : 'Outputs muted'));
  card.append(detail);
  card.append(el('p', 'oxygen-indicator', !b?.fresh ? '' : b.mode === 'oxygen' ? 'Live oxygen alerts paused' :
    !b.oxygen_enabled ? 'Low-oxygen SOS off' : b.local_oxygen_state === '2' ? 'LOW OXYGEN · detected locally' :
    b.local_oxygen_state === '1' ? 'Oxygen at or above threshold' : 'Oxygen awaiting valid confirmation'));
}
function simulationBoard(node) {
  const b = state.boards.find(x => x.node === node);
  const card = $('sim-board-' + node);
  const source = state.simulation_source;
  const role = source ? source === node ? 'SENDING' : 'RECEIVING' : 'READY';
  card.replaceChildren();
  const head = el('div', 'board-head');
  head.append(el('h2', '', node === 1 ? 'Feather' : 'Lite'), el('span', 'tag synthetic', role));
  card.append(head);
  const metrics = el('div', 'metrics');
  for (const [label, value] of [['Test input', b?.simulation_spo2], ['Received from buddy', b?.simulation_received_spo2]]) {
    const metric = el('div', 'metric');
    metric.append(el('label', '', label),
      el('strong', '', b?.fresh && source && value != null ? String(Math.round(value)) : '—'),
      el('small', '', '%'));
    metrics.append(metric);
  }
  card.append(metrics);
  card.append(el('p', 'sim-output', !b?.fresh ? 'Waiting for device status' :
    b.buzzer ? 'Buzzer output ON' : 'Buzzer output off'));
  const r = state.direction_results?.[String(node)];
  const peer = node === 1 ? 'Lite' : 'Feather';
  card.append(el('p', 'direction-result', r ?
    `To ${peer}: low ${r.low_received ? 'received ✓' : 'unconfirmed'} · recovery ${r.recovery_received ? 'received ✓' : 'unconfirmed'}` :
    `To ${peer}: not tested yet`));
}
function render() {
  for (const n of [1, 2]) board(n);
  const connected = state.connected;
  const oxygen = state.boards.some(b => b.fresh && b.mode === 'oxygen');
  $('connection').textContent = connected ? 'CONNECTED' : 'OFFLINE';
  $('connection').classList.toggle('online', connected);
  $('connect').textContent = state.busy ? 'Working…' : connected ? 'Connected ✓' : 'Connect gloves ↗';
  $('connect').disabled = connected || state.busy;
  for (const id of ['oxygen', 'both', 'disconnect']) $(id).disabled = !connected || state.busy;
  $('source').disabled = oxygen || state.busy;
  $('stop').disabled = !connected && !state.busy;
  $('error').hidden = !state.error;
  $('error').textContent = state.error;
  // Operator detail stays short; the simulation panel owns test-phase messages.
  $('message').textContent = state.error ? 'Check device connections before continuing.' :
    !connected ? 'Connect both gloves to see live status.' : oxygen ? 'Connected · simulation running below' :
    state.active ? 'Connected · live alerts enabled on both gloves' : 'Connected · both outputs off';
  const liveBoards = state.boards;
  const supported = liveBoards.length === 2 && liveBoards.every(b => b.fresh && b.live_controls);
  for (const [id, key] of [['manual-toggle', 'manual_enabled'], ['oxygen-toggle', 'oxygen_enabled']]) {
    $(id).checked = supported && liveBoards.every(b => b[key]);
    $(id).indeterminate = supported && liveBoards.some(b => b[key]) && !liveBoards.every(b => b[key]);
    $(id).disabled = !connected || !supported || state.busy || oxygen || request;
  }
  $('live-policy-status').textContent = !connected ? 'Connect both gloves to change settings.' :
    !supported ? 'Live SOS controls require the updated demo firmware on both gloves.' :
    state.busy ? 'Applying settings to both gloves…' : oxygen ? 'Live SOS paused during simulation.' :
    'Settings confirmed on both gloves. Live readings continue with either toggle off.';
  $('oxygen').disabled = !connected || state.busy || oxygen;
  $('both').disabled = !connected || state.busy || oxygen;
  const source = state.boards.find(b => b.fresh && b.source === 'synthetic');
  for (const span of document.querySelectorAll('[data-phase]')) {
    span.classList.toggle('active', oxygen && span.dataset.phase === source?.phase);
  }
  for (const n of [1, 2]) simulationBoard(n);
  $('sim-status').textContent = oxygen ?
    `${state.two_way ? 'Two-way test · ' : ''}${state.simulation_source === 1 ? 'Feather → Lite' : 'Lite → Feather'} · ${{normal: 'normal oxygen', low: 'low oxygen', recovery: 'recovery'}[source?.phase] || 'preparing…'}` :
    state.result ? 'Test finished · see each direction’s result above' : 'Ready · test one direction or both';
  const events = $('events');
  events.replaceChildren();
  for (const e of state.events.slice(-35).reverse()) {
    const li = el('li');
    li.append(el('time', '', Math.max(0, Math.floor(state.now - e.at)) + 's ago'));
    const text = el('span');
    text.append(el('b', '', e.board + ' · '), document.createTextNode(e.text));
    li.append(text);
    events.append(li);
  }
  if (!state.events.length) events.append(el('li', 'empty', 'Device activity will appear here.'));
}
async function action(action, source, policies = {}) {
  if (request) return;
  request = true;
  try {
    const r = await fetch('/api/action', {method: 'POST', headers: {'Content-Type': 'application/json'},
      body: JSON.stringify({action, source, ...policies})});
    const body = await r.json();
    if (!r.ok) throw Error(body.error);
    await poll();
  } catch (e) {
    $('error').hidden = false;
    $('error').textContent = e.message;
  } finally { request = false; }
}
async function poll() {
  try {
    const r = await fetch('/api/state');
    if (!r.ok) throw Error('Local server unavailable');
    state = await r.json();
    render();
  } catch (e) {
    $('error').hidden = false;
    $('error').textContent = 'Connection to local server lost. Output status is unknown; check the gloves.';
    if (state) {
      state.connected = false; state.busy = false;
      for (const b of state.boards) b.fresh = b.live_fresh = false;
      for (const n of [1, 2]) board(n);
    }
    if (state) for (const n of [1, 2]) simulationBoard(n);
    $('sim-status').textContent = 'Connection lost';
    $('connection').textContent = 'SERVER OFFLINE';
    $('connection').classList.remove('online');
    for (const id of ['manual-toggle', 'oxygen-toggle', 'oxygen', 'both', 'connect']) $(id).disabled = true;
  }
}
$('connect').onclick = () => action('connect');
function updateLive() {
  const policies = {manual: $('manual-toggle').checked, oxygen: $('oxygen-toggle').checked};
  $('manual-toggle').disabled = $('oxygen-toggle').disabled = true;
  $('live-policy-status').textContent = 'Applying settings to both gloves…';
  action('live', undefined, policies);
}
$('manual-toggle').onchange = updateLive;
$('oxygen-toggle').onchange = updateLive;
$('oxygen').onclick = () => action('oxygen', Number($('source').value));
$('both').onclick = () => action('oxygen-both');
$('stop').onclick = () => action('stop');
$('disconnect').onclick = () => action('disconnect');
async function loop() { await poll(); setTimeout(loop, 500); }
loop();
