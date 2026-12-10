// Panel del reactor CSTR. Se sirve desde LittleFS del ESP32 (sin internet en modo AP).
// Recibe por WebSocket (/ws): {"type":"status",...} cada 1 s y {"type":"history",...} al conectar.
// Los comandos van por REST y el firmware los encola; nunca se actúa directo sobre el hardware.
'use strict';

const $ = (id) => document.getElementById(id);
const MAX_POINTS = 7200; // 2 h a 1 Hz en el navegador (el ESP32 solo guarda 10 min en RAM)

const STATE_TEXT = {
  idle: 'En espera', running: 'En marcha', paused: 'En pausa', stopped: 'Detenido', fault: 'FALLA',
  calibrating: 'Calibrando bomba', manual: 'Prueba de componentes',
};

let lastStatus = null;
let serverRecipe = null;   // receta vigente en el ESP32
let serverPlan = null;     // plan de la receta vigente
let formDirty = false;
let previewApplicable = true;
let tempEnabled = false;   // el firmware mide temperatura (status.temp)
let cmdSentAt = 0;
let currentRunId = null;
let t0 = null;             // t (s desde arranque del ESP32) de la primera muestra de la corrida
let historyBuf = null;     // bloques de historial en curso

// ── Utilidades ───────────────────────────────────────────────
const fmt = (v, d) => (v === null || v === undefined || !Number.isFinite(v) ? '—' : v.toFixed(d));

function fmtDuration(s) {
  if (!Number.isFinite(s)) return '—';
  s = Math.max(0, Math.round(s));
  const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), sec = s % 60;
  const mm = String(m).padStart(h ? 2 : 1, '0'), ss = String(sec).padStart(2, '0');
  return h ? `${h}:${mm}:${ss}` : `${mm}:${ss}`;
}

// Color aproximado de la col morada según el pH.
function cabbageColor(ph) {
  if (!Number.isFinite(ph)) return ['transparent', '—'];
  if (ph < 3) return ['#d7263d', 'rojo (exceso de ácido)'];
  if (ph < 4.5) return ['#c2185b', 'rosa'];
  if (ph < 6) return ['#8e44ad', 'morado'];
  if (ph < 7) return ['#6a3d9a', 'violeta (≈ equivalencia)'];
  if (ph < 8) return ['#3f51b5', 'azul violáceo'];
  if (ph < 9) return ['#2e6fd8', 'azul (exceso de bicarbonato)'];
  if (ph < 10.5) return ['#1aa39a', 'verde azulado'];
  if (ph < 12) return ['#3caa3c', 'verde'];
  return ['#d4c21a', 'amarillo'];
}

function cssVar(name) {
  return getComputedStyle(document.documentElement).getPropertyValue(name).trim();
}

// ── Gráfico ──────────────────────────────────────────────────
const chart = new Chart($('chart'), {
  type: 'line',
  data: {
    datasets: [
      { label: 'pH', data: [], yAxisID: 'yPh', borderColor: cssVar('--chart-ph'),
        backgroundColor: cssVar('--chart-ph'), borderWidth: 2, pointRadius: 0, tension: 0.1 },
    ],
  },
  options: {
    animation: false,
    maintainAspectRatio: false,
    parsing: false,
    normalized: true,
    interaction: { mode: 'nearest', axis: 'x', intersect: false },
    plugins: {
      legend: { display: false },
      tooltip: {
        callbacks: {
          title: (items) => (items.length ? `t = ${fmtDuration(items[0].parsed.x * 60)}` : ''),
        },
      },
    },
    scales: {
      x: { type: 'linear', title: { display: true, text: 'tiempo (min)', color: cssVar('--muted') },
           ticks: { color: cssVar('--muted') }, grid: { color: cssVar('--grid') } },
      yPh: { position: 'left', suggestedMin: 2, suggestedMax: 9,
             title: { display: true, text: 'pH', color: cssVar('--muted') },
             ticks: { color: cssVar('--muted') }, grid: { color: cssVar('--grid') } },
    },
  },
});

// ── Zoom vertical del pH ─────────────────────────────────────
// Con zoom: eje fijo en ZOOM_MIN–ZOOM_MAX; si el pH registrado sale de ahí, el eje se amplía hasta
// cubrirlo (con un margen y redondeado a 0.5). Sin zoom: escala automática de Chart.js (2–9 sugerido).
const ZOOM_MIN = 4, ZOOM_MAX = 8, ZOOM_MARGIN = 0.2;
const storage = (() => { try { return window.localStorage; } catch { return null; } })();
let phZoom = (() => { try { return storage && storage.getItem('phZoom') === '1'; } catch { return false; } })();

