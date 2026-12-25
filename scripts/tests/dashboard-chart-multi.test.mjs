import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

// The multi-sensor chart on the Charts tab (docs/CHARTS_HISTORY.md): a
// Compare button on each chart only while the device's charts.multi_enabled
// setting is on, one chart of the chosen lines over 1h/3h/24h with one unit per
// Y axis (two at most), a third unit refused with the device's message, legend
// chips that hide a line without dropping it, and the same round axes as the
// device (MultiChartAxis::fit).
const root = new URL('../../', import.meta.url);
const source = readFileSync(new URL('src/web/WebTemplatesDashboardAp.cpp', root), 'utf8');
const script = source.match(/<script>\r?\n([\s\S]*?)<\/script>/)?.[1];
assert.ok(script);
new vm.Script(script);

function fn(name) {
  const re = new RegExp('\\n((?:async )?function ' + name + '\\([\\s\\S]*?\\n\\})\\n');
  const found = script.match(re)?.[1];
  assert.ok(found, 'missing function ' + name);
  return found;
}
function constant(name) {
  const found = script.match(new RegExp('const ' + name + ' = [\\s\\S]*?;\\n'))?.[0];
  assert.ok(found, 'missing ' + name);
  return found.replace(/^const /, 'var ');
}

const code = [
  ...['MULTI_RANGES', 'MULTI_DIVISIONS', 'MULTI_THIRD_UNIT', 'multiChart'].map(constant),
  ...['multiChartEnabled', 'multiChartSensors', 'multiSensor', 'toggleMultiLine', 'multiGasUnit',
    'openMultiChart', 'multiChartOpen', 'leaveMultiChart', 'closeMultiChart', 'syncMultiChart',
    'multiNiceStep', 'multiAxisFit', 'readMultiRows', 'multiLinePath', 'renderMultiChart',
    'refreshMultiChart', 'splitSegments'].map(fn),
].join('\n');

const LAYOUTS = {
  core: [
    { title: 'CO2', unit: 'ppm', lines: [{ key: 'co2', name: 'CO2', color: '#1', digits: 0, unit: 'ppm' }] },
    { title: 'Temperature', unit: 'C', lines: [{ key: 'temperature', name: 'Temp', color: '#2', digits: 1, unit: 'C' }] },
    { title: 'Humidity', unit: '%', lines: [{ key: 'humidity', name: 'RH', color: '#3', digits: 0, unit: '%' }] },
  ],
  gases: [
    { title: 'CO', unit: 'ppm', lines: [{ key: 'co', name: 'CO', color: '#4', digits: 1, unit: 'ppm' }] },
    { title: 'Gas', unit: 'ppm', lines: [{ key: 'optional_gas', name: 'Gas', color: '#5', digits: 1, unit: 'ppm' }] },
  ],
};

function harness({ values = { multi_enabled: true }, replies = {} } = {}) {
  const grid = { innerHTML: '', querySelectorAll: () => [] };
  const buttons = {};
  const calls = [];
  const context = vm.createContext({
    Math, Map, Set, Object, isFinite, Number, String,
    isNum: Number.isFinite, esc: String,
    deviceChartValues: values, chartsRefreshToken: 1,
    chartFullEnabled: () => false, leaveChartFull: () => {}, chartFull: { index: null, height: 140 }, 
    settings: { tempUnit: 'c' },
    gasUnit: 'ppm',
    CHART_LAYOUTS: LAYOUTS,
    shouldShowChartCard: () => true,
    temperatureUnitLabel: () => '\u00B0C', pressureUnitLabel: () => 'hPa',
    pressureLabelText: () => 'Pressure', pressureDigits: () => 1,
    formatChartTime: ts => 't' + ts,
    convertChartValueByKey: (key, v) => v,
    buildSmoothPath: seg => (seg.length ? 'M' + seg.map(p => p.x.toFixed(1) + ' ' + p.y.toFixed(1)).join(' L') : ''),
    refreshCharts: async () => calls.push(['refresh']),
    getJson: async url => { calls.push(['GET', url]); return replies[url] || { timestamps: [], series: [] }; },
    document: {
      getElementById: id => {
        if (id === 'chartGrid') return grid;
        return buttons[id] ||= { addEventListener: () => {} };
      },
    },
  });
  context.chartCardForState = card => (card.lines.some(l => l.key === 'optional_gas')
    ? { ...card, lines: card.lines.map(l => (l.key === 'optional_gas' ? { ...l, unit: context.gasUnit } : l)) }
    : card);
  vm.runInContext(code, context);
  return { context, grid, calls };
}

test('the axis is the same round axis the device fits', () => {
  const { context } = harness();
  const near = (a, b) => assert.ok(Math.abs(a - b) < 1e-9, a + ' != ' + b);
  let a = context.multiAxisFit(20.3, 23.8);
  near(a.step, 1); near(a.min, 20); assert.equal(a.decimals, 0);
  a = context.multiAxisFit(405, 1210);
  near(a.step, 500); near(a.min, 0);
  a = context.multiAxisFit(0.012, 0.031);
  near(a.step, 0.01); near(a.min, 0.01); assert.equal(a.decimals, 2);
  a = context.multiAxisFit(0.012, 0.029);
  near(a.step, 0.005); assert.equal(a.decimals, 3);
  a = context.multiAxisFit(21, 21);
  assert.ok(a.min < 21 && a.min + a.step * 4 > 21);
  a = context.multiAxisFit(-7.5, 3.2);
  assert.ok(a.min <= -7.5 && a.min + a.step * 4 >= 3.2);
  assert.equal(context.multiAxisFit(NaN, 1), null);
  assert.equal(context.multiAxisFit(0, Infinity), null);
  assert.equal(context.multiAxisFit(2, 1), null);
});

