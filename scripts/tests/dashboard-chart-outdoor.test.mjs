import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

// The outdoor temperature line on the web charts (docs/WEATHER.md): while the
// device says weather is on, the Temperature chart gets an Outdoor line in
// cyan next to the Indoor line on every range, with its own band, min, max
// and latest value; while it is off the charts are exactly as before.
const source = readFileSync(new URL('../../src/web/WebTemplatesDashboardAp.cpp', import.meta.url), 'utf8');
const script = source.match(/<script>\r?\n([\s\S]*?)<\/script>/)?.[1];
assert.ok(script);
new vm.Script(script);
function range(start, end) {
  const a = script.indexOf(start), b = script.indexOf(end, a);
  assert.ok(a >= 0 && b > a, 'missing ' + start);
  return script.slice(a, b);
}
function fn(name) {
  const re = new RegExp('\\n((?:async )?function ' + name + '\\([\\s\\S]*?\\n\\})\\n');
  const found = script.match(re)?.[1];
  assert.ok(found, 'missing function ' + name);
  return found;
}
const outdoorCode = range('const OUTDOOR_TEMP_LINE =', 'function bindChartPointTooltips(');
const formatCode = range('function isNum(', 'function formatBytes(');
const renderCode = range('function renderCharts(', 'function renderEvents(');

const LAYOUTS = {
  core: [
    { title: 'CO2 Concentration', unit: 'ppm', lines: [{ key: 'co2', name: 'CO2', color: '#10b981', digits: 0, unit: 'ppm' }] },
    { title: 'Temperature', unit: '\u00B0C', lines: [{ key: 'temperature', name: 'Temp', color: '#f59e0b', digits: 1, unit: '\u00B0C' }] },
  ],
};

function context(on, extra = {}) {
  const ctx = vm.createContext({
    Math, Number, String, Object, JSON,
    chartOutdoorOn: () => on,
    CHART_LAYOUTS: LAYOUTS, chartGroup: 'core',
    ...extra,
  });
  vm.runInContext(formatCode + outdoorCode + fn('chartGroupKeys'), ctx);
  return ctx;
}

test('off, the temperature card is the card it always was', () => {
  const ctx = context(false, { shouldShowChartCard: () => true });
  const card = LAYOUTS.core[1];
  assert.equal(ctx.chartCardWithOutdoor(card), card);
  assert.deepEqual([...ctx.chartGroupKeys()], ['co2', 'temperature']);
});

test('on, the temperature card gets the outdoor line after an Indoor line; others do not change', () => {
  const ctx = context(true, { shouldShowChartCard: () => true });
  const card = ctx.chartCardWithOutdoor(LAYOUTS.core[1]);
  assert.deepEqual(JSON.parse(JSON.stringify(card.lines)), [
    { key: 'temperature', name: 'Indoor', color: '#f59e0b', digits: 1, unit: '\u00B0C' },
    { key: 'outdoor_temp', name: 'Outdoor', color: '#00e5ff', digits: 1, unit: '\u00B0C' },
  ]);
  assert.equal(card.title, 'Temperature');
  assert.equal(ctx.chartCardWithOutdoor(LAYOUTS.core[0]), LAYOUTS.core[0]);
  assert.equal(LAYOUTS.core[1].lines.length, 1, 'the layout itself is left alone');
  // The long ranges read the outdoor line too.
  assert.deepEqual([...ctx.chartGroupKeys()], ['co2', 'temperature', 'outdoor_temp']);
});

test('the outdoor line is shown in the chosen temperature unit', () => {
  const ctx = vm.createContext({ Math, Number, settings: { tempUnit: 'f' } });
  vm.runInContext(formatCode + fn('convertChartValueByKey'), ctx);
  ctx.tempToDisplay = (v, unit) => (unit === 'f' ? v * 9 / 5 + 32 : v);
  assert.equal(ctx.convertChartValueByKey('outdoor_temp', 10, 'f'), 50);
  assert.equal(ctx.convertChartValueByKey('temperature', 10, 'f'), 50);
  assert.equal(ctx.convertChartValueByKey('co2', 10, 'f'), 10);
});

function renderCard(on) {
  const grid = { innerHTML: '', querySelectorAll: () => [] };
  const svgCalls = [];
  const ctx = vm.createContext({
    Math, Number, String, Object, JSON,
    document: { getElementById: () => grid },
    settings: { tempUnit: 'c' }, chartGroup: 'core', stateCache: { sensors: { temp: 21.4 } },
    CHART_LAYOUTS: { core: [LAYOUTS.core[1]] },
    shouldShowChartCard: () => true, chartCardForState: card => card,
    chartOutdoorOn: () => on,
    formatChartTime: String, esc: String,
    convertChartValueByKey: (_key, value) => value,
    mapSeriesKeyToSensorKey: key => (key === 'temperature' ? 'temp' : key),
    buildChartSvg: (rows, keys, colors, h, options) => { svgCalls.push({ keys, colors, options }); return '<svg></svg>'; },
    bindChartPointTooltips: () => {},
    multiChartEnabled: () => true, deviceChartValues: { axis_enabled: false },
    chartFullEnabled: () => false, leaveChartFull: () => {}, chartFull: { index: null, height: 140 }, 
    temperatureUnitLabel: () => '\u00B0C',
    pressureLabelText: () => 'Pressure', pressureUnitLabel: () => 'hPa', pressureDigits: () => 1,
    payload: {
      timestamps: [1, 2, 3],
      series: [
        { key: 'temperature', latest: 21.4, values: [20.5, 22.25, 21.4], min: [20, 22, 21], max: [21, 23, 22] },
        { key: 'outdoor_temp', latest: -2.5, values: [-4.75, 1.5, -2.5], min: [-5, 1, -3], max: [-4, 2, -2] },
      ],
    },
  });
  vm.runInContext(formatCode + outdoorCode + renderCode + 'renderCharts(payload, { band: true });', ctx);
  return { html: grid.innerHTML, svgCalls };
}