function applyPhRange() {
  const y = chart.options.scales.yPh;
  if (!phZoom) {
    y.min = undefined;
    y.max = undefined;
    return;
  }
  let lo = ZOOM_MIN, hi = ZOOM_MAX;
  for (const p of chart.data.datasets[0].data) {
    if (p.y === null) continue;
    if (p.y - ZOOM_MARGIN < lo) lo = p.y - ZOOM_MARGIN;
    if (p.y + ZOOM_MARGIN > hi) hi = p.y + ZOOM_MARGIN;
  }
  y.min = Math.max(0, Math.floor(lo * 2) / 2);
  y.max = Math.min(14, Math.ceil(hi * 2) / 2);
}

function refreshChart() {
  applyPhRange();
  chart.update('none');
}

$('phZoom').checked = phZoom;
$('phZoom').onchange = () => {
  phZoom = $('phZoom').checked;
  try { if (storage) storage.setItem('phZoom', phZoom ? '1' : '0'); } catch { /* sin almacenamiento */ }
  refreshChart();
};

function clearChart() {
  chart.data.datasets.forEach((d) => (d.data = []));
  t0 = null;
  refreshChart();
}

function pushPoint(t, ph) {
  if (t0 === null) t0 = t;
  const x = (t - t0) / 60;
  const dPh = chart.data.datasets[0];
  if (dPh.data.length && x <= dPh.data[dPh.data.length - 1].x) return; // duplicado
  dPh.data.push({ x, y: Number.isFinite(ph) ? ph : null });
  if (dPh.data.length > MAX_POINTS) dPh.data.shift();
}

// ── WebSocket ────────────────────────────────────────────────
let ws = null;
let retryMs = 1000;

function connect() {
  ws = new WebSocket(`ws://${location.host}/ws`);
  ws.onopen = () => {
    retryMs = 1000;
    $('conn').textContent = 'conectado';
    $('conn').classList.remove('off');
    loadRecipe();
    loadRuns();
  };
  ws.onclose = () => {
    $('conn').textContent = 'sin conexión — reintentando…';
    $('conn').classList.add('off');
    setTimeout(connect, retryMs);
    retryMs = Math.min(retryMs * 2, 10000);
  };
  ws.onerror = () => ws.close();
  ws.onmessage = (ev) => {
    let msg;
    try { msg = JSON.parse(ev.data); } catch { return; }
    if (msg.type === 'status') onStatus(msg);
    else if (msg.type === 'history') onHistory(msg);
    else if (msg.type === 'cal') onCal(msg);
  };
}

function onHistory(msg) {
  if (!historyBuf) historyBuf = [];
  historyBuf.push(...msg.samples);
  if (!msg.final) return;
  const samples = historyBuf;
  historyBuf = null;
  // Reemplaza el gráfico por el historial del ESP32 + lo recibido en vivo después.
  const live = chart.data.datasets[0].data.length && t0 !== null
    ? chart.data.datasets[0].data.map((p) => [p.x * 60 + t0, p.y])
    : [];
  clearChart();
  currentRunId = msg.runId;
  for (const s of samples) pushPoint(s[0], s[2]);
  const lastT = samples.length ? samples[samples.length - 1][0] : -Infinity;
  for (const p of live) if (p[0] > lastT) pushPoint(p[0], p[1]);
  refreshChart();
}

