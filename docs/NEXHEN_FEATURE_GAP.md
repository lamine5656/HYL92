# nexHEN comparison

Reference: [ItsJokerZz/nexHEN](https://github.com/ItsJokerZz/nexHEN) (GPLv3),
read on 2026-12-09 at commit `main`. nexHEN is a separate PS4 + PS5 HEN: about
46 000 lines of C++ with its own native Toolbox built from Settings and quick
menu row detours. HyperHEN is about 74 000 lines built on the onionHEN/etaHEN
tree, with an XML-driven Toolbox injected through NineS. The two share no code,
so a merge is not a copy job: only behaviour can be ported, one feature at a
time, onto HyperHEN's own modules.

## Already in HyperHEN with no gap

| nexHEN feature | HyperHEN equivalent |
| --- | --- |
| Toolbox in Settings and quick menu | ShellUI Toolbox |
| Fan target, stock reset | `cooling.fan_control` + threshold |
| Overlay: FPS, CPU, GPU, RAM, IP, fan, temperatures | same six metrics, position, align, font size |
| Cheats: JSON, SHN, MC4; download | same formats plus ShnExt and mirror choice |
| Package installer with queue and web upload | HyperDPI on 12800 |
| Payload manager with autostart | `payloads/` + `.auto_start` |
| Plugin start/stop/reload/remove | Toolbox Plugins page |
| Remote Play pairing, account activation | same |
| USB and external drive access | external HDD tools |
| Title IDs on home tiles | `home_screen.show_title_ids` |
| klogsrv 3232, ftpsrv 2121, ELF loader | same switches |
| Log files with rotation and size cap | same (`logging.max_bytes`) |
| Reload ShellUI, restart daemon, close app | Advanced Debug tools |

## Ported in this change

**Per-title plugin autoload (`plugins.ini`).** nexHEN picks a plugin per game
from its Toolbox. HyperHEN only had a global `.auto_start` marker per plugin,
so a plugin either started for every title or not at all. The new daemon
module reads the familiar `plugins.ini` layout, resolves the `[DEFAULT]`
section plus the launching Title ID, and starts the matching plugins through
the existing private loader on the Big App lifecycle event.

Files:

- `source/daemon/include/plugin_title_autoload.hpp`
- `source/daemon/source/plugin_title_autoload.cpp`
- `source/daemon/source/app_lifecycle_runtime.cpp` (subscriber, priority 200)

## Not ported, and why

| nexHEN feature | Reason |
| --- | --- |
| Instant plugin load (hold the game at its entry point) | 1 064 lines of kernel work on nexHEN's own plugin ABI; needs a new hook chain and per-firmware offsets, and cannot be validated without a console |
| PS5 home folders, folder sort, library search | ShellUI detour work on nexHEN's own UI tree; HyperHEN injects a different XML Toolbox |
| Console Info Overlay on the home screen | same ShellUI constraint |
| Delete Update, Go to Game Hub in game options | new ShellUI menu hooks and unknown patch-folder layout |
| Extra services: websrv 8080, shsrv 2323, gdbsrv 2159, rpcsrv 8000 | nexHEN ships them as separate prebuilt ELFs that are not in its repository; embedding unverified binaries is not acceptable |
| Built-in updater that downloads its own ELF | needs a versioned release channel per fork plus a bootstrapper preference rule; safe to add later, not blind |
| Clock sync (network or fake date) | nexHEN sets it through the ShellUI Mono RTC class (`RtcSetCurrentClockLocalTime`); a wrong call here changes the system clock on the user's console |

## Next candidates

1. Overlay: frame time, min/average FPS, uptime, play time, CPU frequency and
   thread count. Needs new overlay widgets, so it is a ShellUI layout change.
2. Built-in updater, with a `latest.elf` preference in the bootstrapper.
3. Per-title plugin autoload UI in the Toolbox, so `plugins.ini` is optional.
