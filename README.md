# Moka

ESP32 firmware for the LilyGO TTGO VGA32 v1.4 board: a standalone Forth computer with a VGA
monitor and a PS/2 keyboard (design: `doc/ref/md/40-design.md`). It runs the ff Forth engine on a
terminal — a VT220 subset on the monitor, mirrored to the serial port — with a line editor and a
line history kept on the SD card; the `board-test` word checks the VGA output, keyboard, mouse
and sound.

The Forth engine [ff](https://github.com/stoneagesoft/ff) is a git submodule, so clone with
submodules (or run `git submodule update --init` in an existing clone).

Requires ESP-IDF 6.1; load its environment first, then use the scripts:

```sh
git clone --recurse-submodules <this repository>
. ~/esp/esp-idf/export.sh   # path to your ESP-IDF 6.1
espsecure generate-signing-key --version 1 moka_signing_key.pem   # once: the signing key
./build.sh                  # build/moka.bin, signed
./install.sh                # flash through /dev/ttyUSB0
./clean.sh                  # remove build/
```

The build signs the firmware with the private key `moka_signing_key.pem` in the project
directory. The key is not in git (`*.pem` is ignored): copy it to every computer you build on and
keep a backup: a board accepts only updates signed with the key its firmware was built with.
The flash holds two firmware slots (`partitions.csv`): `"moka.bin" firmware-update` writes a
signed image from the SD card into the free slot, checks it and restarts into it; the new
firmware confirms itself once the shell has started, otherwise the next start returns to the
previous one. `.firmware` lists the slots. Over Wi-Fi, `firmware-update` takes an address instead
of a file: serve the build directory with `python3 -m http.server 8000` and run
`"http://<computer>:8000/moka.bin" firmware-update`. Plain HTTP is enough, because the signature
proves the image. The write shows a progress bar.

The board can also look for upgrades by itself: `"http://<computer>:8000/moka.bin" upgrade.url pr!`
sets the address, and while Wi-Fi is connected the board checks it about a minute after
connecting and then every `upgrade.check.interval` hours (24 by default); `upgrade-check` checks
at once. Only Moka with a higher version number than the running firmware is taken, so a release
needs a new number in `VERSION`. With `upgrade.auto.enabled` on (the default), a scheduled check
downloads and checks the new firmware in the background, and it starts at the next restart;
`upgrade-check` installs it and restarts at once. With `false upgrade.auto.enabled pr!` the board
only says that new firmware is available.

`.wifi` lists the Wi-Fi networks the board hears (2.4 GHz only). `"Home" wifi.network pr!` and
`"password" wifi.password pr!` set the network to use; the password is kept and shown in plain
text. `wifi-connect` connects, and from then on the board connects at every start, in the
background; `wifi-disconnect` switches the radio off. Wi-Fi keeps its buffers in the board's
PSRAM, so the firmware no longer starts on a board without PSRAM.

Moka keeps its own log in the last 48 KB of the flash (the `log` partition), so the messages that
led to a crash survive the restart. `.log` shows it, `"moka.log" log-save` writes it as text to
the SD card, and `log-clear` erases it; new firmware starts a new log. Warnings and errors always
reach the screen; `true log.debug.enabled pr!` adds the debug messages, and `"vt shell"
log.debug.tags pr!` keeps only the modules you name. The board has no battery clock: once Wi-Fi
connects, it asks the time servers in `ntp.server1` … `ntp.server3`, and `"2026-12-14 15:30"
clock!` sets the clock by hand. `.clock` shows the time in `time.zone` (POSIX TZ, `MSK-3` by
default). The log partition arrives with a USB flash (`./install.sh`): firmware updates don't
change the partition table, and without the partition the log is only shown, not kept.

The build makes `sdkconfig` from `sdkconfig.defaults`, but an existing `sdkconfig` keeps the values
it has. So after `sdkconfig.defaults` changes, the build stops and names the settings that differ:
move `sdkconfig` away and build again.

## Source layout

The whole program is one ESP-IDF component, `src` (see `src/CMakeLists.txt`):

  * `src/main.cpp`: the entry point.
  * `src/app`: the application.
  * `src/tools`: helpers for the board (button, SD card, chip info) and helpers shared by the
    modules below.
  * `src/gfx`, `src/vga`, `src/ps2`, `src/sound`: graphics, VGA output, PS/2 keyboard and mouse,
    and sound (namespaces `moka::gfx`, `moka::vga`, `moka::ps2` and `moka::sound`).
  * `src/vt`: the terminal — a VT220 subset on the VGA screen, PS/2 and UART0 input, the line
    editor (`moka::vt`); the parts that don't depend on ESP-IDF have host tests in `test`
    (`test/run.sh`).
  * `src/shell`: the Forth shell and its words (`moka::shell`).
  * `src/config`: settings kept across restarts in the ESP32's non-volatile storage, NVS
    (`moka::config`).
  * `src/s11n`: conversion of setting values to JSON and back (`moka::s11n`): integers, `float`,
    `bool` and `std::string`, on yyjson; host tests in `test/s11n`.
  * `src/firmware`: firmware updates (`moka::firmware`): writing a signed image into the free
    firmware slot and checking it, the slots and their state, confirming new firmware, and
    version numbers (host tests in `test/firmware`).
  * `src/net`: downloads over HTTP (`moka::net`), for firmware updates over the network.
  * `src/wifi`: the Wi-Fi station (`moka::wifi`): connecting, reconnecting and searching for
    networks.
  * `src/upgrade`: upgrade checks (`moka::upgrade`): the `upgrade.*` properties and the
    background service that checks `upgrade.url` and installs newer firmware; the decision
    whether to take an image has host tests in `test/upgrade`.
  * `src/log`: Moka's log (`moka::log`): choosing messages by level and tag, showing them, and
    keeping them as records without text in a ring of flash sectors; host tests in `test/log`.
    The `MOKA_LOGE` … `MOKA_LOGD` macros are in `src/tools/moka_log.h`.
  * `src/clock`: the clock (`moka::clock`): time servers (SNTP), the time zone and local time;
    host tests in `test/clock`.
  * `src/property`: properties — settings kept across restarts, each declared once with help in
    English and Russian (`moka::property`). Each is a Forth word that leaves its handle:
    `3 video.mode pr!` sets one, `pr@` and `pr-reset` read and reset it, `.pr` lists them all,
    and `man video.mode` explains one.
  * `src/3rdparty`: the yyjson and utf8.h libraries, and the ff submodule, which is built by its
    own `CMakeLists.txt` as a subproject.

The Unicode Terminus 10×18 font tables (`moka::terminal_font`) are not in the repository: the
build generates them in the build directory with `misc/fonts/ttf2font.py` from the console font
`misc/fonts/Uni2-Terminus18x10.psf.gz`.

## FabGL

The graphics, VGA, PS/2 and sound classes and the shared helpers in `src/tools/moka_tools.*` are
derived from [FabGL](http://www.fabgl.com) 1.0.9 by Fabrizio Di Vittorio (GPL-3.0), taken from
its ESP-IDF 6 port (https://github.com/shaeberling/FabGL, branch idf6-port, commit 3f21e97).
`sprite::next_frame()` includes a fix by Dean Belfield from vdp-gl
(https://github.com/AgonConsole8/vdp-gl). `src/ps2/moka_ps2_ulp_macro_ex.cpp` is based on
`ulp_macro.c` from ESP-IDF (Espressif, Apache-2.0).

## License

GPL-3.0, see `LICENSE`. The third-party parts keep their own licences: yyjson and ff are MIT,
utf8.h is public domain, and the Terminus font is SIL OFL 1.1 (`misc/fonts/LICENSE.terminus`).