function onStatus(st) {
  const prev = lastStatus;
  lastStatus = st;

  // Corrida nueva: gráfico vacío.
  if (currentRunId !== null && st.runId !== currentRunId) clearChart();
  currentRunId = st.runId;
  if (st.logging && !historyBuf) {
    pushPoint(st.s.t, st.s.ph);
    refreshChart();
  }

  // Encabezado
  const badge = $('stateBadge');
  badge.textContent = STATE_TEXT[st.state] || st.state;
  badge.className = `badge ${st.state}`;
  $('simBadge').classList.toggle('hidden', !st.sim);

  // Fallas y avisos
  const faults = st.state === 'fault' ? st.latched : st.faults;
  const fb = $('faultBanner');
  if (faults.length) {
    fb.textContent = (st.state === 'fault' ? 'FALLA: ' : 'Inicio bloqueado: ') + faults.join(', ') +
      (st.state === 'fault' ? '. Todo apagado. Resolver la causa y pulsar Reset.' : '');
    fb.classList.remove('hidden');
  } else fb.classList.add('hidden');

  const warns = [];
  if (st.testMode) warns.push('MODO PRUEBA: el pH no se vigila ni bloquea el inicio');
  if (!st.pumpsCal) warns.push(st.sim ? 'bombas sin calibrar (caudal de simulación 0.25 L/min)'
                                       : 'bombas sin calibrar: medir su caudal en Calibración');
  if (!st.phCal && st.testMode) warns.push('pH sin calibrar');
  if (serverPlan && serverPlan.flowImbalance > 0.05)
    warns.push(`caudales A/B distintos (${(serverPlan.flowImbalance * 100).toFixed(0)} %): ` +
               `relación estequiométrica ${fmt(serverPlan.stoichRatio, 2)}`);
  $('warnBanner').textContent = 'Aviso: ' + warns.join(' · ');
  $('warnBanner').classList.toggle('hidden', warns.length === 0);

  // Botones
  const connected = ws && ws.readyState === WebSocket.OPEN;
  $('btnStart').disabled = !connected || !['idle', 'paused'].includes(st.state);
  $('btnPause').disabled = !connected || !['running', 'paused', 'calibrating', 'manual'].includes(st.state);
  $('btnPause').textContent = st.state === 'paused' ? 'Stop' : st.state === 'calibrating' ? 'Abortar'
    : st.state === 'manual' ? 'Apagar todo' : 'Pausa';
  $('btnReset').disabled = !connected || !['stopped', 'fault'].includes(st.state);
  $('testMode').disabled = !connected || st.state !== 'idle';
  if (document.activeElement !== $('testMode')) $('testMode').checked = st.testMode === true;

  updateCalibrationStatus(st, connected);
  if (prev && prev.state !== st.state) loadRuns();

  // Rechazo del último comando (se muestra solo justo después de enviarlo).
  if (Date.now() - cmdSentAt < 3000 && st.reject !== 'ok') {
    let txt = `Rechazado: ${st.reject}`;
    if (st.reject === 'receta invalida') txt += ` (${st.recipeError})`;
    $('cmdMsg').textContent = txt;
    $('cmdMsg').className = 'msg bad';
  }
  if (Date.now() - calSentAt < 3000 && st.reject !== 'ok') {
    $('calMsg').textContent = `Rechazado: ${st.reject}`;
    $('calMsg').className = 'msg bad';
  }

  // Progreso
  const total = st.pumpedS + st.remainingS;
  $('pumpedTxt').textContent = fmtDuration(st.pumpedS);
  $('remainTxt').textContent = fmtDuration(st.remainingS);
  $('progressBar').style.width = total > 0 ? `${(100 * st.pumpedS) / total}%` : '0';

  // Métricas
  const s = st.s;
  const [color, name] = cabbageColor(s.ph);
  $('phVal').textContent = fmt(s.ph, 2);
  $('phSwatch').style.background = color;
  $('phColor').textContent = Number.isFinite(s.ph) ? `col morada: ${name}` : 'sin lectura válida';

  if ((st.temp === true) !== tempEnabled) {
    tempEnabled = st.temp === true;
    for (const el of document.querySelectorAll('.tempOnly')) el.classList.toggle('hidden', !tempEnabled);
    if (lastCal) onCal(lastCal);
  }
  $('tVal').textContent = fmt(s.tR, 1);
  $('valveVal').textContent = st.valve === true ? 'Abierta' : st.valve === false ? 'Cerrada' : '—';
  $('stirrerVal').textContent = st.stirrer === true ? 'Encendido' : st.stirrer === false ? 'Apagado' : '—';


  $('flowVal').textContent = `${fmt(s.qA, 2)} / ${fmt(s.qB, 2)}`;
  $('pumpCalVal').textContent = st.pumpsCal ? 'calibradas' : 'sin calibrar';

  // El ESP32 aplica la receta en el siguiente ciclo: refrescarla al volver a Idle o tras un cambio.
  if (prev && prev.state !== st.state && st.state === 'idle') loadRecipe();
  updateApplyButton();
}

// ── Comandos ─────────────────────────────────────────────────
async function sendCmd(name) {
  cmdSentAt = Date.now();
  $('cmdMsg').textContent = 'enviado…';
  $('cmdMsg').className = 'msg';
  try {
    const r = await fetch(`/api/cmd/${name}`, { method: 'POST' });
    if (!r.ok) throw new Error(await r.text());
    setTimeout(() => {
      if ($('cmdMsg').textContent === 'enviado…') $('cmdMsg').textContent = '';
    }, 2500);
  } catch (e) {
    $('cmdMsg').textContent = `Error: ${e.message}`;
    $('cmdMsg').className = 'msg bad';
  }
}

