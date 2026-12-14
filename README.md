# e-ink-apps

Custom firmware for the Xteink X4 e-ink reader that turns it into an app/widget display.

- Apps come in **kinds** (like classes) and **instances** (like objects). Each instance has its own name and its own JSON config on the SD card (`/apps/*.json`).
- Next/previous buttons cycle through instances. Only the instance on screen refreshes, on its own interval.
- Built with PlatformIO + Arduino on top of the [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk).

Work is tracked in [issues](../../issues), implemented one at a time.

## Prerequisites

- [PlatformIO Core](https://platformio.org/). The easiest way to get it is the PlatformIO IDE extension for VS Code, which installs `pio` at `~/.platformio/penv/bin/pio`. Add that folder to your `PATH`, or use the extension's Build/Upload buttons.
  - Don't install it with `brew install platformio`. That copy runs on a Python version the ESP32 platform rejects.

Clone with the SDK submodule:

```sh
git clone --recursive https://github.com/coseguera/e-ink-apps.git
# or, in an existing clone:
git submodule update --init
```

## Build

```sh
pio run
```

## Flash

1. Connect the X4 over USB-C and make sure it's **awake**. The device only shows up over USB while it's awake: in deep sleep the port disappears, so press Power first.
2. Find the port. On macOS it's named `/dev/cu.usbmodem…`:
   ```sh
   ls /dev/cu.usbmodem*
   ```
3. Flash it:
   ```sh
   pio run -t upload --upload-port /dev/cu.usbmodemXXXX
   ```
4. Optionally, watch the serial log:
   ```sh
   pio device monitor --port /dev/cu.usbmodemXXXX
   ```

Back up the stock firmware before you flash for the first time (see below).
