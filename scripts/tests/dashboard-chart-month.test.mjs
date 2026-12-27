import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

// The Month and Year charts on the Charts tab (docs/CHARTS_HISTORY.md): a
// Month and a Year button, each only while the device's charts.month_enabled
// or charts.year_enabled setting is on, one local month (with a step band per
// day) or year (one point per day) from /api/charts/long, the ‹ › header, and
// the device's messages in red when the period cannot be read.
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
const consts = ['MONTH_NAMES', 'MONTH_SHORT', 'LONG_RANGES'].map(name => {
  const found = script.match(new RegExp('const ' + name + ' = \\[[\\s\\S]*?\\];'))?.[0];
  assert.ok(found, 'missing ' + name);
  return found;
});

// A small DOM: elements by id, children of the range segment, attributes and classes.
function makeElement(id) {
  const classes = new Set();
  const listeners = {};
  return {
    id, attrs: {}, children: [], textContent: '', innerHTML: '', className: '', parentNode: null,
    classList: {
      toggle(name, on) { if (on) classes.add(name); else classes.delete(name); },
      add(name) { classes.add(name); }, contains: name => classes.has(name),
    },
    has: name => classes.has(name),
    setAttribute(k, v) { this.attrs[k] = v; }, getAttribute(k) { return this.attrs[k]; },
    addEventListener(type, f) { (listeners[type] ||= []).push(f); },
    click() { for (const f of listeners.click || []) f(); },
    appendChild(child) { child.parentNode = this; this.children.push(child); },
    insertBefore(child, ref) {
      child.parentNode = this;
      const at = this.children.indexOf(ref);
      if (at >= 0) this.children.splice(at, 0, child); else this.children.push(child);
      if (child.id) byId.set(child.id, child);
    },
    remove() { const p = this.parentNode; if (p) p.children = p.children.filter(c => c !== this); if (this.id) byId.delete(this.id); },
    querySelector(sel) {
      const m = sel.match(/^\[data-range="(.*)"\]$/);
      return this.children.find(c => c.attrs['data-range'] === m[1]) || null;
    },
  };
}
let byId;

// The derived readings' layout and helpers (chartGroupKeys reads chartLayout).
const derivedStart = script.indexOf('const DERIVED_CHART_GROUP =');
const derivedEnd = script.indexOf('// ── Value scale', derivedStart);
assert.ok(derivedStart >= 0 && derivedEnd > derivedStart, 'missing the derived readings block');
const derivedCode = script.slice(derivedStart, derivedEnd);

const code = [...consts, derivedCode,
  'var chartPeriod = null; var chartPeriods = null; var monthChartCache = null;',
  ...['isLongRange', 'hasChartPeriods', 'monthTitle', 'periodTitle', 'syncLongRangeButtons', 'syncChartPeriodBar', 'stepChartPeriod', 'readLongChart',
    'chartGroupKeys', 'refreshMonthCharts', 'formatMonthTime', 'formatYearDay', 'renderYearCharts', 'formatLifetimeDay', 'lineValueAt',
    'renderLifetimeCharts',
    'renderMonthCharts', 'buildChartStepBandPaths',
    'selectChartRange', 'bindChartRangeButton'].map(fn)].join('\n');

