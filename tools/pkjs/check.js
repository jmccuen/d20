/*
 * check.js — runs the phone's side of the face without a phone.
 *
 *   node tools/pkjs/check.js
 *
 * Loads src/pkjs/index.js and the plugin's script, the one package.json
 * names, against a stand-in for the Pebble app: its plugin sources, a
 * location, Open-Meteo, the watch at the other end of AppMessage, and a
 * clock the checks move by hand.
 * Each check starts from a fresh launch. It says nothing of the real
 * app's behaviour, only that this code does what its comments say when
 * the app behaves as documented.
 */

'use strict';

var path = require('path');
var fs = require('fs');
var vm = require('vm');

var root = path.resolve(__dirname, '..', '..');
var pkjs = path.join(root, 'src', 'pkjs');
var MIN = 60 * 1000;
var UUID = require(path.join(root, 'package.json')).pebble.uuid;
/* The script the pbw will carry: plugin.js unless package.json says otherwise. */
var PLUGIN_SCRIPT = require(path.join(root, 'package.json')).pebble.plugin.script || 'plugin.js';

/* --- The stand-in ------------------------------------------------------- */

var now, timers, nextTimer, store, listeners, sent, subs, lookups, world;
var realNow = Date.now;

function reset(settings, opts) {
  opts = opts || {};
  now = 1800000000000;
  timers = [];
  nextTimer = 1;
  store = {};
  if (settings) store['clay-settings'] = JSON.stringify(settings);
  listeners = {};
  sent = [];       /* every AppMessage the watch took */
  subs = [];       /* open subscriptions: { key, plugin, onData, onError } */
  lookups = 0;     /* requests to Open-Meteo */
  world = { plugins: opts.plugins !== false, watch: true, location: true,
            celsius: 21.7, wmo: 2, http: 200 };

  Date.now = function () { return now; };
  global.setTimeout = function (fn, ms) {
    var t = { id: nextTimer++, at: now + (ms || 0), fn: fn };
    timers.push(t);
    return t.id;
  };
  global.clearTimeout = function (id) {
    timers = timers.filter(function (t) { return t.id !== id; });
  };
  global.localStorage = {
    getItem: function (k) { return store.hasOwnProperty(k) ? store[k] : null; },
    setItem: function (k, v) { store[k] = String(v); }
  };
  Object.defineProperty(global, 'navigator', { configurable: true, writable: true, value: {
    geolocation: { getCurrentPosition: function (ok, fail) {
      if (world.location) ok({ coords: { latitude: 1.3521, longitude: 103.8198 } });
      else fail({ message: 'denied' });
    } }
  } });
  global.XMLHttpRequest = function () {
    var xhr = this;
    xhr.open = function (method, url) { xhr.url = url; };
    xhr.send = function () {
      lookups++;
      if (!world.http) { xhr.onerror(); return; }
      xhr.status = world.http;
      xhr.responseText = JSON.stringify({ current_weather:
        { temperature: world.celsius, weathercode: world.wmo } });
      xhr.onload();
    };
  };
  global.Pebble = {
    addEventListener: function (type, fn) { (listeners[type] = listeners[type] || []).push(fn); },
    sendAppMessage: function (message, ok, fail) {
      if (!world.watch) { fail({ error: 'nack' }); return; }
      sent.push(message);
      ok();
    }
  };
  if (world.plugins) {
    global.Pebble.subscribeToSource = function (config) {
      var sub = { key: config.category + '/' + config.item, plugin: config.plugin,
                  properties: config.properties, onData: config.onData, onError: config.onError };
      subs.push(sub);
      return { unsubscribe: function () { subs = subs.filter(function (s) { return s !== sub; }); } };
    };
  }

  /* A fresh launch: nothing of the last check's state. */
  Object.keys(require.cache).forEach(function (file) {
    if (file.indexOf(pkjs) === 0) delete require.cache[file];
  });
  var clay = path.join(pkjs, 'clay.js');
  require.cache[clay] = { id: clay, filename: clay, loaded: true, exports: function Clay() {} };
  require(path.join(pkjs, 'index.js'));
}

function fire(type) {
  (listeners[type] || []).forEach(function (fn) { fn({}); });
}

