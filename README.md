# Cap-LoRa-1262

LoRa chat application for M5Stack CardputerZero and the SX1262 radio built
into the Cap LoRa-1262 accessory.

## Features

- Send and receive LoRa text messages, including Japanese text
- Type Japanese with fcitx5, the same input method the CardputerZero launcher uses
- Show radio status, RSSI/SNR, SPI probe results, and initialization diagnostics
- Use an SDL desktop display for UI development without Cap hardware

## Dependencies

Run the bootstrap script once after cloning this repository:

```bash
./bootstrap.sh
```

It fetches `lvgl`, `spdlog`, `smooth_ui_toolkit`, RadioLib, and `pigweed` under
`dependencies/`. RadioLib supplies the SX1262 driver. Device builds compile
Pigweed's `pw_spi_linux`, `pw_i2c_linux`, and `pw_digital_io_linux` Linux
userspace drivers (with their Pigweed dependencies) into the binary; SDL builds
do not use Pigweed.
SDL builds require SDL2 development files.

The bootstrap script also fetches the CardputerZero launcher (`launcher`,
`feature/jpinput` branch). Device builds compile only its fcitx5 D-Bus client
and key helpers, for Japanese input. Japanese support also needs FreeType
(`libfreetype-dev`) in every build, and GLib/GIO (`libglib2.0-dev`) in device
builds. `CAP_LORA_JAPANESE_INPUT` (default `AUTO`) turns it on when these are
found; set it to `ON` to make missing ones an error, or `OFF` to build without
Japanese support. Debian packages are always built with `ON`. The fcitx5 bridge
test also needs `dbus-run-session` (`dbus-daemon`).

## Build

For SDL desktop testing:

```bash
cmake -S . -B build/sdl -DCAP_LORA_USE_SDL=ON
cmake --build build/sdl -j8
```

For a native CardputerZero build:

```bash
cmake -S . -B build/cp0 -DCAP_LORA_USE_SDL=OFF
cmake --build build/cp0 -j8
```

The desktop and device binaries are written to `dist/sdl/` and `dist/device/`
respectively.

Run the SDL tests locally with:

```bash
cmake -S . -B build/tests -DCAP_LORA_USE_SDL=ON -DBUILD_TESTING=ON
cmake --build build/tests -j8
ctest --test-dir build/tests --output-on-failure
```

GitHub Actions runs only the device test suite (`CAP_LORA_USE_SDL=OFF`) and
builds the Debian package. SDL builds and tests are reserved for local development.

Startup and shutdown logs are flushed immediately so they survive the forced
shutdown deadline. LVGL warnings and assertion failures include their source
location. The shutdown signal test enables `SPDLOG_LEVEL=debug` to log each
main-loop phase and prints the process exit code and captured logs on failure.
Set `SPDLOG_LEVEL=debug` when running manually to collect the same diagnostics.

## Usage

Run the SDL build with:

```bash
CAP_LORA_SDL_ZOOM=2 ./dist/sdl/Cap-LoRa-1262
```

The radio regulations notice defaults to **Decline**, which exits the app.
Press `C` or Right to select **Accept**, then Enter to confirm. Press `7` or
Space to toggle **Don't show again** before accepting. Select a radio region
to enable LoRa. If you skip setup, the app opens with the radio off.
Open Info and press `S` to return to the region picker. After upgrading from a
version with individual frequency and power settings, select your region again.
The updated notice appears once on upgrade before it can be dismissed again.

Use `Z`/`C` or Left/Right to cycle through regions. The picker shows the
frequency, conducted TX power, duty cycle, and bandwidth before you save.
Press Enter to save or Esc to skip or cancel. Other Cap Chat devices must use
the same region to communicate.

