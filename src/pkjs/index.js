/*
 * index.js — PebbleKit JS for the Initiative watchface.
 *
 * Settings: Clay builds the config page from config.js and sends the
 * chosen values to the watch itself when the page is saved.
 *
 * Fetches current weather from Open-Meteo (no API key required) using
 * the phone's geolocation and forwards the temperature to the watch
 * via AppMessage. Fires on launch and re-fetches every 30 minutes
 * while the watchface is active. The JS context dies when the
 * watchface is dismissed, so on next launch we fetch again.
 */

var Clay = require('./clay');
var clayConfig = require('./config');
var clay = new Clay(clayConfig);

var WEATHER_REFRESH_MS = 30 * 60 * 1000;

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

function fetchWeather() {
  if (!navigator.geolocation) {
    console.log('geolocation unavailable');
    return;
  }
  navigator.geolocation.getCurrentPosition(
    function onPos(pos) {
      var lat = pos.coords.latitude;
      var lon = pos.coords.longitude;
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
          Pebble.sendAppMessage(
            { 'WEATHER_TEMP': temp, 'WEATHER_CODE': icon },
            function onSent() { console.log('weather sent: ' + temp + 'C'); },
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
    { timeout: 15000, maximumAge: WEATHER_REFRESH_MS, enableHighAccuracy: false }
  );
}

Pebble.addEventListener('ready', function onReady() {
  console.log('pkjs ready');
  fetchWeather();
  setInterval(fetchWeather, WEATHER_REFRESH_MS);
});