/* Moves the clock on, running what falls due on the way. */
function advance(ms) {
  var end = now + ms;
  for (;;) {
    var due = timers.filter(function (t) { return t.at <= end; })
                    .sort(function (a, b) { return a.at - b.at || a.id - b.id; })[0];
    if (!due) break;
    timers = timers.filter(function (t) { return t !== due; });
    now = Math.max(now, due.at);
    due.fn();
  }
  now = end;
}

function launch(settings, opts) {
  reset(settings, opts);
  fire('ready');
}

function open(key) {
  return subs.filter(function (s) { return s.key === key; });
}

function push(key, instances, extra) {
  var envelope = { pluginUuid: 'x', instances: instances };
  Object.keys(extra || {}).forEach(function (k) { envelope[k] = extra[k]; });
  open(key).forEach(function (s) { s.onData(envelope); });
}

function fail(key, code) {
  open(key).forEach(function (s) { s.onError({ code: code, message: code }); });
}

function place(value, unit, code) {
  var properties = { temperature: { numericValue: { value: value, unit: unit },
                                    shortText: { text: value + unit } } };
  if (code) properties.condition_code = { longText: { text: code } };
  return { instanceId: 'here', properties: properties };
}

function slot(category, item, index, property) {
  function text(t) { return { shortText: { text: t } }; }
  return { instanceId: String(index), properties: { category: text(category), item: text(item),
           index: { numericValue: { value: index } }, property: text(property) } };
}

/* The Pebble app's own list, until the user makes theirs. */
var DEFAULT_SLOTS = [
  slot('weather', 'location', 0, 'temperature'),
  slot('phone', 'phone_state', 0, 'battery_level'),
  slot('calendar', 'event', 0, 'starts_at'),
  slot('weather', 'location', 0, 'condition')
];

function battery(pct) {
  return [{ instanceId: 'phone', properties: { battery_level: {
    numericValue: { value: pct, unit: '%', min: 0, max: 100 }, shortText: { text: pct + '%' } } } }];
}

function last(key) {
  for (var i = sent.length - 1; i >= 0; i--) {
    if (sent[i].hasOwnProperty(key)) return sent[i];
  }
  return null;
}

function count(key) {
  return sent.filter(function (m) { return m.hasOwnProperty(key); }).length;
}

/* --- Checks ------------------------------------------------------------- */

var checks = 0, failed = 0, group = '';
var say = console.log;

function check(what, got, want) {
  checks++;
  if (JSON.stringify(got) === JSON.stringify(want)) return;
  failed++;
  say('FAIL ' + group + ': ' + what + '\n  got  ' + JSON.stringify(got) +
      '\n  want ' + JSON.stringify(want));
}

function section(name, fn) {
  group = name;
  console.log = function () {};   /* the code under test logs as it goes */
  try {
    fn();
  } catch (e) {
    failed++;
    say('FAIL ' + name + ': threw ' + (e && e.stack || e));
  } finally {
    console.log = say;
  }
}

section('weather, an app without plugins', function () {
  launch(null, { plugins: false });
  check('looked up at launch', lookups, 1);
  check('sent in both units, good for three hours', sent,
        [{ WEATHER_TEMP: 22, WEATHER_TEMP_F: 71, WEATHER_CODE: 1, WEATHER_TTL: 180 }]);
  advance(59 * MIN);
  check('no lookup before the hour', lookups, 1);
  advance(2 * MIN);
  check('one at the hour', lookups, 2);
  check('unchanged and repeated, the last being an hour old', sent.length, 2);
  world.celsius = 25.2;
  advance(60 * MIN);
  check('a change is sent', last('WEATHER_TEMP').WEATHER_TEMP, 25);
  world.http = 0;
  advance(5 * 60 * MIN);
  check('failed lookups send nothing: the watch lets it run out', sent.length, 3);
});

section('weather, every 15 minutes without plugins', function () {
  launch({ WEATHER_INTERVAL: '15' }, { plugins: false });
  advance(46 * MIN);
  check('four lookups', lookups, 4);
  check('unchanged: told once', sent.length, 1);
  check('good for 135 minutes', sent[0].WEATHER_TTL, 135);
  advance(15 * MIN);
  check('repeated at the hour', sent.length, 2);
});

