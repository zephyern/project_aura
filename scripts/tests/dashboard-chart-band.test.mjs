import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

// The faded min/max band on the Charts tab (docs/CHARTS_HISTORY.md): drawn only
// when the device's charts.band_enabled setting is on.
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

const svgCode = ['clamp', 'splitSegments', 'buildSmoothPath', 'buildChartSvg', 'buildChartBandPaths']
  .map(fn).join('\n');

function svgContext() {
  const context = vm.createContext({
    isNum: Number.isFinite,
    esc: String,
    fmtValForKey: (k, v, d) => v.toFixed(d),
    Math,
  });
  vm.runInContext(svgCode, context);
  return context;
}

const rows = (values, lows, highs) => values.map((v, i) => ({
  _time: String(i), co2: v, co2__min: lows[i], co2__max: highs[i],
}));

test('band off draws no band and ignores any lows and highs', () => {
  const c = svgContext();
  const plain = c.buildChartSvg(rows([500, 510, 520], [null, null, null], [null, null, null]),
    ['co2'], ['#10b981'], 140, {});
  const withRanges = c.buildChartSvg(rows([500, 510, 520], [400, 400, 400], [900, 900, 900]),
    ['co2'], ['#10b981'], 140, {});
  assert.doesNotMatch(plain, /chart-band/);
  // Same shape: the uid differs, everything else is identical.
  const strip = s => s.replace(/g[a-z0-9]{1,7}0/g, 'gX0');
  assert.equal(strip(withRanges), strip(plain));
});

