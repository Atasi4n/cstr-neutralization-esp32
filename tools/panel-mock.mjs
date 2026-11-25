// Servidor de prueba del panel web SIN ESP32 (Node >= 18, sin dependencias).
//   node tools/panel-mock.mjs [puerto]      ->  http://localhost:8080
// Sirve data/, imita la API REST del firmware y emite por /ws los mismos mensajes JSON
// (status cada 1 s, history al conectar) con un modelo CSTR simplificado.
// Solo para desarrollo: el comportamiento real es el de src/ (ReactorController, etc.).
import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { createHash } from 'node:crypto';
import { extname, join, normalize, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const PORT = Number(process.argv[2] || 8080);
const DATA = join(dirname(fileURLToPath(import.meta.url)), '..', 'data');
const V = 2.5;
const SPEEDUP = 10; // el tiempo del modelo corre 10x para ver cambios rápido

// ── Estado simulado ──────────────────────────────────────────
let recipe = { pumpFlowLpm: 0.25, durationS: 1800, citricM: 0.05, bicarbonateM: 0.15,
               bottleCapacityL: 19, sweepAirLpm: 1 };
let state = 'idle', runId = 0, pumpedMs = 0, reject = 'ok', recipeError = 'ok', endedAt = 0;
let a = 0, b = 0, co2Rate = 0, co2Cum = 0, x = 0;
const history = [];
const boot = Date.now();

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
  return 'ok';
}
const recipeJson = (r) => { const e = validate(r); return { recipe: r, plan: plan(r), error: e, valid: e === 'ok' }; };

function command(c) {
  reject = 'ok';
  if (c === 'start') {
    if (state === 'idle') {
      recipeError = validate(recipe);
      if (recipeError !== 'ok') { reject = 'receta invalida'; return; }
      runId++; pumpedMs = 0; co2Cum = 0; history.length = 0; state = 'running';
    } else if (state === 'paused') state = 'running';
    else reject = 'no permitido en este estado';
  } else if (c === 'pause') {
    if (state === 'running') state = 'paused';
    else if (state === 'paused') { state = 'stopped'; endedAt = Date.now(); }
    else reject = 'no permitido en este estado';
  } else if (c === 'reset') {
    if (state === 'stopped' || state === 'fault') { state = 'idle'; a = b = x = co2Rate = 0; pumpedMs = 0; }
    else reject = 'no permitido en este estado';
  }
}

function step(dtMs) {
  const dt = (dtMs * SPEEDUP) / 60000; // min de modelo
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
  const air = state === 'idle' ? 0 : recipe.sweepAirLpm;
  x = air > 0 ? co2Rate / 1000 / (air + co2Rate / 1000) : (co2Rate > 1 ? 0.98 : x * 0.99);
}
function ph() {
  const e = 3 * a - b, w = Math.min(1, (a + b) / 0.005);
  const m = e >= 0 ? 6.3 - 3.9 * Math.tanh(e / 0.01) : 6.3 + 1.9 * Math.tanh(-e / 0.01);
  return 5.8 * (1 - w) + m * w + (Math.random() - 0.5) * 0.02;
}
const logging = () => state === 'running' || state === 'paused' ||
  ((state === 'stopped' || state === 'fault') && Date.now() - endedAt < 120000 / SPEEDUP);

function status() {
  const t = (Date.now() - boot) / 1000, q1 = state === 'running' ? recipe.pumpFlowLpm : 0;
  const s = { t, ph: ph(), tR: 25 - (q1 > 0 ? 0.2 : 0) + (Math.random() - 0.5) * 0.04, tA: 25, tB: 25,
              co2Pct: x * 100, co2Rate, co2Cum, qA: q1, qB: q1 };
  if (logging()) history.push([t, pumpedMs / 1000, s.ph, s.tR, co2Rate, co2Cum]);
  if (history.length > 600) history.shift();
  return { type: 'status', runId, state, pumpedS: pumpedMs / 1000,
           remainingS: Math.max(0, recipe.durationS - pumpedMs / 1000), logging: logging(),
           faults: [], latched: [], reject, recipeError, sim: true, co2: true, pumpsCal: false,
           phCal: true, phVolts: null, railV: null, s };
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

// ── HTTP ─────────────────────────────────────────────────────
const MIME = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css' };
const body = (req) => new Promise((res) => { let d = ''; req.on('data', (c) => (d += c)); req.on('end', () => res(d)); });
const json = (res, code, obj) => { res.writeHead(code, { 'Content-Type': 'application/json' }); res.end(JSON.stringify(obj)); };

const server = createServer(async (req, res) => {
  const url = new URL(req.url, 'http://x');
  if (url.pathname === '/api/recipe' && req.method === 'GET') return json(res, 200, recipeJson(recipe));
  if (url.pathname === '/api/recipe' && req.method === 'POST') {
    const r = { ...recipe, ...JSON.parse((await body(req)) || '{}') };
    setTimeout(() => {          // el firmware la aplica en el loop, no en el callback
      reject = 'ok';
      if (state !== 'idle') { reject = 'no permitido en este estado'; return; }
      recipeError = validate(r);
      if (recipeError !== 'ok') { reject = 'receta invalida'; return; }
      recipe = r;
    }, 50);
    return json(res, 202, { queued: true });
  }
  if (url.pathname === '/api/recipe/preview' && req.method === 'POST')
    return json(res, 200, recipeJson({ ...recipe, ...JSON.parse((await body(req)) || '{}') }));
  const m = url.pathname.match(/^\/api\/cmd\/(start|pause|reset)$/);
  if (m && req.method === 'POST') { setTimeout(() => command(m[1]), 20); return json(res, 202, { queued: true }); }
  if (url.pathname === '/api/run.csv') {
    res.writeHead(200, { 'Content-Type': 'text/csv', 'Content-Disposition': 'attachment; filename=run.csv' });
    return res.end('t_s,pumped_s,ph,t_reactor_c,co2_ml_min,co2_cum_ml\n' + history.map((h) => h.join(',')).join('\n'));
  }
  const file = normalize(join(DATA, url.pathname === '/' ? 'index.html' : url.pathname));
  if (!file.startsWith(DATA)) { res.writeHead(403); return res.end(); }
  try {
    const data = await readFile(file);
    res.writeHead(200, { 'Content-Type': MIME[extname(file)] || 'application/octet-stream' });
    res.end(data);
  } catch { res.writeHead(404); res.end('no encontrado'); }
});

server.on('upgrade', (req, sock) => {
  if (req.url !== '/ws') return sock.destroy();
  const accept = createHash('sha1').update(req.headers['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
  sock.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${accept}\r\n\r\n`);
  clients.add(sock);
  sock.on('close', () => clients.delete(sock));
  sock.on('error', () => clients.delete(sock));
  for (let i = 0; i < history.length || i === 0; i += 30)
    send(sock, { type: 'history', runId, final: i + 30 >= history.length, samples: history.slice(i, i + 30) });
});

let last = Date.now();
setInterval(() => { const now = Date.now(); step(now - last); last = now; }, 100);
setInterval(() => { const st = status(); for (const c of clients) send(c, st); }, 1000);
server.listen(PORT, () => console.log(`Panel de prueba en http://localhost:${PORT} (modelo x${SPEEDUP})`));
