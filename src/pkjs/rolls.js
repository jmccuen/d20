/*
 * rolls.js — a D20 rolled by the face's plugin lands on the watch.
 *
 * The plugin (src/plugin/index.js) rolls dice on the phone for whoever
 * asks: the Index assistant, another watchapp. It cannot reach the watch
 * itself, so the face reads its own plugin's dice/roll source, which is
 * re-read for every subscriber the moment a roll is made. A plain D20,
 * one die and nothing added, is sent on for the face to throw: the same
 * big D20 a flick throws, landing on the number already given out. Any
 * other roll has no die on the face to show it.
 *
 * Needs the Pebble app 2.0 or later; without it there is no plugin to
 * roll anything.
 */

/* The pbw's own uuid, from package.json: its plugin goes by the same. */
var PLUGIN_UUID = '72f69112-d354-4317-a734-617e4c48512f';

var subscription = null;
var seen = null;   /* the newest roll's id; null until the list has come once */

/* Newest first. The first list to come is history: only a roll made
 * while the face is up is thrown. */
function onRolls(envelope) {
  var newest = envelope && envelope.instances && envelope.instances[0];
  var id = newest ? String(newest.instanceId) : '';
  var first = seen === null;
  if (id === seen) return;
  seen = id;
  if (first || !newest) return;

  var p = newest.properties || {};
  var dice = p.name && p.name.shortText ? p.name.shortText.text : '';
  var face = p.result && p.result.numericValue ? p.result.numericValue.value : 0;
  if (dice !== 'd20' || !(face >= 1 && face <= 20)) return;
  Pebble.sendAppMessage({ 'ROLL_D20': face },
    function onSent() { console.log('roll sent: ' + face); },
    function onFail(e) { console.log('roll send failed: ' + JSON.stringify(e)); });
}

function start() {
  if (subscription || typeof Pebble.subscribeToSource !== 'function') return;
  try {
    subscription = Pebble.subscribeToSource({
      plugin: PLUGIN_UUID,
      category: 'dice',
      item: 'roll',
      onData: onRolls,
      onError: function onError(err) {
        console.log('rolls: ' + (err && err.code));
      }
    });
  } catch (e) {
    console.log('rolls: subscribing failed: ' + e);
  }
}

module.exports = { start: start };
