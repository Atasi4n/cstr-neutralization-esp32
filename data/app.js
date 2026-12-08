// Panel del reactor CSTR. Se sirve desde LittleFS del ESP32 (sin internet en modo AP).
// Recibe por WebSocket (/ws): {"type":"status",...} cada 1 s y {"type":"history",...} al conectar.
// Los comandos van por REST y el firmware los encola; nunca se actúa directo sobre el hardware.
'use strict';

const $ = (id) => document.getElementById(id);
const MAX_POINTS = 7200; // 2 h a 1 Hz en el navegador (el ESP32 solo guarda 10 min en RAM)

const STATE_TEXT = {
  idle: 'En espera', running: 'En marcha', paused: 'En pausa', stopped: 'Detenido', fault: 'FALLA',
  calibrating: 'Calibrando bomba',
};
const ROLE_TEXT = { reactor: 'Reactor', feedA: 'Alimentación A', feedB: 'Alimentación B' };

let lastStatus = null;
let serverRecipe = null;   // receta vigente en el ESP32
let serverPlan = null;     // plan de la receta vigente (para la eficiencia)
let formDirty = false;
let previewValid = true;
let tempEnabled = false;   // el firmware mide temperatura (status.temp)
let co2Enabled = null;     // el firmware mide CO₂ (status.co2); null = aún sin status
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
      { label: 'CO₂ (mL/min)', data: [], yAxisID: 'yCo2', borderColor: cssVar('--chart-co2'),
        backgroundColor: cssVar('--chart-co2'), borderWidth: 2, pointRadius: 0, tension: 0.1,
        borderDash: [6, 3] },
    ],
  },
  options: {
    animation: false,
    maintainAspectRatio: false,
    parsing: false,
    normalized: true,
    interaction: { mode: 'nearest', axis: 'x', intersect: false },
    plugins: {
      legend: { labels: { color: cssVar('--muted'), boxWidth: 14,
                          // sin CO₂ la serie va oculta: no mostrarla tachada en la leyenda
                          filter: (item) => item.datasetIndex !== 1 || co2Enabled === true } },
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
      yCo2: { position: 'right', suggestedMin: 0, beginAtZero: true,
              title: { display: true, text: 'CO₂ mL/min', color: cssVar('--muted') },
              ticks: { color: cssVar('--muted') }, grid: { drawOnChartArea: false } },
    },
  },
});

function clearChart() {
  chart.data.datasets.forEach((d) => (d.data = []));
  t0 = null;
  chart.update('none');
}

// Sin medición de CO₂ (REACTOR_CO2=0) se ocultan métricas, serie del gráfico, aire de barrido y su bomba.
function setCo2Enabled(on) {
  co2Enabled = on;
  for (const el of document.querySelectorAll('.co2Only')) el.classList.toggle('hidden', !on);
  const air = document.querySelector('#calPump option[value="air"]');
  air.hidden = air.disabled = !on;
  if (!on && $('calPump').value === 'air') { $('calPump').value = 'A'; if (lastCal) renderPumpCal(); }
  chart.data.datasets[1].hidden = !on;
  chart.options.scales.yCo2.display = on;
  chart.update('none');
}

function pushPoint(t, ph, co2Rate) {
  if (t0 === null) t0 = t;
  const x = (t - t0) / 60;
  const [dPh, dCo2] = chart.data.datasets;
  if (dPh.data.length && x <= dPh.data[dPh.data.length - 1].x) return; // duplicado
  dPh.data.push({ x, y: Number.isFinite(ph) ? ph : null });
  dCo2.data.push({ x, y: Number.isFinite(co2Rate) ? co2Rate : null });
  if (dPh.data.length > MAX_POINTS) { dPh.data.shift(); dCo2.data.shift(); }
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
    ? chart.data.datasets[0].data.map((p, i) => [p.x * 60 + t0, p.y, chart.data.datasets[1].data[i].y])
    : [];
  clearChart();
  currentRunId = msg.runId;
  for (const s of samples) pushPoint(s[0], s[2], s[4]);
  const lastT = samples.length ? samples[samples.length - 1][0] : -Infinity;
  for (const p of live) if (p[0] > lastT) pushPoint(p[0], p[1], p[2]);
  chart.update('none');
}

