# e-ink-apps

Custom firmware for the Xteink X4 e-ink reader that turns it into an app/widget display.

- Apps come in **kinds** (like classes) and **instances** (like objects). Each instance has its own name and its own JSON config on the SD card (`/apps/*.json`).
- Next/previous buttons cycle through instances. Only the instance on screen refreshes, on its own interval.
- Built with PlatformIO + Arduino on top of the [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk).

Work is tracked in [issues](../../issues), implemented one at a time.
