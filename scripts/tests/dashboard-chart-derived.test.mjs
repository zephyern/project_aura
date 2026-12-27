import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

// The derived readings' web charts (charts.derived_enabled;
// docs/CHARTS_HISTORY.md "Derived readings"): with the switch off the page
// has no Derived tab and draws every card as before; on, the Derived tab
// shows dew point, absolute humidity, mold risk and AQI with the device's
// zones and units, and none of them reaches Compare.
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
const derivedCode = range('const DERIVED_CHART_GROUP =', '// \u2500\u2500 Value scale');
const formatCode = range('function isNum(', 'function formatBytes(');
const statusCode = script.match(/const statusColors\s*=\s*\{[^}]*\};/)?.[0];
assert.ok(statusCode);
const renderCode = range('function renderCharts(', 'function renderEvents(');
const CORE = [{ title: 'Temperature', unit: '\u00B0C', lines: [{ key: 'temperature', name: 'Temp', color: '#f59e0b', digits: 1, unit: '\u00B0C' }] }];
const AQI_ZONES = { bounds: [null, 50, 75, null], tones: ['green', 'yellow', 'red'] };
const DP_ZONES = { bounds: [null, 10, 20, null], tones: ['yellow', 'green', 'orange'] };

// A small group segment: Core, Gases and PM buttons, and what is appended.
function segment() {
  const buttons = ['core', 'gases', 'pm'].map(group => button(group));
  const seg = {
    children: buttons,
    querySelector: sel => {
      const m = sel.match(/data-group="([^"]+)"/);
      return seg.children.find(b => b.attrs['data-group'] === m[1]) || null;
    },
    appendChild: b => { b.parent = seg; seg.children.push(b); },
  };
  buttons.forEach(b => { b.parent = seg; });
  buttons[0].classList.add('active');
  return seg;
}
function button(group) {
  const classes = new Set(['seg-btn']);
  const b = {
    attrs: group ? { 'data-group': group } : {},
    textContent: '',
    listeners: [],
    classList: { add: c => classes.add(c), toggle: (c, on) => (on ? classes.add(c) : classes.delete(c)), has: c => classes.has(c) },
    setAttribute: (k, v) => { b.attrs[k] = v; },
    getAttribute: k => b.attrs[k],
    remove: () => { b.parent.children = b.parent.children.filter(x => x !== b); },
    set className(v) { v.split(' ').forEach(c => classes.add(c)); },
  };
  return b;
}

function groupHarness(values, group = 'core') {
  const seg = segment();
  const c = vm.createContext({
    Math, Number, String, Object, JSON, console,
    deviceChartValues: values, chartGroup: group, settings: { tempUnit: 'c' },
    CHART_LAYOUTS: { core: CORE },
    document: { getElementById: id => (id === 'cgroupSeg' ? seg : null), createElement: () => button(null) },
    convertChartValueByKey: (_k, v) => v,
  });
  vm.runInContext(formatCode + statusCode + derivedCode +
    'var selected = []; function selectChartGroup(btn) { selected.push(btn.getAttribute("data-group")); chartGroup = btn.getAttribute("data-group"); }' +
    'function bindChartGroupButton(btn) { btn.bound = true; }', c);
  return { c, seg };
}

test('off, there is no Derived tab and the cards are the group\'s own', () => {
  for (const values of [null, {}, { derived_enabled: false }]) {
    const { c, seg } = groupHarness(values);
    c.syncDerivedGroupButton();
    assert.deepEqual(seg.children.map(b => b.attrs['data-group']), ['core', 'gases', 'pm']);
    assert.equal(c.chartLayout(), c.CHART_LAYOUTS.core);
    assert.equal(c.derivedChartsOn(), false);
  }
});

test('on, the Derived tab comes after PM once; off again it goes and Core comes back', () => {
  const values = { derived_enabled: true };
  const { c, seg } = groupHarness(values);
  c.syncDerivedGroupButton();
  c.syncDerivedGroupButton();
  assert.deepEqual(seg.children.map(b => b.attrs['data-group']), ['core', 'gases', 'pm', 'derived']);
  const derived = seg.children[3];
  assert.equal(derived.textContent, 'Derived');
  assert.equal(derived.bound, true);
  c.chartGroup = 'derived';
  assert.deepEqual(JSON.parse(JSON.stringify(c.chartLayout().map(card => card.lines[0].key))), ['dew_point', 'abs_humidity', 'mold_risk', 'aqi']);
  values.derived_enabled = false;
  c.syncDerivedGroupButton();
  assert.deepEqual(seg.children.map(b => b.attrs['data-group']), ['core', 'gases', 'pm']);
  assert.deepEqual(JSON.parse(JSON.stringify(c.selected)), ['core']);
  assert.equal(c.chartLayout(), c.CHART_LAYOUTS.core);
});