section('weather, from the plugin', function () {
  launch();
  check('subscribed for two properties', open('weather/location').map(function (s) { return s.properties; }),
        [['temperature', 'condition_code']]);
  check('no lookup while the plugin has yet to answer', lookups, 0);
  push('weather/location', [place(71, '\u00B0F', 'partly_cloudy'), place(3, '\u00B0F', 'heavy_snow')]);
  check('the first location, Fahrenheit as the phone has it', sent,
        [{ WEATHER_TEMP: 22, WEATHER_TEMP_F: 71, WEATHER_CODE: 1, WEATHER_TTL: 180 }]);
  advance(20 * MIN);
  push('weather/location', [place(73, '\u00B0F', 'light_rain')]);
  check('a change within the hour waits', sent.length, 1);
  push('weather/location', [place(74, '\u00B0F', 'heavy_rain')]);
  advance(41 * MIN);
  check('then the latest goes, once', sent.slice(1),
        [{ WEATHER_TEMP: 23, WEATHER_TEMP_F: 74, WEATHER_CODE: 3, WEATHER_TTL: 180 }]);
  advance(61 * MIN);
  check('unchanged: kept up after an hour', sent.length, 3);
  check('never a lookup', lookups, 0);
});

section('weather, Celsius and every condition', function () {
  var icons = { sun: 0, partly_cloudy: 1, cloudy: 2, light_rain: 3, heavy_rain: 3,
                light_snow: 4, heavy_snow: 4, rain_and_snow: 4, unknown: 2 };
  Object.keys(icons).forEach(function (code) {
    launch();
    push('weather/location', [place(-4, '\u00B0C', code)]);
    check(code, sent, [{ WEATHER_TEMP: -4, WEATHER_TEMP_F: 25, WEATHER_CODE: icons[code], WEATHER_TTL: 180 }]);
  });
  launch();
  push('weather/location', [place(18, '\u00B0C')]);
  check('no condition: the cloud', sent[0].WEATHER_CODE, 2);
});

section('weather, the plugin with nothing to give', function () {
  launch();
  fail('weather/location', 'PERMISSION_DENIED');
  check('an error: Open-Meteo', lookups, 1);
  check('and its reading', sent[0].WEATHER_TEMP, 22);
  fail('weather/location', 'PERMISSION_DENIED');
  fail('weather/location', 'PERMISSION_DENIED');
  check('more errors start no more lookups', lookups, 1);
  advance(60 * MIN);
  check('looked up again at the hour', lookups, 2);
  push('weather/location', [place(30, '\u00B0C', 'sun')]);
  advance(60 * MIN);
  check('the plugin takes over when it can', last('WEATHER_TEMP').WEATHER_TEMP, 30);
  advance(3 * 60 * MIN);
  check('and the lookups stop', lookups, 2);
  fail('weather/location', 'UNKNOWN');
  check('back to Open-Meteo if it fails again', lookups, 3);
  world.http = 0;
  advance(61 * MIN);
  check('its reading goes when the interval allows', last('WEATHER_TEMP').WEATHER_TEMP, 22);
  var n = sent.length;
  advance(6 * 60 * MIN);
  check('and nothing is kept up while the lookups fail', sent.slice(n), []);

  launch();
  push('weather/location', []);
  check('no weather location set up: Open-Meteo', lookups, 1);

  launch();
  advance(11 * 1000);
  check('no answer in ten seconds: Open-Meteo', lookups, 1);
});

section('weather, hidden', function () {
  launch({ WEATHER_INTERVAL: '0' });
  advance(5 * 60 * MIN);
  check('no subscription', open('weather/location').length, 0);
  check('no lookup', lookups, 0);
  check('nothing sent', sent.length, 0);
  store['clay-settings'] = JSON.stringify({ WEATHER_INTERVAL: '30' });
  fire('webviewclosed');
  advance(1);
  check('turned on: subscribed', open('weather/location').length, 1);
  push('weather/location', [place(12, '\u00B0C', 'cloudy')]);
  check('and sent, good for 150 minutes', last('WEATHER_TEMP').WEATHER_TTL, 150);
  store['clay-settings'] = JSON.stringify({ WEATHER_INTERVAL: '0' });
  fire('webviewclosed');
  advance(5 * 60 * MIN);
  check('turned off: unsubscribed', open('weather/location').length, 0);
  check('and nothing more sent', count('WEATHER_TEMP'), 1);
});

section('weather, the watch away', function () {
  launch();
  world.watch = false;
  push('weather/location', [place(9, '\u00B0C', 'cloudy')]);
  advance(3 * MIN);
  check('nothing taken', sent.length, 0);
  world.watch = true;
  advance(MIN);
  check('tried again within a minute or so', sent.length, 1);
});

