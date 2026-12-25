# Initiative

A D&D / TTRPG watchface for Pebble Time 2 and Pebble Round 2, with a
smaller layout for the Pebble Time, Time Steel and Time Round.

Available on the [Pebble Appstore](https://apps.repebble.com/initiative_248860c122f54afda37af156).

## Build

Requires the Pebble SDK.

    pebble build
    pebble install --emulator emery

Building needs SDK 4.44 or later and pebble-tool 5.1.0 or later: they
pack the plugin (below) into the pbw.

## Plugins

With the Pebble app 2.0 or later the face uses the app's plugins, and has
one of its own. In an older app, or another one, all three do nothing and
the weather comes from Open-Meteo as before.

- **Weather.** The cloud shows the weather for the first of your weather
  locations in the Pebble app, from whichever weather plugin you use
  there. Open-Meteo is asked only while the plugin has nothing to give.
- **Complication.** Off until turned on in the face's settings. The banner
  then leads with the first of your complications (Pebble app: Settings,
  Plugins, Complications) that fits it, in place of the day count:
  "84% · Wed 27 May". The temperature and the conditions are passed over
  while the cloud shows them.
- **Dice.** The pbw carries a plugin, `src/plugin/index.js`, with a
  `roll_dice` action (a d20 unless told otherwise: `count`, `sides`,
  `modifier`) and a `dice/roll` source listing the latest rolls. Index and
  other apps can use both. A plain d20 rolled this way is thrown on the
  face too, if it is showing.

The phone's side of all this runs without a phone:

    node tools/pkjs/check.js

It should end with `0 failed`.

## Preview and checks without the SDK

`tools/preview` builds `src/c` against a mock `pebble.h` on the host and
renders what the face draws to PNGs and GIFs. It needs Python with Pillow
and a C compiler.

    tools/preview/run.sh              # themes, dice styles, every hour value
    tools/preview/run.sh throw        # a flick, frame by frame
    tools/preview/run.sh static gabbro
    tools/preview/run.sh layouts basalt   # every state of the scene, Time
    tools/preview/run.sh plugins      # a complication, and a D20 rolled on the phone
    tools/preview/verify.sh           # partial repaint against full repaint, emery
    tools/preview/verify.sh gabbro 400

The watch is `emery` (Time 2), `gabbro` (Round 2), `basalt` (Time, Time
Steel) or `chalk` (Time Round).

The store page's files, five GIFs and a banner for each watch, come from
the same renders. The fifth GIF is the face with the plugins at work, a
complication leading the banner and a D20 rolled on the phone:

    tools/preview/store.sh            # into output/store

`verify.sh` should end with `0 differ`. The scripts use zig
(`pip install ziglang`) unless `CC` is set. With gcc, link the maths
library and turn off the fortified string checks, which trip on the
mock's tuples:

    CC="gcc -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -Wl,--no-as-needed -lm" tools/preview/verify.sh

## Credits

- Weather data from the Pebble app's weather plugin, or from Open-Meteo
- Wrist-shake dice roll inspired by Vestman's Pokeball watchface

## License

MIT
