import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

// The full-screen chart on the web (charts.fullscreen_enabled;
// docs/CHARTS_HISTORY.md "Full-screen chart"): off, no arrow and the cards
// as before; on, an arrow per card grows that chart to the window under the
// range buttons and puts the page back.
const source = readFileSync(new URL('../../src/web/WebTemplatesDashboardAp.cpp', import.meta.url), 'utf8');
const script = source.match(/<script>\r?\n([\s\S]*?)<\/script>/)?.[1];
assert.ok(script);
new vm.Script(script);
function range(start, end) {
  const a = script.indexOf(start), b = script.indexOf(end, a);
  assert.ok(a >= 0 && b > a, 'missing ' + start);
  return script.slice(a, b);
}
const fullCode = range('const chartFull = {', 'function multiNiceStep(').replace('const chartFull =', 'var chartFull =')
  .replace('let chartFullLast =', 'var chartFullLast =');
const renderCode = range('function renderChartCards(', 'function renderEvents(');
// The derived readings' layout and helpers renderChartCards uses.
const derivedCode = range('const DERIVED_CHART_GROUP =', '// ── Value scale');
const formatCode = range('function isNum(', 'function formatBytes(');

const LAYOUT = [
  { title: 'CO2', unit: 'ppm', lines: [{ key: 'co2', name: 'CO2', color: '#1', digits: 0, unit: 'ppm' }] },
  { title: 'Humidity', unit: '%', lines: [{ key: 'humidity', name: 'RH', color: '#3', digits: 0, unit: '%' }] },
];

function harness(values) {
  const tabClasses = new Set();
  const buttons = [];
  const heights = [];
  const grid = {
    innerHTML: '',
    querySelectorAll: sel => (sel === '.chart-full-btn' ? buttons : []),
    querySelector: sel => (sel === '.chart-full-card .chart-svg-wrap' && grid.innerHTML.includes('chart-full-card')
      ? { getBoundingClientRect: () => ({ top: 150 }) } : null),
  };
  const listeners = {};
  const context = vm.createContext({
    Math, Number, String, Object, JSON, console,
    deviceChartValues: values,
    window: { innerHeight: 900, scrollTo: () => { context.scrolled = true; } },
    document: {
      getElementById: id => (id === 'tab-charts' ? { classList: { toggle: (c, on) => (on ? tabClasses.add(c) : tabClasses.delete(c)) } } : grid),
      addEventListener: (type, cb) => { listeners[type] = cb; },
    },
    settings: { tempUnit: 'c' }, chartGroup: 'core', stateCache: { sensors: {} },
    CHART_LAYOUTS: { core: LAYOUT },
    shouldShowChartCard: () => true, chartCardForState: card => card, chartCardWithOutdoor: card => card,
    esc: String, convertChartValueByKey: (_k, v) => v, mapSeriesKeyToSensorKey: k => k,
    temperatureUnitLabel: () => 'C', pressureLabelText: () => 'Pressure', pressureUnitLabel: () => 'hPa', pressureDigits: () => 1,
    buildChartSvg: (rows, keys, colors, height) => { heights.push([keys[0], height]); return '<svg></svg>'; },
    bindChartPointTooltips: () => {}, multiChartEnabled: () => false, chartValueAxisOn: () => false,
    multiChart: { open: false },
  });
  vm.runInContext(formatCode + derivedCode + fullCode + renderCode, context);
  // Each render makes fresh buttons; a click runs the listener added to it.
  const origInner = Object.getOwnPropertyDescriptor(grid, 'innerHTML');
  Object.defineProperty(grid, 'innerHTML', {
    get: () => origInner.value,
    set: v => {
      origInner.value = v;
      buttons.length = 0;
      for (const m of v.matchAll(/class="chart-full-btn" type="button" data-index="(\d+)"/g)) {
        const btn = { index: m[1], getAttribute: () => m[1], addEventListener: (_t, cb) => { btn.click = cb; } };
        buttons.push(btn);
      }
    },
  });
  const rows = [{ co2: 400, humidity: 40 }, { co2: 500, humidity: 45 }];
  const render = () => { heights.length = 0; context.renderChartCards(grid, rows, {}, {}); };
  return { context, grid, buttons, heights, tabClasses, render };
}