test('the device\'s zone tones become the page\'s status colours, in the page\'s units', () => {
  const { c } = groupHarness({ derived_enabled: true });
  assert.deepEqual(JSON.parse(JSON.stringify(c.derivedChartZones('aqi', AQI_ZONES))), [
    { low: null, high: 50, color: '#22c55e' },
    { low: 50, high: 75, color: '#facc15' },
    { low: 75, high: null, color: '#ef4444' },
  ]);
  c.convertChartValueByKey = (k, v) => (k === 'dew_point' ? v * 9 / 5 + 32 : v);
  const dp = c.derivedChartZones('dew_point', DP_ZONES);
  assert.equal(dp[0].high, 50);
  assert.equal(dp[1].high, 68);
  assert.equal(dp[2].color, '#f97316');
  // Anything not the device's shape is refused, never guessed.
  for (const bad of [null, {}, { bounds: [null, 1], tones: ['green', 'red'] }, { bounds: [null, null], tones: ['blue'] },
    { bounds: [null, 'x', null], tones: ['green', 'red'] }]) {
    assert.equal(c.derivedChartZones('aqi', bad), null);
  }
});

test('dew point is a temperature on the page; the other readings are not converted', () => {
  const c = vm.createContext({ Math, Number, settings: { tempUnit: 'f' } });
  vm.runInContext(formatCode + fn('isUsUnitSystem') + fn('tempToDisplay') + fn('convertChartValueByKey'), c);
  assert.equal(c.convertChartValueByKey('dew_point', 10, 'f'), 50);
  assert.equal(c.convertChartValueByKey('abs_humidity', 10, 'f'), 10);
  assert.equal(c.convertChartValueByKey('aqi', 40, 'f'), 40);
});

test('the value scale follows the device\'s derived axes', () => {
  const c = vm.createContext({ Math, Number });
  vm.runInContext(fn('valueAxisLimits'), c);
  const plain = key => JSON.parse(JSON.stringify(c.valueAxisLimits(key, '')));
  assert.deepEqual(plain('dew_point'), { pointScale: 10, floorZero: false, ceiling: null });
  assert.deepEqual(plain('abs_humidity'), { pointScale: 10, floorZero: true, ceiling: null });
  assert.deepEqual(plain('mold_risk'), { pointScale: 1, floorZero: true, ceiling: 10 });
  assert.deepEqual(plain('aqi'), { pointScale: 1, floorZero: true, ceiling: 100 });
});

test('zones are drawn inside the plot and never past it', () => {
  const c = vm.createContext({ Math, Number });
  vm.runInContext(formatCode + fn('clamp') + fn('buildChartZoneRects'), c);
  // A scale from 0 (y=100) to 100 (y=0).
  const html = c.buildChartZoneRects([
    { low: null, high: 50, color: '#a' },
    { low: 50, high: 75, color: '#b' },
    { low: 75, high: null, color: '#c' },
    { low: 200, high: null, color: '#d' },
  ], v => 100 - v);
  const rects = [...html.matchAll(/y="([\d.]+)" width="100" height="([\d.]+)" fill="([^"]+)"/g)].map(m => [m[1], m[2], m[3]]);
  assert.deepEqual(rects, [['50.00', '50.00', '#a'], ['25.00', '25.00', '#b'], ['0.00', '25.00', '#c']]);
});

function renderDerived(payload, values = { derived_enabled: true, axis_enabled: false }) {
  const grid = { innerHTML: '', querySelectorAll: () => [] };
  const svgCalls = [];
  const c = vm.createContext({
    Math, Number, String, Object, JSON, console,
    document: { getElementById: () => grid },
    settings: { tempUnit: 'c' }, chartGroup: 'derived',
    stateCache: { sensors: { dew_point: 99, abs_humidity: 99, mold_risk: 99, aqi: 99 } },
    deviceChartValues: values,
    CHART_LAYOUTS: { core: CORE },
    shouldShowChartCard: () => true, chartCardForState: card => card, chartCardWithOutdoor: card => card,
    formatChartTime: String, esc: s => String(s),
    convertChartValueByKey: (_key, value) => value, mapSeriesKeyToSensorKey: key => key,
    buildChartSvg: (rows, keys, colors, h, options) => { svgCalls.push([keys[0], options]); return '<svg></svg>'; },
    bindChartPointTooltips: () => {}, multiChartEnabled: () => true, chartValueAxisOn: () => false,
    chartFullEnabled: () => false, leaveChartFull: () => {}, chartFull: { index: null, height: 140 },
    temperatureUnitLabel: () => '\u00B0F',
    pressureLabelText: () => 'Pressure', pressureUnitLabel: () => 'hPa', pressureDigits: () => 1,
    placeChartCardTags: () => {},
    payload,
  });
  vm.runInContext(formatCode + statusCode + derivedCode + renderCode + 'renderCharts(payload);', c);
  return { html: grid.innerHTML, svgCalls };
}
function derivedPayload(zones = true) {
  const series = [['dew_point', 'C', 9.5], ['abs_humidity', 'g/m3', 8.1], ['mold_risk', 'idx', 3], ['aqi', 'idx', 42]]
    .map(([key, unit, latest]) => ({ key, unit, latest, values: [latest - 1, null, latest],
      ...(zones ? { zones: key === 'aqi' ? AQI_ZONES : DP_ZONES } : {}) }));
  return { timestamps: [1, 2, 3], series };
}

