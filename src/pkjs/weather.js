/*
 * weather.js — the weather for the cloud.
 *
 * From a weather plugin when the Pebble app has one to ask (Pebble app
 * 2.0 and later): the face subscribes to weather/location and takes the
 * first of the user's weather locations, from whichever plugin they have
 * chosen. The app has that weather anyway, so there is no lookup of the
 * face's own, and it follows the user's provider and places.
 *
 * Otherwise from Open-Meteo (no API key required) at the phone's own
 * location, as often as the "Weather" setting says. That is what happens
 * in an app without plugins, and while the plugin has nothing to give:
 * the user has not allowed it, or has set up no weather location. The
 * subscription stays open, and the first reading it brings takes over.
 *
 * Either way the reading goes through a Feed (feed.js), so the watch
 * hears of a change no oftener than the "Weather" setting says, and
 * nothing at all if that is "Hide". The plugin's reading is kept up on
 * the watch for as long as the plugin stands by it; Open-Meteo's only by
 * the next lookup that succeeds.
 *
 * The temperature is sent in both units. A plugin gives whole degrees in
 * the user's unit, and whole Celsius does not convert back to every whole
 * Fahrenheit: the face shows whichever it is set to, as the phone has it.
 *
 * For Open-Meteo the location is rounded to two decimal places, about a
 * kilometre: plenty for the weather, and not an address.
 */

var Feed = require('./feed');
var settings = require('./settings');

/* Matches the WEATHER_INTERVAL default in config.js. */
var DEFAULT_REFRESH_MIN = 60;

/* How long the plugin has to say something, a reading or an error,
 * before Open-Meteo is asked instead. */
var ANSWER_MS = 10 * 1000;

/* The watch has six icons, in the order of the WeatherIcon enum in
 * src/c/widgets.h. */
var ICON_CLEAR = 0, ICON_PARTLY = 1, ICON_CLOUDY = 2,
    ICON_RAIN = 3, ICON_SNOW = 4, ICON_STORM = 5;

/* A weather plugin's condition_code. There is none for a thunderstorm,
 * and "unknown" is the cloud, as an unknown WMO code is below. */
var CONDITION_ICONS = {
  sun: ICON_CLEAR,
  partly_cloudy: ICON_PARTLY,
  cloudy: ICON_CLOUDY,
  light_rain: ICON_RAIN,
  heavy_rain: ICON_RAIN,
  light_snow: ICON_SNOW,
  heavy_snow: ICON_SNOW,
  rain_and_snow: ICON_SNOW
};

/* Open-Meteo reports WMO weather codes. */
function iconForWmoCode(code) {
  if (code === 0) return ICON_CLEAR;
  if (code === 1 || code === 2) return ICON_PARTLY;
  if (code >= 95) return ICON_STORM;
  if ((code >= 71 && code <= 77) || code === 85 || code === 86) return ICON_SNOW;
  if (code >= 51 && code <= 82) return ICON_RAIN;
  return ICON_CLOUDY;   /* 3 overcast, 45/48 fog, anything unknown */
}

/* The WEATHER_INTERVAL setting, in ms; 0 if the weather is hidden. */
function refreshMs() {
  return settings.minutes('WEATHER_INTERVAL', DEFAULT_REFRESH_MIN) * 60 * 1000;
}

var feed = new Feed('weather', refreshMs, function toMessage(w, ttl) {
  return { 'WEATHER_TEMP': w.c, 'WEATHER_TEMP_F': w.f,
           'WEATHER_CODE': w.icon, 'WEATHER_TTL': ttl };
});

function key(w) {
  return w.c + 'C/' + w.f + 'F/' + w.icon;
}

/* Where the weather is coming from: null until something has answered,
 * then 'plugin' or 'open-meteo'. */
var source = null;

/* --- Open-Meteo --------------------------------------------------------- */

var refreshTimer = null;

function fetchOpenMeteo() {
  if (!navigator.geolocation) {
    console.log('geolocation unavailable');
    return;
  }
  navigator.geolocation.getCurrentPosition(
    function onPos(pos) {
      if (source !== 'open-meteo') return;   /* the plugin came good meanwhile */
      var lat = pos.coords.latitude.toFixed(2);
      var lon = pos.coords.longitude.toFixed(2);
      var url = 'https://api.open-meteo.com/v1/forecast?latitude=' +
                lat + '&longitude=' + lon +
                '&current_weather=true&temperature_unit=celsius';
      var xhr = new XMLHttpRequest();
      xhr.open('GET', url, true);
      xhr.timeout = 10000;
      xhr.onload = function onLoad() {
        if (source !== 'open-meteo') return;
        if (xhr.status < 200 || xhr.status >= 300) {
          console.log('weather http ' + xhr.status);
          return;
        }
        try {
          var data = JSON.parse(xhr.responseText);
          var celsius = data.current_weather.temperature;
          var w = { c: Math.round(celsius), f: Math.round(celsius * 9 / 5 + 32),
                    icon: iconForWmoCode(data.current_weather.weathercode) };
          feed.poll(key(w), w);
        } catch (e) {
          console.log('weather parse error: ' + e);
        }
      };
      xhr.onerror = function onErr() { console.log('weather xhr error'); };
      xhr.ontimeout = function onTo() { console.log('weather xhr timeout'); };
      xhr.send();
    },
    function onErr(err) {
      console.log('geolocation error: ' + err.message);
    },
    /* A recent, coarse fix is plenty for weather: no GPS wake-up. */
    { timeout: 15000, maximumAge: refreshMs(), enableHighAccuracy: false }
  );
}

