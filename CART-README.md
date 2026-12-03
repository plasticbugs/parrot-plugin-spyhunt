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

BSD 3-Clause license. Source: <https://github.com/plasticbugs/parrot-plugin-spyhunt>