$('btnStart').onclick = () => sendCmd('start');
$('testMode').onchange = async () => {
  const on = $('testMode').checked;
  if (on && !confirm('Modo prueba: el reactor corre sin vigilar el pH (no se detiene si la sonda falla). ' +
                     'Usarlo solo para probar bombas, válvula y agitador. ¿Activar?')) {
    $('testMode').checked = false;
    return;
  }
  cmdSentAt = Date.now();
  $('cmdMsg').textContent = 'enviado…';
  $('cmdMsg').className = 'msg';
  try {
    const r = await fetch('/api/cmd/testmode', {
      method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ on }),
    });
    if (!r.ok) throw new Error(await r.text());
    $('cmdMsg').textContent = on ? 'modo prueba activado' : 'modo prueba desactivado';
  } catch (e) {
    $('cmdMsg').textContent = `Error: ${e.message}`;
    $('cmdMsg').className = 'msg bad';
  }
  $('testMode').blur();
};
$('btnPause').onclick = () => sendCmd('pause');
$('btnReset').onclick = () => {
  if (confirm('¿Ya se vació el botellón y se rellenó el reactor con agua destilada?')) sendCmd('reset');
};

// ── Receta ───────────────────────────────────────────────────
const form = $('recipeForm');

function recipeFromForm() {
  const f = new FormData(form);
  return {
    durationS: Math.round(Number(f.get('durationMin')) * 60),
    citricM: Number(f.get('citricM')),
    bicarbonateM: Number(f.get('bicarbonateM')),
    bottleCapacityL: Number(f.get('bottleCapacityL')),
  };
}

function fillForm(r) {
  form.durationMin.value = +(r.durationS / 60).toFixed(2);
  form.citricM.value = r.citricM;
  form.bicarbonateM.value = r.bicarbonateM;
  form.bottleCapacityL.value = r.bottleCapacityL;
}

function stoichText(r) {
  if (!Number.isFinite(r)) return '—';
  if (Math.abs(r - 1) < 0.03) return `${r.toFixed(2)} (equivalencia)`;
  return `${r.toFixed(2)} (${r < 1 ? 'sobra ácido' : 'sobra bicarbonato'})`;
}

function renderPlan(p, error, valid, applicable) {
  const rows = [
    ['Caudal A / B (medido)', `${fmt(p.flowALpm, 3)} / ${fmt(p.flowBLpm, 3)} L/min`],
    ['τ (residencia)', `${fmt(p.tauMin, 1)} min`],
    ['Estado estable (3τ)', `${fmt(p.steadyStateMin, 1)} min`],
    ['Volúmenes de reactor', fmt(p.residenceTimes, 1)],
    ['Alimentación A', `${fmt(p.feedAL, 2)} L · ${fmt(p.citricG, 0)} g cítrico anhidro`],
    ['Alimentación B', `${fmt(p.feedBL, 2)} L · ${fmt(p.bicarbonateG, 0)} g NaHCO₃`],
    ['Efluente total', `${fmt(p.effluentL, 2)} L`],
    ['NaHCO₃ / ácido (1 = equiv.)', stoichText(p.stoichRatio)],
  ];
  $('plan').innerHTML = rows.map(([k, v]) => `<div><span>${k}:</span> ${v}</div>`).join('');
  previewApplicable = applicable !== false;
  $('ratedFlowTxt').textContent = `A ${fmt(p.flowALpm, 3)} / B ${fmt(p.flowBLpm, 3)} L/min`;
  let msg = formDirty ? 'cambios sin aplicar' : 'receta vigente';
  if (!valid) msg = previewApplicable ? `${msg} · no se puede iniciar: ${error}` : `Inválida: ${error}`;
  $('recipeMsg').textContent = msg;
  $('recipeMsg').className = valid ? 'msg' : 'msg bad';
  updateApplyButton();
}

function updateApplyButton() {
  const idle = lastStatus && lastStatus.state === 'idle';
  $('btnApply').disabled = !idle || !formDirty || !previewApplicable;
  $('btnRevert').disabled = !formDirty;
}

async function loadRecipe() {
  try {
    const r = await fetch('/api/recipe');
    const j = await r.json();
    serverRecipe = j.recipe;
    serverPlan = j.plan;
    if (!formDirty) {
      fillForm(j.recipe);
      renderPlan(j.plan, j.error, j.valid, j.applicable);
    }
  } catch { /* sin conexión: se reintenta al reconectar */ }
}

