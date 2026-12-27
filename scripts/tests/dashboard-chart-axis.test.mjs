import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

// The value scale on the web charts (charts.axis_enabled;
// docs/CHARTS_HISTORY.md "Value axis"): the device's fit and tag placement in
// JavaScript, checked against the device's own test values
// (test/test_chart_value_axis), and the cards drawn with and without it.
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
const axisCode = range('const VALUE_AXIS_FLAT_STEPS =', 'function bindChartPointTooltips(');
const formatCode = range('function isNum(', 'function formatBytes(');
const multiFit = 'const MULTI_DIVISIONS = 4;\n' + fn('multiNiceStep') + '\n' + fn('multiAxisFit');

function ctx(extra = {}) {
  const c = vm.createContext({ Math, Number, String, Object, JSON, console, deviceChartValues: null, ...extra });
  vm.runInContext(formatCode + multiFit + '\n' + axisCode, c);
  return c;
}
const plain = v => JSON.parse(JSON.stringify(v));
const near = (a, b) => assert.ok(Math.abs(a - b) < 1e-6, a + ' != ' + b);
const lim = (pointScale, more = {}) => ({ pointScale, floorZero: false, ceiling: null, ...more });

test('the switch follows the device setting', () => {
  assert.equal(ctx().chartValueAxisOn(), false);
  assert.equal(ctx({ deviceChartValues: { axis_enabled: false } }).chartValueAxisOn(), false);
  assert.equal(ctx({ deviceChartValues: { axis_enabled: true } }).chartValueAxisOn(), true);
});

test('the fit matches the device: round steps, flat lines, floors and the ceiling', () => {
  const c = ctx();
  let a = c.valueAxisFit(19.7, 22.3, lim(10));
  near(a.min, 19); near(a.step, 1);
  a = c.valueAxisFit(405, 1210, lim(1, { floorZero: true }));
  near(a.min, 0); near(a.step, 500);
  a = c.valueAxisFit(21, 21, lim(10));
  near(a.min, 20.8); near(a.step, 0.1); assert.equal(a.decimals, 1);
  a = c.valueAxisFit(420, 420, lim(1));
  near(a.min, 418); near(a.step, 1);
  a = c.valueAxisFit(29.91, 29.91, lim(100));
  near(a.min, 29.89); assert.equal(a.decimals, 2);
  a = c.valueAxisFit(2, 3, lim(1));
  near(a.min, 1);
  a = c.valueAxisFit(1, 4, lim(1, { floorZero: true }));
  near(a.min, 1); near(a.step, 1);
  a = c.valueAxisFit(0, 0.3, lim(10, { floorZero: true }));
  near(a.min, 0); near(a.min + a.step * 4, 0.4);
  a = c.valueAxisFit(0, 0, lim(1, { floorZero: true }));
  near(a.min, 0); near(a.min + a.step * 4, 4);
  const rh = lim(10, { floorZero: true, ceiling: 100 });
  a = c.valueAxisFit(42, 98, rh);
  near(a.min + a.step * 4, 100); assert.ok(a.min <= 42);
  a = c.valueAxisFit(96, 100, rh);
  near(a.min, 96); near(a.min + a.step * 4, 100);
  a = c.valueAxisFit(100, 100, rh);
  near(a.min, 99.6);
  // The device's axis-fits-the-data-alone values.
  near(c.valueAxisFit(19.9, 22.4, lim(10)).min, 19);
  near(c.valueAxisFit(19.7, 23.3, lim(10)).min, 18);
  assert.equal(c.valueAxisFit(NaN, 1, lim(1)), null);
  assert.equal(c.valueAxisFit(2, 1, lim(1)), null);
  assert.equal(c.valueAxisFit(1, 2, lim(0)), null);
});

test('each chart uses the device limits and the labels carry the unit', () => {
  const c = ctx();
  assert.deepEqual(plain(c.valueAxisLimits('humidity', '%')), { pointScale: 10, floorZero: true, ceiling: 100 });
  assert.equal(c.valueAxisLimits('pressure', 'inHg').pointScale, 100);
  assert.equal(c.valueAxisLimits('pressure', 'hPa').pointScale, 10);
  assert.equal(c.valueAxisLimits('optional_gas', 'ppb').pointScale, 1);
  assert.equal(c.valueAxisLimits('optional_gas', '%Vol').pointScale, 10);
  assert.equal(c.valueAxisLimits('optional_gas', 'ppm').pointScale, 100);
  assert.equal(c.valueAxisLimits('co2', 'ppm').floorZero, false);
  assert.equal(c.valueAxisLimits('pm25', 'ug').pointScale, 10);
  assert.equal(c.valueAxisLimits('outdoor_temp', 'C').pointScale, 10);
  assert.deepEqual([...c.valueAxisLabels({ min: 19, step: 1, decimals: 0 }, '\u00B0C')],
    ['23\u00B0C', '22\u00B0C', '21\u00B0C', '20\u00B0C', '19\u00B0C']);
  assert.deepEqual([...c.valueAxisLabels({ min: -0.2, step: 0.1, decimals: 1 }, '')], ['0.2', '0.1', '0.0', '-0.1', '-0.2']);
});

