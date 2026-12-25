/*
 * index.js — PebbleKit JS for the Initiative watchface.
 *
 * Settings: Clay builds the config page from config.js and sends the
 * chosen values to the watch itself when the page is saved.
 *
 * The rest is what the phone tells the watch, each in its own file:
 *
 *   weather.js       the weather for the cloud, from the Pebble app's
 *                    weather plugin, or from Open-Meteo without one
 *   complication.js  a reading from any plugin, for the banner
 *   rolls.js         a D20 rolled by the face's own plugin
 *
 * The first two go through a Feed (feed.js), which sees that the watch is
 * told only what has changed, and no oftener than their settings say: a
 * message wakes it and its radio. The JS context dies when the watchface
 * is dismissed, so on next launch everything starts again.
 *
 * The plugin itself, plugin.js at the top of the project, is not part of
 * this: the Pebble app runs it on its own, whether the face is showing or
 * not.
 */

var Clay = require('./clay');
var clayConfig = require('./config');
var clay = new Clay(clayConfig);

var weather = require('./weather');
var complication = require('./complication');
var rolls = require('./rolls');

Pebble.addEventListener('ready', function onReady() {
  console.log('pkjs ready');
  weather.start();
  complication.start();
  rolls.start();
});

/* The config page was saved: an interval may have changed, or the
 * weather or the complication been turned off or back on. Deferred so
 * that Clay's own handler for this event has stored the new settings
 * whichever of the two runs first. */
Pebble.addEventListener('webviewclosed', function onConfigClosed() {
  setTimeout(function onSettled() {
    weather.start();
    complication.start();
  }, 0);
});
