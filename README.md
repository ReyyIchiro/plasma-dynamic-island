# plasma-dynamic-island

A personal, hardened fork of **Dynamic Island for KDE Plasma 6 on Wayland**, maintained by
[ReyyIchiro](https://github.com/ReyyIchiro).

The island is a notch (or a floating pill) at the top of the screen. It shows what is playing,
replaces Plasma's volume, brightness, microphone-mute and power-profile OSD and notification popups when enabled,
and opens into a panel with a calendar, weather, prayer times, timer, sound mixer, notifications,
to-do list, system monitor, clipboard history, notes, quick links and a few utilities.

> **Fork notice**
> This repository is a fork of [Alnyz/dynamic-island](https://github.com/Alnyz/dynamic-island),
> originally created by Alnyz and contributors and released under the MIT License. Fork maintenance
> and fork-specific modifications are by ReyyIchiro. This is an independent fork, not an official
> upstream release, and it is not endorsed by or affiliated with the original author. See
> [Credits and license](#credits-and-license).

## About this fork

This fork intentionally keeps the upstream application identity so existing configuration,
shortcuts and upstream updates continue to work:

- Installed executable and app ID: `dynamic-island`
- QML module: `Island`
- D-Bus name: `io.github.alnyz.DynamicIsland`
- Settings file: `~/.config/dynamic-island.conf`
- Data directory: `~/.local/share/dynamic-island/`

Only the repository name differs (`plasma-dynamic-island`); the installed app is still
**Dynamic Island** (`dynamic-island`).

### Fork-specific changes

- **Single instance:** a `QLockFile` at `$XDG_RUNTIME_DIR/dynamic-island.lock` makes a second launch
  exit instead of drawing another island or racing on configuration.
- **Safe Plasma handover:** before hiding Plasma's OSD or notification popups, the fork snapshots
  only the values it is about to change in a private `plasma-state.json`. Settings the user had
  already disabled stay disabled. Original values are restored on normal exit and on
  `SIGTERM`/`SIGINT`/`SIGHUP`/`SIGQUIT`; after a crash or `SIGKILL`, the next start restores them
  before applying any suppression again. Manual recovery while the island is stopped:
  `dynamic-island --restore-plasma`.
- **Private local data:** data folders are `0700` and data/config files are `0600`; notes, to-do,
  notification history and clipboard data are written atomically with `QSaveFile`. Files created
  by older versions are tightened when read.
- **Safer autostart entry:** the executable path written to the XDG autostart desktop file is
  quoted and escaped for Desktop Entry and KConfig rules.
- **Display selection:** the QML window and LayerShell surface use Qt's primary screen by default,
  so the island no longer relies on the coordinate-based default that can pick another monitor in
  a multi-monitor setup. **Settings → Display** lists every connected monitor (updated
  automatically on hotplug) and can move the island to another one. A disconnected choice falls
  back to the primary display until the monitor returns; the full-screen watcher follows the
  chosen monitor.
- **Power-profile alert:** a read-only libdbus monitor watches Plasma's
  `org.kde.osdService.powerProfileChanged` OSD calls (for example the `Meta+B` shortcut or the
  battery applet) and mirrors them as a compact **Power Saver**, **Balanced** or **Performance**
  alert. It follows the same alert and full-screen preferences as volume/brightness; turning the
  **Show → Volume, brightness, microphone mute and power profile** category off disables the
  mirrored alert. Direct `powerprofilesctl set ...` changes do not request an OSD and are not
  mirrored.
- **Microphone mute alert:** pressing the laptop's microphone mute key (or Plasma's audio
  shortcut) toggles the default input source and shows a compact **Microphone muted** or
  **Microphone unmuted** alert with its own icon and colour. It follows the same
  **Show → Volume, brightness, microphone mute and power profile** and full-screen preferences as
  volume/brightness, and stays quiet while the panel is open or during startup.
- **Wi-Fi and Bluetooth lists:** left-clicking the **Wi-Fi** or **Bluetooth** quick button opens a
  device-style popup in the island; right-clicking either button still toggles its radio. The
  Wi-Fi list supports scanning, joining networks (with an inline password prompt for new or
  re-entered credentials), disconnecting, and switching the radio off or on. The Bluetooth list
  shows connected, paired, and discovered devices with connect, disconnect, and pair actions.
  Live updates, scanning, and discovery run only while the relevant popup is open. Both popups
  use the island's theme, custom colour and accent. Turning Bluetooth on first lifts a soft
  rfkill block (the state Plasma leaves behind when it turns Bluetooth off) and then powers the
  adapter. The island stays open while the pointer is over an open popup and closes once the
  pointer leaves both the island and the popup.
- **Tests and contributor docs:** 16 CTest targets (one offscreen QML suite covering 24 QML test
  files, plus 15 C++ tests) and maintainer/AI guides in [`AGENTS.md`](AGENTS.md) and
  [`docs/`](docs/INDEX.md).

## Requirements

- KDE Plasma 6 on Wayland. The island relies on KWin and Plasma services, so it does not work on
  X11 or other desktop environments. Upstream keeps a separate Plasma 5/X11 port in the
  [`port/plasma5-x11`](https://github.com/Alnyz/dynamic-island/tree/port/plasma5-x11) branch.
- Plasma's private music and volume modules. Plasma updates can change those APIs; the music or
  mixer features may need an update if that happens.
- Plasma Browser Integration in the browser for browser download progress to appear.
- Tested by the fork maintainer on CachyOS with KDE Plasma 6.8.4 Wayland, Qt 6.12 and KDE
  Frameworks 6.33.

Packages on Arch-based distributions:

```sh
sudo pacman -S --needed cmake ninja pkgconf qt6-base qt6-declarative qt6-shadertools \
    layer-shell-qt kirigami kcalendarcore kconfig kidletime kglobalaccel kwindowsystem \
    plasma-workspace plasma-pa wireplumber networkmanager bluez-utils spectacle
```

## Build, test and install

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
cmake --install build
```

- The test suite runs the QML tests with `QT_QPA_PLATFORM=offscreen`, so it does not touch the
  real screen, pointer or keyboard. `ctest` expects a working session D-Bus for `cpp_watchers`; in
  a plain shell run `dbus-run-session -- ctest --test-dir build --output-on-failure` or start it
  from the KDE session.
- `cmake --install build` installs the `dynamic-island` executable to `~/.local/bin`, the desktop
  entry to `~/.local/share/applications` and `adzan.ogg` to `~/.local/share/dynamic-island`. No
  `sudo` is needed for a user-local prefix.
- Start from the build tree with `./build/dynamic-island`, or install and launch **Dynamic Island**
  from the application menu. Because of the single-instance guard, stop a running island before
  starting a second copy.
- Turn on **Settings → General → Start at login** to create
  `~/.config/autostart/dynamic-island.desktop` and start the island with Plasma.

### Plasma recovery

If the island was killed forcefully and Plasma's OSD or notification popups still look suppressed,
stop any running island and restore the saved Plasma values without opening a window:

```sh
~/.local/bin/dynamic-island --restore-plasma
```

The next normal launch also restores crash state automatically before applying its own
suppression. `--restore-plasma` refuses to run while another island instance is active.

## Using it

| Do this | What happens |
|---|---|
| Click the pill or press `Meta+N` | Opens the panel |
| Press `Meta+N` again or `Esc` | Closes the panel |
| Point at the pill | Shows the song title and a seek bar you can drag |
| Scroll on the pill | Changes volume, or the remaining minutes while the timer is showing |
| Middle-click the pill | Plays or pauses |
| Swipe on the touchpad | Switches between music and the timer |
| Right-click the pill | Quick menu: pause/resume notifications for an hour, start a 5, 10 or 25 minute timer, hide the island for an hour or show it again, open Settings |
| Press `Meta+Shift+V` | Opens clipboard history with the search box ready |

When the panel is opened with `Meta+N`, keyboard control works too: `1`–`9` or `Tab` switch tabs,
`Space` plays or pauses, and `←` / `→` seek 5 seconds.

Both global shortcuts can be changed in **System Settings → Shortcuts → Dynamic Island**. To use
`Meta+V` for clipboard history, first remove `Meta+V` from Plasma's own clipboard popup in that
same page.

## Features

### Pill when closed

- **Music:** cover art, optional live level bars and synced lyrics. When a timed lyric line is
  available and pill lyrics are enabled, it replaces the title and the notch grows to fit it; it
  scrolls only when the line is wider than the screen.
- **Headphone guard:** when wired headphones or Bluetooth audio disconnect, playing music pauses
  instead of continuing through the speakers. Controlled by **Settings → Behaviour → Headphones**.
- **Timer:** shows the countdown. When music is also playing, the pill alternates between music and
  timer.
- **Downloads and copies:** while a download, copy or extraction runs, the pill shows the file name
  (or "3 jobs"), total percent and a progress line along the bottom. Hover for per-job details and
  time left. Other turns show a small blue chip while jobs are running.
- **When idle:** choose **Glances**, **My animation** or **Nothing** in **Settings → When idle**.
  - Glances can show: events starting within 30 minutes, low battery (laptop at 15% or less, or a
    Bluetooth device), the time, weather, pending system updates (off by default; click to see
    packages and update in a terminal), or the next To-Do task with a circle to tick it off.
  - Animations: Aurora, Wave, Fireflies, Pixel Cat, or your own GIF/WebP.
- **Battery ring:** point at it to see charge percent, charging state, and time until full or
  empty.
- **Missed notifications:** an amber bell chip counts notifications you have not looked at yet;
  click it to open the Notifications tab.

### Alerts

Short alerts appear in the pill for:

- Volume, brightness, microphone mute/unmute (for example the laptop's mic-mute key or Plasma's
  audio shortcut), power-profile changes (`Meta+B` or battery applet), Caps Lock and Num Lock.
  When **Show → Volume, brightness, microphone mute and power profile** is enabled, these replace
  Plasma's own on-screen box; the fork restores Plasma's original OSD setting when the island is
  stopped.
- Notifications, replacing Plasma's popups when enabled. Each alert shows the app's icon and
  name, the title and body, and a red marker for critical notifications. Long titles and bodies
  are elided while the alert is collapsed; hover the alert to read the full text wrapped neatly
  in a taller card (short notifications keep their compact size). Very long text is capped to
  the screen and scrolls with the mouse wheel, while the action buttons stay below the text.
  Click an alert to open its app, or use the app's own pill-shaped action buttons (Mark as read,
  Accept, ...) directly on the alert. Typed replies still go through Plasma's popup, because only
  Plasma can deliver them to the app.
- Downloads and copies finishing or failing. Click a finished job to open its folder.
- An app starting or stopping use of the microphone or camera, a Bluetooth device connecting or
  disconnecting (a failed connect, pair, or disconnect shows the reason with an error badge, never
  a success checkmark), and the charger being plugged in or out.
- The internet going down while Wi-Fi is on and coming back. Once a minute the island loads Arch's
  small NetworkManager test page (`ping.archlinux.org`).
- A calendar event 5 minutes before it starts. Click it to join when the event contains a Meet,
  Zoom or Teams link.
- A felt earthquake near you, in Indonesia only. Every 2 minutes the island downloads BMKG's public
  list of felt earthquakes and computes the distance on your computer, so BMKG never learns where
  you are. Click the alert for BMKG's page.
- A VPN connecting or dropping, including Tailscale and WireGuard.
- Memory reaching 90% used, and the processor staying at 95 °C or more for a minute. Each warns
  once, then again only after it has come back down.
- A drive getting past 90% full, once until it drops back under 85%. Click it to open Filelight (or
  the file manager) on your home folder.
- Prayer times when enabled (see [Prayer times](#prayer-times)).

By default, every notification is saved for 7 days, including ones that never popped up because of
do not disturb, a locked screen, an open panel, or the popup switch. Retention (1, 7 or 30 days),
which kinds to save, and individual apps can be changed under **Settings → Alerts → History**.

During a game or film on the island's screen, the pill tucks into a thin sliver at the top edge.
Alerts still pop up briefly; **Settings → Alerts → Over full-screen apps** decides which ones pass
through (volume/brightness/microphone mute/power profile, downloads/copies, microphone/camera,
Bluetooth devices, charger, prayer times). Notifications appear there only if they are critical or come from an app
on your urgent list, unless **Show all notifications** is enabled; event, earthquake, internet,
VPN and system-health alerts are not gated by that section.

### Panel tabs

- **Home:** prayer times for today (if enabled), music, the month calendar, weather for the next
  few hours, upcoming events and the timer. Click a day in the calendar to see its events; public
  holidays are orange and festivals have an orange dot. Click the weather for the full forecast on
  weather.com. Events with a Meet, Zoom or Teams link get a Join button.
- **Music:** cover with a soft colour glow, seeking, shuffle, repeat and player volume. With more
  than one player open, pick which one the island follows. The lyrics button shows synced lyrics;
  click a line to jump to it. Level bars, seek bars and a thin edge of the pill can use the cover's
  main colour (**Settings → Look**).
- **Timer:** drag the minute tape or pick a preset, or start a Pomodoro (25 minutes focus, 5
  minutes break, a long break every fourth cycle). The pill countdown is red during focus and
  green during a break.
- **Sound Mixer:** output and input devices, microphone level, and volume per application.
- **Notifications:** saved notifications from the last 1, 7 or 30 days, grouped into app cards
  with an icon, count, and new markers. The header badge counts unread ones, **Clear all** wipes
  the list, and hovering a row reveals its remove button. Click one to open its app. Visibility
  of this tab follows **Settings → Alerts → History → Save notifications**.
- **To-Do:** add tasks, tick them off, and clear completed ones.
- **System:** CPU usage and temperature graph for the last minute, memory, graphics, drive space,
  battery, network speed, and the three apps using the most resources. Stop asks for confirmation
  and closes an app normally. Nothing is read while the tab is closed.
- **`⋯` menu:** tools including clipboard history, notes, a shelf for dragged files, quick links to
  sites and folders, and a colour picker. Deleting a note, clipboard item or task shows **Undo**
  for a few seconds.

### Quick buttons

The panel can show buttons for **Battery**, **Volume**, **Wi-Fi**, **Bluetooth** (with a badge for a
connected device's battery), **Do Not Disturb**, **Keep screen awake**, **Screenshot** and **Lock**.
Choose which are visible in **Settings → Quick buttons**. They use `wpctl`, `nmcli`,
`bluetoothctl`, `rfkill`, `spectacle` and `loginctl`. Left-click **Wi-Fi** or **Bluetooth** to
open its device list inside the island; right-click either button to turn its radio on or off.
The popups also include scan/refresh and radio controls, and follow the island's theme, custom
colour and accent. Turning Bluetooth on lifts a soft rfkill block before powering the adapter.
Wi-Fi networks can be joined with an inline password prompt, disconnected or ignored by
connecting elsewhere; Bluetooth entries show connected, paired or available state and offer Pair,
Connect or Disconnect as appropriate. The island stays open while the pointer is over an open
popup and closes after the pointer leaves both.

### Appearance

- A notch joined to the top edge, or a floating pill; switching between them animates.
- Dark, light or system theme (following Plasma's colour scheme), built-in colours or a custom
  colour. Text switches between dark and light to stay readable.
- An opacity slider makes the island transparent. **Blur what shows through** enables KWin blur
  behind the island; the blur-strength slider changes KWin's own setting, so it affects every
  blurred window.
- The **Look** page also includes accent colour, cover tinting, live level bars, and shape settings
  such as height, idle width, compact width, corner roundness, top curves, and clock/date display
  in the open panel.

## Settings

Open Settings with the gear button in the panel or from the right-click menu. Settings has a search
box and eleven pages: **Look**, **Behaviour**, **Alerts**, **When idle**, **Calendar**, **Weather**,
**Prayer times**, **Quick buttons**, **Quick links**, **Display**, and **General**.

**Display** chooses which connected monitor shows the island. **Primary display (automatic)** is
the default and follows Qt's primary screen (the same display the island used before). Every
connected monitor is detected automatically and listed with its connector name, model, resolution
and primary marker; the choice is remembered across restarts. If a chosen monitor is unplugged,
the island falls back to the primary display and returns when that monitor reconnects.

**General** includes **Start at login**, showing the tour again, and **Reset to defaults**. Reset
returns appearance, behaviour and display preferences to defaults, while keeping personal data
such as calendar links, custom adhan files, the selected animation file, quick links, saved
colours, known notification apps and last-known prayer location.

### Calendar

- Public holidays and festivals come from Google's public holiday calendar for the selected
  country. The automatic choice follows the country of your weather location, or otherwise your
  system language.
- Pick another country, or turn holidays and festivals off, under **Settings → Calendar**.
- For personal events, add your calendar's secret iCal address. In Google Calendar it is under
  **Settings → your calendar → Integrate calendar → Secret address in iCal format**. The address is
  stored in your private settings file and is never logged; treat it like a password. Calendar
  links can be enabled or removed individually and refreshed automatically.

### Weather

Weather data comes from [Open-Meteo](https://open-meteo.com). When no city is set, the location is
found from your IP address through geojs.io; if the IP lookup has no city name, coordinates are
reverse-geocoded through BigDataCloud. You can choose a city, Celsius or Fahrenheit in
**Settings → Weather**.

### Prayer times

- Off by default; turn it on under **Settings → Prayer times**.
- Prayer times are calculated locally from the weather location, with no extra prayer-time service.
- The calculation method follows your country: Kemenag in Indonesia, JAKIM in Malaysia, MUIS in
  Singapore, Umm al-Qura in Saudi Arabia, and Muslim World League elsewhere. You can pick another
  method and shift each prayer by a few minutes to match your mosque.
- From 30 minutes before each prayer, a short reminder appears every 5 minutes, followed by an
  alert at the prayer time.
- The call to prayer has its own switch and is off by default. While it plays, the alert stays on
  screen; click the alert to stop the sound. The built-in recording is
  [Beautiful adhan](https://commons.wikimedia.org/wiki/File:Beautiful_adhan.ogg) by Adam-synagda
  (CC0), with the voice lightly brought forward. **Use my own…** plays an MP3, OGG, Opus, FLAC or
  WAV file of your choice; Subuh can use a separate file.

### Lyrics and missing covers

- Lyrics come from [BetterLyrics](https://lyrics-api.boidu.dev), [lrc.red](https://lrc.red) and QQ
  Music (through BetterLyrics), which provide word timing. If none of them has the song,
  [LRCLIB](https://lrclib.net) is asked as a fallback. Requests are made only while lyrics are
  requested or shown, and send the artist, title, album and length as needed.
- Browsers sometimes omit the cover of a song you skip to. When a cover is missing, the island
  searches the iTunes Search API using only the artist and title. Turn this off under **Settings →
  Behaviour → Missing song covers**.

### Other behaviour settings

**Settings → Behaviour** also controls how often music and timer alternate, how long a swipe
holds, how long paused music stays visible, whether the panel opens on click or when the pointer
rests on it, and lyric sources. **Alerts** contains the master switches for alert categories,
full-screen exceptions, urgent apps, and notification-history options. **Quick links** manages
links shown under `⋯ → Quick links`.

## Network services and privacy

There is no telemetry and no server operated by this project. Network requests are only made to
provide features:

| Feature | Service | What is involved |
|---|---|---|
| Weather | Open-Meteo, geojs.io, BigDataCloud | Forecast for coordinates; automatic IP-based location; reverse geocoding when needed |
| Calendar | Google public holiday calendar, your iCal URL(s) | Public holiday feed for the selected country; request to the calendar address you configure |
| Lyrics | BetterLyrics (`lyrics-api.boidu.dev`), QQ Music via BetterLyrics, lrc.red, LRCLIB | Artist, title, album and length/duration as needed, only when lyrics are requested or shown |
| Missing covers | iTunes Search API | Artist and title; disable with **Missing song covers** |
| Earthquakes | BMKG public JSON | Whole feed downloaded every 2 minutes in Indonesia when enabled; distance computed locally |
| Internet alert | `http://ping.archlinux.org/nm-check.txt` (plain HTTP) | Response text only, checked once a minute while Wi-Fi is on and the alert is enabled |

Weather lookups run to fill the weather card; other network-backed alerts and lookups have
individual switches in Settings. Features such as lyrics, cover lookup, earthquakes, internet
checking, calendar feeds and prayer times can be turned off independently. No network listener is
opened by the island.

Wi-Fi listing and connection management talk directly to NetworkManager over the system D-Bus
bus; the island does not run a shell or pass Wi-Fi passwords to command-line tools. A password
entered in the popup is sent only to NetworkManager as a D-Bus secret, is never written to the
island's own config or logs, and is cleared from the popup when it is submitted, cancelled or
closed. Saved Wi-Fi profiles themselves belong to NetworkManager. Bluetooth listing uses BlueZ
over D-Bus; pairing runs `bluetoothctl` directly with a validated device address and no shell,
and turning the Bluetooth radio on runs `rfkill unblock bluetooth` before `bluetoothctl power on`.
Scanning and Bluetooth discovery are active only while their popup is open.

## Where things are stored

The fork keeps personal data private: directories are `0700`, files are `0600`, and updates are
atomic where the application manages them.

- `~/.config/dynamic-island.conf` — all settings, including secret iCal URLs.
- `~/.local/share/dynamic-island/clipboard/` — clipboard history JSON and PNG images (up to 50
  unpinned entries plus pinned entries).
- `~/.local/share/dynamic-island/notes/` — one `.txt` file per note.
- `~/.local/share/dynamic-island/todo.json` — To-Do list.
- `~/.local/share/dynamic-island/notifications.json` — saved notification history.
- `~/.local/share/dynamic-island/plasma-state.json` — temporary backup of Plasma OSD/popup values
  changed by the island; removed after a successful restore.
- `$XDG_RUNTIME_DIR/dynamic-island.lock` — single-instance lock.
- `~/.config/autostart/dynamic-island.desktop` — created only when **Start at login** is enabled.

Do not share these files; clipboard contents, notes, notification text and calendar addresses can
be sensitive.

## Maintainer documentation

- [`FORK.md`](FORK.md) — fork operations, recovery, upstream sync, uninstall and troubleshooting
  (Indonesian).
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — runtime architecture, integrations, storage,
  performance and test map (Indonesian).
- [`docs/AI_WORKFLOW.md`](docs/AI_WORKFLOW.md) and [`AGENTS.md`](AGENTS.md) — mandatory research,
  engineering and testing workflow for AI contributors.
- [`docs/CHANGELOG.md`](docs/CHANGELOG.md) — fork change log.
- [`docs/INDEX.md`](docs/INDEX.md) — documentation map and canonical owners.

## Credits and license

- Original project: [Dynamic Island for KDE Plasma](https://github.com/Alnyz/dynamic-island) by
  Alnyz and contributors.
- Fork: [plasma-dynamic-island](https://github.com/ReyyIchiro/plasma-dynamic-island), maintained by
  ReyyIchiro; fork-specific changes © 2026 ReyyIchiro.
- Built-in call to prayer: [Beautiful adhan](https://commons.wikimedia.org/wiki/File:Beautiful_adhan.ogg)
  by Adam-synagda, CC0.
- Licensed under the [MIT License](LICENSE). Both the original copyright notice and the fork
  copyright notice are kept in [`LICENSE`](LICENSE).