const W = 718, H = 172, TW = 110, TH = 22;
const AREA = { x: 0, y: 0, w: W, h: H };
const rect = (p, t) => ({ x: p.x, y: p.y, w: t.w, h: t.h });

test('tags sit next to their points like on the device', () => {
  const c = ctx();
  const tags = [
    { kind: 'max', anchor: { x: 360, y: 40 }, w: TW, h: TH },
    { kind: 'min', anchor: { x: 150, y: 130 }, w: TW, h: TH },
    { kind: 'now', anchor: { x: 717, y: 90 }, w: TW, h: TH },
  ];
  assert.deepEqual(plain(c.placeChartTags(tags, AREA, [])), [
    { x: 360 - TW / 2, y: 40 - 8 - TH }, { x: 150 - TW / 2, y: 130 + 8 }, { x: 717 - 8 - TW, y: 90 - 8 - TH },
  ]);
  // At the edges they slide inside.
  const edge = c.placeChartTags([
    { kind: 'max', anchor: { x: 0, y: 60 }, w: TW, h: TH },
    { kind: 'min', anchor: { x: W - 1, y: 100 }, w: TW, h: TH },
  ], AREA, []);
  assert.deepEqual(plain(edge), [{ x: 0, y: 60 - 8 - TH }, { x: W - TW, y: 108 }]);
});

test('tags never overlap each other, any dot or a line, and stay inside', () => {
  const c = ctx();
  for (let step = 0; step < 40; ++step) {
    const x = (step * 37) % W, y = (step * 53) % H;
    const tags = [
      { kind: 'max', anchor: { x, y } }, { kind: 'min', anchor: { x, y: (y + 9) % H } },
      { kind: 'now', anchor: { x: W - 1, y } }, { kind: 'max', anchor: { x: x + 3, y } },
      { kind: 'min', anchor: { x, y: (y + 4) % H } }, { kind: 'now', anchor: { x: W - 1, y: (y + 5) % H } },
    ].map(t => ({ ...t, w: TW, h: TH }));
    const out = c.placeChartTags(tags, AREA, []);
    assert.ok(out);
    out.forEach((p, i) => {
      assert.ok(p.x >= 0 && p.y >= 0 && p.x + TW <= W && p.y + TH <= H);
      out.forEach((q, j) => { if (i !== j) assert.equal(c.chartTagOverlaps(rect(p, tags[i]), rect(q, tags[j]), 4), false); });
    });
  }
  // A line straight through where MAX would go pushes it elsewhere.
  const line = Array.from({ length: 50 }, (_, i) => ({ x: i * 15, y: 20 }));
  line[24] = { x: 360, y: 40 };
  const out = c.placeChartTags([{ kind: 'max', anchor: { x: 360, y: 40 }, w: TW, h: TH }], AREA, [line]);
  assert.equal(c.chartTagCrossesLine(rect(out[0], { w: TW, h: TH }), line), false);
  // A tag larger than the area is refused.
  assert.equal(c.placeChartTags([{ kind: 'max', anchor: { x: 1, y: 1 }, w: W + 1, h: TH }], AREA, []), null);
});

test('extremes skip gaps and the first of equal highs or lows wins', () => {
  const c = ctx();
  assert.deepEqual(plain(c.chartLineExtremes([null, 20.5, 23, null, 19, 23, 19.8, null])), { max: 2, min: 4, last: 6 });
  assert.equal(c.chartLineExtremes([null, null]), null);
});