function onStatus(st) {
  const prev = lastStatus;
  lastStatus = st;

  // Corrida nueva: gráfico vacío.
  if (currentRunId !== null && st.runId !== currentRunId) clearChart();
  currentRunId = st.runId;
  if (st.logging && !historyBuf) {
    pushPoint(st.s.t, st.s.ph, st.s.co2Rate);
    chart.update('none');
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
  if (!st.pumpsCal) warns.push('bombas sin calibrar (caudal estimado)');
  if (!st.phCal) warns.push('pH sin calibrar');
  $('warnBanner').textContent = 'Aviso: ' + warns.join(' · ');
  $('warnBanner').classList.toggle('hidden', warns.length === 0);

  if ((st.co2 === true) !== co2Enabled) setCo2Enabled(st.co2 === true);

  // Botones
  const connected = ws && ws.readyState === WebSocket.OPEN;
  $('btnStart').disabled = !connected || !['idle', 'paused'].includes(st.state);
  $('btnPause').disabled = !connected || !['running', 'paused', 'calibrating'].includes(st.state);
  $('btnPause').textContent =
    st.state === 'paused' ? 'Stop' : st.state === 'calibrating' ? 'Abortar' : 'Pausa';
  $('btnReset').disabled = !connected || !['stopped', 'fault'].includes(st.state);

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
  $('tVal').textContent = fmt(s.tR, 2);
  const feeds = [s.tA, s.tB].filter(Number.isFinite);
  $('dtVal').textContent = feeds.length && Number.isFinite(s.tR)
    ? `ΔT vs alimentación: ${(s.tR - feeds.reduce((a, b) => a + b, 0) / feeds.length).toFixed(2)} °C`
    : 'ΔT vs alimentación: — (sin sonda)';

  $('co2RateVal').textContent = fmt(s.co2Rate, 0);
  $('co2PctVal').textContent = Number.isFinite(s.co2Pct) ? `${s.co2Pct.toFixed(1)} % CO₂ en el gas` : '— % en el gas';
  $('co2CumVal').textContent = fmt(s.co2Cum, 0);

  // Eficiencia de liberación: acumulado medido vs CO₂ teórico producido hasta ahora.
  let eff = '—';
  if (serverPlan && Number.isFinite(s.co2Cum) && st.pumpedS > 0) {
    const producedMl = serverPlan.co2TotalMl * st.pumpedS / (serverPlan.durationMin * 60);
    if (producedMl > 0) eff = `${((100 * s.co2Cum) / producedMl).toFixed(0)} % del teórico`;
  }
  $('co2EffVal').textContent = `eficiencia: ${eff}`;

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
$('btnPause').onclick = () => sendCmd('pause');
$('btnReset').onclick = () => {
  if (confirm('¿Ya se vació el botellón y se rellenó el reactor con agua destilada?')) sendCmd('reset');
};

// ── Receta ───────────────────────────────────────────────────
const form = $('recipeForm');

function recipeFromForm() {
  const f = new FormData(form);
  return {
    pumpFlowLpm: Number(f.get('pumpFlowLpm')),
    durationS: Math.round(Number(f.get('durationMin')) * 60),
    citricM: Number(f.get('citricM')),
    bicarbonateM: Number(f.get('bicarbonateM')),
    bottleCapacityL: Number(f.get('bottleCapacityL')),
    sweepAirLpm: Number(f.get('sweepAirLpm')),
  };
}

function fillForm(r) {
  form.pumpFlowLpm.value = r.pumpFlowLpm;
  form.durationMin.value = +(r.durationS / 60).toFixed(2);
  form.citricM.value = r.citricM;
  form.bicarbonateM.value = r.bicarbonateM;
  form.bottleCapacityL.value = r.bottleCapacityL;
  form.sweepAirLpm.value = r.sweepAirLpm;
}

function renderPlan(p, error, valid) {
  const rows = [
    ['τ (residencia)', `${fmt(p.tauMin, 1)} min`],
    ['Estado estable (3τ)', `${fmt(p.steadyStateMin, 1)} min`],
    ['Volúmenes de reactor', fmt(p.residenceTimes, 1)],
    ['Alimentación A', `${fmt(p.feedAL, 2)} L · ${fmt(p.citricG, 0)} g cítrico anhidro`],
    ['Alimentación B', `${fmt(p.feedBL, 2)} L · ${fmt(p.bicarbonateG, 0)} g NaHCO₃`],
    ['Efluente total', `${fmt(p.effluentL, 2)} L`],
    ['CO₂ teórico (estable)', `${fmt(p.co2RateMlMin, 0)} mL/min`],
    ['CO₂ total producido', `${fmt(p.co2TotalMl / 1000, 2)} L`],
    ['CO₂ liberable (est.)', `${fmt(p.co2ReleasableMl / 1000, 2)} L`],
  ];
  $('plan').innerHTML = rows.map(([k, v]) => `<div><span>${k}:</span> ${v}</div>`).join('');
  previewValid = valid;
  $('recipeMsg').textContent = valid ? (formDirty ? 'cambios sin aplicar' : 'receta vigente') : `Inválida: ${error}`;
  $('recipeMsg').className = valid ? 'msg' : 'msg bad';
  updateApplyButton();
}

function updateApplyButton() {
  const idle = lastStatus && lastStatus.state === 'idle';
  $('btnApply').disabled = !idle || !formDirty || !previewValid;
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
      renderPlan(j.plan, j.error, j.valid);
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
    renderPlan(j.plan, j.error, j.valid);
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
let lastCalRun = null;  // {pump, dutyPct, seconds} de la última corrida de calibración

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
  const p = lastCal.pumps.find((x) => x.id === selectedPump());
  if (!p) {
    $('calPointsBody').innerHTML = '';
    $('calPumpInfo').textContent = 'Bomba no disponible.';
    return;
  }
  $('calPointsBody').innerHTML = p.points.length
    ? p.points.map(([d, l]) => `<tr><td>${(d * 100).toFixed(0)} %</td><td>${l.toFixed(3)}</td></tr>`).join('')
    : '<tr><td colspan="2" class="msg">Sin puntos. Hacen falta al menos 2 duties distintos.</td></tr>';
  $('calPumpInfo').textContent =
    `${p.saved ? 'Guardada' : 'SIN CALIBRAR (valores por defecto)'}: caudal = ${fmt(p.a, 3)}·duty ` +
    `${p.b >= 0 ? '+' : '−'} ${fmt(Math.abs(p.b), 3)} L/min · arranque ${fmt(p.minDuty * 100, 0)} % · ` +
    `máximo ${fmt(p.maxLpm, 3)} L/min`;
}

function onCal(cal) {
  lastCal = cal;
  renderPumpCal();

  const ph = cal.ph;
  $('phPointsBody').innerHTML = ph.points.length
    ? ph.points.map(([p, v, t]) => `<tr><td>${p.toFixed(2)}</td><td>${v.toFixed(4)} V</td>${tempEnabled ? `<td>${fmt(t, 1)}</td>` : ''}</tr>`).join('')
    : `<tr><td colspan="${tempEnabled ? 3 : 2}" class="msg">Sin puntos. Hacen falta 2 o 3 buffers.</td></tr>`;
  $('phCalInfo').textContent = ph.valid
    ? `${ph.saved ? 'Guardada' : 'Por defecto'}: ${(ph.slope * 1000).toFixed(1)} mV/pH, ` +
      `${ph.offset.toFixed(3)} V a pH 0, ` +
      (tempEnabled ? `calibrada a ${fmt(ph.tcal, 1)} °C` : 'sin compensación de temperatura (25 °C)')
    : 'SIN CALIBRAR: el pH no se mide y el inicio queda bloqueado.';

  const roleOptions = (sel) => ['', 'reactor', 'feedA', 'feedB']
    .map((r) => `<option value="${r}"${r === (sel || '') ? ' selected' : ''}>${r ? ROLE_TEXT[r] : '— sin rol —'}</option>`)
    .join('');
  // No redibujar mientras el usuario tiene un select abierto/enfocado.
  if (!document.activeElement || !document.activeElement.closest || !document.activeElement.closest('#probesBody')) {
    $('probesBody').innerHTML = cal.probes.length
      ? cal.probes.map((p) => `<tr><td><code>${p.addr}</code></td><td>${fmt(p.t, 2)}</td>` +
          `<td><select data-addr="${p.addr}">${roleOptions(p.role)}</select></td></tr>`).join('')
      : '<tr><td colspan="3" class="msg">No se detectaron sondas DS18B20.</td></tr>';
  }
}

$('calPump').onchange = renderPumpCal;

$('probesBody').addEventListener('change', (ev) => {
  const sel = ev.target.closest('select[data-addr]');
  if (!sel || !sel.value) return;
  calAction('/api/cal/temp', { role: sel.value, addr: sel.dataset.addr }, 'sonda asignada');
});

$('btnCalRun').onclick = () => {
  lastCalRun = { pump: selectedPump(), dutyPct: Number($('calDuty').value), seconds: Number($('calSeconds').value) };
  calAction('/api/cal/pump/run', lastCalRun);
};

$('btnCalPoint').onclick = () => {
  const ml = Number($('calMl').value);
  if (!lastCalRun || lastCalRun.pump !== selectedPump()) {
    // Sin corrida en esta sesión: usar lo que está en el formulario.
    lastCalRun = { pump: selectedPump(), dutyPct: Number($('calDuty').value), seconds: Number($('calSeconds').value) };
  }
  calAction('/api/cal/pump/point', { ...lastCalRun, ml }, 'punto agregado');
  $('calMl').value = '';
};

$('btnCalSave').onclick = () =>
  calAction('/api/cal/pump/save', { pump: selectedPump(), minDutyPct: Number($('calMinDuty').value) }, 'calibración guardada');
$('btnCalClear').onclick = () => calAction('/api/cal/pump/clear', { pump: selectedPump() }, 'puntos borrados');
$('btnPhCapture').onclick = () => calAction('/api/cal/ph/capture', { ph: Number($('phBuffer').value) }, 'punto capturado');
$('btnPhSave').onclick = () => calAction('/api/cal/ph/save', undefined, 'calibración guardada');
$('btnPhClear').onclick = () => calAction('/api/cal/ph/clear', undefined, 'puntos borrados');

function updateCalibrationStatus(st, connected) {
  const idle = connected && st.state === 'idle';
  for (const id of ['btnCalRun', 'btnCalPoint', 'btnCalSave', 'btnCalClear', 'btnPhCapture', 'btnPhSave', 'btnPhClear'])
    $(id).disabled = !idle;

  if (st.state === 'calibrating' && st.cal) {
    $('calRunMsg').textContent = `Bomba ${st.cal.pump} a ${(st.cal.duty * 100).toFixed(0)} %: ` +
      `faltan ${fmtDuration(st.cal.remainingS)}. Al terminar, ingresar los mL recogidos.`;
    $('calRunMsg').className = 'msg';
  } else if (lastCalRun && prevStateWasCal) {
    $('calRunMsg').textContent = `Listo. Medir el volumen recogido de la bomba ${lastCalRun.pump} e ingresarlo.`;
  }
  prevStateWasCal = st.state === 'calibrating';

  $('phVoltsTxt').textContent = fmt(st.phVolts, 4);
  $('phTempTxt').textContent = fmt(st.s.tR, 1);
  $('maxFlowTxt').textContent = `máx. bomba ${fmt(st.maxPumpLpm, 2)} L/min` +
    (co2Enabled ? `, aire ${fmt(st.maxAirLpm, 2)} L/min` : '');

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
