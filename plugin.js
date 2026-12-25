/*
 * plugin.js — Initiative's plugin: dice, rolled on the phone.
 *
 * It is at the top of the project and not under src/: CloudPebble takes
 * everything in src/ outside src/pkjs for the watch's C sources, and
 * leaves a script there out of the build. plugin.js here is also where
 * the SDK looks when package.json names no script.
 *
 * The Pebble app (2.0 and later) runs this by itself, whether the face
 * is showing or not, for whoever asks: the Index assistant ("roll for
 * initiative"), a dashboard tile, another watchface. package.json
 * declares what it offers, under pebble.plugin:
 *
 *   roll_dice   an action: `count` dice of `sides` sides, plus `modifier`.
 *               A D20 by default, so it can be fired with no arguments.
 *   dice/roll   a source: the latest rolls, newest first.
 *
 * A plugin is started afresh for every request, so the rolls are kept in
 * localStorage. It has no way to the watch. The face's own PebbleKit JS
 * reads dice/roll (src/pkjs/rolls.js), and a plain D20 is thrown there
 * too, to the number given out here.
 */

var ROLLS_KEY = 'initiative-rolls';
var KEEP = 10;

/* Newest first: { n, dice, total, min, max, detail, at }. */
function rolls() {
  try {
    var kept = JSON.parse(localStorage.getItem(ROLLS_KEY) || '[]');
    return Array.isArray(kept) ? kept : [];
  } catch (e) {
    return [];
  }
}

/* A whole number from an argument that may have come as a string, or
 * `fallback` if there was none; null if it is not one from min to max. */
function whole(value, fallback, min, max) {
  if (value === undefined || value === null || value === '') return fallback;
  var n = Number(value);
  if (Math.floor(n) !== n || n < min || n > max) return null;
  return n;
}

function rollDie(sides) {
  return 1 + Math.floor(Math.random() * sides);
}

/* "d20", "2d6", "d20+5", "4d6-1". */
function diceName(count, sides, modifier) {
  return (count > 1 ? count : '') + 'd' + sides +
         (modifier > 0 ? '+' + modifier : modifier < 0 ? String(modifier) : '');
}

Pebble.registerSourceHandler(function onSource(request, respond) {
  if (!request || request.category !== 'dice' || request.item !== 'roll') {
    respond.error('INVALID_REQUEST', 'Initiative serves dice/roll.');
    return;
  }
  respond.data({
    instances: rolls().map(function toInstance(roll) {
      return {
        instanceId: String(roll.n),
        properties: {
          name: { shortText: { text: roll.dice } },
          result: {
            shortText: { text: String(roll.total) },
            longText: { text: roll.detail },
            numericValue: { value: roll.total, min: roll.min, max: roll.max }
          },
          rolled_at: { timestamp: { value: roll.at } }
        }
      };
    })
  });
});

Pebble.registerActionHandler(function onAction(request, respond) {
  if (!request || request.action !== 'roll_dice') {
    respond.error('INVALID_REQUEST', 'Initiative has one action, roll_dice.');
    return;
  }
  var args = request.args || {};
  var sides = whole(args.sides, 20, 2, 1000);
  var count = whole(args.count, 1, 1, 20);
  var modifier = whole(args.modifier, 0, -1000, 1000);
  if (sides === null || count === null || modifier === null) {
    respond.error('INVALID_ARGS', 'sides is a whole number from 2 to 1000, count from 1 to 20, ' +
                                  'modifier from -1000 to 1000.');
    return;
  }

  var faces = [];
  var total = modifier;
  for (var i = 0; i < count; i++) {
    faces.push(rollDie(sides));
    total += faces[i];
  }
  var dice = diceName(count, sides, modifier);
  /* "d20: 17", "2d6+3: 4 + 5 + 3 = 12". */
  var detail = dice + ': ';
  if (count > 1 || modifier !== 0) {
    detail += faces.join(' + ') +
              (modifier > 0 ? ' + ' + modifier : modifier < 0 ? ' - ' + (-modifier) : '') + ' = ';
  }
  detail += total;
  if (count === 1 && sides === 20 && (faces[0] === 20 || faces[0] === 1)) {
    detail += ' (natural ' + faces[0] + ')';
  }

  var kept = rolls();
  kept.unshift({
    n: (kept.length ? Number(kept[0].n) || 0 : 0) + 1,
    dice: dice,
    total: total,
    min: count + modifier,
    max: count * sides + modifier,
    detail: detail,
    at: Math.floor(Date.now() / 1000)
  });
  localStorage.setItem(ROLLS_KEY, JSON.stringify(kept.slice(0, KEEP)));

  /* dice/roll has changed: whoever is subscribed to it is told now. */
  respond.ok({ text: detail, refreshed: ['dice/roll'] });
});