test('band on draws one shape per run of ranges and the scale grows to fit it', () => {
  const c = svgContext();
  const svg = c.buildChartSvg(rows([500, 510, 520, 530, 540], [450, 460, null, 480, 490], [700, 710, null, 730, 740]),
    ['co2'], ['#10b981'], 140, { band: true, bandScale: 'widens' });
  const shapes = svg.match(/class="chart-band"/g) || [];
  assert.equal(shapes.length, 2, 'the interval without a range splits the band');
  assert.match(svg, /fill="#10b981" fill-opacity="0.4"/);
  // The top edge of the first shape is the highest high (700/710): above the line.
  const first = svg.match(/class="chart-band" d="M 0.00 ([\d.]+)/);
  assert.ok(first);
  const lineTop = svg.match(/<path d="M 0.00 ([\d.]+)/);
  assert.ok(lineTop);
  assert.ok(Number(first[1]) < Number(lineTop[1]), 'band high sits above the line');
});

test('a single interval with a range is too short to draw', () => {
  const c = svgContext();
  const svg = c.buildChartSvg(rows([500, 510, 520], [null, 460, null], [null, 700, null]),
    ['co2'], ['#10b981'], 140, { band: true, bandScale: 'widens' });
  assert.doesNotMatch(svg, /chart-band/);
});

// refreshCharts: needs the device's chart settings; asks for min/max only with the band on.
test('the band breaks where the line breaks', () => {
  const c = svgContext();
  const svg = c.buildChartSvg(rows([500, 510, null, 530, 540], [450, 460, 470, 480, 490], [700, 710, 720, 730, 740]),
    ['co2'], ['#10b981'], 140, { band: true, bandScale: 'widens' });
  assert.equal((svg.match(/class="chart-band"/g) || []).length, 2);
});
test('a band without a scale rule is refused, not drawn on a guess', () => {
  const c = svgContext();
  const svg = c.buildChartSvg(rows([500, 510], [450, 460], [700, 710]), ['co2'], ['#10b981'], 140, { band: true });
  assert.match(svg, /chart-error/);
  assert.doesNotMatch(svg, /<svg/);
});

// Month, Year and All (bandScale 'line'): the scale fits the line alone, so a
// tall band no longer squashes it, and the band is cut at the plot's edges.
test("bandScale 'line' fits the scale to the line and clips the band to the plot", () => {
  const c = svgContext();
  const data = rows([100, 150, 120], [10, 20, 15], [480, 430, 450]);
  const lineOnly = c.buildChartSvg(data, ['co2'], ['#10b981'], 140, { band: true, bandScale: 'line' });
  const widens = c.buildChartSvg(data, ['co2'], ['#10b981'], 140, { band: true, bandScale: 'widens' });
  // The line's own height on the plot: the spread of its path's y values.
  const lineSpread = svg => {
    const d = svg.match(/<path d="([^"]+)" fill="none"/)[1];
    const ys = (d.match(/-?[\d.]+/g) || []).map(Number).filter((_, i) => i % 2 === 1);
    return Math.max(...ys) - Math.min(...ys);
  };
  assert.ok(lineSpread(lineOnly) > 3 * lineSpread(widens), 'the line fills far more of the plot');
  // The band reaches past the top (negative y) and is drawn inside a clip.
  const band = lineOnly.match(/class="chart-band" d="M 0.00 (-?[\d.]+)/);
  assert.ok(band && Number(band[1]) < 0, 'the band runs past the top of the scale');
  const clip = lineOnly.match(/<clipPath id="(c[a-z0-9]+)"><rect x="0" y="0" width="100" height="100"\/><\/clipPath><g clip-path="url\(#(c[a-z0-9]+)\)"><path class="chart-band"/);
  assert.ok(clip && clip[1] === clip[2], 'the band is inside the plot clip');
});

const refreshCode = fn('renderChartsError') + '\n' + fn('refreshCharts');
function refreshContext(values, error) {
  const calls = [];
  const grid = { innerHTML: '' };
  const context = vm.createContext({
    otaUploadInFlight: false, otaAwaitingDeviceOutcome: false, otaRestartPending: false,
    chartsRefreshController: null, chartsRefreshToken: 0, chartGroup: 'core', chartRange: '24h',
    lastStateError: '', AbortController: class { abort() {} },
    deviceChartValues: null, deviceChartError: '', deviceWeatherOn: false,
    esc: String,
    syncChartPeriodBar: () => {},
    syncMultiChart: () => {}, multiChartOpen: () => false,
    isLongRange: range => range === 'month' || range === 'year' || range === 'lifetime',
    document: { getElementById: id => (id === 'chartGrid' ? grid : null) },
    loadChartSettings: async () => {
      calls.push(['settings']);
      if (values) context.deviceChartValues = values; else context.deviceChartError = error;
    },
    getJson: async url => { calls.push(['GET', url]); return { series: [] }; },
    renderCharts: (payload, options) => calls.push(['render', JSON.parse(JSON.stringify(options))]),
  });
  vm.runInContext(refreshCode, context);
  return { context, calls, grid };
}

test('band on asks for the interval lows and highs', async () => {
  const h = refreshContext({ band_enabled: true });
  await h.context.refreshCharts();
  assert.deepEqual(h.calls, [
    ['settings'],
    ['GET', '/api/charts?group=core&window=24h&stats=1'],
    ['render', { band: true }],
  ]);
});

test('band off asks for exactly what upstream asks for', async () => {
  const h = refreshContext({ band_enabled: false });
  await h.context.refreshCharts();
  assert.deepEqual(h.calls, [
    ['settings'],
    ['GET', '/api/charts?group=core&window=24h'],
    ['render', { band: false }],
  ]);
});

test('settings that did not load are shown in red and no chart is asked for', async () => {
  const h = refreshContext(null, 'Chart settings did not load: HTTP 500');
  await h.context.refreshCharts();
  assert.deepEqual(h.calls, [['settings']]);
  assert.equal(h.grid.innerHTML, '<div class="no-data chart-error">Chart settings did not load: HTTP 500</div>');
});

test('loaded settings are not read again', async () => {
  const h = refreshContext({ band_enabled: false });
  h.context.deviceChartValues = { band_enabled: true };
  await h.context.refreshCharts();
  assert.deepEqual(h.calls[0], ['GET', '/api/charts?group=core&window=24h&stats=1']);
});