// The cards.
const renderCode = range('function renderCharts(', 'function renderEvents(');
// The derived readings' layout and helpers renderChartCards uses.
const derivedCode = range('const DERIVED_CHART_GROUP =', '// ── Value scale');
const CARD = { title: 'Temperature', unit: '\u00B0C', lines: [{ key: 'temperature', name: 'Temp', color: '#f59e0b', digits: 1, unit: '\u00B0C' }] };
function render(axisOn) {
  const grid = { innerHTML: '', querySelectorAll: () => [] };
  const svgCalls = [];
  const c = ctx({
    document: { getElementById: () => grid },
    settings: { tempUnit: 'c' }, chartGroup: 'core', stateCache: { sensors: {} },
    deviceChartValues: { axis_enabled: axisOn },
    CHART_LAYOUTS: { core: [CARD] },
    shouldShowChartCard: () => true, chartCardForState: card => card, chartCardWithOutdoor: card => card,
    formatChartTime: String, esc: s => String(s).replace(/"/g, '&quot;'),
    convertChartValueByKey: (_key, value) => value, mapSeriesKeyToSensorKey: key => key,
    buildChartSvg: (rows, keys, colors, h, options) => {
      svgCalls.push(options);
      if (options.valueAxis) {
        options.valueAxis.fitted = { min: 19, step: 1, decimals: 0 };
        options.valueAxis.lines.push([[0, 50], [50, 10], [100, 80]]);
      }
      return '<svg></svg>';
    },
    bindChartPointTooltips: () => {}, multiChartEnabled: () => false,
    chartFullEnabled: () => false, leaveChartFull: () => {}, chartFull: { index: null, height: 140 }, 
    temperatureUnitLabel: () => '\u00B0C',
    pressureLabelText: () => 'Pressure', pressureUnitLabel: () => 'hPa', pressureDigits: () => 1,
    payload: { timestamps: [1, 2, 3], series: [{ key: 'temperature', latest: 20.2, values: [21, 22.6, 20.2] }] },
  });
  c.placeChartCardTags = () => { c.placed = true; };
  vm.runInContext(derivedCode + renderCode + 'renderCharts(payload);', c);
  return { html: grid.innerHTML, svgCalls, c };
}

test('off, the card is the original one', () => {
  const { html, svgCalls } = render(false);
  assert.equal(svgCalls[0].valueAxis, undefined);
  assert.doesNotMatch(html, /chart-axis|chart-tag/);
  assert.match(html, /<span>min 20.2 \u00B0C<\/span>/);
});

test('on, the card gets the labels, the tags on their points and no min/max row', () => {
  const { html, svgCalls } = render(true);
  assert.deepEqual(plain(svgCalls[0].valueAxis.limits), { pointScale: 10, floorZero: false, ceiling: null });
  assert.match(html, /<div class="chart-axis"><span style="top:0.00%">23\u00B0C<\/span>.*<span style="top:100.00%">19\u00B0C<\/span><\/div>/s);
  assert.match(html, /data-kind="max" data-line="0" data-index="1" style="color:#f59e0b">MAX 22.6</);
  assert.match(html, /data-kind="min" data-line="0" data-index="2" style="color:#f59e0b">MIN 20.2</);
  assert.match(html, /data-kind="now" data-line="0" data-index="2" style="color:#f59e0b">NOW 20.2</);
  assert.match(html, /chart-tag-dot" style="left:50%;top:10%;background:#f59e0b"/);
  assert.doesNotMatch(html, /chart-minmax/);
  assert.match(html, /data-tag-lines="\[\{&quot;points&quot;:\[\[0,50\],\[50,10\],\[100,80\]\]\}\]"/);
});

test('buildChartSvg takes the fitted axis as its scale, and refuses in red what cannot be fitted', () => {
  const c = ctx({ clamp: (v, a, b) => Math.max(a, Math.min(b, v)), esc: String });
  vm.runInContext(fn('splitSegments') + '\n' + fn('buildSmoothPath') + '\n' + fn('buildChartSvg'), c);
  const rows = [{ t: 19.7 }, { t: 22.3 }];
  const valueAxis = { limits: { pointScale: 10, floorZero: false, ceiling: null }, fitted: null, lines: [] };
  c.buildChartSvg(rows, ['t'], ['#fff'], 140, { valueAxis });
  near(valueAxis.fitted.min, 19);
  // 19.7 on a 19..23 axis is 82.5 % down; 22.3 is 17.5 % down.
  assert.deepEqual(plain(valueAxis.lines), [[[0, 82.5], [100, 17.5]]]);
  const bad = { limits: { pointScale: 0, floorZero: false, ceiling: null }, fitted: null, lines: [] };
  assert.equal(c.buildChartSvg(rows, ['t'], ['#fff'], 140, { valueAxis: bad }),
    '<div class="no-data chart-error">The value scale cannot be fitted to these readings</div>');
});