let previewTimer = null;
form.addEventListener('input', () => {
  formDirty = true;
  updateApplyButton();
  clearTimeout(previewTimer);
  previewTimer = setTimeout(preview, 300);
});

async function preview() {
  try {
    const r = await fetch('/api/recipe/preview', {
      method: 'POST', headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(recipeFromForm()),
    });
    const j = await r.json();
    renderPlan(j.plan, j.error, j.valid, j.applicable);
  } catch (e) {
    $('recipeMsg').textContent = `Error: ${e.message}`;
    $('recipeMsg').className = 'msg bad';
  }
}

$('btnApply').onclick = async () => {
  const sent = recipeFromForm();
  cmdSentAt = Date.now();
  $('recipeMsg').textContent = 'aplicando…';
  try {
    const r = await fetch('/api/recipe', {
      method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(sent),
    });
    if (!r.ok) throw new Error(await r.text());
    // El ESP32 publica la receta aceptada en su ciclo de 1 s.
    setTimeout(async () => {
      formDirty = false;
      await loadRecipe();
      const same = serverRecipe && Object.keys(sent).every((k) => Math.abs(serverRecipe[k] - sent[k]) < 1e-4);
      if (!same) {
        $('recipeMsg').textContent = `No aplicada: ${lastStatus ? lastStatus.recipeError : '?'}`;
        $('recipeMsg').className = 'msg bad';
      }
    }, 1500);
  } catch (e) {
    $('recipeMsg').textContent = `Error: ${e.message}`;
    $('recipeMsg').className = 'msg bad';
  }
};

$('btnRevert').onclick = () => {
  formDirty = false;
  loadRecipe();
};

// ── Corridas guardadas ───────────────────────────────────────
async function loadRuns() {
  try {
    const runs = await (await fetch('/api/runs')).json();
    runs.sort((a, b) => b.name.localeCompare(a.name));  // más reciente primero
    $('runsBody').innerHTML = runs.length
      ? runs.map((r) => `<tr><td>${r.name}</td><td>${(r.size / 1024).toFixed(1)} KB</td>` +
          `<td><a href="/runs/${encodeURIComponent(r.name)}" download="${r.name}">Descargar</a></td></tr>`).join('')
      : '<tr><td colspan="3" class="msg">Todavía no hay corridas.</td></tr>';
  } catch { /* sin conexión */ }
}
$('btnRuns').onclick = loadRuns;

// ── Calibración ──────────────────────────────────────────────
let calSentAt = 0;
let lastCal = null;
let lastCalRun = null;  // {pump, seconds} de la última vez que se encendió una bomba para calibrar

async function postJson(url, body) {
  const r = await fetch(url, {
    method: 'POST', headers: { 'Content-Type': 'application/json' },
    body: body === undefined ? undefined : JSON.stringify(body),
  });
  if (!r.ok) throw new Error(await r.text());
}

async function calAction(url, body, okText) {
  calSentAt = Date.now();
  $('calMsg').textContent = 'enviado…';
  $('calMsg').className = 'msg';
  try {
    await postJson(url, body);
    setTimeout(() => {
      if ($('calMsg').textContent === 'enviado…') $('calMsg').textContent = okText || '';
    }, 1500);
  } catch (e) {
    $('calMsg').textContent = `Error: ${e.message}`;
    $('calMsg').className = 'msg bad';
  }
}

function selectedPump() { return $('calPump').value; }

function renderPumpCal() {
  if (!lastCal) return;
  $('calPumpsBody').innerHTML = lastCal.pumps.map((p) =>
    `<tr><td>${p.id}</td><td>${p.lpm > 0 ? p.lpm.toFixed(3) : '—'}</td>` +
    `<td>${p.saved ? 'medido' : p.lpm > 0 ? 'por defecto (simulación)' : 'SIN CALIBRAR'}</td></tr>`).join('');
}

let lastFlowsKey = null;