function harness({ values = { month_enabled: true, year_enabled: true, lifetime_enabled: true }, replies = new Map(), range = '24h' } = {}) {
  byId = new Map();
  const panel = makeElement('tab-charts');
  const seg = makeElement('crangeSeg');
  for (const r of ['1h', '3h', '24h']) {
    const b = makeElement('');
    b.attrs['data-range'] = r;
    seg.appendChild(b);
  }
  const grid = makeElement('chartGrid');
  grid.parentNode = panel;
  byId.set('crangeSeg', seg);
  byId.set('chartGrid', grid);
  const calls = [];
  const document = {
    getElementById: id => byId.get(id) || null,
    createElement: () => {
      const el = makeElement('');
      // The header's buttons and title appear when its HTML is set.
      Object.defineProperty(el, 'innerHTML', {
        set(html) {
          for (const id of ['chartPeriodPrev', 'chartPeriodTitle', 'chartPeriodNext']) {
            if (html.includes('id="' + id + '"')) byId.set(id, makeElement(id));
          }
        }, get() { return ''; },
      });
      return el;
    },
    querySelectorAll: () => seg.children,
  };
  Object.defineProperty(document, 'createElement', { value: document.createElement });
  const context = vm.createContext({
    document, Math, Date, String, Object, JSON,
    isNum: Number.isFinite,
    clamp: (v, lo, hi) => Math.max(lo, Math.min(hi, v)),
    deviceChartValues: values, chartRange: range, chartGroup: 'core', chartsRefreshToken: 1,
    settings: { tempUnit: 'c' },
    CHART_LAYOUTS: { core: [{ lines: [{ key: 'co2' }] }, { lines: [{ key: 'temperature' }] }] },
    shouldShowChartCard: () => true,
    convertChartValueByKey: (key, v) => v,
    renderChartsError: message => calls.push(['error', message]),
    renderChartCards: (el, rows, seriesByKey, options) => calls.push(['cards', rows, options]),
    refreshCharts: async () => calls.push(['refresh']),
    leaveMultiChart: () => {},
    chartCardWithOutdoor: card => card, chartOutdoorOn: () => false,
    fetch: async url => {
      calls.push(['FETCH', url]);
      const reply = replies.get(url);
      if (!reply) return { ok: false, status: 404, json: async () => ({ success: false, error: 'No mock for ' + url }) };
      return { ok: reply.http === undefined, status: reply.http || 200, json: async () => reply.body || reply };
    },
  });
  vm.runInContext(code, context);
  return { context, calls, seg, grid };
}

const month = (key, period, oldest = period - 2) => ({
  success: true, status: 'ok', range: 'month', metric: key, period, oldest, latest: period,
  line: { start: 1000, slot_seconds: 10800, mean: [400, null, 420], min: [390, null, 410], max: [410, null, 430] },
  band: { start: 1000, slot_seconds: 86400, min: [380, null], max: [440, null],
          span_start: [1000, null], span_end: [1000 + 90000, null] },
});
const url = (key, period, range = 'month') => '/api/charts/long?range=' + range + '&metric=' + key + '&period=' + period;
const year = (key, period) => ({
  success: true, status: 'ok', range: 'year', metric: key, period, year: period, oldest: period - 1, latest: period,
  line: { start: 5000, slot_seconds: 86400, mean: [20, null, 22], min: [18, null, 21], max: [23, null, 24] },
  band: { start: 5000, slot_seconds: 86400, min: [18, null, 21], max: [23, null, 24],
          span_start: [5000, null, 5000 + 2 * 86400], span_end: [5000 + 86400, null, 5000 + 3 * 86400] },
});

test('the Month button exists only while the setting is on, and leaving falls back to 3h', () => {
  const h = harness({ values: { month_enabled: false } });
  h.context.syncLongRangeButtons();
  assert.equal(h.seg.children.length, 3);
  h.context.deviceChartValues = { month_enabled: true };
  h.context.syncLongRangeButtons();
  assert.equal(h.seg.children.length, 4);
  assert.equal(h.seg.children[3].textContent, 'Month');
  h.seg.children[3].click();
  assert.equal(h.context.chartRange, 'month');
  h.context.deviceChartValues = { month_enabled: false };
  h.context.syncLongRangeButtons();
  assert.equal(h.seg.children.length, 3);
  assert.equal(h.context.chartRange, '3h');
});

