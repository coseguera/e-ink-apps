# Scripting with Lua on the X4

Findings from issue #16, tested on one X4. The code is in `src/main.cpp`. The experiments are kept as separate commits, listed below.

## Result

Lua works on the X4. A script on the SD card draws text and reacts to buttons. Lua and the script use about 22 KB of RAM and add about 194 KB to the firmware. No blocker was found, so Berry wasn't tried.

## Setup

- Lua 5.4.9, the official source, as a git submodule in `lib/lua/lua`, pinned to the `v5.4.9` tag.
- `lib/lua/library.json` tells PlatformIO to build the Lua core and standard libraries only. It skips `lua.c`, `onelua.c` and `ltests.c`, which have their own `main()` or are for Lua's own tests.
- Default `luaconf.h`: 64-bit integers and doubles. The ESP32-C3 has no floating-point unit, so doubles are done in software. That was fine for this test.
- All standard libraries are opened with `luaL_openlibs`.

## The spike's API

- The script defines `start()` and `button(name)`, the names from the lifecycle in #15. `name` is `"back"`, `"confirm"`, `"left"`, `"right"`, `"up"` or `"down"`. Power stays with the runtime.
- The script draws with one native function, `text(x, y, s)`.
- The runtime clears the screen before each call and refreshes it after. This rule is only for the spike. #15 has the app "ask for a redraw", with the runtime choosing the refresh type, so #17 decides between the two. #17 chose: the app clears the screen with `clear()`, and the runtime refreshes after each call if the app drew something (see the README).
- On a Lua error, the screen shows "Script error" and the message, with the line number. Tested with `presses + nil` in `button()`: every press showed `main.lua:9: attempt to perform arithmetic on a nil value`, and the device kept running.

## Memory

Free heap from `ESP.getFreeHeap()`, and Lua's own count from `lua_gc(LUA_GCCOUNT)`. Each value was measured after the step in its row:

| Step | Free heap (bytes) | Lua's count (bytes) |
|---|---|---|
| Boot | 279,884 | |
| SD card and display started (screen buffer: 48,000) | 235,120 | |
| `luaL_newstate` | 230,624 | 3,275 |
| `luaL_openlibs` | 214,936 | 15,290 |
| `main.lua` loaded and run | 212,812 | 16,761 |
| `start()` | 212,760 | 16,797 |

- **Lua and the script: about 22 KB.** Lua counts 16.8 KB itself. The rest is the C allocator's overhead.
- **Free after starting: about 208 KB.**
- **Garbage, not a leak:** free heap dropped about 50–130 bytes on every press, and once by about 1 KB. With a full collection (`lua_gc(LUA_GCCOLLECT)`) after every press, the heap came back to exactly 213,320 bytes free (Lua 16,146 bytes) each time, over about 25 presses. Lua only collects when its memory has grown enough since the last collection, so the drop is garbage waiting to be collected. A full collection took about 0.44 ms.

## Stack

The loop task has an 8 KB stack (8,192 bytes). At least 5,552 bytes of it were never used (`uxTaskGetStackHighWaterMark`), so loading and running this script used at most about 2.6 KB. Handling a Lua error used about 3 KB (5,104 bytes left). Lua's parser recurses for nested code, so bigger scripts will use more. The log keeps printing this number.

## Firmware size

| Build | Flash used (bytes) |
|---|---|
| Before Lua | 461,432 |
| Lua state started at boot | 655,598 (+194,166) |
| Script runner, JSON loader and ArduinoJson removed | 632,472 |

The app partition has room for 6,553,600 bytes.

## Screen

- FAST refresh after each button: 509 ms, no blink.
- FULL refresh at power-on: about 3.8 s.

## Problems found

- **Build error in C++:** `luaconf.h` checks `LLONG_MAX` to know if `long long` exists. In `main.cpp` it wasn't defined when the Lua headers were included, so the build stopped with "Compiler does not support 'long long'". Including `<climits>` before the Lua headers fixes it.
- **Serial log at boot:** the X4's USB serial drops anything printed before the computer opens the port, so a monitor started after flashing misses the boot log. Waiting for `Serial` doesn't help: it's true as soon as USB is connected. What works is keeping the port open and resetting the chip through it by toggling RTS, the way esptool resets it. The port stays open across that reset, and the whole log arrives.

## Commits

- `2bc0092` Free heap at boot.
- `d99433e` Lua embedded, a Lua state started at boot.
- `fc4ffb2` Script runner: `/apps/hello/main.lua`, `text()`, `start()`, `button()`.
- `410603b` Stack log.
- `b273eef` Full garbage collection experiment, reverted by `747fe85`.
