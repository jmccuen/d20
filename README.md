# Initiative

A D&D / TTRPG watchface for Pebble Time 2 and Pebble Round 2, with a
smaller layout for the Pebble Time, Time Steel and Time Round.

Available on the [Pebble Appstore](https://apps.repebble.com/initiative_248860c122f54afda37af156).

## Build

Requires the Pebble SDK.

    pebble build
    pebble install --emulator emery

## Preview and checks without the SDK

`tools/preview` builds `src/c` against a mock `pebble.h` on the host and
renders what the face draws to PNGs and GIFs. It needs Python with Pillow
and a C compiler.

    tools/preview/run.sh              # themes, dice styles, every hour value
    tools/preview/run.sh throw        # a flick, frame by frame
    tools/preview/run.sh static gabbro
    tools/preview/run.sh layouts basalt   # every state of the scene, Time
    tools/preview/verify.sh           # partial repaint against full repaint, emery
    tools/preview/verify.sh gabbro 400

The watch is `emery` (Time 2), `gabbro` (Round 2), `basalt` (Time, Time
Steel) or `chalk` (Time Round).

The store page's files, four GIFs and a banner for each watch, come from
the same renders:

    tools/preview/store.sh            # into output/store

`verify.sh` should end with `0 differ`. The scripts use zig
(`pip install ziglang`) unless `CC` is set. With gcc, link the maths
library and turn off the fortified string checks, which trip on the
mock's tuples:

    CC="gcc -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -Wl,--no-as-needed -lm" tools/preview/verify.sh

## Credits

- Weather data from Open-Meteo
- Wrist-shake dice roll inspired by Vestman's Pokeball watchface

## License

MIT
