// Servidor de prueba del panel web SIN ESP32 (Node >= 18, sin dependencias).
//   node tools/panel-mock.mjs [puerto]      ->  http://localhost:8080
// Sirve data/ (incluidos los .gz, como el ESP32), imita la API REST del firmware y emite por /ws
// los mismos mensajes JSON (status cada 1 s, cal cada 2 s, history al conectar) con un modelo
// CSTR simplificado. Solo para desarrollo: el comportamiento real es el de src/.
import { createServer } from 'node:http';
import { readFile, stat } from 'node:fs/promises';
import { createHash } from 'node:crypto';
import { extname, join, normalize, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const PORT = Number(process.argv[2] || 8080);
const DATA = join(dirname(fileURLToPath(import.meta.url)), '..', 'data');
const V = 2.5;
const SPEEDUP = 10; // el tiempo del modelo corre 10x para ver cambios rápido
const CO2 = false;  // como el firmware con REACTOR_CO2=0: sin CO₂ ni bomba de aire

// ── Estado simulado ──────────────────────────────────────────
let recipe = { pumpFlowLpm: 0.25, durationS: 1800, citricM: 0.05, bicarbonateM: 0.15,
               bottleCapacityL: 19, sweepAirLpm: CO2 ? 1 : 0 };
let state = 'idle', runId = 0, runNumber = 0, pumpedMs = 0, reject = 'ok', recipeError = 'ok', endedAt = 0;
let a = 0, b = 0, co2Rate = 0, co2Cum = 0, x = 0;
const history = [];
const runs = []; // {name, rows}
const boot = Date.now();
const sim = { highLevel: false, railLost: false, phDead: false, buffer: null };

// Calibraciones
const pumps = {
  A: { a: 0.5, b: 0, minDuty: 0.15, saved: false, points: [] },
  B: { a: 0.5, b: 0, minDuty: 0.15, saved: false, points: [] },
  air: { a: 2.0, b: 0, minDuty: 0.15, saved: false, points: [] },
};
const phCal = { valid: true, saved: false, slope: -0.18, offset: 3.76, tcal: 25, points: [] };
const probes = [
  { addr: '28ff4a1b2c3d0001', role: 'reactor' },
  { addr: '28ff4a1b2c3d0002', role: 'feedA' },
  { addr: '28ff4a1b2c3d0003', role: null },
];
let calRun = null; // {pump, duty, endsAt}

const maxLpm = (p) => (p.a * 1 + p.b);
const limits = () => ({ maxPumpLpm: Math.min(maxLpm(pumps.A), maxLpm(pumps.B)), maxAirLpm: CO2 ? maxLpm(pumps.air) : 0 });

function plan(r) {
  const vm = 0.082057 * (28 + 273.15);
  const q = 2 * r.pumpFlowLpm, tau = V / q, durMin = r.durationS / 60;
  const lim = Math.min(3 * r.citricM, r.bicarbonateM);
  const totalMol = r.pumpFlowLpm * durMin * lim;
  const effluentL = q * durMin;
  return {
    totalFlowLpm: q, tauMin: tau, steadyStateMin: 3 * tau, durationMin: durMin,
    residenceTimes: durMin / tau, feedAL: effluentL / 2, feedBL: effluentL / 2, effluentL,
    citricG: r.citricM * 192.12 * effluentL / 2, bicarbonateG: r.bicarbonateM * 84.01 * effluentL / 2,
    co2RateMlMin: q * lim / 2 * vm * 1000, co2TotalMl: totalMol * vm * 1000,
    co2ReleasableMl: Math.max(0, totalMol - Math.min(0.03, lim / 2) * (effluentL + V)) * vm * 1000,
  };
}
function validate(r) {
  if (!(r.pumpFlowLpm > 0)) return 'caudal invalido';
  if (!(r.durationS > 0) || r.durationS > 86400) return 'duracion invalida';
  if (!(r.citricM >= 0) || !(r.bicarbonateM >= 0)) return 'concentracion invalida';
  if (!(r.bottleCapacityL > 0)) return 'capacidad de botellon invalida';
  if (!(r.sweepAirLpm >= 0)) return 'caudal de aire invalido';
  if (plan(r).effluentL > 0.9 * r.bottleCapacityL) return 'el efluente supera la capacidad del botellon';
  if (r.pumpFlowLpm > limits().maxPumpLpm) return 'caudal mayor al maximo de la bomba';
  if (r.sweepAirLpm > 0 && r.sweepAirLpm > limits().maxAirLpm) return 'caudal de aire mayor al maximo de la bomba de aire';
  return 'ok';
}
const recipeJson = (r) => { const e = validate(r); return { recipe: r, plan: plan(r), error: e, valid: e === 'ok' }; };

function faults() {
  const f = [];
  if (sim.highLevel) f.push('nivel alto');
  if (sim.phDead) f.push('pH sin lectura');
  if (sim.railLost) f.push('sin 12 V');
  return f;
}
let latched = [];

function command(c, args = {}) {
  reject = 'ok';
  const active = faults();
  if (c === 'start') {
    if (!['idle', 'paused'].includes(state)) { reject = 'no permitido en este estado'; return; }
    if (active.length) { reject = 'falla activa'; return; }
    if (state === 'idle') {
      recipeError = validate(recipe);
      if (recipeError !== 'ok') { reject = 'receta invalida'; return; }
      runId++; runNumber++; pumpedMs = 0; co2Cum = 0; history.length = 0;
      runs.push({ name: `run_${String(runNumber).padStart(4, '0')}.csv`, rows: [] });
      if (runs.length > 10) runs.shift();
    }
    state = 'running';
  } else if (c === 'pause') {
    if (state === 'running') state = 'paused';
    else if (state === 'paused') { state = 'stopped'; endedAt = Date.now(); }
    else if (state === 'calibrating') { state = 'idle'; calRun = null; }
    else reject = 'no permitido en este estado';
  } else if (c === 'reset') {
    if (!['stopped', 'fault'].includes(state)) { reject = 'no permitido en este estado'; return; }
    if (active.length) { reject = 'falla activa'; return; }
    state = 'idle'; a = b = x = co2Rate = 0; pumpedMs = 0; latched = [];
  } else if (c === 'calRun') {
    if (state !== 'idle') { reject = 'no permitido en este estado'; return; }
    if (sim.highLevel || sim.railLost) { reject = 'falla activa'; return; }
    const duty = args.dutyPct / 100;
    if (!pumps[args.pump] || !(duty > 0 && duty <= 1) || !(args.seconds >= 1 && args.seconds <= 600)) {
      reject = 'parametros invalidos'; return;
    }
    calRun = { pump: args.pump, duty, endsAt: Date.now() + args.seconds * 1000 };
    state = 'calibrating';
  }
}

// Comandos de configuración (solo en Idle), como ReactorApp::applyConfig.
function config(fn) {
  reject = 'ok';
  if (state !== 'idle') { reject = 'no permitido en este estado'; return; }
  if (!fn()) reject = 'no se pudo aplicar la configuracion';
}
function fitLine(points) {
  const n = points.length;
  if (n < 2) return null;
  let sx = 0, sy = 0, sxx = 0, sxy = 0;
  for (const [px, py] of points) { sx += px; sy += py; sxx += px * px; sxy += px * py; }
  const den = n * sxx - sx * sx;
  if (Math.abs(den) < 1e-9) return null;
  const m = (n * sxy - sx * sy) / den;
  return { m, c: (sy - m * sx) / n };
}

function step(dtMs) {
  const dt = (dtMs * SPEEDUP) / 60000; // min de modelo
  if (state === 'calibrating' && Date.now() >= calRun.endsAt) { state = 'idle'; calRun = null; }
  const f = faults();
  if (f.length && ['running', 'paused', 'stopped'].includes(state)) {
    latched = f; state = 'fault'; endedAt = Date.now();
  }
  if (state === 'calibrating' && (sim.highLevel || sim.railLost)) {
    latched = f; state = 'fault'; endedAt = Date.now(); calRun = null;
  }
  const q1 = state === 'running' ? recipe.pumpFlowLpm : 0, q = 2 * q1;
  if (state === 'running') {
    pumpedMs += dtMs * SPEEDUP;
    if (pumpedMs >= recipe.durationS * 1000) { pumpedMs = recipe.durationS * 1000; state = 'stopped'; endedAt = Date.now(); }
  }
  a += ((q1 * recipe.citricM - q * a) / V) * dt;
  b += ((q1 * recipe.bicarbonateM - q * b) / V) * dt;
  const gen = Math.min(3 * q1 * recipe.citricM, q1 * recipe.bicarbonateM);
  const target = Math.max(0, gen - q * 0.03) * 24.7 * 1000;
  co2Rate += (target - co2Rate) * Math.min(1, dt / 1.5);
  co2Cum += co2Rate * dt;
  const air = ['idle', 'calibrating', 'fault'].includes(state) ? 0 : recipe.sweepAirLpm;
  x = air > 0 ? co2Rate / 1000 / (air + co2Rate / 1000) : (co2Rate > 1 ? 0.98 : x * 0.99);
}
function truePh() {
  const e = 3 * a - b, w = Math.min(1, (a + b) / 0.005);
  const m = e >= 0 ? 6.3 - 3.9 * Math.tanh(e / 0.01) : 6.3 + 1.9 * Math.tanh(-e / 0.01);
  return 5.8 * (1 - w) + m * w;
}
function probeVolts() {
  if (sim.phDead) return null;
  const ph = sim.buffer ?? truePh();
  return 2.5 - 0.18 * (ph - 7) + (Math.random() - 0.5) * 0.002;
}
const voltsToPh = (v) => (phCal.valid && v !== null ? (v - phCal.offset) / phCal.slope : null);
const logging = () => state === 'running' || state === 'paused' ||
  (['stopped', 'fault'].includes(state) && Date.now() - endedAt < 120000 / SPEEDUP);

function status() {
  const t = (Date.now() - boot) / 1000, q1 = state === 'running' ? recipe.pumpFlowLpm : 0;
  const volts = probeVolts();
  const s = { t, ph: voltsToPh(volts), tR: 25 - (q1 > 0 ? 0.2 : 0) + (Math.random() - 0.5) * 0.04, tA: 25, tB: 25,
              co2Pct: CO2 ? x * 100 : null, co2Rate: CO2 ? co2Rate : null, co2Cum: CO2 ? co2Cum : null, qA: q1, qB: q1 };
  if (state === 'calibrating') {  // caudal estimado de la bomba que se calibra
    const est = (id) => (calRun.pump === id ? Math.max(0, pumps[id].a * calRun.duty + pumps[id].b) : 0);
    s.qA = est('A');
    s.qB = est('B');
  }
  if (logging()) {
    const row = [t, pumpedMs / 1000, s.ph, s.tR, co2Rate, co2Cum];
    history.push(row);
    if (runs.length) runs[runs.length - 1].rows.push(row);
  }
  if (history.length > 600) history.shift();
  const st = { type: 'status', runId, runNumber, state, pumpedS: pumpedMs / 1000,
           remainingS: Math.max(0, recipe.durationS - pumpedMs / 1000), logging: logging(),
           faults: faults(), latched, reject, recipeError, sim: true, co2: CO2, temp: true,
           pumpsCal: pumps.A.saved && pumps.B.saved, phCal: phCal.valid, phVolts: volts, railV: null,
           ...limits(), simCtl: { ...sim }, s };
  if (state === 'calibrating')
    st.cal = { pump: calRun.pump, duty: calRun.duty, remainingS: Math.max(0, (calRun.endsAt - Date.now()) / 1000) };
  return st;
}
function calMsg() {
  return {
    type: 'cal',
    pumps: Object.entries(pumps).filter(([id]) => CO2 || id !== 'air').map(([id, p]) => ({ id, saved: p.saved, a: p.a, b: p.b, minDuty: p.minDuty,
      maxLpm: maxLpm(p), points: p.points })),
    ph: { valid: phCal.valid, saved: phCal.saved, slope: phCal.slope, offset: phCal.offset, tcal: phCal.tcal,
          points: phCal.points },
    probes: [], // como en el firmware simulado: sin sondas con dirección
  };
}

// ── WebSocket mínimo (solo servidor -> cliente, frames de texto) ──
const clients = new Set();
function wsFrame(str) {
  const p = Buffer.from(str);
  const h = p.length < 126 ? Buffer.from([0x81, p.length])
    : p.length < 65536 ? Buffer.from([0x81, 126, p.length >> 8, p.length & 255])
    : (() => { const b = Buffer.alloc(10); b[0] = 0x81; b[1] = 127; b.writeBigUInt64BE(BigInt(p.length), 2); return b; })();
  return Buffer.concat([h, p]);
}
const send = (sock, obj) => { try { sock.write(wsFrame(JSON.stringify(obj))); } catch { clients.delete(sock); } };
const broadcast = (obj) => { for (const c of clients) send(c, obj); };

// ── HTTP ─────────────────────────────────────────────────────
const MIME = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css' };
const body = (req) => new Promise((res) => { let d = ''; req.on('data', (c) => (d += c)); req.on('end', () => res(d)); });
const jsonBody = async (req) => { try { return JSON.parse((await body(req)) || '{}'); } catch { return {}; } };
const json = (res, code, obj) => { res.writeHead(code, { 'Content-Type': 'application/json' }); res.end(JSON.stringify(obj)); };
const queued = (res, fn) => { setTimeout(() => { fn(); broadcast(calMsg()); }, 20); json(res, 202, { queued: true }); };
const csv = (rows) => 't_s,pumped_s,ph,t_reactor_c,co2_ml_min,co2_cum_ml\n' + rows.map((h) => h.join(',')).join('\n');

const server = createServer(async (req, res) => {
  const url = new URL(req.url, 'http://x');
  const p = url.pathname, post = req.method === 'POST';
  if (p === '/api/recipe' && !post) return json(res, 200, recipeJson(recipe));
  if (p === '/api/recipe' && post) {
    const r = { ...recipe, ...(await jsonBody(req)) };
    return queued(res, () => config(() => { recipeError = validate(r); if (recipeError !== 'ok') return false; recipe = r; return true; }));
  }
  if (p === '/api/recipe/preview' && post) return json(res, 200, recipeJson({ ...recipe, ...(await jsonBody(req)) }));
  const m = p.match(/^\/api\/cmd\/(start|pause|reset)$/);
  if (m && post) return queued(res, () => command(m[1]));

  // Calibración
  if (p === '/api/cal/pump/run' && post) { const j = await jsonBody(req); return queued(res, () => command('calRun', j)); }
  if (p === '/api/cal/pump/point' && post) {
    const j = await jsonBody(req);
    return queued(res, () => config(() => {
      const pp = pumps[j.pump]; if (!pp || !(j.seconds > 0) || !(j.ml >= 0)) return false;
      pp.points.push([j.dutyPct / 100, (j.ml / 1000) / (j.seconds / 60)]); return true;
    }));
  }
  if (p === '/api/cal/pump/save' && post) {
    const j = await jsonBody(req);
    return queued(res, () => config(() => {
      const pp = pumps[j.pump]; const fit = pp && fitLine(pp.points);
      if (!fit || !(fit.m > 0)) return false;
      Object.assign(pp, { a: fit.m, b: fit.c, minDuty: j.minDutyPct / 100, saved: true, points: [] }); return true;
    }));
  }
  if (p === '/api/cal/pump/clear' && post) { const j = await jsonBody(req); return queued(res, () => config(() => { if (!pumps[j.pump]) return false; pumps[j.pump].points = []; return true; })); }
  if (p === '/api/cal/ph/capture' && post) {
    const j = await jsonBody(req);
    return queued(res, () => config(() => {
      const v = probeVolts(); if (v === null) return false;
      const i = phCal.points.findIndex(([ph]) => Math.abs(ph - j.ph) < 0.5);
      if (i >= 0) phCal.points[i] = [j.ph, v, 25]; else if (phCal.points.length < 3) phCal.points.push([j.ph, v, 25]); else return false;
      return true;
    }));
  }
  if (p === '/api/cal/ph/save' && post) return queued(res, () => config(() => {
    const fit = fitLine(phCal.points.map(([ph, v]) => [ph, v]));
    if (!fit || Math.abs(fit.m) < 0.005) return false;
    Object.assign(phCal, { slope: fit.m, offset: fit.c, valid: true, saved: true, points: [] }); return true;
  }));
  if (p === '/api/cal/ph/clear' && post) return queued(res, () => config(() => { phCal.points = []; return true; }));
  if (p === '/api/cal/temp' && post) return queued(res, () => config(() => false)); // simulación: sin sondas

  // Simulación
  if (p === '/api/sim/fault' && post) { const j = await jsonBody(req); if (j.fault in sim) sim[j.fault] = !!j.on; return json(res, 200, { ok: true }); }
  if (p === '/api/sim/buffer' && post) { const j = await jsonBody(req); sim.buffer = typeof j.ph === 'number' ? j.ph : null; return json(res, 200, { ok: true }); }

  // Corridas
  if (p === '/api/runs') return json(res, 200, runs.map((r) => ({ name: r.name, size: csv(r.rows).length })));
  if (p === '/api/run.csv' || p.startsWith('/runs/')) {
    const r = p === '/api/run.csv' ? runs[runs.length - 1] : runs.find((x) => `/runs/${x.name}` === p);
    if (!r) { res.writeHead(404); return res.end('sin corrida'); }
    res.writeHead(200, { 'Content-Type': 'text/csv', 'Content-Disposition': `attachment; filename=${r.name}` });
    return res.end(csv(r.rows));
  }

  // Archivos estáticos (con .gz como el ESP32)
  const file = normalize(join(DATA, p === '/' ? 'index.html' : p));
  if (!file.startsWith(DATA)) { res.writeHead(403); return res.end(); }
  for (const [path, gz] of [[file, false], [file + '.gz', true]]) {
    try {
      if (!(await stat(path)).isFile()) continue;
      const data = await readFile(path);
      res.writeHead(200, { 'Content-Type': MIME[extname(file)] || 'application/octet-stream',
                           ...(gz ? { 'Content-Encoding': 'gzip' } : {}) });
      return res.end(data);
    } catch { /* probar el siguiente */ }
  }
  res.writeHead(404); res.end('no encontrado');
});

server.on('upgrade', (req, sock) => {
  if (req.url !== '/ws') return sock.destroy();
  const accept = createHash('sha1').update(req.headers['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
  sock.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${accept}\r\n\r\n`);
  clients.add(sock);
  sock.on('close', () => clients.delete(sock));
  sock.on('error', () => clients.delete(sock));
  send(sock, calMsg());
  for (let i = 0; i < history.length || i === 0; i += 30)
    send(sock, { type: 'history', runId, final: i + 30 >= history.length, samples: history.slice(i, i + 30) });
});

let last = Date.now();
setInterval(() => { const now = Date.now(); step(now - last); last = now; }, 100);
setInterval(() => broadcast(status()), 1000);
setInterval(() => broadcast(calMsg()), 2000);
server.listen(PORT, () => console.log(`Panel de prueba en http://localhost:${PORT} (modelo x${SPEEDUP})`));
