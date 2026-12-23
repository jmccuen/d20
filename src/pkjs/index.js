/*
 * index.js — PebbleKit JS for the Initiative watchface.
 *
 * Settings: Clay builds the config page from config.js and sends the
 * chosen values to the watch itself when the page is saved.
 *
 * Fetches current weather from Open-Meteo (no API key required) using
 * the phone's geolocation and forwards the temperature to the watch
 * via AppMessage. Fires on launch and re-fetches while the watchface is
 * active, as often as the "Weather" setting says, or not at all if that
 * is "Hide". The watch is only told when the weather has changed since
 * it was last told, or when what it was told is getting old: a message
 * wakes it and its radio. Each report says how long it is good for
 * (WEATHER_TTL); after that the watch takes the cloud down, so a phone
 * that is away or cannot reach the service does not leave an old figure
 * up. The JS context dies when the watchface is dismissed, so on next
 * launch we fetch and send again.
 *
 * The location is rounded to two decimal places, about a kilometre:
 * plenty for the weather, and not an address.
 */

var Clay = require('./clay');
var clayConfig = require('./config');
var clay = new Clay(clayConfig);

/* Matches the WEATHER_INTERVAL default in config.js. */
var DEFAULT_REFRESH_MIN = 60;

/* The same report is sent again once this old, and never sooner. */
var RESEND_MIN_MS = 60 * 60 * 1000;

/* Open-Meteo reports WMO weather codes; the watch has six icons, in the
 * order of the WeatherIcon enum in src/c/widgets.h. */
var ICON_CLEAR = 0, ICON_PARTLY = 1, ICON_CLOUDY = 2,
    ICON_RAIN = 3, ICON_SNOW = 4, ICON_STORM = 5;

function iconForWmoCode(code) {
  if (code === 0) return ICON_CLEAR;
  if (code === 1 || code === 2) return ICON_PARTLY;
  if (code >= 95) return ICON_STORM;
  if ((code >= 71 && code <= 77) || code === 85 || code === 86) return ICON_SNOW;
  if (code >= 51 && code <= 82) return ICON_RAIN;
  return ICON_CLOUDY;   /* 3 overcast, 45/48 fog, anything unknown */
}

/* The WEATHER_INTERVAL setting, in ms; 0 if the weather is hidden. Clay
 * keeps the saved settings in localStorage under their message keys. */
function refreshMs() {
  var minutes = DEFAULT_REFRESH_MIN;
  try {
    var saved = JSON.parse(localStorage.getItem('clay-settings')) || {};
    var chosen = parseInt(saved.WEATHER_INTERVAL, 10);
    if (chosen === 0 || (chosen >= 5 && chosen <= 24 * 60)) minutes = chosen;
  } catch (e) {
    console.log('weather interval unreadable: ' + e);
  }
  return minutes * 60 * 1000;
}

/* What the watch was last told, as "temp/icon", and when. */
var lastSent = null;
var lastSentAt = 0;

/* An unchanged report is repeated after this long. */
function resendMs() {
  return Math.max(refreshMs(), RESEND_MIN_MS);
}

/* Minutes a report is good for: two repeats, and a lookup's worth of
 * slack, so one missed lookup does not blank the cloud. */
function ttlMinutes() {
  return Math.round((2 * resendMs() + refreshMs()) / 60000);
}

function fetchWeather() {
  if (!refreshMs()) return;   /* hidden: no lookups, no location */
  if (!navigator.geolocation) {
    console.log('geolocation unavailable');
    return;
  }
  navigator.geolocation.getCurrentPosition(
    function onPos(pos) {
      var lat = pos.coords.latitude.toFixed(2);
      var lon = pos.coords.longitude.toFixed(2);
      var url = 'https://api.open-meteo.com/v1/forecast?latitude=' +
                lat + '&longitude=' + lon +
                '&current_weather=true&temperature_unit=celsius';
      var xhr = new XMLHttpRequest();
      xhr.open('GET', url, true);
      xhr.timeout = 10000;
      xhr.onload = function onLoad() {
        if (xhr.status < 200 || xhr.status >= 300) {
          console.log('weather http ' + xhr.status);
          return;
        }
        try {
          var data = JSON.parse(xhr.responseText);
          var temp = Math.round(data.current_weather.temperature);
          var icon = iconForWmoCode(data.current_weather.weathercode);
          var report = temp + '/' + icon;
          if (report === lastSent && Date.now() - lastSentAt < resendMs()) {
            console.log('weather unchanged: ' + temp + 'C');
            return;
          }
          Pebble.sendAppMessage(
            { 'WEATHER_TEMP': temp, 'WEATHER_CODE': icon,
              'WEATHER_TTL': ttlMinutes() },
            function onSent() {
              lastSent = report;
              lastSentAt = Date.now();
              console.log('weather sent: ' + temp + 'C');
            },
            function onFail(e) {
              console.log('weather send failed: ' + JSON.stringify(e));
            }
          );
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

var refreshTimer = null;

/* One timer at a time, re-read from the setting every time it is set. */
function scheduleRefresh() {
  if (refreshTimer !== null) clearTimeout(refreshTimer);
  refreshTimer = null;
  if (!refreshMs()) return;
  refreshTimer = setTimeout(function onRefresh() {
    refreshTimer = null;
    fetchWeather();
    scheduleRefresh();
  }, refreshMs());
}

Pebble.addEventListener('ready', function onReady() {
  console.log('pkjs ready');
  fetchWeather();
  scheduleRefresh();
});

/* The config page was saved: the interval may have changed, or the
 * weather been turned back on. Deferred so that Clay's own handler for
 * this event has stored the new settings whichever of the two runs
 * first. */
Pebble.addEventListener('webviewclosed', function onConfigClosed() {
  setTimeout(function onSettled() {
    fetchWeather();
    scheduleRefresh();
  }, 0);
});
