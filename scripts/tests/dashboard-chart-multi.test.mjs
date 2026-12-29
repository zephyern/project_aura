import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

// The multi-sensor chart on the Charts tab (docs/CHARTS_HISTORY.md): a
// Compare button on each chart only while the device's charts.multi_enabled
// setting is on, one chart of the chosen lines over 1h/3h/24h (and Month, Year
// and All from /api/charts/long while long-term history is on) with one unit
// per Y axis (two at most), a third unit refused with the device's message,
// legend chips that hide a line without dropping it, the outdoor temperature
// as a line while weather is on, and the same round axes as the device
// (MultiChartAxis::fit).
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
  ...['MULTI_RANGES', 'MULTI_DIVISIONS', 'MULTI_THIRD_UNIT', 'multiChart', 'MONTH_SHORT', 'LONG_RANGES',
    'OUTDOOR_TEMP_LINE', 'MULTI_LINE_COLORS'].map(constant),
  'var chartPeriods = null; var chartWindow = null;',
  ...['multiChartEnabled', 'multiChartSensors', 'multiSensor', 'toggleMultiLine', 'multiGasUnit',
    'openMultiChart', 'multiChartOpen', 'leaveMultiChart', 'closeMultiChart', 'syncMultiChart',
    'multiChartRanges', 'multiRangeLabel', 'selectMultiRange', 'multiPeriodShown', 'multiPeriodTitle',
    'stepMultiPeriod', 'readMultiLongRows', 'multiLongRows',
    'isLongRange', 'hasChartPeriods', 'windowDay', 'readLongChart', 'lineValueAt',
    'formatMonthTime', 'formatYearDay', 'formatLifetimeDay',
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

function harness({ values = { multi_enabled: true }, replies = {}, longReplies = new Map(),
                   longHistory = false, weather = false } = {}) {
  const grid = { innerHTML: '', querySelectorAll: () => [] };
  const buttons = {};
  const calls = [];
  const context = vm.createContext({
    Math, Map, Set, Object, isFinite, Number, String, Date,
    isNum: Number.isFinite, esc: String,
    deviceChartValues: values, chartsRefreshToken: 1,
    deviceLongHistoryOn: longHistory, deviceWeatherOn: weather,
    chartOutdoorOn: () => context.deviceWeatherOn === true,
    fetch: async url => {
      calls.push(['FETCH', url]);
      const reply = longReplies.get(url);
      if (!reply) return { ok: false, status: 404, json: async () => ({ success: false, error: 'No mock for ' + url }) };
      return { ok: reply.http === undefined, status: reply.http || 200, json: async () => reply.body || reply };
    },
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
        return buttons[id] ||= {
          listeners: [], addEventListener(type, f) { this.listeners.push(f); },
          click() { this.listeners.forEach(f => f()); },
        };
      },
    },
  });
  context.chartCardForState = card => (card.lines.some(l => l.key === 'optional_gas')
    ? { ...card, lines: card.lines.map(l => (l.key === 'optional_gas' ? { ...l, unit: context.gasUnit } : l)) }
    : card);
  vm.runInContext(code, context);
  return { context, grid, calls, buttons };
}

// Window 0 on Dec 28, 2026 is Nov 29 - Dec 28; -1 is Oct 30 - Nov 28.
const MONTH_DAYS = { 0: [20261129, 20261228], '-1': [20261030, 20261128], '-2': [20260930, 20261029] };
// Three three-hour slots; the band and the slots' min and max reach far past
// the means, so an axis fitted to them would differ from one fitted to the lines.
const longAnswer = (key, mean, period = 0, range = 'month') => ({
  success: true, status: 'ok', range, metric: key, period, oldest: -2, latest: 0,
  first_day: MONTH_DAYS[period][0], last_day: MONTH_DAYS[period][1],
  line: { start: 1000, slot_seconds: 10800, mean, min: mean.map(v => (v === null ? null : v - 900)),
          max: mean.map(v => (v === null ? null : v + 9000)) },
  band: { start: 1000, slot_seconds: 86400, min: [-5000, null], max: [50000, null],
          span_start: [1000, null], span_end: [91000, null] },
});
const longUrl = (key, period = 'latest', range = 'month') =>
  '/api/charts/long?range=' + range + '&metric=' + key + '&period=' + period;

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