section('weather, a plugin that says when its reading runs out', function () {
  launch();
  push('weather/location', [place(9, '\u00B0C', 'cloudy')], { validUntilMs: now + 30 * MIN });
  advance(61 * MIN);
  check('out of date: not repeated', sent.length, 1);
});

section('complication, off', function () {
  launch();
  check('no subscription unless turned on', open('preferences/complications').length, 0);
});

section('complication, the default list', function () {
  launch({ COMPLICATION_INTERVAL: '15' });
  push('preferences/complications', DEFAULT_SLOTS);
  check('the temperature is on the cloud: the battery is asked for',
        subs.map(function (s) { return s.key; }),
        ['weather/location', 'preferences/complications', 'dice/roll', 'phone/phone_state']);
  push('phone/phone_state', battery(84));
  check('sent, good for 135 minutes', last('COMPLICATION'),
        { COMPLICATION: '84%', COMPLICATION_TTL: 135 });
  push('phone/phone_state', battery(83));
  push('phone/phone_state', battery(82));
  check('changes wait for the interval', count('COMPLICATION'), 1);
  advance(16 * MIN);
  check('then the latest goes', last('COMPLICATION').COMPLICATION, '82%');
  check('once', count('COMPLICATION'), 2);
  advance(61 * MIN);
  check('unchanged: kept up after an hour', count('COMPLICATION'), 3);
  check('the calendar was never asked for', open('calendar/event').length, 0);
});

section('complication, with the weather hidden', function () {
  launch({ COMPLICATION_INTERVAL: '5', WEATHER_INTERVAL: '0' });
  push('preferences/complications', DEFAULT_SLOTS);
  check('the temperature is the first on the list', open('weather/location').map(function (s) { return s.properties; }),
        [['temperature']]);
  push('weather/location', [place(72, '\u00B0F', 'sun')]);
  check('shown as the plugin writes it', last('COMPLICATION').COMPLICATION, '72\u00B0F');
});

section('complication, down the list and back', function () {
  launch({ COMPLICATION_INTERVAL: '5' });
  push('preferences/complications', DEFAULT_SLOTS);
  fail('phone/phone_state', 'PERMISSION_DENIED');
  check('refused: the next is asked for', open('calendar/event').length, 1);
  check('nothing sent while it has yet to answer', count('COMPLICATION'), 0);
  push('calendar/event', [{ instanceId: '0', properties: { starts_at: { shortText: { text: '14:30' } } } }]);
  check('the event', last('COMPLICATION').COMPLICATION, '14:30');
  push('phone/phone_state', battery(60));
  advance(6 * MIN);
  check('allowed after all: the battery takes its place back', last('COMPLICATION').COMPLICATION, '60%');
  check('and the calendar is let go', open('calendar/event').length, 0);
  fail('phone/phone_state', 'UNKNOWN');
  check('fails again: the calendar is asked again', open('calendar/event').length, 1);
  push('calendar/event', []);
  advance(6 * MIN);
  check('no event either, and the conditions are on the cloud: taken down',
        last('COMPLICATION'), { COMPLICATION: '', COMPLICATION_TTL: 125 });
  var n = count('COMPLICATION');
  fail('phone/phone_state', 'UNKNOWN');
  advance(3 * 60 * MIN);
  check('told once, not reminded', count('COMPLICATION'), n);
});

section('complication, what fits', function () {
  function first(payloads) {
    launch({ COMPLICATION_INTERVAL: '5' });
    push('preferences/complications', [slot('finance', 'stock', 1, 'price'), slot('phone', 'phone_state', 0, 'battery_level')]);
    push('finance/stock', [{ instanceId: 'A', properties: {} }, { instanceId: 'B', properties: { price: payloads } }]);
    push('phone/phone_state', battery(50));
    return last('COMPLICATION') && last('COMPLICATION').COMPLICATION;
  }
  check('the instance the user picked', first({ shortText: { text: '$123.45' } }), '$123.45');
  check('a number without text', first({ numericValue: { value: 64.4, unit: '%' } }), '64%');
  check('too long for the banner: the next one', first({ shortText: { text: 'Partly cloudy' } }), '50%');
  check('a picture only: the next one', first({ icon: { pixels: '', palette: '', width: 1, height: 1 } }), '50%');
  launch({ COMPLICATION_INTERVAL: '5' });
  push('preferences/complications', []);
  check('an empty list: taken down', last('COMPLICATION').COMPLICATION, '');
  launch({ COMPLICATION_INTERVAL: '5' });
  push('preferences/complications', [slot('phone', 'phone_state', 0, 'battery_level')]);
  advance(11 * 1000);
  check('no answer in ten seconds: taken down', last('COMPLICATION').COMPLICATION, '');
  push('phone/phone_state', battery(77));
  advance(6 * MIN);
  check('a late answer still counts', last('COMPLICATION').COMPLICATION, '77%');
});