test('on, the card draws both lines with their bands and shows both values, indoor first', () => {
  const { html, svgCalls } = renderCard(true);
  assert.deepEqual([...svgCalls[0].keys], ['temperature', 'outdoor_temp']);
  assert.deepEqual([...svgCalls[0].colors], ['#f59e0b', '#00e5ff']);
  assert.equal(svgCalls[0].options.band, true);
  assert.deepEqual([...svgCalls[0].options.lineNames], ['Indoor', 'Outdoor']);
  assert.match(html, /<span class="chart-latest-item" style="color:#f59e0b">21.4<\/span>\s*<span class="chart-latest-item" style="color:#00e5ff">-2.5<\/span>/);
  assert.match(html, /<span>min <b style="color:#f59e0b">20.5<\/b> \/ <b style="color:#00e5ff">-4.8<\/b> \u00B0C<\/span>/);
  assert.match(html, /<span>max <b style="color:#f59e0b">22.3<\/b> \/ <b style="color:#00e5ff">1.5<\/b> \u00B0C<\/span>/);
  // Compare adds the indoor line only; the outdoor one is picked from Lines.
  assert.match(html, /data-keys="temperature"/);
});

test('off, the card is drawn exactly as before, even if the reply carried an outdoor series', () => {
  const { html, svgCalls } = renderCard(false);
  assert.deepEqual([...svgCalls[0].keys], ['temperature']);
  assert.doesNotMatch(html, /#00e5ff/);
  assert.match(html, /<span>min 20.5 \u00B0C<\/span>/);
});

// refreshCharts: the device's weather state is read once, like the chart
// settings; if it cannot be read the charts say so in red.
const refreshCode = fn('renderChartsError') + '\n' + fn('refreshCharts');
function refreshContext(weather) {
  const calls = [];
  const grid = { innerHTML: '' };
  const ctx = vm.createContext({
    otaUploadInFlight: false, otaAwaitingDeviceOutcome: false, otaRestartPending: false,
    chartsRefreshController: null, chartsRefreshToken: 0, chartGroup: 'core', chartRange: '24h',
    lastStateError: '', AbortController: class { abort() {} },
    deviceChartValues: { band_enabled: false }, deviceChartError: '',
    deviceWeatherOn: null, deviceWeatherError: '',
    esc: String,
    syncChartPeriodBar: () => {}, syncMultiChart: () => {}, multiChartOpen: () => false,
    isLongRange: () => false,
    document: { getElementById: id => (id === 'chartGrid' ? grid : null) },
    loadChartSettings: async () => calls.push(['settings']),
    loadWeatherSettings: async () => {
      calls.push(['weather']);
      if (weather === null) ctx.deviceWeatherError = 'Weather settings did not load: HTTP 503';
      else ctx.deviceWeatherOn = weather;
    },
    getJson: async url => { calls.push(['GET', url]); return { series: [] }; },
    renderCharts: () => calls.push(['render']),
  });
  vm.runInContext(refreshCode, ctx);
  return { ctx, calls, grid };
}

test('the weather state is read before the first chart and not again', async () => {
  const h = refreshContext(false);
  await h.ctx.refreshCharts();
  await h.ctx.refreshCharts();
  assert.deepEqual(h.calls, [
    ['weather'], ['GET', '/api/charts?group=core&window=24h'], ['render'],
    ['GET', '/api/charts?group=core&window=24h'], ['render'],
  ]);
});

test('a weather state that did not load is shown in red and no chart is asked for', async () => {
  const h = refreshContext(null);
  await h.ctx.refreshCharts();
  assert.deepEqual(h.calls, [['weather']]);
  assert.equal(h.grid.innerHTML, '<div class="no-data chart-error">Weather settings did not load: HTTP 503</div>');
});

test('the weather state follows the device: on while its status is not off', () => {
  const ctx = vm.createContext({
    setWeatherEnabledSwitch: () => {}, setSettingsNote: () => {}, weatherStateText: () => '',
    syncWeatherCheckBtn: () => {},
    deviceWeatherOn: null, deviceWeatherError: 'old',
  });
  vm.runInContext(fn('renderWeatherSettings'), ctx);
  ctx.renderWeatherSettings({ enabled: false, status: 'off' });
  assert.equal(ctx.deviceWeatherOn, false);
  assert.equal(ctx.deviceWeatherError, '');
  ctx.renderWeatherSettings({ enabled: true, status: 'not_set_up' });
  assert.equal(ctx.deviceWeatherOn, true);
});