function cancelRefresh() {
  if (refreshTimer !== null) clearTimeout(refreshTimer);
  refreshTimer = null;
}

/* One timer at a time, re-read from the setting every time it is set. */
function scheduleRefresh() {
  cancelRefresh();
  if (!refreshMs()) return;
  refreshTimer = setTimeout(function onRefresh() {
    refreshTimer = null;
    fetchOpenMeteo();
    scheduleRefresh();
  }, refreshMs());
}

/* --- The weather plugin ------------------------------------------------- */

var subscription = null;
var answerTimer = null;

function cancelAnswerTimer() {
  if (answerTimer !== null) clearTimeout(answerTimer);
  answerTimer = null;
}

/* The plugin has nothing for the face, now at least. An error does not
 * end a subscription, and one comes with every refresh while it lasts:
 * only the first of them starts the lookups. */
function useOpenMeteo(why) {
  cancelAnswerTimer();
  if (source === 'open-meteo') return;
  console.log('weather from Open-Meteo: ' + why);
  source = 'open-meteo';
  feed.drop();   /* what the plugin last said is no longer kept up */
  fetchOpenMeteo();
  scheduleRefresh();
}

function usePlugin() {
  cancelAnswerTimer();
  if (source === 'plugin') return;
  console.log('weather from the weather plugin');
  source = 'plugin';
  cancelRefresh();
}

/* One instance per weather location, in the user's order: the first is
 * theirs to choose in the Pebble app. Any property can be missing. */
function onPluginData(envelope) {
  var here = envelope && envelope.instances && envelope.instances[0];
  var properties = (here && here.properties) || {};
  var reading = properties.temperature && properties.temperature.numericValue;
  if (!reading || typeof reading.value !== 'number') {
    useOpenMeteo(here ? 'the plugin gave no temperature' : 'no weather location is set up');
    return;
  }
  /* Whole degrees, in the unit the user picked in the Pebble app. */
  var w = {};
  if (/f/i.test(reading.unit || '')) {
    w.f = Math.round(reading.value);
    w.c = Math.round((reading.value - 32) * 5 / 9);
  } else {
    w.c = Math.round(reading.value);
    w.f = Math.round(reading.value * 9 / 5 + 32);
  }
  var code = properties.condition_code || {};
  var name = (code.longText && code.longText.text) ||
             (code.shortText && code.shortText.text) || '';
  w.icon = CONDITION_ICONS.hasOwnProperty(name) ? CONDITION_ICONS[name] : ICON_CLOUDY;
  usePlugin();
  feed.offer(key(w), w, envelope.validUntilMs);
}

function onPluginError(err) {
  useOpenMeteo('the plugin said ' + ((err && err.code) || 'nothing useful'));
}

/* --- Starting and stopping ---------------------------------------------- */

function stop() {
  if (subscription) subscription.unsubscribe();
  subscription = null;
  cancelAnswerTimer();
  cancelRefresh();
  feed.drop();
  source = null;
}

/* On launch, and again whenever the config page has been saved: the
 * interval may have changed, or the weather been hidden or brought back. */
function start() {
  stop();
  if (!refreshMs()) return;   /* hidden: no subscription, no lookups, no location */
  if (typeof Pebble.subscribeToSource !== 'function') {
    useOpenMeteo('this Pebble app has no plugins');
    return;
  }
  try {
    subscription = Pebble.subscribeToSource({
      category: 'weather',
      item: 'location',
      properties: ['temperature', 'condition_code'],
      onData: onPluginData,
      onError: onPluginError
    });
  } catch (e) {
    useOpenMeteo('subscribing failed: ' + e);
    return;
  }
  if (source === null) {
    answerTimer = setTimeout(function onNoAnswer() {
      answerTimer = null;
      useOpenMeteo('the plugin did not answer');
    }, ANSWER_MS);
  }
}

module.exports = { start: start, shown: function shown() { return refreshMs() > 0; } };
