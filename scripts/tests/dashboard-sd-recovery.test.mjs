import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

const root = new URL('../../', import.meta.url);
const source = readFileSync(new URL('src/web/WebTemplatesDashboardAp.cpp', root), 'utf8');
const script = source.match(/<script>\r?\n([\s\S]*?)<\/script>/)?.[1];
assert.ok(script);
new vm.Script(script);
const sdCode = script.slice(script.indexOf('function setSdNote('), script.indexOf("let activeTab = 'sensors';"));
const healthy = () => ({
  sd: {mounted:true, ready:true, can_reconnect:true, state:'mounted', runtime_healthy:true,
       recovery_attempts:2, recovery_successes:1, has_successful_write:true, last_write_age_ms:9000},
  daily: {current_day:20260928, current_sample_count:120, last_write_ok:true},
  files: {daily_csv:{exists:true, size_bytes:123}, current_day_state:{exists:true, size_bytes:200}},
});
const toggleDomCode = script.match(/function updateToggleDom\(swId, enabled\) \{[\s\S]*?\n\}/)?.[0];
assert.ok(toggleDomCode);
function harness(payload=healthy()) {
  const elements = new Map(), calls=[], timers=[], replies=new Map();
  const get = id => {
    if (!elements.has(id)) {
      const classes=new Set(), listeners={};
      elements.set(id, {textContent:'', disabled:false, className:'', value:'', attrs:{}, classes,
        classList:{toggle(name, on){ if (on) classes.add(name); else classes.delete(name); }},
        setAttribute(k,v){this.attrs[k]=v;}, removeAttribute(k){delete this.attrs[k];},
        addEventListener(type, fn){ (listeners[type] ||= []).push(fn); },
        fire(type){ for (const fn of listeners[type] || []) fn(); }});
    }
    return elements.get(id);
  };
  const context = vm.createContext({
    document:{getElementById:get}, window:{confirm:()=>true},
    sdHistoryRefreshBusy:false, sdHistoryStatusCache:null, sdReconnectBusy:false, sdServiceBusy:false,
    otaUploadInFlight:false, otaAwaitingDeviceOutcome:false, otaRestartPending:false,
    isNum:Number.isFinite, formatBytes:String, formatDayKey:String,
    formatFileStatus:x=>x?.error || (x?.exists ? 'Present':'--'),
    setInfoValue:(id,text,cls)=>Object.assign(get(id),{textContent:text,className:cls}),
    getJson:async url=>{calls.push(['GET',url]); return payload;},
    postJson:async url=>{calls.push(['POST',url]); return {success:true,queued:true};},
    setTimeout:fn=>{timers.push(fn); return timers.length;},
    // The Charts tab's Month button (dashboard-chart-month.test.mjs).
    syncLongRangeButtons:()=>{},
    syncDerivedGroupButton:()=>{},
    syncMultiChart:()=>{}, syncChartFull:()=>{},
    // fetch answers from `replies`: a value is the JSON body (HTTP 200), an Error is a network failure.
    fetch:async url=>{
      calls.push(['FETCH',url]);
      const reply=replies.get(url);
      if (reply instanceof Error) throw reply;
      if (!reply) return {ok:false, status:404, json:async()=>({success:false, error:'No mock for '+url})};
      return {ok:reply.status === undefined, status:reply.status || 200, json:async()=>reply.body || reply};
    },
  });
  vm.runInContext(toggleDomCode + '\n' + sdCode, context);
  return {context,get,calls,payload,timers,replies};
}
const settle = async () => { for (let i=0; i<5; ++i) await new Promise(resolve=>setImmediate(resolve)); };
const plain = value => JSON.parse(JSON.stringify(value));