section('complication, the list changes', function () {
  launch({ COMPLICATION_INTERVAL: '5' });
  push('preferences/complications', DEFAULT_SLOTS);
  push('phone/phone_state', battery(84));
  push('preferences/complications', [slot('finance', 'stock', 0, 'price')]);
  check('the old reading is let go', open('phone/phone_state').length, 0);
  push('finance/stock', [{ instanceId: 'A', properties: { price: { shortText: { text: '$9' } } } }]);
  advance(6 * MIN);
  check('the new one shown', last('COMPLICATION').COMPLICATION, '$9');
  store['clay-settings'] = JSON.stringify({ COMPLICATION_INTERVAL: '0' });
  fire('webviewclosed');
  advance(3 * 60 * MIN);
  check('turned off: every subscription closed', open('finance/stock').length + open('preferences/complications').length, 0);
});

section('an app without plugins', function () {
  launch({ COMPLICATION_INTERVAL: '5' }, { plugins: false });
  advance(3 * 60 * MIN);
  check('only the weather is sent', count('COMPLICATION') + count('ROLL_D20'), 0);
});

/* --- The plugin --------------------------------------------------------- */

function loadPlugin(storage, random) {
  var plugin = {};
  var context = {
    localStorage: {
      getItem: function (k) { return storage.hasOwnProperty(k) ? storage[k] : null; },
      setItem: function (k, v) { storage[k] = String(v); }
    },
    Pebble: {
      registerSourceHandler: function (fn) { plugin.source = fn; },
      registerActionHandler: function (fn) { plugin.action = fn; }
    },
    Math: Object.create(Math),
    Date: Date, JSON: JSON, Number: Number, String: String, Array: Array, console: { log: function () {} }
  };
  if (random) context.Math.random = random;
  vm.runInNewContext(fs.readFileSync(path.join(root, PLUGIN_SCRIPT), 'utf8'), context);
  /* Started afresh for each request, as the Pebble app does. */
  function ask(handler, request) {
    var answer = null;
    var respond = {
      data: function (d) { answer = { data: d }; },
      ok: function (r) { answer = { ok: r }; },
      error: function (code, message) { answer = { error: code, message: message }; }
    };
    loadAgain()[handler](request, respond);
    return JSON.parse(JSON.stringify(answer));
  }
  function loadAgain() {
    var fresh = {};
    context.Pebble.registerSourceHandler = function (fn) { fresh.source = fn; };
    context.Pebble.registerActionHandler = function (fn) { fresh.action = fn; };
    vm.runInNewContext(fs.readFileSync(path.join(root, PLUGIN_SCRIPT), 'utf8'), context);
    return fresh;
  }
  return {
    roll: function (args) { return ask('action', { action: 'roll_dice', args: args }); },
    read: function () { return ask('source', { category: 'dice', item: 'roll' }); },
    ask: ask
  };
}

