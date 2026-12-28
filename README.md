# Mixeer Companion

The desktop companion app for [Mixeer](https://github.com/ni2clas/Mixeer),
a motorized fader controller. It talks to the device over USB and is meant to
keep its channels and the computer's audio volumes in step: move a fader and
the volume follows, change the volume on the computer and the fader moves.

C++20 with Qt 6 (Qt Quick for the UI). Linux first; the structure keeps
Windows and macOS in reach (Qt everywhere, one audio backend per platform).

**Status:** skeleton. The protocol layer and a first UI work: the app
connects, shows the channel slots, and sets values and mute. The audio side
is not written yet; see [Roadmap](#roadmap).

## Getting started

```sh
nix-shell                                   # Qt 6, CMake, Ninja, libpulse
cmake -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure

./build/src/app/mixeer-companion                        # choose the port in the window
./build/src/app/mixeer-companion --port /dev/ttyUSB0
./build/src/app/mixeer-companion --sim ../Mixeer/firmware/bin/native64/mixeer.elf
```

Without Nix you need Qt ≥ 6.5 (Base, Declarative, SerialPort), CMake ≥ 3.21
and a C++20 compiler.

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
src/app/                 the Qt Quick application
  device_controller.cpp    connect / disconnect / reconnect, exposed to QML
  channel_model.cpp        channel slots as a list model
  qml/                     Main.qml, ChannelStrip.qml
tests/
  tst_framing.cpp          COBS / CRC vectors, also checked against the Python tool
  tst_messages.cpp         encoding and decoding, malformed input
  tst_device.cpp           session logic against a scripted fake transport
  tst_simulator.cpp        end to end against the native64 simulator
                           (skipped if it isn't built; -DMIXEER_SIM_ELF=... to point at it)
```

**Coalescing.** A dragged slider produces far more values than a motor can
follow. `Device::setValue` keeps at most one `SET_VALUE` per channel in
flight; newer values replace each other, and only the latest goes out when
the ACK arrives. A hand on the fader (a `VALUE` notification) drops values
still waiting.

## Roadmap

1. **Audio backend (Linux)**: an `AudioBackend` interface with a libpulse
   implementation (works with PipeWire through pipewire-pulse): volume and
   mute of the default output and input, with change notifications.
2. **Sync engine**: bind a channel to the default output or input; sync value
   and mute both ways without feedback loops (suppress echoes of what was
   just set, deadband); cubic fader-to-volume curve; bindings stored with
   QSettings.
3. Tray icon, start minimized, autostart.
4. Port discovery: probe candidate ports with `HELLO`, remember the device.
5. Later: any sink / source, per-application streams, calibration in the
   UI, Windows (WASAPI) and macOS (CoreAudio) backends, BLE / IP transports.

## License

Apache 2.0, see [LICENSE](LICENSE).
