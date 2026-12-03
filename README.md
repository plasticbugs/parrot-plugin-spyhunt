# Spy Hunter

Runs the 1983 arcade game Spy Hunter from your own ROM set.

## Setup

Copy the MAME set `spyhunt.zip` to `/ARCADE` on the SD card. It's the only file the plugin needs (not `midssio.zip` or `midcsd.zip`). Keep the plugin in `/PLUGINS/ARCADE`.

## Controls

- Stick left and right: steer
- Stick up: more gas. The pedal stays where you leave it.
- Stick down: less gas
- Left fire button: machine guns
- Right fire button: gear shift, low or high
- Keypad 4: oil slick
- Keypad 5: missiles
- Keypad 6: smoke screen
- Keypad \* or #: insert a coin
- Keypad 1: start, and call the weapons van
- Keypad 3: settings
- RESET, or both fire buttons and \* held for 2 seconds: back to the cart's menu

A start from standing needs the low gear. When the car has stopped, the plugin puts it in low for you. Shift up when it's at full speed.

## With a USB pad

- Left stick: steer, as far as you push it
- Left stick or d-pad up and down, or ZR and ZL: gas
- Bottom button or R: machine guns
- Right button: gear shift
- Left button: oil slick
- Top button: missiles
- L: smoke screen
- Plus: start, and the weapons van
- Minus: insert a coin
- Home: settings
- Minus and plus held for 2 seconds: back to the cart's menu

Pads need a powered USB hub, because the cart can't power them.

## On the screen

The right side shows the gear (LOW or HI) and the cabinet's lit buttons: GUN, MIS, OIL, SMK and VAN. A white one is ready to use. Drive into the back of the weapons van to pick up a weapon.

## Settings

Press 3 (Home on a pad). Stick up and down picks a line, left and right changes it, and 3 goes back to the game. A change starts the game again.

- GAME TIMER: 1:00 or 1:30
- GEAR SHIFT: the right fire button, or AUTOMATIC. With automatic gears, the right fire button uses the first weapon you have.
- DEMO SOUNDS: sound while nobody plays
- COINS: 1 or 2 coins for a credit. The cabinet came set to 2.

The settings and high scores are saved next to the ROM set, as `spyhunt.dip` and `spyhunt.nv`. MAME's `nvram` file for the game has the same format as `spyhunt.nv`.

## What's different from the arcade

- The picture is smaller: the cabinet's has 480 lines and the console's has 192. It has the console's 15 colors, and the trees and road are drawn more simply so they can scroll.
- The game runs at the arcade's speed. The picture is drawn up to 30 times a second, and less often when you drive fast.
- The sound comes from one speaker instead of two.

## Credits

- Spy Hunter is a trademark of its owner. This plugin isn't made or approved by them.
- MAME's Spy Hunter, SSIO and Cheap Squeak Deluxe drivers, by Aaron Giles, BSD 3-Clause: how the boards work <https://github.com/mamedev/mame>
- MAME's AY-3-8910, by Couriersud, BSD 3-Clause: the sound chips' code
- Parrot Cart plugin template and SDK, by the Parrot Cart contributors, MIT: <https://github.com/plasticbugs/parrot-plugin-template>
- TinyUSB, by Ha Thach and contributors, MIT: <https://github.com/hathach/tinyusb>
- Raspberry Pi Pico SDK, BSD 3-Clause: <https://github.com/raspberrypi/pico-sdk>

Source: <https://github.com/plasticbugs/parrot-plugin-spyhunt>

## License

BSD 3-Clause. See LICENSE. THIRD-PARTY.md lists the parts that came from other projects. No ROMs are included, and none can be downloaded here.

## How it works

The cabinet has three processors, and the plugin runs all of it at the arcade's speed on one of the RP2350's cores at 150 MHz.

- The main Z80 (5 MHz) and the SSIO sound board's Z80 (2 MHz) run the game's own code on the kit's `lib/z80lite`. The two loops where they wait for an interrupt are passed over in one step (`src/spy.c`).
- The SSIO's two AY-3-8910s are the kit's `lib/ay8910` (`src/spysnd.c`).
- The Cheap Squeak Deluxe plays the music on a 68000. Its program does one thing: it reads tunes and adds up 8 voices of 256-byte waves. The plugin doesn't run a 68000. It does the same in C (`src/spycsd.c`), from the board's own ROMs, and makes the same DAC samples as the 68000's program does in MAME. When the ending cuts a tune short it can be one sample out (0.2 ms) from there on. One thing is added: the step from the DAC's rest to a tune's middle level is eased over about 0.15 seconds, because it's a loud pop otherwise.
- The picture is the road's tiles, the sprites and the text, brought to 192 lines and the console's two colors in 8 pixels (`src/spyvid.c`). Four of every five lines and columns are kept. The lines left out are fixed to the road, so it moves as one piece.

The lists run back to back and each has 100 samples, about 5,930 a second.

## Building

```sh
cmake -B build -G Ninja \
  -DPICO_SDK_PATH=$HOME/pico-sdk
ninja -C build
```

This makes `build/SPYHUNT.CVP`.

## Testing

You need your own `spyhunt.zip`. The comparisons with MAME need `midssio.zip` and `midcsd.zip` as well, because MAME does.

- `SPYHUNT_ZIP=/path/to/spyhunt.zip test/run.sh`: the plugin on a model of the console, and its lists on the real kernel in MAME
- `SPYHUNT_ZIP=/path/to/spyhunt.zip sim/test.sh`: the same plugin in the simulator
- `test/sh/build.sh host`: the board on your computer. `host spyhunt.zip FRAMES -pilot 100 -record drive.txt` has a driver play, and writes what it pressed as a script. `test/sh/mc.sh` runs MAME with that script, and `tools/mame-compare/compare.py` compares the two.
- `test/sh/buildplay.sh play`: the plugin's game loop, a list at a time, for pictures and the picture rate
- `test/sh/bench/build.sh` and `run.sh`: the cost of each list on the cart's processor (`tools/armcount`)
