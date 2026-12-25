/*
 * complication.js — a reading from a plugin, for the banner.
 *
 * In the Pebble app (Settings, Plugins, Complications) the user lists the
 * readings they like to have on a watchface: the phone's battery, their
 * next event, a share price. The face has room for one, and it leads the
 * banner in place of the day count: "84% · Wed 27 May".
 *
 * Which one: the first in the user's order that the face can show, as a
 * few characters of text, and does not show already (the temperature and
 * the conditions are on the cloud). The list is read from
 * preferences/complications; each entry names a source, which is then
 * subscribed to in its turn. The next entry is only asked for when every
 * one before it has nothing, so the user is not asked to allow a source
 * the face has no use for. The earlier ones stay subscribed: an error
 * does not end a subscription, and one that comes good takes its place
 * back.
 *
 * The reading goes through a Feed (feed.js): the watch hears of a change
 * no oftener than the "Complication" setting says, which is "Off" until
 * the user turns it on. Needs the Pebble app 2.0 or later.
 */

var Feed = require('./feed');
var settings = require('./settings');
var weather = require('./weather');

/* Matches the COMPLICATION_INTERVAL default in config.js: off. */
var DEFAULT_INTERVAL_MIN = 0;

/* A source that has said nothing after this long, a reading or an error,
 * is passed over until it does. */
var ANSWER_MS = 10 * 1000;

/* A shortText is "up to ~7 characters"; the banner has room for no more. */
var MAX_CHARS = 7;

function intervalMs() {
  return settings.minutes('COMPLICATION_INTERVAL', DEFAULT_INTERVAL_MIN) * 60 * 1000;
}

var feed = new Feed('complication', intervalMs, function toMessage(text, ttl) {
  return { 'COMPLICATION': text, 'COMPLICATION_TTL': ttl };
});

var preferred = null;   /* the subscription to the user's list */
var readings = [];      /* the list: { category, item, index, property } */
var slots = [];         /* one per reading asked for so far, in order */

function textOf(payloads) {
  return payloads && payloads.shortText ? String(payloads.shortText.text || '') : '';
}

/* What the cloud already says, while there is a cloud. */
function onTheFace(reading) {
  return weather.shown() && reading.category === 'weather' && reading.item === 'location' &&
         ['temperature', 'condition', 'condition_code'].indexOf(reading.property) !== -1;
}

/* The reading as the banner can carry it, or '' if it cannot: its
 * shortText, else its number with the unit. */
function shown(envelope, reading) {
  var instance = envelope && envelope.instances && envelope.instances[reading.index];
  var payloads = instance && instance.properties && instance.properties[reading.property];
  if (!payloads) return '';
  var text = textOf(payloads);
  var number = payloads.numericValue;
  if (!text && number && typeof number.value === 'number') {
    text = Math.round(number.value) + (number.unit || '');
  }
  text = text.replace(/\s+/g, ' ').replace(/^ | $/g, '');
  return text.length > MAX_CHARS ? '' : text;
}

function closeSlot(slot) {
  if (slot.timer !== null) clearTimeout(slot.timer);
  slot.timer = null;
  if (slot.subscription) slot.subscription.unsubscribe();
  slot.subscription = null;
  slot.closed = true;
}

/* Asks for the next reading on the list. False if there is none. */
function openSlot() {
  var reading = readings[slots.length];
  if (!reading) return false;
  var slot = { text: null, timer: null, subscription: null, closed: false };
  slots.push(slot);   /* text: null until it answers, then '' for nothing */
  function answer(text, validUntilMs) {
    if (slot.closed) return;
    if (slot.timer !== null) clearTimeout(slot.timer);
    slot.timer = null;
    slot.text = text;
    slot.validUntilMs = validUntilMs;
    settle();
  }
  slot.timer = setTimeout(function onNoAnswer() {
    slot.timer = null;
    answer('');
  }, ANSWER_MS);
  try {
    slot.subscription = Pebble.subscribeToSource({
      category: reading.category,
      item: reading.item,
      properties: [reading.property],
      onData: function onData(envelope) {
        answer(shown(envelope, reading), envelope && envelope.validUntilMs);
      },
      onError: function onError(err) {
        console.log('complication ' + reading.category + '/' + reading.item + ': ' +
                    (err && err.code));
        answer('');
      }
    });
  } catch (e) {
    console.log('complication: subscribing failed: ' + e);
    answer('');
  }
  return true;
}

/* Shows the first reading in the user's order that has something to
 * show. One that has not answered yet is waited for; with every one so
 * far empty-handed, the next is asked for. */
function settle() {
  for (var i = 0; i < slots.length; i++) {
    var slot = slots[i];
    if (slot.text === null) return;
    if (slot.text !== '') {
      /* Those after it are not wanted now. */
      while (slots.length > i + 1) closeSlot(slots.pop());
      feed.offer(slot.text, slot.text, slot.validUntilMs);
      return;
    }
  }
  if (openSlot()) return;
  /* Nothing on the list for the banner: it has its day count back. */
  feed.last('', '');
}

function onPreferred(envelope) {
  var instances = (envelope && envelope.instances) || [];
  while (slots.length) closeSlot(slots.pop());
  readings = instances.map(function toReading(instance) {
    var p = instance.properties || {};
    var index = p.index && p.index.numericValue ? p.index.numericValue.value : 0;
    return { category: textOf(p.category), item: textOf(p.item),
             index: index >= 0 ? Math.floor(index) : 0, property: textOf(p.property) };
  }).filter(function usable(reading) {
    return reading.category && reading.item && reading.property && !onTheFace(reading);
  });
  settle();
}

function stop() {
  if (preferred) preferred.unsubscribe();
  preferred = null;
  while (slots.length) closeSlot(slots.pop());
  readings = [];
  feed.drop();
}

/* On launch, and again whenever the config page has been saved: the
 * setting may have changed, and so may what the cloud shows. */
function start() {
  stop();
  if (!intervalMs()) return;   /* off: no subscriptions */
  if (typeof Pebble.subscribeToSource !== 'function') {
    console.log('complication: this Pebble app has no plugins');
    return;
  }
  try {
    preferred = Pebble.subscribeToSource({
      category: 'preferences',
      item: 'complications',
      onData: onPreferred,
      onError: function onError(err) {
        console.log('complication list: ' + (err && err.code));
      }
    });
  } catch (e) {
    console.log('complication: subscribing failed: ' + e);
  }
}

module.exports = { start: start };