test('on, the Derived cards draw the zones, show the newest point and have no Compare', () => {
  const { html, svgCalls } = renderDerived(derivedPayload());
  assert.deepEqual(svgCalls.map(call => call[0]), ['dew_point', 'abs_humidity', 'mold_risk', 'aqi']);
  svgCalls.forEach(([, options]) => assert.equal(options.zones.length, 3));
  assert.equal(svgCalls[3][1].zones[2].color, '#ef4444');
  assert.ok(!html.includes('chart-compare-btn'));
  assert.ok(!html.includes('99'), 'the head value is the chart\'s newest point, not the live state');
  assert.ok(html.includes('42'));
  assert.ok(html.includes('\u00B0F'), 'the dew point card is in the page\'s temperature unit');
  assert.ok(html.includes('min 2 idx') && html.includes('max 3 idx'), 'mold risk min/max in whole numbers, as the device');
  assert.ok(html.includes('min 8.5') && html.includes('max 9.5'), 'dew point min/max with one decimal');
});

test('a derived chart without zones says so in red instead of drawing without them', () => {
  const { html, svgCalls } = renderDerived(derivedPayload(false));
  assert.equal(svgCalls.length, 0);
  assert.ok(html.includes('no-data chart-error'));
  assert.ok(html.includes('The device sent no colour zones for Dew Point'));
});

test('off, a core card is drawn with no zones and keeps Compare', () => {
  const grid = { innerHTML: '', querySelectorAll: () => [] };
  const svgCalls = [];
  const c = vm.createContext({
    Math, Number, String, Object, JSON, console,
    document: { getElementById: () => grid },
    settings: { tempUnit: 'c' }, chartGroup: 'core', stateCache: { sensors: {} },
    deviceChartValues: { derived_enabled: false },
    CHART_LAYOUTS: { core: CORE },
    shouldShowChartCard: () => true, chartCardForState: card => card, chartCardWithOutdoor: card => card,
    formatChartTime: String, esc: s => String(s),
    convertChartValueByKey: (_key, value) => value, mapSeriesKeyToSensorKey: key => key,
    buildChartSvg: (rows, keys, colors, h, options) => { svgCalls.push(options); return '<svg></svg>'; },
    bindChartPointTooltips: () => {}, multiChartEnabled: () => true, chartValueAxisOn: () => false,
    chartFullEnabled: () => false, leaveChartFull: () => {}, chartFull: { index: null, height: 140 },
    temperatureUnitLabel: () => '\u00B0C',
    pressureLabelText: () => 'Pressure', pressureUnitLabel: () => 'hPa', pressureDigits: () => 1,
    placeChartCardTags: () => {},
    payload: { timestamps: [1, 2, 3], series: [{ key: 'temperature', latest: 20, values: [21, 22, 20] }] },
  });
  vm.runInContext(formatCode + statusCode + derivedCode + renderCode + 'renderCharts(payload);', c);
  assert.equal(svgCalls.length, 1);
  assert.equal('zones' in svgCalls[0], false);
  assert.ok(grid.innerHTML.includes('data-keys="temperature"'));
});

// refreshCharts: a derived answer that failed is shown in red where the charts
// go; the other groups keep the author's behaviour (the error goes up).
function refreshHarness(group, failure) {
  const grid = { innerHTML: '' };
  const c = vm.createContext({
    otaUploadInFlight: false, otaAwaitingDeviceOutcome: false, otaRestartPending: false,
    chartsRefreshController: null, chartsRefreshToken: 0, chartGroup: group, chartRange: '3h',
    lastStateError: '', AbortController: class { abort() {} },
    deviceChartValues: { band_enabled: false, derived_enabled: true }, deviceChartError: '',
    deviceWeatherOn: false, deviceWeatherError: '',
    esc: String,
    syncChartPeriodBar: () => {}, syncMultiChart: () => {}, multiChartOpen: () => false,
    isLongRange: () => false,
    document: { getElementById: id => (id === 'chartGrid' ? grid : null) },
    getJson: async () => { throw failure; },
    renderCharts: () => {},
  });
  vm.runInContext("const DERIVED_CHART_GROUP = 'derived';\n" + fn('renderChartsError') + '\n' + fn('refreshCharts'), c);
  return { c, grid };
}

test('a derived chart answer that failed is shown in red; other groups are unchanged', async () => {
  const failure = new Error('Display thresholds unavailable for the derived charts');
  const derived = refreshHarness('derived', failure);
  await derived.c.refreshCharts();
  assert.equal(derived.grid.innerHTML,
    '<div class="no-data chart-error">Display thresholds unavailable for the derived charts</div>');
  const core = refreshHarness('core', failure);
  await assert.rejects(core.c.refreshCharts(), failure);
  assert.equal(core.grid.innerHTML, '');
});
