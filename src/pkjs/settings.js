/*
 * settings.js — the saved settings, for the phone's side of the face.
 *
 * Clay keeps what the config page saved in localStorage, under the
 * message keys. Until the page has been saved once there is nothing
 * there, and each caller's default stands in: it has to match the
 * setting's defaultValue in config.js.
 */

function saved() {
  try {
    return JSON.parse(localStorage.getItem('clay-settings')) || {};
  } catch (e) {
    console.log('settings unreadable: ' + e);
    return {};
  }
}

/* A setting that is a number of minutes, from 5 to a day, or 0 for off. */
function minutes(key, fallback) {
  var chosen = parseInt(saved()[key], 10);
  if (chosen === 0 || (chosen >= 5 && chosen <= 24 * 60)) return chosen;
  return fallback;
}

module.exports = { minutes: minutes };