test('a month is read once per metric and drawn with a step band per day', async () => {
  const replies = new Map([[url('co2', 'latest'), month('co2', 24323)],
                           [url('temperature', 'latest'), month('temperature', 24323)]]);
  const h = harness({ replies, range: 'month' });
  await h.context.refreshMonthCharts(1, undefined);
  assert.deepEqual(h.calls.filter(c => c[0] === 'FETCH').map(c => c[1]),
    [url('co2', 'latest'), url('temperature', 'latest')]);
  const cards = h.calls.find(c => c[0] === 'cards');
  const rows = JSON.parse(JSON.stringify(cards[1]));
  assert.equal(rows.length, 3);
  assert.equal(rows[0].co2, 400);
  assert.equal(rows[1].co2, null);
  const steps = JSON.parse(JSON.stringify(cards[2].stepBands.co2));
  // The first day runs from before the first point (cut at 0) to 25 hours on.
  assert.deepEqual(steps[0], { x0: 0, x1: 100, low: 380, high: 440 });
  assert.equal(steps[1], null);
  assert.equal(byId.get('chartPeriodTitle').textContent, 'December 2026');
  assert.ok(!byId.get('chartPeriodPrev').has('is-hidden'));
  assert.ok(byId.get('chartPeriodNext').has('is-hidden'));
  // The next refresh in the same hour reads nothing again.
  await h.context.refreshMonthCharts(1, undefined);
  assert.equal(h.calls.filter(c => c[0] === 'FETCH').length, 2);
});

test('the arrows step between the oldest month and this month', async () => {
  const replies = new Map([[url('co2', 'latest'), month('co2', 24323)],
                           [url('temperature', 'latest'), month('temperature', 24323)]]);
  const h = harness({ replies, range: 'month' });
  await h.context.refreshMonthCharts(1, undefined);
  h.context.stepChartPeriod(1);
  assert.equal(h.context.chartPeriod, null);
  h.context.stepChartPeriod(-1);
  assert.equal(h.context.chartPeriod, 24322);
  h.context.stepChartPeriod(-1);
  h.context.stepChartPeriod(-1);
  assert.equal(h.context.chartPeriod, 24321);
  assert.equal(byId.get('chartPeriodTitle').textContent, 'October 2026');
});

test('the device message is shown in red when the month cannot be read', async () => {
  const replies = new Map([[url('co2', 'latest'),
    { http: 503, body: { success: false, status: 'no_card', error: 'No SD card \u2013 history off' } }]]);
  const h = harness({ replies, range: 'month' });
  await h.context.refreshMonthCharts(1, undefined);
  assert.deepEqual(h.calls.filter(c => c[0] === 'error'), [['error', 'No SD card \u2013 history off']]);
  assert.equal(h.calls.filter(c => c[0] === 'FETCH').length, 1);
  assert.equal(byId.get('chartPeriodTitle').textContent, 'Month');
});

test('busy keeps the month on show and reads again on the next refresh', async () => {
  const replies = new Map([[url('co2', 'latest'), month('co2', 24323)],
                           [url('temperature', 'latest'), month('temperature', 24323)]]);
  const h = harness({ replies, range: 'month' });
  await h.context.refreshMonthCharts(1, undefined);
  h.context.monthChartCache.hour = -1; // the hour has changed
  replies.set(url('co2', 'latest'), { http: 503, body: { success: false, status: 'busy', error: 'busy' } });
  await h.context.refreshMonthCharts(1, undefined);
  assert.equal(h.calls.filter(c => c[0] === 'error').length, 0);
  assert.equal(h.calls.filter(c => c[0] === 'cards').length, 1);
});

test('the step band joins touching days and breaks at a missing day', () => {
  const h = harness();
  const yFor = v => 100 - v;
  const html = h.context.buildChartStepBandPaths([
    { x0: 0, x1: 10, low: 1, high: 5 }, { x0: 10, x1: 20, low: 2, high: 6 }, null,
    { x0: 30, x1: 40, low: 1, high: 3 },
  ], '#10b981', yFor);
  assert.equal((html.match(/class="chart-band"/g) || []).length, 2);
  assert.match(html, /M 0.00 95.00 L 10.00 95.00 L 10.00 94.00 L 20.00 94.00/);
  assert.match(html, /fill-opacity="0.4"/);
});

test('Month and Year each follow their own setting and keep their order', () => {
  const h = harness({ values: { year_enabled: true } });
  h.context.syncLongRangeButtons();
  assert.deepEqual(h.seg.children.map(b => b.attrs['data-range']), ['1h', '3h', '24h', 'year']);
  h.context.deviceChartValues = { month_enabled: true, year_enabled: true };
  h.context.syncLongRangeButtons();
  assert.deepEqual(h.seg.children.map(b => b.attrs['data-range']), ['1h', '3h', '24h', 'month', 'year']);
  h.seg.children[4].click();
  assert.equal(h.context.chartRange, 'year');
  h.context.deviceChartValues = { month_enabled: true, year_enabled: false };
  h.context.syncLongRangeButtons();
  assert.deepEqual(h.seg.children.map(b => b.attrs['data-range']), ['1h', '3h', '24h', 'month']);
  assert.equal(h.context.chartRange, '3h');
});