The picker lists the Meshtastic region table through `NP_865` in table order.
Regions that cannot fit a full channel in the Cap's 868–923 MHz hardware
range show the table's frequency range, power limit, and duty cycle with Save
disabled. For supported regions, the carrier is centered in the overlap and
power is capped at the Cap's 22 dBm maximum. The app tracks
transmit airtime over a rolling hour while it is running. Choose the region
for your location and follow the applicable rules for point-to-point
operation. [Meshtastic region table](https://meshtastic.org/docs/configuration/radio/lora/#region) · [Cap specifications](https://docs.m5stack.com/en/cap/Cap_LoRa-1262)

`JP` differs from the Meshtastic table so that it stays within the Cap
LoRa-1262's Japanese technical conformity certification (922.0–923.4 MHz,
1.5–5.0 mW) and ARIB STD-T108:

- 922.2 MHz (unit channel 32), 125 kHz, SF11, 5 dBm (about 3.2 mW).
- Carrier sense before every frame: at least 5 ms of instantaneous RSSI
  below −80 dBm, otherwise the send fails with "Channel busy".
- At most 4 s per transmission (a full 127-byte frame is about 2.9 s at
  SF11) and at least 50 ms pause after each transmission.
- At most 360 s of transmit time per rolling hour (10% duty).

JP devices running an earlier version (921.75 MHz, SF12) cannot talk to
this version.

Key controls:

- `Z`/`C` or Left/Right: switch between Messages and Info
- `F`/`X` or Up/Down: select a message or scroll Info; `Fn+F`/`Fn+X` selects messages
- Enter: compose a message or reply to the selected message
- `Ctrl+C`/`Ctrl+V`: copy the selected message or paste into the editor
- `Fn+H` (`H` on desktop): open Help; Esc closes it
- Esc: close a dialog or exit

### Auto reply

The app can answer received messages by itself. On the Info page, press `A`
to switch between the modes, and `E` to edit the away message. While a mode is
on, `AUTO: SIGNAL` or `AUTO: AWAY` is shown at the top right of Messages.

| Mode | Reply |
| --- | --- |
| Off | No automatic replies (default) |
| Signal test | Every received message is answered with the signal it arrived with, for example `[Auto] RSSI -87 dBm, SNR 6.5 dB`. Use it on one device to measure range from another. |
| Away message | Each sender gets your away message (100 bytes max; Japanese input works) once in 10 minutes. |

- Auto replies quote the message they answer and start with `[Auto] `. A
  message that starts with `[Auto] ` is never answered automatically, so two
  devices with auto reply on do not answer each other forever.
- The app waits a random 0.5 to 2.5 s before replying, so devices that hear the
  same message do not all transmit at once. It sends at most one auto reply
  every 5 s and never more than one is waiting.
- Auto replies follow the region's rules like any other message (duty cycle,
  and in JP carrier sense). A reply the radio cannot send is dropped, not
  retried later; a busy channel is retried for up to 10 s.
- The mode and the away message are saved in `~/.config/Cap-LoRa-1262/auto-reply`
  and kept across restarts.

### Japanese input

Japanese input uses fcitx5 with mozc, anthy, or skk, set up on the device for
the launcher's Japanese input (`applaunch-fcitx5-*` packages; see the launcher's
`docs/ime-fcitx5.ja.md`). The app runs as a separate process and opens its own
fcitx5 input context on the session bus.

- In the message editor, `Ctrl+Space` switches between Japanese and direct
  input. A badge in the top right shows the mode (`あ` or `A`).
- Type romaji. The unconverted text and the candidates appear at the bottom of
  the screen. Space converts and picks the next candidate, Enter confirms, Esc
  cancels, and Backspace deletes. With nothing being converted, Enter sends the
  message and Esc closes the editor, as before.
- In Japanese mode, typing on the message list opens the editor with that key as
  the first key of the composition.
- Nicknames stay ASCII, so Japanese input is off in the nickname editor.
- Messages are limited in bytes (116, or 107 when replying), and a Japanese
  character takes 3 bytes, so a message holds about 38 Japanese characters.
- The launcher setting Settings > Keyboard > Japanese Input also applies to this
  app, read when the app starts. If fcitx5 is not running, keys go straight to
  the app.

