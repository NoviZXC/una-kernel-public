# UNA Watch kernel 1.9.0, test build for the companion app

A test build of the UNA Watch kernel with the data the companion app reads: night HRV, sleep, movement per minute and a 48 h log. It is work in progress and it is **not released by UNA Watch**.

| | |
|---|---|
| File | `UnaWatch-Kernel_1.9.0-40-1a65ef1.ota` |
| Version it reports (screen and Bluetooth) | `1.9.0-40-1a65ef1` |
| Built on | official kernel 1.9.0, everything in it is still there |
| SHA-256 | `d967397e99d7b693505596ba1347cd0f2117f01f63050b4492c77dd99b1533e9` |

> **Status: built and tested on a computer only. It has not run on a watch yet.**

## Install

These are the steps of the kernel's own README. Copying the `.ota` to the normal `UNA WATCH` drive does not install it.

1. Charge the watch. The bootloader won't install an update when the battery is low.
2. Turn the watch off. Hold the power button for 4 seconds as it turns on, until the bootloader menu appears.
3. Connect the watch to a computer by USB. It shows "USB connected" and a drive appears.
4. Copy the `.ota` to the root of that drive. Leave the `.gld` file as it is: it is the image the watch restores on a factory reset.
5. Eject the drive and unplug the cable.
6. Choose **Continue**. The watch installs the update and starts it.

To check it: "Find my" is in the top menu, below Sleep, and there is a Sleep row in Glances.

**Going back:** install the official 1.9.0 `.ota` the same way. If you go back to a kernel older than 1.9.0, check the time afterwards: from reading the code, the time zone is lost until the phone syncs.

### Optional: ABC and Nap

`apps/` has the two apps of una-kernel-public#26. With the watch running normally, put each file in its own folder on the `UNA WATCH` drive (`Apps/ABC/`, `Apps/Nap/`), one `.uapp` per folder, and restart the watch. They need ABI 4, which only this build has: they won't open on the official kernel. Apps you already have keep working.

## First sync

1. Sync with the companion app. The 48 h log starts from the installation, so the first charts are short.
2. Wear the watch for a night, for at least 3 hours of sleep. HRV is measured between 22:00 and 08:00, up to one window every 10 minutes while you lie still.
3. The watch shows a morning notification with the night, and the app shows Sleep and Night HRV after the next sync. Readiness needs 3 earlier nights.

## What is inside

**For the companion app** (files in `/DailyHealth/`)

| What | File |
|---|---|
| Night HRV (RMSSD, coverage of each window) | `hrv_live.json` |
| Movement for every minute | `mpm_YYYYMMDD.bin` |
| Sleep history | `sleep_hist.bin` |
| Steps, active minutes and battery, every 10 minutes for 48 h | `trend.bin` |
| Debug trace | `hrv_debug.txt` |

**On the watch**

- Glances: R1 opens a chart on Heart Rate, Steps, Activity and Battery. The new Sleep row opens last night, overnight values, 7 nights and an early recovery estimate.
- Notifications: a setting for how long the backlight stays on (Off to 20 s).
- Battery gauge: recovers from a false end of charge that could leave it at 100 %. This is our own workaround, not the fix in #36.
- Heart rate at rest: fewer gaps from the watch taking a still wearer for an unworn watch.

**Pull requests already open on una-kernel-public**

#23 Find my Phone (turned on here), #26 ABC, Nap and Sleep mode holds, #48 call timer, #49 iOS Focus, #50 12 h notification list, #51 R1 opens a glance's app, #52 full-screen notifications. From the SDK: una-sdk#400.

Not inside: #35 and #36.

## Known limits

- HRV and sleep are experimental estimates. They are not validated and not for medical use.
- Awake time is overcounted on restless nights. Lying still while awake can count as sleep.
- Heart rate sometimes reads about double at rest or asleep.
- Find my Phone stays on "Waiting for connection" unless the phone app listens for it, and the menu label is cut to "Find my".
- The debug trace grows about 150 KB a day. It has heart data and stays on the watch unless you or the app copy it.
- The HRV sensor type uses the number 0x48 as a placeholder. Please don't build apps against it.

## Source

- Kernel: branch `test/companion-1.9.0` of `NoviZXC/una-kernel-public`, commit `1a65ef15b8`
- SDK: branch `test/companion-1.9.0` of `NoviZXC/una-sdk`, commit `e4b3211984`

```bash
git clone --recurse-submodules --branch test/companion-1.9.0 https://github.com/NoviZXC/una-kernel-public.git
cd una-kernel-public
git fetch --tags https://github.com/UNAWatch/una-kernel-public.git
```

Then build it as in the kernel's README.

Checked: 1,367 host tests pass, and the screens were gone through in the simulator. The host tests don't cover the screens or the main backend.

If something fails, please send the time it happened and `hrv_debug.txt`, or a photo of the screen.

## Licences

The kernel is UNA Watch Ltd's, under the MIT licence. Third-party parts keep their own terms: see `LICENSE` and `THIRD-PARTY-LICENSES.md` in the source branch.