test('a year is drawn one point per day with the band joined like the line', async () => {
  const replies = new Map([[url('co2', 'latest', 'year'), year('co2', 2026)],
                           [url('temperature', 'latest', 'year'), year('temperature', 2026)]]);
  const h = harness({ replies, range: 'year' });
  await h.context.refreshMonthCharts(1, undefined);
  assert.deepEqual(h.calls.filter(c => c[0] === 'FETCH').map(c => c[1]),
    [url('co2', 'latest', 'year'), url('temperature', 'latest', 'year')]);
  const cards = h.calls.find(c => c[0] === 'cards');
  const rows = JSON.parse(JSON.stringify(cards[1]));
  assert.equal(rows.length, 3);
  assert.deepEqual([rows[0].co2, rows[0].co2__min, rows[0].co2__max], [20, 18, 23]);
  assert.equal(rows[1].co2, null);
  assert.deepEqual(JSON.parse(JSON.stringify(cards[2])), { band: true });
  assert.equal(byId.get('chartPeriodTitle').textContent, '2026');
  h.context.stepChartPeriod(-1);
  assert.equal(h.context.chartPeriod, 2025);
});

test('All follows its own setting, sits after Year and has no period header', () => {
  const h = harness({ values: { lifetime_enabled: true } });
  h.context.syncLongRangeButtons();
  assert.deepEqual(h.seg.children.map(b => b.attrs['data-range']), ['1h', '3h', '24h', 'lifetime']);
  assert.equal(h.seg.children[3].textContent, 'All');
  h.context.deviceChartValues = { month_enabled: true, year_enabled: true, lifetime_enabled: true };
  h.context.syncLongRangeButtons();
  assert.deepEqual(h.seg.children.map(b => b.attrs['data-range']), ['1h', '3h', '24h', 'month', 'year', 'lifetime']);
  h.seg.children[5].click();
  assert.equal(h.context.chartRange, 'lifetime');
  h.context.syncChartPeriodBar();
  assert.equal(byId.get('chartPeriodBar'), undefined);
  h.context.deviceChartValues = { month_enabled: true, year_enabled: true, lifetime_enabled: false };
  h.context.syncLongRangeButtons();
  assert.equal(h.context.chartRange, '3h');
});

test('the All line runs between its slot middles over the finer band', async () => {
  const week = 7 * 86400;
  const life = key => ({
    success: true, status: 'ok', range: 'lifetime', metric: key, period: 0, oldest: 0, latest: 0,
    line: { start: 1000, slot_seconds: 2 * week, mean: [10, 20], min: [8, 18], max: [12, 22] },
    band: { start: 1000, slot_seconds: week, min: [8, 9, 18, null], max: [11, 12, 21, null],
            span_start: [1000, 1000 + week, 1000 + 2 * week, null], span_end: [1000 + week, 1000 + 2 * week, 1000 + 3 * week, null] },
  });
  const replies = new Map([[url('co2', 'latest', 'lifetime'), life('co2')],
                           [url('temperature', 'latest', 'lifetime'), life('temperature')]]);
  const h = harness({ replies, range: 'lifetime' });
  await h.context.refreshMonthCharts(1, undefined);
  const cards = h.calls.find(c => c[0] === 'cards');
  const rows = JSON.parse(JSON.stringify(cards[1]));
  assert.equal(rows.length, 4);
  // Band middles at 0.5, 1.5, 2.5, 3.5 weeks; line middles at 1 and 3 weeks.
  assert.deepEqual(rows.map(r => r.co2), [null, 12.5, 17.5, null]);
  assert.deepEqual(rows.map(r => r.co2__min), [8, 9, 18, null]);
  assert.deepEqual(JSON.parse(JSON.stringify(cards[2])), { band: true });
  assert.equal(byId.get('chartPeriodBar'), undefined);
});