test('waiting recovery blocks SD writes/downloads but preserves RAM export', () => {
  const h=harness(); h.payload.sd.ready=false; h.payload.sd.recovery_pending=true; h.payload.sd.recovery_retry_ms=5000;
  h.context.renderSdHistoryStatus(h.payload);
  assert.equal(h.get('sd-status').textContent, 'Waiting to reconnect');
  assert.match(h.get('sd-note').textContent, /in 5 s/);
  assert.equal(h.get('sdExportCurrentBtn').attrs['aria-disabled'],'false');
  assert.equal(h.get('sdExportCsvBtn').attrs['aria-disabled'],'true');
  assert.equal(h.get('sdClearHistoryBtn').disabled,true);
  assert.equal(h.get('sdReconnectBtn').disabled,false);
});
test('a mount alone is shown as awaiting a history save', () => {
  const h=harness(); h.payload.sd.write_verification_pending=true;
  h.context.renderSdHistoryStatus(h.payload);
  assert.equal(h.get('sd-status').textContent,'Mounted - awaiting save');
  assert.match(h.get('sd-note').textContent,/Waiting for a successful history save/);
  assert.equal(h.get('sd-recovery').textContent,'1 reconnected / 2 attempts');
  assert.equal(h.get('sd-last-saved').textContent,'9 s ago');
});
test('changed media cannot expose a destructive history action', () => {
  const h=harness(); Object.assign(h.payload.sd,{ready:false,recovery_blocked:true,last_error:'Export current day, then restart'});
  h.context.renderSdHistoryStatus(h.payload);
  assert.equal(h.get('sd-status').textContent,'History paused');
  assert.equal(h.get('sdClearHistoryBtn').disabled,true);
  assert.equal(h.get('sdExportCsvBtn').attrs['aria-disabled'],'true');
  assert.equal(h.get('sdExportCurrentBtn').attrs['aria-disabled'],'false');
  assert.match(h.get('sd-note').textContent,/Export current day/);
});
test('manual reconnect posts once, stays busy while waiting, then displays scheduled recovery', async () => {
  const h=harness(); let finish; let count=0;
  h.context.postJson=async url=>{assert.equal(url,'/api/history/sd/reconnect'); ++count; return new Promise(resolve=>{finish=resolve;});};
  Object.assign(h.payload.sd,{ready:false,recovery_pending:true});
  const pending=h.context.reconnectSd();
  assert.equal(h.get('sdReconnectBtn').disabled,true);
  assert.equal(h.get('sdReconnectBtn').attrs['aria-busy'],'true');
  await h.context.reconnectSd(); assert.equal(count,1);
  finish({success:true}); await pending;
  assert.equal(h.get('sdReconnectBtn').disabled,false);
  assert.equal(h.get('sd-status').textContent,'Waiting to reconnect');
});
test('failed reconnect retains its error and restores controls from known card state', async () => {
  const h=harness(); h.context.renderSdHistoryStatus(h.payload);
  h.context.postJson=async()=>{throw new Error('OTA is busy');};
  await h.context.reconnectSd();
  assert.equal(h.get('sd-note').textContent,'OTA is busy');
  assert.equal(h.get('sdReconnectBtn').attrs['aria-busy'],'false');
  assert.equal(h.get('sdReconnectBtn').disabled,false);
});
test('OTA prevents a reconnect request and status refresh remains GET only', async () => {
  const h=harness(); h.context.otaUploadInFlight=true;
  await h.context.reconnectSd(); assert.equal(h.calls.length,0);
  h.context.otaUploadInFlight=false;
  await h.context.refreshSdHistory();
  assert.deepEqual(h.calls,[['GET','/api/history/daily/status']]);
});
test('reconnect is POST-only and never enables automatic formatting', () => {
  const routes=readFileSync(new URL('src/web/WebRouteRegistry.cpp',root),'utf8');
  assert.match(routes,/onPost\("\/api\/history\/sd\/reconnect", daily_history_reconnect_handle\)/);
  assert.doesNotMatch(routes,/onGet\("\/api\/history\/sd\/reconnect"/);
  const manager=readFileSync(new URL('src/modules/SdCardManager.cpp',root),'utf8');
  assert.match(manager,/format_if_mount_failed = false;/);
  assert.doesNotMatch(manager,/format_if_mount_failed = true|esp_restart\(/);
});

test('manual reconnect remains available during the five-minute retry delay', async () => {
  const h=harness();
  Object.assign(h.payload.sd,{mounted:false,ready:false,state:'not_detected',
    recovery_pending:true,recovery_retry_ms:300000,can_reconnect:true});
  h.context.renderSdHistoryStatus(h.payload);
  assert.equal(h.get('sdReconnectBtn').disabled,false);
  assert.equal(h.get('sdReconnectBtn').attrs['aria-busy'],'false');
  await h.context.reconnectSd();
  assert.deepEqual(h.calls,[['POST','/api/history/sd/reconnect'],['GET','/api/history/daily/status']]);
});

test('active recovery and paused recovery keep manual reconnect disabled', () => {
  for (const state of [{recovering:true},{recovery_pending:true,recovery_paused:true}]) {
    const h=harness(); Object.assign(h.payload.sd,state);
    h.context.renderSdHistoryStatus(h.payload);
    assert.equal(h.get('sdReconnectBtn').disabled,true);
  }
});

test('long-term history on: only the current-day clear confirm adds the long-term files', () => {
  const h=harness();
  const payload={...healthy(), long_history:{first_day:'2026-11-07'}};
  payload.daily={...payload.daily, pending_day_count:0, pending_retry_ms:0, dropped_pending_days:0,
    current_day_units_c:true, preferred_units_c:true};
  h.context.renderSdHistoryStatus(payload);
  assert.equal(h.context.sdClearCurrentConfirmText(payload),
    "Delete current day history snapshot and today's long-term history? Earlier days are kept.");
  assert.equal(h.get('sdClearHistoryBtn').disabled,false);
  assert.equal(h.get('sdExportCsvBtn').attrs['aria-disabled'],'false');
});

test('long-term history off: clear confirms are unchanged', () => {
  const h=harness();
  assert.equal(h.context.sdClearCurrentConfirmText(healthy()), 'Delete current day history snapshot?');
});

// Clear history never clears the long-term log, so its confirm is upstream's, log on or off.
test('clear history confirm is upstream text and never mentions the long-term log', () => {
  const handler = script.match(/getElementById\('sdClearHistoryBtn'\)\.addEventListener\('click'[\s\S]*?\}\);/)?.[0];
  assert.ok(handler);
  assert.match(handler, /runSdServiceAction\('\/api\/history\/clear',\s*'Delete daily CSV and current day history\?',/);
  assert.doesNotMatch(handler, /long-term|sdHistoryStatusCache/);
});

test('clear future-dated history shows only with the long-term log running', () => {
  const h=harness();
  h.context.renderSdHistoryStatus(healthy());
  assert.equal(h.get('sdClearFutureBtn').hidden,true);
  const payload={...healthy(), long_history:{first_day:'2026-11-07'}};
  h.context.renderSdHistoryStatus(payload);
  assert.equal(h.get('sdClearFutureBtn').hidden,false);
  assert.equal(h.get('sdClearFutureBtn').disabled,false);
});

test('history settings say only when the log could not start (it switches at once)', () => {
  const h=harness();
  assert.equal(h.context.historySettingsNote({log_enabled:true, log_running:false, log_failed:true}),
    'The history log could not start on this device. See the device log.');
  assert.equal(h.context.historySettingsNote({log_enabled:true, log_running:true, log_failed:false}), '');
  assert.equal(h.context.historySettingsNote({log_enabled:false, log_running:false, log_failed:false}), '');
});

// Every chart switch on the page: [field, element id prefix].
const CHART_KEYS = [
  ['band_enabled', 'chartsBand'],
  ['month_enabled', 'chartsMonth'],
  ['year_enabled', 'chartsYear'],
  ['lifetime_enabled', 'chartsLifetime'],
  ['multi_enabled', 'chartsMulti'],
  ['axis_enabled', 'chartsAxis'],
  ['fullscreen_enabled', 'chartsFullscreen'],
  ['derived_enabled', 'chartsDerived'],
];
const HISTORY_OFF = {log_enabled:false, full_action:'auto_delete', log_failed:false};
const chartReply = values => ({success:true, ...Object.fromEntries(CHART_KEYS.map(([key]) => [key, values(key)]))});

test('chart switches: each click flips its switch and the save sends every field', async () => {
  for (const [key, prefix] of CHART_KEYS) {
    const h=harness();
    h.replies.set('/api/charts/settings', chartReply(() => false));
    h.context.postJson=async (url, body) => { h.calls.push(['POST',url,plain(body)]);
      return {success:true, ...plain(body), history:HISTORY_OFF}; };
    h.context.initChartSettingsUI();
    await settle();
    const btn=h.get('chartsSettingsSaveBtn');
    assert.deepEqual([btn.className, btn.textContent, btn.disabled], ['save-btn idle','No changes',true]);
    h.get(prefix + 'Toggle').fire('click');
    assert.equal(h.get(prefix + 'Sw').classes.has('on'),true);
    assert.deepEqual([btn.className, btn.textContent, btn.disabled], ['save-btn dirty','Save Charts',false]);
    btn.fire('click');
    await settle();
    const {success, ...expected}=chartReply(k => k === key);
    assert.deepEqual(h.calls.at(-1), ['POST','/api/charts/settings',expected]);
    assert.deepEqual([btn.className, btn.textContent], ['save-btn saved','Saved']);
    assert.equal(h.get(prefix + 'Sw').classes.has('on'),true);
  }
});

test('chart switches show what the device returned', async () => {
  const h=harness();
  h.context.renderChartSettings(chartReply(() => true));
  for (const [, prefix] of CHART_KEYS) assert.equal(h.get(prefix + 'Sw').classes.has('on'),true);
  assert.deepEqual(plain(h.context.chartSettingsPayload()), Object.fromEntries(CHART_KEYS.map(([key]) => [key, true])));
  h.context.renderChartSettings(chartReply(() => false));
  for (const [, prefix] of CHART_KEYS) assert.equal(h.get(prefix + 'Sw').classes.has('on'),false);
});

test('chart settings: a refusal is shown in red and a load failure is shown, never thrown', async () => {
  const h=harness();
  h.replies.set('/api/charts/settings', {status:500, body:{success:false, error:'Settings store busy'}});
  h.context.postJson=async (url, body) => { h.calls.push(['POST',url,plain(body)]); throw new Error('Unknown field: x'); };
  h.context.initChartSettingsUI();
  await settle();
  assert.equal(h.get('chartsSettingsNote').textContent,'Chart settings did not load: Settings store busy');
  assert.equal(h.get('chartsSettingsNote').className,'sd-note err');
  h.get(CHART_KEYS[0][1] + 'Toggle').fire('click');
  await h.context.saveChartSettings();
  assert.equal(h.calls.at(-1)[1],'/api/charts/settings');
  assert.equal(h.get('chartsSettingsNote').textContent,'Unknown field: x');
  assert.equal(h.get('chartsSettingsNote').className,'sd-note err');
  assert.deepEqual([h.get('chartsSettingsSaveBtn').className, h.get('chartsSettingsSaveBtn').textContent],
    ['save-btn error','Save Failed']);
});

test('weather save sends the key and place only when given', () => {
  const h=harness();
  assert.deepEqual(JSON.parse(JSON.stringify(h.context.weatherSettingsPayload(false, '', null))), {enabled:false});
  assert.deepEqual(JSON.parse(JSON.stringify(h.context.weatherSettingsPayload(true, 'abc123',
    {lat:39.74, lon:-104.99, label:'Denver, Colorado, US', extra:1}))),
    {enabled:true, api_key:'abc123', location:{lat:39.74, lon:-104.99, label:'Denver, Colorado, US'}});
});

test('weather state shows key presence, place and status, never a key', () => {
  const h=harness();
  assert.equal(h.context.weatherStateText({key_saved:false, location_set:false, status:'off', status_text:'Off'}),
    'No API key saved. No place picked. Status: Off.');
  assert.equal(h.context.weatherStateText({key_saved:true, location_set:true, place_label:'Denver, Colorado, US',
    status:'ok', status_text:'OK', temp_c:7.46}),
    'API key saved. Place: Denver, Colorado, US. Status: OK (7.5 \u00b0C).');
  assert.equal(h.context.weatherStateText({key_saved:true, location_set:true, place_label:'X',
    status:'key_rejected', status_text:'Bad API key', temp_c:3}),
    'API key saved. Place: X. Status: Bad API key.');
});

test('history log switch: a click flips it, the save sends it and the button walks idle, dirty, saved, idle', async () => {
  const h=harness();
  h.replies.set('/api/history/settings', {success:true, log_enabled:false, full_action:'auto_delete', log_failed:false});
  let finish;
  h.context.postJson=async (url, body) => { h.calls.push(['POST',url,plain(body)]); return new Promise(resolve=>{finish=resolve;}); };
  h.context.initHistorySettingsUI();
  await settle();
  const sw=h.get('historyLogSw'), btn=h.get('historySettingsSaveBtn');
  assert.equal(sw.classes.has('on'),false);
  assert.equal(h.get('historyFullAction').value,'auto_delete');
  assert.deepEqual([btn.className, btn.textContent, btn.disabled], ['save-btn idle','No changes',true]);
  btn.fire('click');
  assert.equal(h.calls.filter(c=>c[0]==='POST').length,0);
  h.get('historyLogToggle').fire('click');
  assert.equal(sw.classes.has('on'),true);
  assert.deepEqual([btn.className, btn.textContent, btn.disabled], ['save-btn dirty','Save History',false]);
  h.get('historyFullAction').value='stop_recording';
  h.get('historyFullAction').fire('change');
  btn.fire('click');
  assert.deepEqual([btn.className, btn.textContent, btn.disabled], ['save-btn saving','Saving...',true]);
  assert.deepEqual(h.calls.at(-1), ['POST','/api/history/settings',{log_enabled:true, full_action:'stop_recording'}]);
  finish({success:true, log_enabled:true, full_action:'stop_recording', log_failed:true, charts:chartReply(() => false)});
  await settle();
  assert.deepEqual([btn.className, btn.textContent], ['save-btn saved','Saved']);
  // The log switched at once: the SD history panel is read again.
  assert.equal(h.calls.at(-1)[1],'/api/history/daily/status');
  assert.equal(h.get('historySettingsNote').textContent,'The history log could not start on this device. See the device log.');
  assert.equal(h.get('historySettingsNote').className,'sd-note warn');
  h.timers.forEach(fn=>fn());
  assert.deepEqual([btn.className, btn.textContent, btn.disabled], ['save-btn idle','No changes',true]);
});

test('history settings: a refused or failed save shows the reason in red and keeps the switch', async () => {
  for (const failure of [async()=>{throw new Error('Card busy');}, async()=>({success:false, error:'Card busy'})]) {
    const h=harness();
    h.context.postJson=failure;
    h.context.initHistorySettingsUI();
    await settle();
    h.get('historyLogToggle').fire('click');
    await h.context.saveHistorySettings();
    const btn=h.get('historySettingsSaveBtn');
    assert.deepEqual([btn.className, btn.textContent, btn.disabled], ['save-btn error','Save Failed',false]);
    assert.equal(h.get('historySettingsNote').textContent,'Card busy');
    assert.equal(h.get('historySettingsNote').className,'sd-note err');
    assert.equal(h.get('historyLogSw').classes.has('on'),true);
  }
});

test('a Month, Year or Lifetime range turns the history log on too, and says so', async () => {
  for (const key of ['month_enabled', 'year_enabled', 'lifetime_enabled']) {
    const h=harness();
    h.context.postJson=async (url, body) => ({success:true, ...plain(body),
      history:{log_enabled:true, full_action:'auto_delete', log_failed:false}});
    h.context.renderHistorySettings(HISTORY_OFF);
    h.context.renderChartSettings(chartReply(() => false));
    h.context.initChartSettingsUI();
    await settle();
    const prefix = CHART_KEYS.find(([k]) => k === key)[1];
    h.get(prefix + 'Toggle').fire('click');
    await h.context.saveChartSettings();
    assert.equal(h.get(prefix + 'Sw').classes.has('on'),true);
    assert.equal(h.get('historyLogSw').classes.has('on'),true);
    assert.equal(h.get('chartsSettingsNote').textContent,
      'Chart settings saved. The history log is now on too, because Month, Year and Lifetime are drawn from it.');
    assert.equal(h.get('chartsSettingsSaveBtn').className,'save-btn saved');
  }
});

test('turning the history log off turns the Month, Year and Lifetime ranges off on the page', async () => {
  const h=harness();
  h.context.renderChartSettings(chartReply(k => k !== 'band_enabled'));
  h.context.renderHistorySettings({log_enabled:true, full_action:'auto_delete', log_failed:false});
  h.context.postJson=async (url, body) => ({success:true, ...plain(body), log_failed:false,
    charts:chartReply(k => !['band_enabled', 'month_enabled', 'year_enabled', 'lifetime_enabled'].includes(k))});
  h.context.initHistorySettingsUI();
  await settle();
  h.get('historyLogToggle').fire('click');
  await h.context.saveHistorySettings();
  assert.equal(h.get('historyLogSw').classes.has('on'),false);
  for (const [key, prefix] of CHART_KEYS) {
    assert.equal(h.get(prefix + 'Sw').classes.has('on'), !['band_enabled', 'month_enabled', 'year_enabled', 'lifetime_enabled'].includes(key), key);
  }
});

test('without an SD card the switch the user turned on stays on and the reason shows in red', async () => {
  const message='An SD card is required first.';
  const h=harness();
  h.context.postJson=async () => { throw new Error(message); };
  h.context.renderHistorySettings(HISTORY_OFF);
  h.context.renderChartSettings(chartReply(() => false));
  h.context.initChartSettingsUI();
  h.context.initHistorySettingsUI();
  await settle();
  h.get('chartsMonthToggle').fire('click');
  await h.context.saveChartSettings();
  assert.equal(h.get('chartsMonthSw').classes.has('on'),true);
  assert.equal(h.get('historyLogSw').classes.has('on'),false);
  assert.deepEqual([h.get('chartsSettingsNote').textContent, h.get('chartsSettingsNote').className], [message,'sd-note err']);
  assert.equal(h.get('chartsSettingsSaveBtn').className,'save-btn error');
  h.get('historyLogToggle').fire('click');
  await h.context.saveHistorySettings();
  assert.equal(h.get('historyLogSw').classes.has('on'),true);
  assert.deepEqual([h.get('historySettingsNote').textContent, h.get('historySettingsNote').className], [message,'sd-note err']);
});

test('history settings: a load failure is shown on the page, never thrown', async () => {
  const h=harness();
  h.replies.set('/api/history/settings', {status:503, body:{success:false, error:'Storage not ready'}});
  await h.context.loadHistorySettings();
  assert.equal(h.get('historySettingsNote').textContent,'History settings did not load: Storage not ready');
  assert.equal(h.get('historySettingsNote').className,'sd-note err');
  h.replies.set('/api/history/settings', new Error('Failed to fetch'));
  await h.context.loadHistorySettings();
  assert.equal(h.get('historySettingsNote').textContent,
    'History settings did not load: Could not reach /api/history/settings: Failed to fetch');
});

test('history settings: an edit made while a save is in flight stays unsaved', async () => {
  const h=harness();
  let finish;
  h.context.postJson=async () => new Promise(resolve=>{finish=resolve;});
  h.context.initHistorySettingsUI();
  await settle();
  h.get('historyLogToggle').fire('click');
  const pending=h.context.saveHistorySettings();
  h.get('historyLogToggle').fire('click');
  finish({success:true, log_enabled:true, full_action:'auto_delete', log_failed:false});
  await pending;
  assert.equal(h.get('historyLogSw').classes.has('on'),false);
  assert.equal(h.get('historySettingsSaveBtn').className,'save-btn dirty');
});

function weatherHarness() {
  const h=harness();
  h.context.document.createElement=() => ({value:'', textContent:''});
  const select=h.get('weatherMatch');
  select.options=[];
  select.appendChild=option => { select.options.push(option); };
  Object.defineProperty(select, 'innerHTML', {set(){ select.options=[]; }});
  for (const [id, value] of [['weatherLookupKind','city'], ['weatherQuery',''], ['weatherCountry',''], ['weatherApiKey','']]) {
    h.get(id).value=value;
  }
  h.replies.set('/api/weather/settings', {body:{success:true, enabled:false, key_saved:true, location_set:false,
    status:'off', status_text:'Off'}});
  h.context.postJson=async (url, body) => {
    h.calls.push(['POST',url,plain(body)]);
    if (url === '/api/weather/geocode') return {success:true, matches:[{label:'Denver, Colorado, US', lat:39.74, lon:-104.99}]};
    return {success:true, enabled:body.enabled, key_saved:true, location_set:!!body.location,
      place_label:body.location && body.location.label, status:'ok', status_text:'OK', temp_c:3};
  };
  return h;
}

test('weather loads its settings without a place lookup and without field messages', async () => {
  const h=weatherHarness();
  h.context.initWeatherSettingsUI();
  await settle();
  assert.deepEqual(h.calls.filter(c => c[1] === '/api/weather/geocode'), []);
  assert.equal(h.get('weatherCountryMsg').textContent,'');
  assert.equal(h.get('weatherQueryMsg').textContent,'');
  assert.equal(h.get('weatherNote').textContent,'');
  assert.equal(h.get('weatherState').textContent,'API key saved. No place picked. Status: Off.');
  assert.deepEqual([h.get('weatherSaveBtn').className, h.get('weatherSaveBtn').textContent], ['save-btn idle','No changes']);
});

test('weather Find checks the place fields first and sends nothing when one is wrong', async () => {
  const cases=[
    ['', 'US', 'Enter a city name or a ZIP / postal code.', ''],
    ['Denver', '', '', 'Enter the 2-letter country code, for example US.'],
    ['Denver', 'U', '', 'The country code must be 2 letters, for example US.'],
    ['Denver', 'U1', '', 'The country code must be 2 letters, for example US.'],
    ['  ', ' ', 'Enter a city name or a ZIP / postal code.', 'Enter the 2-letter country code, for example US.'],
  ];
  for (const [query, country, queryMsg, countryMsg] of cases) {
    const h=weatherHarness();
    h.context.initWeatherSettingsUI();
    await settle();
    h.get('weatherQuery').value=query;
    h.get('weatherCountry').value=country;
    h.get('weatherFindBtn').fire('click');
    await settle();
    assert.equal(h.get('weatherQueryMsg').textContent, queryMsg);
    assert.equal(h.get('weatherCountryMsg').textContent, countryMsg);
    assert.deepEqual(h.calls.filter(c => c[0] === 'POST'), []);
  }
});

test('weather Find with good fields looks the place up, offers the match and arms the save', async () => {
  const h=weatherHarness();
  h.context.initWeatherSettingsUI();
  await settle();
  h.get('weatherCountry').value='U';
  h.get('weatherFindBtn').fire('click');
  await settle();
  h.get('weatherQuery').value=' Denver ';
  h.get('weatherCountry').value='us';
  h.get('weatherFindBtn').fire('click');
  await settle();
  assert.equal(h.get('weatherCountryMsg').textContent,'');
  assert.deepEqual(h.calls.at(-1), ['POST','/api/weather/geocode',{kind:'city', query:'Denver', country:'US'}]);
  assert.equal(h.get('weatherMatch').options.length,1);
  assert.equal(h.get('weatherMatch').value,'0');
  assert.equal(h.get('weatherMatch').disabled,false);
  assert.equal(h.get('weatherNote').textContent,'Pick the right match, then save.');
  assert.deepEqual([h.get('weatherSaveBtn').className, h.get('weatherSaveBtn').textContent], ['save-btn dirty','Save Weather']);
  h.get('weatherSaveBtn').fire('click');
  await settle();
  assert.deepEqual(h.calls.at(-1), ['POST','/api/weather/settings',
    {enabled:false, location:{lat:39.74, lon:-104.99, label:'Denver, Colorado, US'}}]);
  assert.equal(h.get('weatherSaveBtn').className,'save-btn saved');
  assert.equal(h.get('weatherMatch').disabled,true);
});

test('weather switch and key box arm the save, and the save sends the switch and the key', async () => {
  const h=weatherHarness();
  h.context.initWeatherSettingsUI();
  await settle();
  h.get('weatherEnabledToggle').fire('click');
  assert.equal(h.get('weatherEnabledSw').classes.has('on'),true);
  assert.deepEqual([h.get('weatherSaveBtn').className, h.get('weatherSaveBtn').textContent], ['save-btn dirty','Save Weather']);
  h.get('weatherApiKey').value='abc123';
  h.get('weatherApiKey').fire('input');
  h.get('weatherSaveBtn').fire('click');
  await settle();
  assert.deepEqual(h.calls.at(-1), ['POST','/api/weather/settings',{enabled:true, api_key:'abc123'}]);
  assert.equal(h.get('weatherApiKey').value,'');
  assert.equal(h.get('weatherState').textContent,'API key saved. No place picked. Status: OK (3.0 \u00b0C).');
});

test('weather errors from the device are shown in red, never thrown', async () => {
  const h=weatherHarness();
  h.replies.set('/api/weather/settings', new Error('Failed to fetch'));
  h.context.postJson=async () => { throw new Error('Country must be a 2-letter code (for example US)'); };
  h.context.initWeatherSettingsUI();
  await settle();
  assert.equal(h.get('weatherNote').textContent,
    'Weather settings did not load: Could not reach /api/weather/settings: Failed to fetch');
  assert.equal(h.get('weatherNote').className,'sd-note err');
  h.get('weatherQuery').value='Denver';
  h.get('weatherCountry').value='US';
  await h.context.findWeatherPlace();
  assert.equal(h.get('weatherNote').textContent,'Place lookup failed: Country must be a 2-letter code (for example US)');
  assert.equal(h.get('weatherNote').className,'sd-note err');
  h.get('weatherEnabledToggle').fire('click');
  await h.context.saveWeatherSettings();
  assert.deepEqual([h.get('weatherSaveBtn').className, h.get('weatherSaveBtn').textContent], ['save-btn error','Save Failed']);
  assert.equal(h.get('weatherNote').className,'sd-note err');
});
test('the history log row shows the device storage line, red for errors, only while the log runs', () => {
  const h=harness();
  h.context.renderSdHistoryStatus(h.payload);
  assert.equal(h.get('sd-history-log-row').hidden, true);

  h.payload.long_history={first_day:'2026-11-08',
    storage:{state:'rows_lost', text:'SD card error \u2013 history 09:00\u201310:00 lost', level:'error'}};
  h.context.renderSdHistoryStatus(h.payload);
  assert.equal(h.get('sd-history-log-row').hidden, false);
  assert.equal(h.get('sd-history-log').textContent, 'SD card error \u2013 history 09:00\u201310:00 lost');
  assert.equal(h.get('sd-history-log').className, 'err');

  h.payload.long_history.storage={state:'old_format',
    text:'Old-format history file, not read: /aura/history/15min/2026/12/2026-12-27.csv', level:'error'};
  h.context.renderSdHistoryStatus(h.payload);
  assert.deepEqual([h.get('sd-history-log').textContent, h.get('sd-history-log').className],
    ['Old-format history file, not read: /aura/history/15min/2026/12/2026-12-27.csv', 'err']);

  h.payload.long_history.storage={state:'low_space', text:'SD card: about 12 days left', level:'warn'};
  h.context.renderSdHistoryStatus(h.payload);
  assert.equal(h.get('sd-history-log').className, 'warn');

  h.payload.long_history.storage={state:'ok', text:'OK', level:'ok'};
  h.context.renderSdHistoryStatus(h.payload);
  assert.deepEqual([h.get('sd-history-log').textContent, h.get('sd-history-log').className], ['OK','ok']);

  delete h.payload.long_history;
  h.context.renderSdHistoryStatus(h.payload);
  assert.equal(h.get('sd-history-log-row').hidden, true);
});