section('the plugin, what it declares', function () {
  var manifest = require(path.join(root, 'package.json')).pebble.plugin;
  check('its script is in the project', fs.existsSync(path.join(root, PLUGIN_SCRIPT)), true);
  /* CloudPebble takes src/ outside src/pkjs for C sources, and leaves a
   * script there out of the build. */
  check('and not under src/, where CloudPebble would leave it out', /^src\//.test(PLUGIN_SCRIPT), false);
  check('one source, dice/roll', manifest.sources.map(function (s) { return s.category + '/' + s.items.join(); }), ['dice/roll']);
  var plugin = loadPlugin({}, function () { return 0.5; });
  plugin.roll({ count: 2, sides: 6, modifier: 3 });
  var served = plugin.read().data.instances[0].properties;
  var declared = manifest.sources[0].properties;
  check('it serves the properties it declares', Object.keys(served).sort(), Object.keys(declared).sort());
  Object.keys(served).forEach(function (p) {
    check('and the shapes of ' + p, Object.keys(served[p]).sort(), declared[p].slice().sort());
  });
  check('the action can be fired with no arguments', manifest.actions[0].parameters.required, []);
  check('the action names the source it changes', manifest.actions[0].targets, ['dice/roll']);
});

section('the plugin, rolling', function () {
  var storage = {};
  var plugin = loadPlugin(storage, function () { return 0.8; });
  check('nothing rolled yet', plugin.read(), { data: { instances: [] } });
  check('a d20 by default', plugin.roll({}), { ok: { text: 'd20: 17', refreshed: ['dice/roll'] } });
  check('2d6+3', plugin.roll({ count: 2, sides: 6, modifier: 3 }).ok.text, '2d6+3: 5 + 5 + 3 = 13');
  check('arguments as an assistant may send them', plugin.roll({ count: '1', sides: '8', modifier: '-2' }).ok.text, 'd8-2: 7 - 2 = 5');
  var list = plugin.read().data.instances;
  check('newest first', list.map(function (i) { return i.properties.name.shortText.text; }), ['d8-2', '2d6+3', 'd20']);
  check('each roll its own id', list.map(function (i) { return i.instanceId; }), ['3', '2', '1']);
  check('the total with its range', list[1].properties.result,
        { shortText: { text: '13' }, longText: { text: '2d6+3: 5 + 5 + 3 = 13' }, numericValue: { value: 13, min: 5, max: 15 } });
  for (var i = 0; i < 12; i++) plugin.roll({});
  check('ten are kept', plugin.read().data.instances.length, 10);
  check('the count goes on', plugin.read().data.instances[0].instanceId, '15');
  check('seven sides will do', plugin.roll({ sides: 7 }).ok.text, 'd7: 6');
  check('one side will not', plugin.roll({ sides: 1 }).error, 'INVALID_ARGS');
  check('nor half a die', plugin.roll({ count: 1.5 }).error, 'INVALID_ARGS');
  check('nor a hundred dice', plugin.roll({ count: 100 }).error, 'INVALID_ARGS');
  check('another action', plugin.ask('action', { action: 'cast', args: {} }).error, 'INVALID_REQUEST');
  check('another source', plugin.ask('source', { category: 'dice', item: 'tower' }).error, 'INVALID_REQUEST');
  check('a natural 20', loadPlugin({}, function () { return 0.999; }).roll({}).ok.text, 'd20: 20 (natural 20)');
  check('a natural 1', loadPlugin({}, function () { return 0; }).roll({}).ok.text, 'd20: 1 (natural 1)');
  check('and on a d20+5: it is the die that says so', loadPlugin({}, function () { return 0.999; }).roll({ modifier: 5 }).ok.text, 'd20+5: 20 + 5 = 25 (natural 20)');
  check('but not on 2d20', loadPlugin({}, function () { return 0.999; }).roll({ count: 2 }).ok.text, '2d20: 20 + 20 = 40');

  var fair = loadPlugin({});
  var seen = {};
  for (var j = 0; j < 4000; j++) {
    var text = fair.roll({}).ok.text;
    seen[parseInt(text.slice(5), 10)] = true;
  }
  check('every face of the d20 comes up, and no other', Object.keys(seen).length, 20);
  check('from 1', seen[1], true);
  check('to 20', seen[20], true);
});

section('a roll reaches the watch', function () {
  var storage = {};
  var plugin = loadPlugin(storage, function () { return 0.8; });
  plugin.roll({});
  launch();
  check('the face reads its own plugin', open('dice/roll').map(function (s) { return s.plugin; }), [UUID]);
  /* The Pebble app re-reads the source for subscribers after an action. */
  function tell() { push('dice/roll', plugin.read().data.instances); }
  tell();
  check('a roll from before the face came up is not thrown', count('ROLL_D20'), 0);
  plugin.roll({ count: 2, sides: 6 });
  tell();
  check('nor 2d6: there is no die for it', count('ROLL_D20'), 0);
  plugin.roll({ modifier: 5 });
  tell();
  check('nor a d20+5', count('ROLL_D20'), 0);
  plugin.roll({});
  tell();
  check('a plain d20 is', sent.filter(function (m) { return m.hasOwnProperty('ROLL_D20'); }), [{ ROLL_D20: 17 }]);
  tell();
  advance(60 * MIN);
  tell();
  check('once', count('ROLL_D20'), 1);
});

Date.now = realNow;
say(checks + ' checks, ' + failed + ' failed');
process.exit(failed ? 1 : 0);