function onCal(cal) {
  lastCal = cal;
  renderPumpCal();
  // Caudal de una bomba nuevo: recalcular el plan (τ, consumos, estequiometría).
  const flowsKey = cal.pumps.map((p) => p.lpm.toFixed(4)).join('/');
  if (lastFlowsKey !== null && flowsKey !== lastFlowsKey) {
    if (formDirty) preview(); else loadRecipe();
  }
  lastFlowsKey = flowsKey;

  const ph = cal.ph;
  $('phPointsBody').innerHTML = ph.points.length
    ? ph.points.map(([p, v, t]) => `<tr><td>${p.toFixed(2)}</td><td>${v.toFixed(4)} V</td>${tempEnabled ? `<td>${fmt(t, 1)}</td>` : ''}</tr>`).join('')
    : `<tr><td colspan="${tempEnabled ? 3 : 2}" class="msg">Sin puntos. Hacen falta 2 o 3 buffers.</td></tr>`;
  $('phCalInfo').textContent = ph.valid
    ? `${ph.saved ? 'Guardada' : 'Por defecto'}: ${(ph.slope * 1000).toFixed(1)} mV/pH, ` +
      `${ph.offset.toFixed(3)} V a pH 0, ` +
      (tempEnabled ? `calibrada a ${fmt(ph.tcal, 1)} °C` : 'sin compensación de temperatura (25 °C)')
    : 'SIN CALIBRAR: el pH no se mide y el inicio queda bloqueado.';

}

$('calPump').onchange = renderPumpCal;

$('btnCalRun').onclick = () => {
  lastCalRun = { pump: selectedPump(), seconds: Number($('calSeconds').value) };
  calAction('/api/cal/pump/run', lastCalRun);
};


$('btnCalSave').onclick = () => {
  const ml = Number($('calMl').value);
  // Los segundos son los de la última vez que se encendió esa bomba, o los del formulario
  // (medición hecha a mano).
  const seconds = lastCalRun && lastCalRun.pump === selectedPump() ? lastCalRun.seconds
                                                                    : Number($('calSeconds').value);
  calAction('/api/cal/pump/save', { pump: selectedPump(), seconds, ml }, `caudal guardado (${ml} mL en ${seconds} s)`);
  $('calMl').value = '';
};
$('btnCalClear').onclick = () => {
  if (confirm(`¿Olvidar el caudal medido de la bomba ${selectedPump()}?`))
    calAction('/api/cal/pump/clear', { pump: selectedPump() }, 'caudal olvidado');
};
$('btnPhCapture').onclick = () => calAction('/api/cal/ph/capture', { ph: Number($('phBuffer').value) }, 'punto capturado');
$('btnPhSave').onclick = () => calAction('/api/cal/ph/save', undefined, 'calibración guardada');
$('btnPhClear').onclick = () => calAction('/api/cal/ph/clear', undefined, 'puntos borrados');

function updateCalibrationStatus(st, connected) {
  const idle = connected && st.state === 'idle';
  for (const id of ['btnCalRun', 'btnCalSave', 'btnCalClear', 'btnPhCapture', 'btnPhSave', 'btnPhClear'])
    $(id).disabled = !idle;

  if (st.state === 'calibrating' && st.cal) {
    $('calRunMsg').textContent = `Bomba ${st.cal.pump} encendida (${fmt(st.cal.seconds, 0)} s): ` +
      `faltan ${fmtDuration(st.cal.remainingS)}. Al terminar, ingresar los mL recogidos.`;
    $('calRunMsg').className = 'msg';
  } else if (lastCalRun && prevStateWasCal) {
    $('calRunMsg').textContent = `Listo. Medir el volumen recogido de la bomba ${lastCalRun.pump} e ingresarlo.`;
  }
  prevStateWasCal = st.state === 'calibrating';

  $('phVoltsTxt').textContent = fmt(st.phVolts, 4);
  $('phTempTxt').textContent = fmt(st.s.tR, 1);

  // Simulación
  for (const el of document.querySelectorAll('.simOnly')) el.classList.toggle('hidden', !st.sim);
  if (st.sim && st.simCtl) {
    for (const cb of document.querySelectorAll('#simCard input[data-fault]'))
      if (document.activeElement !== cb) cb.checked = !!st.simCtl[cb.dataset.fault];
    if (document.activeElement !== $('simBuffer'))
      $('simBuffer').value = Number.isFinite(st.simCtl.buffer) ? st.simCtl.buffer.toFixed(2) : '';
  }
}
let prevStateWasCal = false;

for (const cb of document.querySelectorAll('#simCard input[data-fault]')) {
  cb.onchange = () => postJson('/api/sim/fault', { fault: cb.dataset.fault, on: cb.checked }).catch(() => {});
}
$('simBuffer').onchange = () => {
  const v = $('simBuffer').value;
  postJson('/api/sim/buffer', { ph: v === '' ? null : Number(v) }).catch(() => {});
};

connect();