test('Compare adds the chart lines to the ones already chosen and opens the chart', () => {
  const { context, calls } = harness();
  context.openMultiChart(['co2']);
  context.openMultiChart(['temperature']);
  assert.equal(context.multiChartOpen(), true);
  assert.deepEqual([...context.multiChart.lines], ['co2', 'temperature']);
  assert.deepEqual([...context.multiChart.axes], ['ppm', '\u00B0C']);
  assert.equal(calls.filter(c => c[0] === 'refresh').length, 2);
});

test('a third unit is refused, nothing is swapped, and the lines list says why', () => {
  const { context } = harness();
  context.openMultiChart(['co2']);
  context.openMultiChart(['temperature']);
  context.openMultiChart(['humidity']);
  assert.deepEqual([...context.multiChart.lines], ['co2', 'temperature']);
  assert.equal(context.multiChart.thirdUnit, true);
  assert.equal(context.multiChart.linesOpen, true);
  assert.equal(context.MULTI_THIRD_UNIT,
    'Only two units fit, one per side. Remove the lines of one unit first.');
  // A line of a unit already on an axis still fits.
  assert.equal(context.toggleMultiLine('co'), 'added');
  // Removing the last line of a unit frees its axis.
  assert.equal(context.toggleMultiLine('temperature'), 'removed');
  assert.deepEqual([...context.multiChart.axes], ['ppm', null]);
  assert.equal(context.toggleMultiLine('humidity'), 'added');
  assert.deepEqual([...context.multiChart.axes], ['ppm', '%']);
});

test('a hidden line stays chosen and Compare on its chart shows it again', () => {
  const { context } = harness();
  context.openMultiChart(['co2']);
  context.multiChart.hidden.co2 = true;
  context.openMultiChart(['co2']);
  assert.deepEqual([...context.multiChart.lines], ['co2']);
  assert.equal(context.multiChart.hidden.co2, undefined);
});

test('a different optional gas unit starts the selection again', () => {
  const { context } = harness();
  context.openMultiChart(['optional_gas']);
  context.gasUnit = 'ppb';
  context.openMultiChart(['co2']);
  assert.deepEqual([...context.multiChart.lines], ['co2']);
});

test('switching the setting off returns to the sensor charts', () => {
  const values = { multi_enabled: true };
  const { context } = harness({ values });
  context.openMultiChart(['co2']);
  values.multi_enabled = false;
  context.syncMultiChart();
  assert.equal(context.multiChartOpen(), false);
});

test('the chart reads each group once and draws one line per visible sensor on its own axis', async () => {
  const replies = {
    '/api/charts?group=core&window=3h': {
      timestamps: [1, 2, 3],
      series: [{ key: 'co2', values: [400, 800, 1200] }, { key: 'temperature', values: [20, 21, 22] }],
    },
    '/api/charts?group=gases&window=3h': {
      timestamps: [1, 2, 3],
      series: [{ key: 'co', values: [1, 2, 3] }],
    },
  };
  const { context, grid, calls } = harness({ replies });
  context.openMultiChart(['co2']);
  context.openMultiChart(['temperature']);
  context.openMultiChart(['co']);
  await context.refreshMultiChart(1, null);
  assert.deepEqual(calls.filter(c => c[0] === 'GET').map(c => c[1]),
    ['/api/charts?group=core&window=3h', '/api/charts?group=gases&window=3h']);
  assert.equal((grid.innerHTML.match(/<path /g) || []).length, 3);
  assert.match(grid.innerHTML, /<div class="multi-units"><span>ppm<\/span><span>\u00B0C<\/span><\/div>/);
  // The ppm axis holds CO2 (400..1200) and CO (1..3): 0..2000 in steps of 500.
  assert.match(grid.innerHTML, /<span style="top:0.00%">2000<\/span>/);
  assert.match(grid.innerHTML, /<span style="top:100.00%">0<\/span>/);
  // Hidden: its line goes, its chip fades, its unit keeps the axis.
  context.multiChart.hidden.temperature = true;
  await context.refreshMultiChart(1, null);
  assert.equal((grid.innerHTML.match(/<path /g) || []).length, 2);
  assert.match(grid.innerHTML, /multi-chip off" type="button" data-multi-chip="temperature"/);
  assert.match(grid.innerHTML, /<span>\u00B0C<\/span><\/div>/);
});

test('the lines list groups every sensor under its unit and shows the third-unit message in red', async () => {
  const { context, grid } = harness();
  context.openMultiChart(['co2']);
  context.openMultiChart(['temperature']);
  context.openMultiChart(['humidity']);
  await context.refreshMultiChart(1, null);
  assert.match(grid.innerHTML, /<div class="multi-unit-title">ppm<\/div>/);
  assert.match(grid.innerHTML, /data-multi-line="co2"/);
  assert.match(grid.innerHTML, /data-multi-line="optional_gas"/);
  assert.match(grid.innerHTML, /<div class="multi-msg" role="status">Only two units fit/);
});

test('with the setting off no chart card gets a Compare button', () => {
  const card = fn('renderChartCards');
  assert.match(card, /const compareBtn = multiChartEnabled\(\)/);
  assert.match(card, /if \(multiChartEnabled\(\)\) \{/);
  const { context } = harness({ values: { multi_enabled: false } });
  assert.equal(context.multiChartEnabled(), false);
  const none = harness({ values: null });
  assert.equal(none.context.multiChartEnabled(), false);
});
