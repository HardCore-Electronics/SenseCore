/* SenseCore Dashboard — Vanilla JS */
(function() {
'use strict';

/* =========================================================================
 * Config
 * ========================================================================= */
const STATUS_POLL_MS = 3000;
const SENSOR_POLL_MS = 5000;
const CHART_POINTS = 200;
const WS_RECONNECT_MS = 3000;

/* =========================================================================
 * DOM refs
 * ========================================================================= */
const $ = (sel) => document.querySelector(sel);
const $$ = (sel) => document.querySelectorAll(sel);

const el = {
  modePill:     $('#mode-pill'),
  wifiIcon:     $('#wifi-icon'),
  wifiIp:       $('#wifi-ip'),
  wifiSetup:    $('#wifi-setup'),
  wifiForm:     $('#wifi-form'),
  wifiSsid:     $('#wifi-ssid'),
  wifiPass:     $('#wifi-pass'),
  wifiMsg:      $('#wifi-status-msg'),
  valRms:       $('#val-rms'),
  valTemp:      $('#val-temp'),
  valHum:       $('#val-hum'),
  valLux:       $('#val-lux'),
  valAnomaly:   $('#val-anomaly'),
  anomalyBar:   $('#anomaly-bar'),
  cardRms:      $('#card-rms'),
  cardAnomaly:  $('#card-anomaly'),
  modeMsg:      $('#mode-status-msg'),
  imuChart:     $('#imu-chart'),
  imuRate:      $('#imu-rate'),
  gestureName:  $('#gesture-name'),
  sectionInf:   $('#section-inference'),
  valUptime:    $('#val-uptime'),
  valHeap:      $('#val-heap'),
  valPsram:     $('#val-psram'),
  valImu:       $('#val-imu-status'),
  valFw:        $('#val-fw'),
  settingsOver: $('#settings-overlay'),
  mqttForm:     $('#mqtt-form'),
  sensorForm:   $('#sensor-form'),
  sensorAnomaly:    $('#sensor-anomaly'),
  sensorAnomalyVal: $('#sensor-anomaly-val'),
  sensorConf:       $('#sensor-conf'),
  sensorConfVal:    $('#sensor-conf-val'),
};

/* =========================================================================
 * State
 * ========================================================================= */
let currentMode = 'IDLE';
let ws = null;
let wsFrameCount = 0;
let wsLastCountTime = Date.now();

/* IMU chart ring buffer: 6 channels x CHART_POINTS */
const chartData = {
  ax: new Float32Array(CHART_POINTS),
  ay: new Float32Array(CHART_POINTS),
  az: new Float32Array(CHART_POINTS),
  gx: new Float32Array(CHART_POINTS),
  gy: new Float32Array(CHART_POINTS),
  gz: new Float32Array(CHART_POINTS),
  idx: 0,
  count: 0,
};

/* =========================================================================
 * API helpers
 * ========================================================================= */
async function api(method, path, body) {
  const opts = { method, headers: {} };
  if (body) {
    opts.headers['Content-Type'] = 'application/json';
    opts.body = JSON.stringify(body);
  }
  const res = await fetch(path, opts);
  return res.json();
}

/* =========================================================================
 * Status polling
 * ========================================================================= */
async function pollStatus() {
  try {
    const s = await api('GET', '/api/status');
    updateStatus(s);
  } catch(e) { /* offline */ }
}

function updateStatus(s) {
  /* Mode pill */
  currentMode = s.mode || 'IDLE';
  el.modePill.textContent = currentMode;
  el.modePill.className = 'pill ' + currentMode.toLowerCase();

  /* Mode buttons */
  $$('.mode-btn').forEach(btn => {
    btn.classList.toggle('active', btn.dataset.mode === currentMode);
  });

  /* Show/hide inference section */
  el.sectionInf.style.display = currentMode === 'DEMO' ? '' : 'none';

  /* WiFi */
  const ws = s.wifi || {};
  if (ws.state === 'CONNECTED') {
    el.wifiIcon.className = 'connected';
    el.wifiIp.textContent = ws.ip || '';
    el.wifiSetup.classList.add('hidden');
  } else if (ws.state === 'AP_ACTIVE') {
    el.wifiIcon.className = 'ap';
    el.wifiIp.textContent = ws.ip || '192.168.4.1';
    el.wifiSetup.classList.remove('hidden');
  } else {
    el.wifiIcon.className = 'disconnected';
    el.wifiIp.textContent = '--';
  }

  /* System info */
  el.valUptime.textContent = formatUptime(s.uptime_s || 0);
  el.valHeap.textContent = formatBytes(s.heap_free);
  el.valPsram.textContent = formatBytes(s.psram_free);
  el.valImu.textContent = s.imu_connected ? 'Connected' : 'Not found';
  el.valFw.textContent = s.firmware_version || '--';
}

/* =========================================================================
 * Sensor polling (fallback when WS not connected)
 * ========================================================================= */
async function pollSensors() {
  if (ws && ws.readyState === WebSocket.OPEN) return; /* WS handles it */
  try {
    const s = await api('GET', '/api/sensors');
    if (s.rms_vibration != null) updateRms(s.rms_vibration);
    if (s.env) {
      el.valTemp.textContent = s.env.temperature_c.toFixed(1);
      el.valHum.textContent = s.env.humidity_pct.toFixed(1);
    }
    if (s.light) el.valLux.textContent = s.light.lux.toFixed(0);
  } catch(e) { /* offline */ }
}

/* =========================================================================
 * WebSocket
 * ========================================================================= */
function connectWs() {
  const proto = location.protocol === 'https:' ? 'wss' : 'ws';
  ws = new WebSocket(proto + '://' + location.host + '/ws');

  ws.onopen = () => {
    console.log('WS connected');
    wsFrameCount = 0;
    wsLastCountTime = Date.now();
  };

  ws.onmessage = (evt) => {
    wsFrameCount++;
    try {
      const d = JSON.parse(evt.data);
      handleWsFrame(d);
    } catch(e) {}
  };

  ws.onclose = () => {
    ws = null;
    setTimeout(connectWs, WS_RECONNECT_MS);
  };

  ws.onerror = () => { ws.close(); };
}

function handleWsFrame(d) {
  switch (d.t) {
    case 'imu':
      pushChartSample(d);
      updateRms(d.rms);
      break;
    case 'inf':
      updateInference(d);
      break;
    case 'env':
      if (d.temp != null) el.valTemp.textContent = d.temp.toFixed(1);
      if (d.hum != null)  el.valHum.textContent = d.hum.toFixed(1);
      if (d.lux != null)  el.valLux.textContent = d.lux.toFixed(0);
      break;
    case 'mode':
      currentMode = d.mode || 'IDLE';
      el.modePill.textContent = currentMode;
      el.modePill.className = 'pill ' + currentMode.toLowerCase();
      $$('.mode-btn').forEach(btn => {
        btn.classList.toggle('active', btn.dataset.mode === currentMode);
      });
      break;
  }

  /* Update rate display every 2s */
  const now = Date.now();
  if (now - wsLastCountTime > 2000) {
    const rate = (wsFrameCount / ((now - wsLastCountTime) / 1000)).toFixed(0);
    el.imuRate.textContent = '(' + rate + ' fps)';
    wsFrameCount = 0;
    wsLastCountTime = now;
  }
}

/* =========================================================================
 * RMS display with color coding
 * ========================================================================= */
function updateRms(rms) {
  if (rms == null) return;
  el.valRms.textContent = rms.toFixed(4);

  /* Color based on anomaly threshold from config (default 0.5g as proxy) */
  if (rms > 2.0) {
    el.valRms.className = 'metric-value alert';
  } else if (rms > 1.0) {
    el.valRms.className = 'metric-value warn';
  } else {
    el.valRms.className = 'metric-value normal';
  }
}

/* =========================================================================
 * Inference display
 * ========================================================================= */
function updateInference(d) {
  el.valAnomaly.textContent = d.a != null ? d.a.toFixed(2) : '--';

  /* Anomaly bar */
  const pct = Math.min((d.a || 0) * 100, 100);
  el.anomalyBar.style.width = pct + '%';
  if (d.a > 0.5) {
    el.anomalyBar.style.background = 'var(--red)';
  } else if (d.a > 0.3) {
    el.anomalyBar.style.background = 'var(--yellow)';
  } else {
    el.anomalyBar.style.background = 'var(--green)';
  }

  /* Gesture name */
  el.gestureName.textContent = d.g || '--';
  el.gestureName.style.color = d.g === 'IDLE' ? 'var(--text-dim)' :
                                d.g === 'WAVE' ? 'var(--green)' :
                                d.g === 'CIRCLE' ? 'var(--accent)' :
                                d.g === 'PUNCH' ? 'var(--red)' : 'var(--text)';

  /* Score bars (inference result doesn't carry per-class scores over WS,
     but confidence maps to the detected class) */
  const classes = ['IDLE', 'WAVE', 'CIRCLE', 'PUNCH'];
  for (let i = 0; i < 4; i++) {
    const bar = $('#gbar-' + i);
    const score = $('#gscore-' + i);
    const val = (d.g === classes[i]) ? (d.c || 0) : 0;
    bar.style.width = (val * 100) + '%';
    score.textContent = (val * 100).toFixed(0) + '%';
  }
}

/* =========================================================================
 * IMU Chart (Canvas 2D)
 * ========================================================================= */
function pushChartSample(d) {
  const i = chartData.idx;
  chartData.ax[i] = d.ax || 0;
  chartData.ay[i] = d.ay || 0;
  chartData.az[i] = d.az || 0;
  chartData.gx[i] = (d.gx || 0) / 100; /* Scale gyro down for display */
  chartData.gy[i] = (d.gy || 0) / 100;
  chartData.gz[i] = (d.gz || 0) / 100;
  chartData.idx = (i + 1) % CHART_POINTS;
  if (chartData.count < CHART_POINTS) chartData.count++;
}

function drawChart() {
  const canvas = el.imuChart;
  const ctx = canvas.getContext('2d');
  const dpr = window.devicePixelRatio || 1;
  const rect = canvas.getBoundingClientRect();

  /* Handle HiDPI */
  if (canvas.width !== rect.width * dpr || canvas.height !== rect.height * dpr) {
    canvas.width = rect.width * dpr;
    canvas.height = rect.height * dpr;
    ctx.scale(dpr, dpr);
  }

  const w = rect.width;
  const h = rect.height;
  const mid = h / 2;

  /* Clear */
  ctx.fillStyle = '#12141c';
  ctx.fillRect(0, 0, w, h);

  /* Grid */
  ctx.strokeStyle = '#1e2030';
  ctx.lineWidth = 0.5;
  ctx.beginPath();
  ctx.moveTo(0, mid); ctx.lineTo(w, mid);
  ctx.moveTo(0, mid - h/4); ctx.lineTo(w, mid - h/4);
  ctx.moveTo(0, mid + h/4); ctx.lineTo(w, mid + h/4);
  ctx.stroke();

  if (chartData.count < 2) {
    requestAnimationFrame(drawChart);
    return;
  }

  /* Draw channels */
  const channels = [
    { data: chartData.ax, color: '#e63946' },  /* X = red */
    { data: chartData.ay, color: '#2a9d8f' },  /* Y = green */
    { data: chartData.az, color: '#2d7dd2' },  /* Z = blue */
  ];

  const scale = h / 4; /* +-2g fills the chart */
  const step = w / (CHART_POINTS - 1);
  const start = chartData.idx;
  const count = chartData.count;

  channels.forEach(ch => {
    ctx.strokeStyle = ch.color;
    ctx.lineWidth = 1.2;
    ctx.beginPath();
    for (let j = 0; j < count; j++) {
      const di = (start + j) % CHART_POINTS;
      const x = j * step;
      const y = mid - ch.data[di] * scale;
      if (j === 0) ctx.moveTo(x, y);
      else ctx.lineTo(x, y);
    }
    ctx.stroke();
  });

  /* Legend */
  ctx.font = '10px sans-serif';
  ctx.fillStyle = '#e63946'; ctx.fillText('aX', 5, 12);
  ctx.fillStyle = '#2a9d8f'; ctx.fillText('aY', 28, 12);
  ctx.fillStyle = '#2d7dd2'; ctx.fillText('aZ', 51, 12);

  requestAnimationFrame(drawChart);
}

/* =========================================================================
 * Mode switching
 * ========================================================================= */
async function switchMode(mode) {
  el.modeMsg.textContent = 'Switching...';
  el.modeMsg.className = 'msg';
  $$('.mode-btn').forEach(b => b.disabled = true);

  try {
    const res = await api('POST', '/api/mode', { mode });
    if (res.error) {
      el.modeMsg.textContent = res.error;
      el.modeMsg.className = 'msg error';
    } else {
      el.modeMsg.textContent = res.from + ' -> ' + res.to;
      el.modeMsg.className = 'msg ok';
      currentMode = res.to;
      pollStatus();
    }
  } catch(e) {
    el.modeMsg.textContent = 'Network error';
    el.modeMsg.className = 'msg error';
  }

  $$('.mode-btn').forEach(b => b.disabled = false);
  setTimeout(() => { el.modeMsg.textContent = ''; }, 3000);
}

/* =========================================================================
 * Settings
 * ========================================================================= */
async function loadConfig() {
  try {
    const c = await api('GET', '/api/config');
    if (c.mqtt) {
      $('#mqtt-broker').value = c.mqtt.broker || '';
      $('#mqtt-port').value = c.mqtt.port || 1883;
      $('#mqtt-topic').value = c.mqtt.topic || '';
      $('#mqtt-enabled').checked = c.mqtt.enabled || false;
    }
    if (c.sensor) {
      $('#sensor-odr').value = c.sensor.odr_hz || 200;
      el.sensorAnomaly.value = c.sensor.anomaly_threshold || 0.5;
      el.sensorAnomalyVal.textContent = el.sensorAnomaly.value;
      el.sensorConf.value = c.sensor.confidence_threshold || 0.7;
      el.sensorConfVal.textContent = el.sensorConf.value;
    }
  } catch(e) {}
}

/* =========================================================================
 * Formatters
 * ========================================================================= */
function formatUptime(s) {
  const h = Math.floor(s / 3600);
  const m = Math.floor((s % 3600) / 60);
  const sec = Math.floor(s % 60);
  return (h > 0 ? h + 'h ' : '') + m + 'm ' + sec + 's';
}

function formatBytes(b) {
  if (b == null) return '--';
  if (b > 1048576) return (b / 1048576).toFixed(1) + ' MB';
  if (b > 1024) return (b / 1024).toFixed(0) + ' KB';
  return b + ' B';
}

/* =========================================================================
 * Event bindings
 * ========================================================================= */
function init() {
  /* Mode buttons */
  $$('.mode-btn').forEach(btn => {
    btn.addEventListener('click', () => switchMode(btn.dataset.mode));
  });

  /* Settings toggle */
  $('#btn-settings').addEventListener('click', () => {
    el.settingsOver.classList.remove('hidden');
    loadConfig();
  });
  $('#btn-close-settings').addEventListener('click', () => {
    el.settingsOver.classList.add('hidden');
  });
  el.settingsOver.addEventListener('click', (e) => {
    if (e.target === el.settingsOver) el.settingsOver.classList.add('hidden');
  });

  /* WiFi form */
  el.wifiForm.addEventListener('submit', async (e) => {
    e.preventDefault();
    el.wifiMsg.textContent = 'Connecting...';
    el.wifiMsg.className = 'msg';
    try {
      const res = await api('POST', '/api/config/wifi', {
        ssid: el.wifiSsid.value,
        password: el.wifiPass.value
      });
      if (res.status === 'connected') {
        el.wifiMsg.textContent = 'Connected! Page will reload.';
        el.wifiMsg.className = 'msg ok';
        setTimeout(() => location.reload(), 5000);
      } else {
        el.wifiMsg.textContent = res.error || 'Failed';
        el.wifiMsg.className = 'msg error';
      }
    } catch(e) {
      el.wifiMsg.textContent = 'Network error — board may be reconnecting';
      el.wifiMsg.className = 'msg error';
    }
  });

  /* MQTT form */
  el.mqttForm.addEventListener('submit', async (e) => {
    e.preventDefault();
    await api('POST', '/api/config/mqtt', {
      broker: $('#mqtt-broker').value,
      port: parseInt($('#mqtt-port').value) || 1883,
      topic: $('#mqtt-topic').value,
      enabled: $('#mqtt-enabled').checked
    });
  });

  /* Sensor form */
  el.sensorForm.addEventListener('submit', async (e) => {
    e.preventDefault();
    await api('POST', '/api/config/sensor', {
      odr_hz: parseInt($('#sensor-odr').value),
      anomaly_threshold: parseFloat(el.sensorAnomaly.value),
      confidence_threshold: parseFloat(el.sensorConf.value)
    });
  });

  /* Range slider live labels */
  el.sensorAnomaly.addEventListener('input', () => {
    el.sensorAnomalyVal.textContent = el.sensorAnomaly.value;
  });
  el.sensorConf.addEventListener('input', () => {
    el.sensorConfVal.textContent = el.sensorConf.value;
  });

  /* Factory reset */
  $('#btn-factory-reset').addEventListener('click', async () => {
    if (!confirm('Reset all settings to factory defaults?')) return;
    await api('POST', '/api/config/reset', {});
    alert('Settings reset. Rebooting...');
  });

  /* Start polling */
  pollStatus();
  setInterval(pollStatus, STATUS_POLL_MS);
  setInterval(pollSensors, SENSOR_POLL_MS);

  /* Start WebSocket */
  connectWs();

  /* Start chart animation */
  requestAnimationFrame(drawChart);
}

/* Boot */
if (document.readyState === 'loading') {
  document.addEventListener('DOMContentLoaded', init);
} else {
  init();
}

})();
