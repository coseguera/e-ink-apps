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

1. Connect the X4 over USB-C and make sure it's **awake**. The device only shows up over USB while it's awake: in deep sleep the port disappears. Once plugged in, it stays awake. If it was asleep, press Down to wake it, or wait up to a minute (see [docs/sleep.md](docs/sleep.md)).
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

## Back up and restore the stock firmware

Do this once, before the first flash, so you can always return to the factory firmware. It needs [esptool](https://github.com/espressif/esptool) (`brew install esptool`) and an awake X4.

**Back up** (the full 16 MB flash, takes a few minutes):

```sh
mkdir -p backup
esptool --port /dev/cu.usbmodemXXXX --baud 460800 read-flash 0 0x1000000 backup/x4-stock-16MB.bin
shasum -a 256 backup/x4-stock-16MB.bin > backup/x4-stock-16MB.bin.sha256
```

`backup/` is git-ignored: the dump is Xteink's firmware and must not be committed. Keep a copy somewhere safe.

**Restore:**

```sh
shasum -a 256 -c backup/x4-stock-16MB.bin.sha256
esptool --port /dev/cu.usbmodemXXXX --baud 460800 write-flash 0 backup/x4-stock-16MB.bin
```

## SD card

Each app instance is one JSON file in the `/apps` folder of the SD card. To try it, copy the `sd-card/apps` folder to the root of the card.

```json
{
  "kind": "rotating-text",
  "name": "Greeting"
}
```

- `kind` (required): which app shows this instance.
- `name` (optional): defaults to the file name without `.json`.
- Any other fields belong to that kind.

On every start and wake, the screen lists the apps it loaded. Files with invalid JSON or no `kind` are listed as skipped. If there's no card, no `/apps` folder, or no `.json` files, the screen says so instead.

## Buttons

Physical button → FreeInk SDK event (`InputManager::BTN_*`):

| Physical button | SDK event |
|---|---|
| Bottom, 1st from left | `BTN_BACK` |
| Bottom, 2nd from left | `BTN_CONFIRM` |
| Bottom, 3rd from left | `BTN_LEFT` |
| Bottom, 4th from left | `BTN_RIGHT` |
| Side, bottom | `BTN_DOWN` |
| Side, middle | `BTN_UP` |
| Side, top | `BTN_POWER` |

- **Next:** `BTN_DOWN`
- **Previous:** `BTN_UP`
- **Power** turns the device off.
