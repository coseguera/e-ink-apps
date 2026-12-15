# Sleep and wake on the X4

Findings from issue #3, tested on one X4. The code is in `src/main.cpp`. The experiments are kept as separate commits, listed below.

## Recommended approach

- **Sleep:** deep sleep between screen updates, with a timer wake (60 s in the test). The chip restarts on every wake, so anything that must survive goes in RTC memory (`RTC_DATA_ATTR`). RTC memory is cleared by a power-off.
- **Wake sources:** the timer, Power, and the ladder pins GPIO1 and GPIO2 (see [Buttons that wake the device](#buttons-that-wake-the-device)).
- **Screen after waking:** redraw only if the content changed. Keep what's on screen in RTC memory, and on each wake compare it with what should be shown. If nothing changed, go back to sleep without touching the screen. If it changed, do one HALF refresh (a single blink). Use FULL only at power-on.
- **USB:** stay awake while USB power is present, so the device can always be flashed.
- **Power:** pressing it while asleep or awake switches the device off.

## Buttons that wake the device

| Button | Pin | Wakes from deep sleep? |
|---|---|---|
| Back | GPIO1 | no |
| Confirm | GPIO1 | no |
| Left | GPIO1 | yes |
| Right | GPIO1 | yes |
| Up (**Previous**) | GPIO2 | **no** |
| Down (**Next**) | GPIO2 | yes |
| Power | GPIO3 | yes |

- The six front and side buttons share two pins (a resistor "ladder"). Each button pulls its pin to a different voltage. A sleeping chip only sees "low" or "high", and only Left, Right and Down pull their pin low enough to count as low.
- Left and Right both report GPIO1, so the wake alone doesn't tell them apart.
- **Open question for #7:** Up (Previous) can't wake the device, so Previous only works while it's awake.

## How each part works

### Wake reason

`esp_sleep_get_wakeup_cause()` returns `ESP_SLEEP_WAKEUP_TIMER`, `ESP_SLEEP_WAKEUP_GPIO`, or `ESP_SLEEP_WAKEUP_UNDEFINED` (power-on). For a GPIO wake, `esp_sleep_get_gpio_wakeup_status()` returns a bit mask of the pins that woke it.

### Keeping the battery on while asleep

GPIO13 (`BoardConfig::ACTIVE.power.latch0`) keeps the battery connected. Sleep lets go of pins unless told otherwise, and the X4 switches itself off.
- **Deep sleep:** `gpio_hold_en(latch0)` before sleeping. `PowerManager::deepSleep()` makes the hold last through sleep, and `BoardConfig::holdPowerRails()` releases it on the next boot.
- **Light sleep:** `gpio_sleep_sel_dis(latch0)`. Without it, the X4 switched off on its first nap.

### Ladder pins as wake pins

Arm them with `PowerManager::armWakeOnPins(mask, /*wakeLow=*/true)`. Call `pinMode(pin, INPUT)` on both first. The button reader leaves them in analog mode, which turns off their digital input. Without this, both pins read low while asleep, and the device woke immediately in a loop.

### USB

`BoardConfig::ACTIVE.usbDetect` (GPIO20) is high whenever a USB cable gives power, from a computer or a plain phone charger. Tested by plugging and unplugging both.
- While asleep, the device notices USB only at its next wake, so up to 60 s later.
- `usb_serial_jtag_is_connected()` is true only when a computer is connected. Not used, but confirmed to work.

## Screen refresh after waking

**Observed** (one quick look by eye, could be wrong):
- FULL: several blinks.
- FAST, HALF, and FAST after re-sending the previous screen to the panel: one blink each. No visible difference between them.
- All four looked clean, with no leftovers of the previous screen.

**From the SDK code:** `Ssd1677Driver` turns the first FAST refresh after `display.begin()` into HALF (`freeink-sdk/libs/display/FreeInkDisplay/src/driver/Ssd1677Driver.cpp`, `_needsInitialFull`). A wake from deep sleep restarts the chip and calls `begin()` again, so all three one-blink results were really HALF. A blink-free refresh after deep sleep would need an SDK change.

## Light sleep experiment

To make every button work while resting (Up included), the device took 50 ms light-sleep naps and checked the buttons between them.
- **Result:** every button worked, and the timer and Power worked too.
- **Battery:** not measured. The ESP32-C3 datasheet lists about 130 µA in light sleep and about 5 µA in deep sleep, for the chip alone.
- **Not adopted:** the extra battery use isn't worth it just for the Previous button.

## Commits

- `d7c20b6` USB detection.
- `83221eb` Timer wake.
- `d5fb532` Button wake.
- `6299b0d` Light sleep experiment, reverted by `5415f6b`.
- `8c634a3` Refresh-after-wake experiment, replaced by `e4608a4`.
