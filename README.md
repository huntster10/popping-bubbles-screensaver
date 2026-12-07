# Popping Bubbles Screensaver

A Windows screensaver inspired by the classic Windows **Bubbles** screensaver, on a black background, with one twist: **when two bubbles bump into each other, they may pop.**

![Popping Bubbles running on a 4K screen](docs/screenshot.png)

**Web page:** https://huntster10.github.io/popping-bubbles-screensaver/

## Download

[**Download Popping-Bubbles-2-Screensaver.zip**](https://huntster10.github.io/popping-bubbles-screensaver/Popping-Bubbles-2-Screensaver.zip) (about 250 KB). It contains `PoppingBubbles.scr`, install steps and the source code.

Works on Windows 10 and 11 (64-bit), on one or several monitors.

## Install

1. Unzip the download.
2. Copy `PoppingBubbles.scr` into **`C:\Windows\System32`**:
   - Click `PoppingBubbles.scr` once and press **Ctrl + C**.
   - In File Explorer's address bar, type `C:\Windows\System32`, press **Enter**, then press **Ctrl + V**.
   - Windows asks for administrator permission; click **Continue**.
3. Click **Start**, type **screen saver**, and choose **Change screen saver**.
4. Pick **Popping Bubbles** from the list, click **Settings…** to choose your options, set the **Wait** time, and click **OK**.

**Why System32?** The Screen Saver Settings list only shows screensavers stored in `C:\Windows\System32`, plus whichever one is currently selected. If you use right-click → **Install** from another folder instead, it works, but it disappears from the list as soon as you pick a different screensaver.

To update later, copy the new `PoppingBubbles.scr` into `C:\Windows\System32` again and choose to replace the file. Your settings are kept.

The file isn't code-signed, so Windows SmartScreen, Windows Security or other security software may warn you the first time. Allow it only if you're happy to.

## Settings

![The Settings window](docs/settings.png)

| Setting | What it does |
|---|---|
| Bubbles on each screen | 3 to 40 |
| Bubble size | **All the same size**, or **Varied sizes**: each bubble's size is picked from a bell curve (normal distribution) around the average |
| Average size | 4% to 30% of the screen height |
| Size variety | How wide the bell curve is (plus or minus 5% to 60%) |
| Bubble colors | **Each bubble its own color** (like the Windows version) or a **rainbow soap film** |
| Popping rate | The chance that a bump pops a bubble. 0% only bounces, like the classic screensaver; 100% pops every time |
| Pop sound | A small pop, made in code |

Settings are stored in the registry under `HKEY_CURRENT_USER\Software\PoppingBubbles`.

## What it does

- Starts on a blank black screen; bubbles grow from a tiny dot, one at a time.
- Glass bubbles with a clear middle, a colored edge that slowly swirls, and a bright reflection.
- Bubbles bounce off the edges and each other, and squish a little when they bump.
- A pop shows a quick flash ring, torn bits of bubble skin and falling droplets; a new bubble then grows somewhere else.
- Each monitor gets its own set of bubbles.

## Light on your computer

All drawing happens on the graphics card (Direct3D 11). Each bubble is one small square, and a pixel shader paints the glass, the swirling color (animated noise "turbulence") and the reflections. The program sleeps until the monitor is ready for the next frame, so it runs at the monitor's refresh rate without spinning the processor.

Measured on a 4K 60 Hz monitor with a mid-range graphics card and 24 bubbles:

| | |
|---|---|
| Frame rate | 59.3 fps (the monitor's limit) |
| Processor use | about 0.2% of the processor |
| Graphics card time | 1.4 ms per frame |
| Memory | about 48 MB, mostly the graphics driver |

## Build it yourself

The code is plain C plus one HLSL shader, in [`src/`](src). It cross-compiles with MinGW-w64 on Linux or WSL:

```sh
sudo apt install gcc-mingw-w64-x86-64 python3
sh src/build.sh
```

| File | What's in it |
|---|---|
| `main.c` | Windows screensaver modes, Direct3D 11 setup, frame loop, Settings window, pop sound |
| `sim.h` | Bubble movement, bumping, squishing, popping and effects |
| `shader.hlsl` | Everything you see: glass, color, reflections, pop effects |
| `res.rc`, `app.manifest`, `bubble.ico` | Name, icon, version info, DPI awareness |

Command-line switches: `/s` full screen, `/p <hwnd>` preview, `/c` settings. Two developer helpers: `/t <seconds>` runs a timed speed test that writes `speedtest.txt` and two screenshots next to the program, and `/d` saves a picture of the Settings window. Because Windows starts `.scr` files in screensaver mode, run the helpers from a copy renamed to `.exe`.

## License

GNU General Public License v3.0 (GPL-3.0), see [LICENSE](LICENSE). You can use, change and share it; anything you share that is built from this code must stay open source under the same license.

---

Not affiliated with or endorsed by Microsoft. "Windows" is a trademark of Microsoft Corporation.
