# Watchy 7SEG Sync

Firmware for the [Watchy](https://watchy.sqfmi.com) e-paper watch, built around its
[7_SEG face](https://github.com/sqfmi/Watchy/tree/master/examples/WatchFaces/7_SEG).
Everything works **without a phone**.

![Faces, login code, book, alarm and settings](docs/preview.png)

> **Status: not yet tried on a real watch.** It compiles for v1.0, v1.5, v2.0 and v3.
> The logic is tested, and the images here come from a simulator running the same code.

## Buttons on the watch face

| Button | Action |
|---|---|
| Bottom left | Menu |
| Bottom right | Invert the display |
| Top left | Next watch face |
| Top right | Sync time and location |
| Top right, held 2 s | Pair a phone (optional) |

In menus: right buttons move, bottom left selects, top left goes back.

## Features

- **Login codes** (TOTP, like Google Authenticator): up to 20, SHA-1/256/512, 6 to 8 digits
- **Timer and stopwatch** that keep running while the watch sleeps
- **5 alarms** with weekdays and snooze
- **Clock vibration:** long on the hour, short every 15 minutes, optional quiet nights
- **Steps** with 7 days of history
- **4 faces:** 7-segment, big digits, analog, words
- **Book reader** for text files; remembers your page and sleeps with it on screen
- **Dashboard** in any browser
- **Sync** of time, time zone, location and weather

## Dashboard

![Dashboard](docs/dashboard.png)

Menu > Dashboard. The watch opens its own Wi-Fi with a new password each time; join it
and open `http://192.168.4.1`. It works from any computer, tablet or phone with a browser, and needs
no internet. Set the exact time, change settings and alarms, add login codes, upload
books, write notes, or send a message to the watch. It closes after 10 idle minutes.

To add a tool, put a section in `dashboard_page.h` and a matching handler in `portal.cpp`.

## Login codes: read this

- Codes need the exact time, within about 30 seconds. Sync or set the time from the
  dashboard first. The codes screen says how old the last sync is.
- The v3 has no separate clock chip and will drift. The watch measures its drift between
  syncs at least 12 hours apart and corrects for it. How well that works on real hardware
  is still to be measured.
- Keys are **not encrypted**, and there is no PIN. Someone who has your watch can read the
  codes. Keep backup codes for every account somewhere else.

## Storage

| | v3 (8 MB) | v1.0 to v2.0 (4 MB) |
|---|---|---|
| Firmware | 3 MB | 3 MB |
| Books | about 4.9 MB | about 0.9 MB |

A plain-text novel is roughly 0.5 to 1 MB. Text shows as plain ASCII: accents are
dropped and other alphabets do not display.

## What a sync does

It stops early once it has a trustworthy time and a position.

| Step | Time | Location | Needs |
|---|---|---|---|
| 1. Paired Android phone | yes | yes, GPS | [MiteOS companion app](https://github.com/Adammantium/MiteOS-CompanionApp) |
| 1. Paired iPhone (experimental) | yes | no | pairing once, e.g. with LightBlue |
| 2. Your saved Wi-Fi | yes | yes | internet |
| 3. Any open Wi-Fi | yes | yes | internet, no login page |
| 4. Remembered place | no | yes | an earlier fix there |
| 5. Router broadcasts | rarely | country only | nothing |
| 6. Bluetooth broadcasts | rarely | no | nothing |

**The limit:** nearby access points announce an ID, not where they are. Turning IDs into a
position takes an online database ([beaconDB](https://beacondb.net)). Without internet or a
phone, a place you have never synced before stays unknown. Every fix is stored with the IDs
around it (last 24 places) and recognised later with no connection.

Broadcast times can be wrong, so they are used only if there was no trustworthy sync in the
last 30 days. With saved Wi-Fi, time and weather also update every 30 minutes.

## Privacy

- The survey receives only. It keeps access point announcements and drops everything else.
- An online fix sends nearby access point IDs to beaconDB. Hidden networks and names ending
  in `_nomap` are left out.
- Weather comes from [Open-Meteo](https://open-meteo.com), with the position rounded to about 1 km.
- Joining open Wi-Fi is on by default (`options.h`). Login pages are never clicked through.
- The companion app's settings reply includes its Home Assistant token and one-time-code
  secrets. This firmware ignores and wipes them.
- Only a phone paired from the pairing screen can talk to the watch.

## Build and flash

With [PlatformIO](https://platformio.org):

    pio run -e watchy_v3 -t upload     # or watchy_v10, watchy_v15, watchy_v20

Then set the time from the dashboard, or set up Wi-Fi under Menu > Settings.
Fahrenheit and update times are in `Watchy_7SEG_Sync/options.h`.

## Tests

`test/run.sh` runs the logic tests and the simulator (needs `g++`). It also builds
`build/portal`, which serves the real dashboard at `http://localhost:8080`:

    build/portal build/screens

## License

[MIT](LICENSE): use, change, share or sell this however you like. Just keep the copyright
notice. You don't need to ask.

A few files here were made by others and keep their own licenses:

| Part | License |
|---|---|
| `DSEG7_*.h`, made from the [DSEG fonts](https://github.com/keshikan/DSEG) by keshikan | [SIL OFL 1.1](licenses/DSEG-OFL-1.1.txt) |
| `lib/Rtc_Pcf8563` by Joe Robertson | [LGPL 3.0 or later](lib/Rtc_Pcf8563/COPYING.LESSER) |

**If you share a compiled `.bin`:** the build pulls in GxEPD2 and DS3232RTC, which are
GPL 3.0. That makes the compiled firmware as a whole subject to GPL 3.0, so offer the
matching source code with it, for example by linking to your repo.

## Credits

- 7_SEG face and Watchy library: [SQFMI](https://github.com/sqfmi/Watchy), MIT
- [MiteOS](https://github.com/Adammantium/MiteOS) by Adammantium inspired many features.
  It had no license when this was written, so no code was copied. The phone protocol follows its Apache-2.0
  companion app.
