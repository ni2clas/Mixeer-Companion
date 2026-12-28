# Mixeer Companion

The desktop companion app for [Mixeer](https://github.com/ni2clas/Mixeer),
a motorized fader controller. It talks to the device over USB and is meant to
keep its channels and the computer's audio volumes in step: move a fader and
the volume follows, change the volume on the computer and the fader moves.

C++20 with Qt 6 (Qt Quick for the UI). Linux first; the structure keeps
Windows and macOS in reach (Qt everywhere, one audio backend per platform).

**Status:** early, but it does the job: bind a channel to the computer's
default output or input (the picker under each channel strip), and fader
or encoder and volume follow each other, mute included. Bindings are kept
per board. See [Roadmap](#roadmap) for what's next.

## Getting started

```sh
nix-shell                     # Qt 6, CMake, Ninja, libpulse, pulseaudio
make                          # configure (first time) and build into build/
make test                     # all tests
make run                      # start the app, choose the port in the window
make run ARGS="--port /dev/ttyUSB0"
make run-sim                  # on the simulator (../Mixeer/firmware/bin/native64/mixeer.elf)
make help                     # all targets and variables
```

| Target | |
|---|---|
| `make` / `make build` | configure on first use, then build app and tests |
| `make test` | build, then run all tests |
| `make run`, `make run-sim` | start the app (`ARGS="..."` for options), or on the simulator |
| `make install` | install under `PREFIX` (default `/usr/local`) |
| `make asan` | tests with AddressSanitizer + UBSan, in `build-asan/` |
| `make configure` | reconfigure, e.g. `make configure BUILD_TYPE=Release` |
| `make clean`, `make distclean` | remove build outputs / the build directories |

Variables: `BUILD_DIR` (`build`), `BUILD_TYPE` (`Debug`), `GENERATOR`
(Ninja if installed), `PREFIX`, `SIM_ELF` (the simulator, default
`../Mixeer/firmware/bin/native64/mixeer.elf`). A changed `BUILD_TYPE` or
`PREFIX` takes effect with `make configure`.

The app's options, for `ARGS` or when starting `build/src/app/mixeer-companion`
directly:

| Option | |
|---|---|
| `--port <port>` | connect to a serial port at start |
| `--sim <elf>` | connect to the native64 simulator |
| `--pulse-server <server>` | another sound server, e.g. `unix:/path/to/socket` |

Plain CMake works as well: `cmake -B build -G Ninja && cmake --build build`.

Without Nix you need Qt ≥ 6.5 (Base, Declarative, SerialPort), libpulse
(`libpulse-dev` / `pulseaudio-libs-devel`), CMake ≥ 3.21 and a C++20
compiler. `tst_pulse` also needs the `pulseaudio` daemon and `pactl`; it is
skipped without them.

`--sim` runs the firmware's native64 simulator (built with
`make -C firmware BOARD=native64 all` in the firmware repository) and talks
to it over its stdin/stdout. No hardware needed.

On Linux the serial port must be accessible to your user, usually via the
`dialout` group (`uucp` on some distributions).

## The protocol

The device and the app follow
[docs/protocol.md](https://github.com/ni2clas/Mixeer/blob/main/docs/protocol.md)
in the firmware repository: CBOR messages in COBS frames with a CRC-16, over
USB serial at 115200 8N1. The serial port is shared with the device's shell,
so the app ignores text between frames.

Serial ports of USB-UART bridges (CP210x, CH34x, FTDI: the ESP32 DevKits) are
opened with DTR and RTS deasserted, because those lines reset the board;
native USB ports (ESP32-S3, nRF52840, SAMD21) with DTR asserted, because
RIOT's CDC ACM only sends while it is. Opening a bridge's port can still
reset the board, so the app retries `HELLO` for up to 6 s.

## Audio

The Linux backend uses the PulseAudio client API, libpulse. On current
distributions PipeWire serves that API (pipewire-pulse), so the same code
works on both. It follows the default sink and source (switching devices
elsewhere switches here too), sees changes made by any other program, and
keeps the balance between channels when it sets a volume.

Volumes are 0.0 – 1.0 for 0 – 100 % as the desktop's volume controls show
them. PulseAudio's scale is already cubic (perceptual), so a linear fader
maps onto it directly.

libpulse runs in its own thread (`pa_threaded_mainloop`); its callbacks only
post results to the Qt thread, where all state lives. Like the device side,
it keeps one change per endpoint in flight and sends only the latest one
next. When the sound server goes away, it reconnects every 2 s.

## Sync

`SyncEngine` (`src/sync/`) binds channels to the default output or input:

- **Binding, connecting, a new default device:** the computer wins. Its
  volume is the current truth; the fader moves there.
- **Afterwards the last one to move wins.** A hand on a fader or encoder sets
  the volume; a volume change elsewhere moves the fader. Mute likewise.
- **Range:** the fader ends at 100 %. Moving it sets at most 100 %, also when
  the volume was boosted elsewhere; a boost made elsewhere stays until the
  fader moves (the fader sits at the top meanwhile).
- **Echoes:** while a hand moves a channel, the sound server reports the
  volumes it was set to, often older ones than where the hand is now. Those
  changes are not sent back to the device while the hand is active and for
  400 ms after; then both sides are compared once and the fader's last value
  wins. Channels bound to the same target follow it then.
- Differences of up to 2 counts (0.2 %) are rounding and ignored.

Bindings are stored with QSettings (`~/.config/Mixeer/mixeer-companion.conf`),
per board name.

## Layout

```
src/protocol/            library, Qt Core + SerialPort only, no GUI
  framing.cpp              COBS, CRC-16/CCITT-FALSE, frame reader (splits off shell text)
  messages.cpp             CBOR encoding / decoding of all protocol v1 messages
  transport.hpp            byte stream interface
  serial_transport.cpp     USB serial (QSerialPort), DTR policy
  process_transport.cpp    native64 simulator via stdin/stdout
  device.cpp               session: HELLO handshake with retries, request ids and
                           timeouts, channel cache, notifications, coalescing
src/audio/               library, the computer's audio
  audio_backend.hpp        interface: default output / input, volume, mute, changes
  pulse_backend.cpp        PulseAudio / PipeWire (Linux)
  null_backend.cpp         other platforms, for now: never available
src/sync/                library, binds channels to the computer's audio
  sync_engine.cpp          who wins, echo suppression, shared targets
src/app/                 the Qt Quick application
  device_controller.cpp    connect / disconnect / reconnect, owns the sync engine,
                           loads / saves bindings
  channel_model.cpp        channel slots as a list model
  audio_endpoint_controller.cpp  default output / input for QML
  qml/                     Main.qml, ChannelStrip.qml, AudioStrip.qml
tests/
  tst_framing.cpp          COBS / CRC vectors, also checked against the Python tool
  tst_messages.cpp         encoding and decoding, malformed input
  tst_device.cpp           session logic against a scripted fake transport
  tst_simulator.cpp        end to end against the native64 simulator
                           (skipped if it isn't built; -DMIXEER_SIM_ELF=... to point at it)
  tst_pulse.cpp            PulseBackend against a private PulseAudio daemon with null
                           devices, started in a temporary directory: never touches
                           your own sound server
  tst_sync.cpp             SyncEngine against fakes: who wins, echoes, mute, boost,
                           shared targets
  tst_sync_e2e.cpp         simulator + private PulseAudio daemon + SyncEngine
```

**Coalescing.** A dragged slider produces far more values than a motor can
follow. `Device::setValue` keeps at most one `SET_VALUE` per channel in
flight; newer values replace each other, and only the latest goes out when
the ACK arrives. A hand on the fader (a `VALUE` notification) drops values
still waiting.

## Roadmap

1. ~~**Audio backend (Linux)**~~: done, see [Audio](#audio).
2. ~~**Sync engine**~~: done, see [Sync](#sync).
3. Tray icon, start minimized, autostart.
4. Port discovery: probe candidate ports with `HELLO`, remember the device.
5. Later: any sink / source, per-application streams, calibration in the
   UI, Windows (WASAPI) and macOS (CoreAudio) backends, BLE / IP transports.

## License

Apache 2.0, see [LICENSE](LICENSE).