Japanese text, both received and typed, is drawn with the Noto Sans CJK font
installed by APPLaunch (`/usr/share/APPLaunch/share/font/NotoSansCJK-Regular.ttc`),
or by `fonts-noto-cjk` on a desktop. Without the font, Japanese characters are
shown as boxes. The SDL build shows Japanese text but has no Japanese input.

| Variable | Purpose |
| --- | --- |
| `CAP_LORA_CJK_FONT` | Path of the CJK font to use instead of the default locations |
| `CP0_IME` | `0` turns Japanese input off, overriding the launcher setting |
| `CP0_IME_KEY_TIMEOUT_MS` | How long to wait for fcitx5 to answer each key (default 800 ms, 50 to 10000) |
| `CP0_IME_BADGE` | `0` hides the input mode badge |

The SDL build displays the complete LoRa UI and uses a simulated backend for
initialization, send, and receive/echo testing. It does not access SPI, GPIO,
or I2C; real hardware initialization is performed only by a device build on a
CardputerZero with the Cap attached.

## Hardware

The device build initializes the Cap's SX1262 over SPI and controls reset,
busy, IRQ, and power through the CardputerZero GPIO/I2C interfaces. The
backend accepts these optional environment-variable overrides (the defaults
match the CardputerZero Cap wiring):

| Variable | Purpose |
| --- | --- |
| `LORA_SPI_DEV` | Explicit SPI device path (otherwise probes `/dev/spidev0.1`, then `/dev/spidev0.0`) |
| `LORA_RST_CHIP`, `LORA_RST_OFFSET` | GPIO chip and line for SX1262 reset |
| `LORA_BUSY_CHIP`, `LORA_BUSY_OFFSET` | GPIO chip and line for SX1262 BUSY |
| `LORA_IRQ_CHIP`, `LORA_IRQ_OFFSET` | GPIO chip and line for SX1262 IRQ |
| `HAT_5VOUT_CHIP`, `HAT_5VOUT_OFFSET` | Explicit active-low GPIO override for the 5V rail; both values must be set |

The Debian package launches the app as the APPLaunch user. That user must be a
member of the `video`, `input`, `gpio`, `spi`, and `i2c` groups, as configured
by the CardputerZero image. A package udev rule grants the `gpio` group write
access only to `ext_5v_out/brightness`; the UI and radio protocol code do not
run as root.

Radio initialization errors and SPI/GPIO diagnostics are shown in the app.

## Package

The executable is installed below `/usr/share/Cap-LoRa-1262/`. The package
installs its icon in APPLaunch's shared image directory and its desktop entry
under `/usr/share/APPLaunch/applications/`; these are the paths used by the
CardputerZero launcher for dynamic applications. Keeping only these launcher
integration files in APPLaunch preserves separation from the LoRa source and
executable.

When removing the legacy built-in LoRa page from APPLaunch, keep the
launcher's `lora` display-order token. The desktop entry uses `Name=LoRa`, and
that token keeps this external application in the same position as the former
built-in entry. Disable APPLaunch's `CONFIG_CP0_LVGL_INIT_LORA` (and its
RadioLib component if no other consumer remains) before deleting the shared
cp0 LoRa sources.

Build the CardputerZero `arm64` Debian package on an x86 Linux or WSL2 host with
the Docker wrapper:

```bash
./packaging/docker/package_deb.sh
```

The Docker packager downloads the CardputerZero BSP over HTTPS and verifies the
published SHA-256 for `v0.0.4`. For another BSP release, set both
`BSP_VERSION`/`BSP_URL` and its 64-character `BSP_SHA256` before running the
wrapper. An unverified archive is refused by default; only a trusted local
mirror should use `CAP_LORA_ALLOW_UNVERIFIED_BSP=1`.

To package natively on a CardputerZero instead, run:

```bash
./packaging/deb/package_deb.sh
```

The generated package is written to `dist/`:

```text
dist/m5cardputerzero-cap-lora-1262_<version>_m5stack1_arm64.deb
```

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for dependency licenses.