test('Month, Year and All are offered only while long-term history is on, and leaving falls back to 3h', async () => {
  const h = harness();
  h.context.openMultiChart(['co2']);
  await h.context.refreshMultiChart(1, null);
  assert.deepEqual([...h.grid.innerHTML.matchAll(/data-multi-range="([^"]+)">([^<]+)</g)].map(m => m[1] + ':' + m[2]),
    ['1h:1h', '3h:3h', '24h:24h']);
  h.context.deviceLongHistoryOn = true;
  await h.context.refreshMultiChart(1, null);
  assert.deepEqual([...h.grid.innerHTML.matchAll(/data-multi-range="([^"]+)">([^<]+)</g)].map(m => m[1] + ':' + m[2]),
    ['1h:1h', '3h:3h', '24h:24h', 'month:Month', 'year:Year', 'lifetime:All']);
  h.context.selectMultiRange('year', false);
  h.context.deviceLongHistoryOn = false;
  h.context.syncMultiChart();
  assert.equal(h.context.multiChart.range, '3h');
});

test('a Month window reads each line once from /api/charts/long and fits the axes to the lines only', async () => {
  const longReplies = new Map([
    [longUrl('co2'), longAnswer('co2', [400, null, 1200])],
    [longUrl('co'), longAnswer('co', [1, 2, 3])],
    [longUrl('temperature'), longAnswer('temperature', [20.3, 21, 23.8])],
  ]);
  const h = harness({ longHistory: true, longReplies });
  h.context.openMultiChart(['co2']);
  h.context.openMultiChart(['co']);
  h.context.openMultiChart(['temperature']);
  h.context.selectMultiRange('month', false);
  await h.context.refreshMultiChart(1, null);
  assert.deepEqual(h.calls.filter(c => c[0] === 'FETCH').map(c => c[1]),
    [longUrl('co2'), longUrl('co'), longUrl('temperature')]);
  assert.equal(h.calls.filter(c => c[0] === 'GET').length, 0);
  // CO2 has a gap, so it draws two pieces; CO and temperature one each. No band.
  assert.equal((h.grid.innerHTML.match(/<path /g) || []).length, 4);
  assert.doesNotMatch(h.grid.innerHTML, /chart-band/);
  // ppm: 1..1200 from the lines -> 0..2000; the slots' max (10200) and the band are ignored.
  assert.match(h.grid.innerHTML, /<span style="top:0.00%">2000<\/span>/);
  // Temperature 20.3..23.8 -> 20..24 in steps of 1.
  assert.match(h.grid.innerHTML, /<span style="top:0.00%">24<\/span>/);
  assert.match(h.grid.innerHTML, /<span style="top:100.00%">20<\/span>/);
  assert.match(h.grid.innerHTML, /id="multiPeriodTitle">Nov 29 \u2013 Dec 28</);
  assert.match(h.grid.innerHTML, /chart-period-btn" id="multiPeriodPrev"/);
  assert.match(h.grid.innerHTML, /chart-period-btn is-hidden" id="multiPeriodNext"/);
  // The same hour reads nothing again; the sensor charts' window is untouched.
  await h.context.refreshMultiChart(1, null);
  assert.equal(h.calls.filter(c => c[0] === 'FETCH').length, 3);
  assert.equal(h.context.chartPeriods, null);
  assert.equal(h.context.chartWindow, null);
  // A new hour reads every line again.
  h.context.multiChart.longCache.hour = -1;
  await h.context.refreshMultiChart(1, null);
  assert.equal(h.calls.filter(c => c[0] === 'FETCH').length, 6);
});

test('the arrows step a whole window between the oldest one and the one ending today', async () => {
  const longReplies = new Map([
    [longUrl('co2'), longAnswer('co2', [400, 500, 600])],
    [longUrl('co2', '-1'), longAnswer('co2', [410, 510, 610], -1)],
    [longUrl('co2', '-2'), longAnswer('co2', [420, 520, 620], -2)],
  ]);
  const h = harness({ longHistory: true, longReplies });
  h.context.openMultiChart(['co2']);
  h.context.selectMultiRange('month', false);
  await h.context.refreshMultiChart(1, null);
  h.context.stepMultiPeriod(1);
  assert.equal(h.context.multiChart.period, null); // never past the window ending today
  h.buttons.multiPeriodPrev.click();
  assert.equal(h.context.multiChart.period, -1);
  await h.context.refreshMultiChart(1, null);
  assert.equal(h.calls.filter(c => c[0] === 'FETCH').at(-1)[1], longUrl('co2', '-1'));
  assert.match(h.grid.innerHTML, /id="multiPeriodTitle">Oct 30 \u2013 Nov 28</);
  assert.match(h.grid.innerHTML, /chart-period-btn" id="multiPeriodNext"/);
  h.context.stepMultiPeriod(-1);
  h.context.stepMultiPeriod(-1);
  assert.equal(h.context.multiChart.period, -2);
  await h.context.refreshMultiChart(1, null);
  assert.match(h.grid.innerHTML, /chart-period-btn is-hidden" id="multiPeriodPrev"/);
  // Another range starts on its current window; All has no period row.
  h.context.selectMultiRange('lifetime', false);
  assert.equal(h.context.multiChart.period, null);
  longReplies.set(longUrl('co2', 'latest', 'lifetime'), longAnswer('co2', [400, 500, 600], 0, 'lifetime'));
  await h.context.refreshMultiChart(1, null);
  assert.doesNotMatch(h.grid.innerHTML, /multiPeriodTitle/);
  assert.equal((h.grid.innerHTML.match(/<path /g) || []).length, 1);
});

test('the device messages show in red in the chart, and busy keeps the window on show', async () => {
  for (const [status, error] of [['off', 'History off'], ['no_card', 'No SD card'], ['clock_not_set', 'Clock not set']]) {
    const longReplies = new Map([[longUrl('co2'), { http: 503, body: { success: false, status, error } }]]);
    const h = harness({ longHistory: true, longReplies });
    h.context.openMultiChart(['co2']);
    h.context.selectMultiRange('month', false);
    await h.context.refreshMultiChart(1, null);
    assert.match(h.grid.innerHTML, new RegExp('<div class="no-data chart-error">' + error + '</div>'));
    // The buttons stay, so the chart can be left or another range picked.
    assert.match(h.grid.innerHTML, /id="multiBackBtn"/);
    assert.match(h.grid.innerHTML, /id="multiPeriodTitle">Month</);
  }
  const longReplies = new Map([[longUrl('co2'), longAnswer('co2', [400, 500, 600])]]);
  const h = harness({ longHistory: true, longReplies });
  h.context.openMultiChart(['co2']);
  h.context.selectMultiRange('month', false);
  await h.context.refreshMultiChart(1, null);
  h.context.multiChart.longCache.hour = -1;
  longReplies.set(longUrl('co2'), { http: 503, body: { success: false, status: 'busy', error: 'busy' } });
  await h.context.refreshMultiChart(1, null);
  assert.doesNotMatch(h.grid.innerHTML, /chart-error/);
  assert.equal((h.grid.innerHTML.match(/<path /g) || []).length, 1);
  assert.equal(h.context.multiChart.longCache.hour, -1); // read again next time
});

test('weather on: the outdoor temperature is a line on the temperature axis, for every range', async () => {
  const off = harness();
  assert.equal(off.context.multiSensor('outdoor_temp'), null);
  const longReplies = new Map([
    [longUrl('temperature'), longAnswer('temperature', [20, 21, 22])],
    [longUrl('outdoor_temp'), longAnswer('outdoor_temp', [-4, -2, 1])],
  ]);
  const replies = { '/api/charts?group=core&window=3h': {
    timestamps: [1, 2, 3],
    series: [{ key: 'temperature', values: [20, 21, 22] }, { key: 'outdoor_temp', values: [-4, -2, 1] }],
  } };
  const h = harness({ weather: true, longHistory: true, longReplies, replies });
  const outdoor = h.context.multiSensor('outdoor_temp');
  assert.deepEqual([outdoor.name, outdoor.color, outdoor.unit, outdoor.group], ['Outdoor', '#00e5ff', '\u00B0C', 'core']);
  h.context.openMultiChart(['temperature']);
  h.context.multiChart.linesOpen = true;
  await h.context.refreshMultiChart(1, null);
  assert.match(h.grid.innerHTML, /data-multi-line="temperature"><span>Temp<\/span>[\s\S]*data-multi-line="outdoor_temp"><span>Outdoor<\/span><span>\u00B0C<\/span>/);
  assert.equal(h.context.toggleMultiLine('outdoor_temp'), 'added');
  assert.deepEqual([...h.context.multiChart.axes], ['\u00B0C', null]);
  await h.context.refreshMultiChart(1, null);
  assert.equal((h.grid.innerHTML.match(/<path /g) || []).length, 2);
  assert.match(h.grid.innerHTML, /stroke="#00e5ff"/);
  h.context.selectMultiRange('month', false);
  await h.context.refreshMultiChart(1, null);
  assert.deepEqual(h.calls.filter(c => c[0] === 'FETCH').map(c => c[1]), [longUrl('temperature'), longUrl('outdoor_temp')]);
  assert.equal((h.grid.innerHTML.match(/<path /g) || []).length, 2);
  // One axis for both: -4..22 -> -10..30.
  assert.match(h.grid.innerHTML, /<span style="top:0.00%">30<\/span>/);
  assert.match(h.grid.innerHTML, /<span style="top:100.00%">-10<\/span>/);
  // Weather off: the outdoor line goes.
  h.context.deviceWeatherOn = false;
  h.context.syncMultiChart();
  assert.deepEqual([...h.context.multiChart.lines], ['temperature']);
});

test('each line has the device multi-chart colour (MultiChartPalette.h), so any two lines are told apart', () => {
  const header = readFileSync(new URL('src/ui/MultiChartPalette.h', root), 'utf8');
  const outdoor = header.match(/kOutdoorTemperature = 0x([0-9A-Fa-f]{6});/)[1];
  const block = header.match(/kColours\[\] = \{([\s\S]*?)\};/)[1];
  const device = [...block.matchAll(/(?:0x([0-9A-Fa-f]{6})|kOutdoorTemperature),/g)]
    .map(m => '#' + (m[1] || outdoor).toLowerCase());
  // ChartsHistory::Metric order.
  const keys = ['co2', 'temperature', 'humidity', 'pressure', 'co', 'voc', 'nox', 'hcho', 'pm05',
    'pm1', 'pm25', 'pm4', 'pm10', 'optional_gas', 'outdoor_temp'];
  const colors = vm.runInNewContext(constant('MULTI_LINE_COLORS') + '; MULTI_LINE_COLORS');
  assert.deepEqual(Object.keys(colors), keys);
  assert.deepEqual(keys.map(k => colors[k]), device);
  // Every key the page charts has one (the real layouts, not the harness's).
  for (const m of source.matchAll(/\{ key:'([a-z0-9_]+)', name:/g)) {
    if (['dew_point', 'abs_humidity', 'mold_risk', 'aqi'].includes(m[1])) continue; // derived: not on this chart
    assert.ok(colors[m[1]], 'no multi-chart colour for ' + m[1]);
  }
  // The harness's chart colours are not used: CO2 is drawn in the palette's colour.
  const h = harness();
  assert.equal(h.context.multiSensor('co2').color, '#9999ff');
});