test('off, the cards have no arrow and keep their height', () => {
  const h = harness({ fullscreen_enabled: false });
  h.render();
  assert.doesNotMatch(h.grid.innerHTML, /chart-full/);
  assert.deepEqual(h.heights, [['co2', 140], ['humidity', 140]]);
});

test('on, the arrow grows its chart to the window and the second tap puts the page back', () => {
  const h = harness({ fullscreen_enabled: true });
  h.render();
  assert.equal(h.buttons.length, 2);
  assert.match(h.grid.innerHTML, /aria-label="Full screen"/);
  h.buttons[1].click();
  // 900 px window, the plot starts 150 px down, 48 px kept for its time labels.
  assert.deepEqual(h.heights.at(-1), ['humidity', 702]);
  assert.ok(h.heights.some(([k, height]) => k === 'co2' && height === 140));
  assert.match(h.grid.innerHTML, /chart-box chart-full-card/);
  assert.match(h.grid.innerHTML, /chart-svg-wrap" style="height:702px"/);
  assert.match(h.grid.innerHTML, /aria-label="Leave full screen"/);
  assert.ok(h.tabClasses.has('chart-full'));
  assert.equal(h.context.scrolled, true);
  // Drawn again (a refresh) it stays full.
  h.render();
  assert.deepEqual(h.heights.at(-1), ['humidity', 702]);
  h.heights.length = 0;
  h.buttons[1].click();
  assert.doesNotMatch(h.grid.innerHTML, /chart-full-card/);
  assert.equal(h.tabClasses.has('chart-full'), false);
  assert.deepEqual(h.heights, [['co2', 140], ['humidity', 140]]);
});

test('turning the switch off, Compare and leaving end full screen', () => {
  const h = harness({ fullscreen_enabled: true });
  h.render();
  h.buttons[0].click();
  assert.ok(h.tabClasses.has('chart-full'));
  h.context.deviceChartValues = { fullscreen_enabled: false };
  h.context.syncChartFull();
  assert.equal(h.tabClasses.has('chart-full'), false);
  assert.equal(h.context.chartFull.index, null);

  h.context.deviceChartValues = { fullscreen_enabled: true };
  h.render();
  h.buttons[0].click();
  h.context.leaveChartFull();
  assert.equal(h.context.chartFull.index, null);
  assert.equal(h.tabClasses.has('chart-full'), false);
});

test('with the value scale on, the labels stretch with the full chart', () => {
  assert.match(source, /<div class="chart-axis"\$\{wrapStyle\}>\$\{labels\}<\/div>/);
});

test('a short window keeps the normal height', () => {
  const h = harness({ fullscreen_enabled: true });
  h.context.window.innerHeight = 250;
  h.render();
  h.buttons[0].click();
  assert.deepEqual(h.heights.at(-1), ['humidity', 140]);
  assert.match(h.grid.innerHTML, /chart-full-card/);
});

test('full screen hides every button but the arrow, as on the device', () => {
  assert.match(source, /#tab-charts\.chart-full #crangeSeg, #tab-charts\.chart-full #cgroupSeg, #tab-charts\.chart-full \.chart-compare-btn \{ display: none; \}/);
  assert.match(source, /#tab-charts\.chart-full \.chart-period-btn \{ visibility: hidden; \}/);
  assert.match(source, /#tab-charts\.chart-full \.chart-box:not\(\.chart-full-card\) \{ display: none; \}/);
});

test('the page wires Escape, resize, the tab change and Compare to it', () => {
  assert.match(script, /if \(tab !== activeTab\) leaveChartFull\(\);/);
  assert.match(script, /event\.key === 'Escape' && chartFull\.index !== null/);
  assert.match(script, /window\.addEventListener\('resize', \(\) => \{\n  if \(chartFull\.index !== null/);
  assert.match(range('function openMultiChart(', 'function multiChartOpen('), /leaveChartFull\(\);/);
  assert.match(range('function leaveMultiChart(', 'function closeMultiChart('), /leaveChartFull\(\);/);
  assert.match(range('function renderChartSettings(', 'async function loadChartSettings('), /syncChartFull\(\);/);
});
