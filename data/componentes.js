// Prueba de componentes: enciende y apaga los 4 relés a mano (estado Manual del controlador).
// Recibe el estado por el mismo WebSocket que el panel (/ws, mensaje "status" cada 1 s) y manda
// las órdenes a POST /api/manual {"relays":[...]|"all","on":bool}; el firmware decide.
'use strict';

const $ = (id) => document.getElementById(id);
const STATE_TEXT = {
  idle: 'En espera', running: 'En marcha', paused: 'En pausa', stopped: 'Detenido', fault: 'FALLA',
  calibrating: 'Calibrando bomba', manual: 'Prueba de componentes',
};
const rows = [...document.querySelectorAll('.relay')];
let last = null;
let sentAt = 0;

function fmtDuration(s) {
  if (!Number.isFinite(s)) return '—';
  s = Math.max(0, Math.round(s));
  return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
}

async function send(relays, on) {
  sentAt = Date.now();
  $('msg').textContent = 'enviado…';
  $('msg').className = 'msg';
  try {
    const r = await fetch('/api/manual', {
      method: 'POST', headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ relays, on }),
    });
    if (!r.ok) throw new Error(await r.text());
    setTimeout(() => { if ($('msg').textContent === 'enviado…') $('msg').textContent = ''; }, 2000);
  } catch (e) {
    $('msg').textContent = `Error: ${e.message}`;
    $('msg').className = 'msg bad';
  }
}

const selected = () => rows.filter((r) => r.querySelector('input').checked).map((r) => r.dataset.relay);

for (const row of rows) {
  row.querySelector('button').onclick = () => {
    const on = !(last && last.relays && last.relays[row.dataset.relay]);
    send([row.dataset.relay], on);
  };
}
$('btnSelOn').onclick = () => { const s = selected(); if (s.length) send(s, true); };
$('btnSelOff').onclick = () => { const s = selected(); if (s.length) send(s, false); };
$('btnAllOn').onclick = () => send('all', true);
$('btnAllOff').onclick = () => send('all', false);

function onStatus(st) {
  last = st;
  $('stateBadge').textContent = STATE_TEXT[st.state] || st.state;
  $('stateBadge').className = `badge ${st.state}`;
  $('simBadge').classList.toggle('hidden', !st.sim);

  const connected = ws && ws.readyState === WebSocket.OPEN;
  const usable = connected && (st.state === 'idle' || st.state === 'manual');
  $('busyBanner').classList.toggle('hidden', st.state === 'idle' || st.state === 'manual');

  const relays = st.relays || {};
  for (const row of rows) {
    const on = !!relays[row.dataset.relay];
    const pill = row.querySelector('.pill');
    pill.textContent = on ? 'Encendido' : 'Apagado';
    pill.classList.toggle('lit', on);
    const btn = row.querySelector('button');
    btn.textContent = on ? 'Apagar' : 'Encender';
    btn.className = on ? 'off' : 'on';
    btn.disabled = !usable;
    row.querySelector('input').disabled = !usable;
  }
  const anySel = selected().length > 0;
  $('btnSelOn').disabled = !usable || !anySel;
  $('btnSelOff').disabled = !usable || !anySel;
  $('btnAllOn').disabled = !usable;
  $('btnAllOff').disabled = !usable;

  $('autoOff').textContent = st.state === 'manual' ? `se apaga en ${fmtDuration(st.manualS)}` : 'nada encendido';

  if (Date.now() - sentAt < 3000 && st.reject && st.reject !== 'ok') {
    $('msg').textContent = `Rechazado: ${st.reject}`;
    $('msg').className = 'msg bad';
  }
}

for (const row of rows) row.querySelector('input').onchange = () => last && onStatus(last);

let ws = null;
let retryMs = 1000;
function connect() {
  ws = new WebSocket(`ws://${location.host}/ws`);
  ws.onopen = () => { retryMs = 1000; $('conn').textContent = 'conectado'; $('conn').classList.remove('off'); };
  ws.onclose = () => {
    $('conn').textContent = 'sin conexión — reintentando…';
    $('conn').classList.add('off');
    if (last) onStatus(last);
    setTimeout(connect, retryMs);
    retryMs = Math.min(retryMs * 2, 10000);
  };
  ws.onerror = () => ws.close();
  ws.onmessage = (ev) => {
    let msg;
    try { msg = JSON.parse(ev.data); } catch { return; }
    if (msg.type === 'status') onStatus(msg);
  };
}
connect();
