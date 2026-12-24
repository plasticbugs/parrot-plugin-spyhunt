# Spy Hunter: Runs the arcade game Spy Hunter from your own ROM set.
#
#   cmake -B build -G Ninja -DPICO_SDK_PATH=$HOME/pico-sdk
#   ninja -C build                     -> build/SPYHUNT.CVP
#
# and copy the .CVP into the card's /PLUGINS folder (docs/getting-started.md).
# Made by tools/new-plugin.py.
cmake_minimum_required(VERSION 3.13)
include(cmake/parrotcart.cmake)
project(spy_hunter C CXX ASM)
parrotcart_init()

# The same source makes the same file, whenever and wherever it's built (your
# Mac today, GitHub's release build tomorrow): __DATE__ and __TIME__ come from
# SOURCE_DATE_EPOCH, fixed here (2026-12-03).
set(BUILD_EPOCH 1796256000)
set(CMAKE_C_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})
set(CMAKE_CXX_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})

add_executable(spy_hunter
    src/main.c src/game.c
    src/spy.c src/spycsd.c src/spysnd.c     # the board: the CPUs and the sound
    src/spyvid.c src/spyrom.c               # its picture, and the ROMs decoded
    ${PARROTCART_DIR}/lib/z80lite/z80lite.c
    ${PARROTCART_DIR}/lib/ay8910/ay8910.c
    ${PARROTCART_DIR}/lib/arcade/arclist.c ${PARROTCART_DIR}/lib/arcade/arcdac.c
    ${PARROTCART_DIR}/lib/arcade/arcscreen.c ${PARROTCART_DIR}/lib/arcade/arcroms.c
    ${PARROTCART_DIR}/lib/dips/dips.c ${PARROTCART_DIR}/lib/dips/dipscard.c
    ${PARROTCART_SDK}/sdk/swzip.c)
parrotcart_frames(spy_hunter BACK_TO_BACK)      # a whole list of samples and changes every 16.9 ms

# What runs all the time is built for speed, the rest for size.
target_compile_options(spy_hunter PRIVATE -O2)
set_source_files_properties(
    src/game.c src/spy.c src/spycsd.c src/spysnd.c src/spyvid.c
    ${PARROTCART_DIR}/lib/z80lite/z80lite.c
    ${PARROTCART_DIR}/lib/ay8910/ay8910.c
    ${PARROTCART_DIR}/lib/arcade/arclist.c ${PARROTCART_DIR}/lib/arcade/arcdac.c
    ${PARROTCART_DIR}/lib/arcade/arcscreen.c
    PROPERTIES COMPILE_OPTIONS "-O3;-fno-data-sections")
set_source_files_properties(
    src/main.c src/spyrom.c
    ${PARROTCART_DIR}/lib/arcade/arcroms.c ${PARROTCART_SDK}/sdk/swzip.c
    PROPERTIES COMPILE_OPTIONS "-Os")

# USB game pads, and the card for the ROMs, the settings and the high scores
cvcart_features(spy_hunter PADS CARD)

# The plugin (docs/plugin-rules.md): the ID is yours for good; the version
# is the release's tag without its v.
cvcart_plugin(spy_hunter ID parrotcart.spyhunt NAME "Spy Hunter" VERSION 0.1.2 BY "Parrot Cart"
              NEEDS /ARCADE/spyhunt.zip USES dips
              ICON src/icon.txt README CART-README.md FILE SPYHUNT.CVP)
