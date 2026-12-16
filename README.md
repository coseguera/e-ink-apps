# e-ink-apps

Custom firmware for the Xteink X4 e-ink reader that turns it into an app/widget display.

- The firmware is a runtime. Apps are Lua scripts on the SD card. The design is in [#15](../../issues/15).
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

1. Connect the X4 over USB-C and make sure it's **on**: if the screen shows OFF in the top-right corner, press Power. The device only shows up over USB while it's on.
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

Each folder in `/apps` on the SD card is an app, with its Lua script in `main.lua`:

```
/apps/hello/main.lua
/apps/counter/main.lua
/apps/pomodoro/main.lua
/apps/todo/main.lua
/apps/todo/todo.md
```

To try the sample apps, copy the `apps` folder to the root of the card. Adding an app means copying its folder; the firmware doesn't change.

### Launcher

The launcher lists the app folders, A to Z. Up/Down move, Confirm opens an app, Back returns to the current app. It shows up to 17 apps (scrolling is [#23](../../issues/23)).

At power on the device opens the last app opened from the launcher. Its name is saved in `/last-app.txt` on the card. If there's no such file, or the app is gone, it starts in the launcher.

### Writing an app

The script can define two functions, which the firmware calls:

- `start()`: when the app opens. The screen is blank.
- `button(name)`: when a button is pressed. `name` is `"back"`, `"confirm"`, `"left"`, `"right"`, `"up"`, `"down"` or `"power"`. `"back"` and `"power"` come when the button is released. On `"power"`, apps usually call `poweroff()`.
- `timer()`: every time the timer set with `settimer()` goes off.

Opening an app always starts it from scratch, also when coming back to it from the launcher.

The script can call:

- `clear()`: makes the whole screen white.
- `text(x, y, s)`: draws `s` with its baseline at `y`. The screen is 480x800 in portrait, 800x480 in landscape.
- `rect(x, y, w, h)`: draws a filled black rectangle with its top-left corner at `x`, `y`.
- `orientation(name)`: `"portrait"` (the default, the X4 held as a reader with the buttons at the bottom) or `"landscape"` (turned a quarter to the left). Call it in `start()` before drawing: it only changes where the next drawing goes. Apps open in portrait, and the launcher is always portrait. The `counter` app shows in landscape.
- `quit()`: leaves the app for the launcher, usually on Back.
- `autooff(minutes)`: powers the device off after that many minutes without a button press. The default is 5; `0` means never. It goes back to 5 when another app opens.
- `poweroff()`: turns the device off once `button()` or `timer()` returns. Whatever the app drew stays on screen, with the OFF marker.
- `settimer(seconds)`: calls `timer()` every that many seconds, until `settimer(0)` or the app closes. Calling it again starts the count over. The device stays awake meanwhile, and timer calls don't count as button presses for auto-off.
- `readfile(name)`: the text of the file `name` in the app's own folder, or `nil` if there's no such file. Files up to 50,000 bytes.
- `writefile(name, text)`: replaces the file `name` in the app's own folder with `text`. If the power goes mid-write, the file keeps its old or its new text, never a mix. `name` can't contain `/` or `..`, and the names ending in `.tmp` and `.bak` are used by the write.

After `start()`, `button()` or `timer()`, the firmware refreshes the screen if the app drew something. Keep the top-right corner free, in either orientation: the firmware draws there.

Holding Back for 3 seconds leaves any app, and holding Power for 3 seconds turns the device off from any app. If the script has an error, the screen shows it, Back opens the launcher and Power turns the device off. See [docs/scripting.md](docs/scripting.md) for what Lua costs in memory and flash.

### Todo app

The `todo` app shows `todo.md` from its folder. Write the list on a computer, as Markdown task-list lines:

```
# Groceries
- [ ] Buy milk
- [x] Call the plumber
```

- `- [ ] text` is a task to do, and `- [x] text` (or `[X]`) is a done one. `*` or `+` work in place of `-`.
- On screen, tasks show as `[ ] text` and `[x] text`. Other lines, like headings and notes, show as they are written.
- Up/Down move the pointer between tasks, skipping the other lines. Confirm ticks or unticks the task and saves the file right away. Back quits, Power turns the device off.
- A tick changes only the character between the brackets; the rest of the file is saved as it was.
- Only the first 18 lines show, and long lines are cut off at the right edge ([#24](../../issues/24)). The font has plain ASCII characters only, so accents and emoji don't show.

### Power

A short Power press goes to the app, which decides what to do (usually turn off). In the launcher, it turns the device off. Holding Power for 3 seconds always turns the device off. Turning off draws a small OFF in the top-right corner. The screen keeps the image. On USB the device can't turn off: it keeps showing OFF and waits for Power.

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
- **Power** goes to the app; held for 3 seconds, it turns the device off.
- **Back**, held for 3 seconds, opens the launcher.
