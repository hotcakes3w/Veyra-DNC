<div align="center">

# Veyra-DNC

### Day/Night colour grading for [Veyra](https://github.com/Likely7/Veyra-NRVideo)

**Automatic day/night detection · per-cycle exposure, tone and colour offsets · per-cycle 3D LUTs**

*An unofficial community modification of Veyra, made for open-world games with a day/night cycle played through a capture card.*

</div>

---

> **Credits and disclaimer.**
> **Veyra** is created by **[Likely7](https://github.com/Likely7)** and published at
> <https://github.com/Likely7/Veyra-NRVideo> under the GPL-3.0 licence. Everything in this repository that is not listed in
> [`CHANGES-DAYNIGHT.md`](CHANGES-DAYNIGHT.md) is the original author's work, and this project would not exist without it.
> Veyra-DNC is **not affiliated with, endorsed by, or supported by** the original author. It is based on **Veyra 2.2.5**
> (upstream commit `4be50a12`) and was modified in December 2026. Please do not report problems of this modification to the
> original project; open an issue here instead. If you like what Veyra does, please support the original work.

## What it adds

Games with a day/night cycle ask for a different colour treatment at noon and at midnight. Veyra-DNC lets you give each cycle its
own look and switches between them automatically, by watching the picture itself. Veyra only receives video from a capture card, so
nothing is read from the game: the detector works from the picture alone.

| | |
|---|---|
| **Automatic detection** | Measures the brightness of the sky area of every incoming frame, **before** any grading, and turns it into a smooth *Day/Night factor* from 0 % (night) to 100 % (day). |
| **Per-cycle offsets** | Exposure, Contrast, Highlights, Shadows, Whites, Blacks, Temperature, Tint, Vibrance and Saturation each get a **Day** and a **Night** slider, added to the normal value and blended by the factor. |
| **Per-cycle LUTs** | Keep one **Global** `.cube` LUT for both cycles, and optionally add a different LUT for **Day** and one for **Night**. They cross-fade as the factor moves. |
| **Calibration** | Two buttons store what *your* capture card sees by day and by night, so the detector fits your setup. |
| **Four modes** | **Off** (base values and Global LUT only), **Auto**, **Day** (forced) or **Night** (forced). |
| **Saved with your settings** | Presets, colour looks and sessions keep the Day/Night values. Files that do not use the feature stay byte-for-byte unchanged. |
| **Translated** | The new texts exist in the 11 languages of the interface. |

<p align="center"><img src="docs/images/daynight/daynight-section.png" alt="The Day/Night section" width="60%"></p>

## Quick start

1. Start your game through your capture card and open **Colour → Day/Night**. The mode is **Auto**; the gauge shows the detected factor after a few seconds.
2. **Calibrate** once: in a clear *daytime* scene with the sky visible, wait about 20 seconds, then press **Calibrate as Day**.
   Do the same in a *night* scene with **Calibrate as Night**. The gauge should now read close to 100 % by day and 0 % by night.
3. Set your **Day** and **Night** offsets in the **Light** and **Color** sections, and optionally pick a **Day LUT** and a **Night LUT**.

<p align="center">
  <img src="docs/images/daynight/calibration-day.png" alt="Gauge after calibrating a day scene" width="45%">
  <img src="docs/images/daynight/calibration-night.png" alt="Gauge after calibrating a night scene" width="45%">
</p>

## The settings

### Day/Night section

| Setting | Meaning |
|---|---|
| **Day/Night detection** | *Off*: no Day/Night effect at all. *Auto*: use the detector. *Day* / *Night*: force a cycle (the detector keeps measuring, so Auto resumes instantly and calibration still works). |
| **Detection result** | The detected factor. **0 % is Night, 100 % is Day.** |
| **Calibrate as Day / Night** | Stores the brightness currently measured as the reference for that cycle. Refused if the Day and Night references would be less than one stop apart. |
| **Day/Night sensitivity** (0–100) | How decisive the switch is. **Low** = wide, soft transition; **high** = narrow, sharp transition. Default 50. |
| **Day/Night smoothing (s)** (1–60) | How slowly the factor follows the measurement. Default 8 s. Lower values also shorten the detector's averaging window, so it reacts faster (about 6 s to follow a sudden change at 1 s, about 30 s at the default). |

### Light and Color sections

For every setting below, a **Day** and a **Night** slider sit right under the normal one. The value actually used is
`base + night + (day − night) × factor`.

| Section | Settings with Day/Night sliders |
|---|---|
| **Light** | Exposure (±5 EV), Contrast, Highlights, Shadows, Whites, Blacks (±100) |
| **Color** | Temperature, Tint, Vibrance, Saturation (±100) |

<p align="center">
  <img src="docs/images/daynight/light-offsets.png" alt="Light section with Day and Night sliders" width="45%">
  <img src="docs/images/daynight/color-offsets.png" alt="Color section with Day and Night sliders" width="45%">
</p>

### LUT section

| Row | Meaning |
|---|---|
| **Global LUT** | The LUT used in both cycles (the original single LUT). |
| **Day LUT** / **Night LUT** | Optional. Left on *Use the Global LUT*, a cycle simply uses the Global LUT. With no Global LUT, an unset cycle is a pass-through. |

Each row has its own **Import .cube…** button. The three LUTs may have different sizes; they are resampled to a common size. In *Off* mode only
the Global LUT is applied.

<p align="center"><img src="docs/images/daynight/lut-section.png" alt="LUT section" width="60%"></p>

## How the detection works

* **Where it measures.** The 64×36 luminance sample of the **source** picture that Veyra already takes, i.e. *before* your exposure, LUT or noise
  reduction. Your own grading can therefore never feed back into the measurement.
* **What it measures.** The top 30 % of the picture (mostly sky): its brightness and its 90th percentile, in log scale.
* **How it stays stable.** One sample per second, median over up to 20 seconds, ignoring black frames and scene cuts, with a dead zone and exponential
  smoothing. The first verdict is immediate, and the last verdict is kept when the processing graph is rebuilt.
* **Time base.** Frame timestamps, so an offline export behaves like the live preview.
* **Cost.** A few microseconds per frame. The grade tables are re-baked only when the factor moves by about 0.4 %, and a LUT cross-fade updates at
  most about 8 times per second and only while the factor is moving. No shader change and no extra GPU resources are used.

A dark interior by day, a tunnel or a storm can look like night to a brightness-based detector. The smoothing and the freeze on black frames and cuts
reduce this; the **Day** and **Night** modes are the manual override.

## Getting Veyra-DNC

> **No ready-made program is published for now.** A community build made with the public CI workflow cannot yet reproduce everything the official
> release contains (it lacks the PS5 Remote Play, PC streaming and Xbox streaming components), and replacing the official files with it would remove those features.
> Until that is solved, Veyra-DNC is distributed as **source code and a patch**.

You have two ways to get the code:

* **The branch `daynight-225` of this repository**: it is Veyra 2.2.5 plus the Day/Night commits, ready to build.
* **The patch `veyra-daynight-v2.2.5.patch`** (attached to the [release](../../releases)): apply it to the original source at the `v2.2.5` tag.

```powershell
git clone https://github.com/Likely7/Veyra-NRVideo
cd Veyra-NRVideo
git checkout v2.2.5
git apply --3way --whitespace=nowarn ..\veyra-daynight-v2.2.5.patch
```

`git apply --3way` also works on a nearby version: conflicts, if any, are marked in the files for you to resolve. Check the file's SHA-256 against the
`SHA256SUMS.txt` attached to the release before applying it.

### Building and installing

1. Build Veyra with **all product options** exactly as the original project documents (`docs/DEVELOPMENT.md` and its build scripts). The release build needs
   `VEYRA_BUILD_QML_UI`, `VEYRA_ENABLE_REMOTEPLAY`, `VEYRA_ENABLE_MOONLIGHT` and `VEYRA_ENABLE_XBOX` turned on, which is why the public CI workflow alone is not enough.
2. Download the official **Veyra 2.2.5** portable package for your GPU from the
   [original releases page](https://github.com/Likely7/Veyra-NRVideo/releases/tag/v2.2.5) (only from there) and check its SHA-256 against the `SHA256SUMS.txt`
   published next to it. Extract it into a **new folder** (it provides the proprietary runtimes that no source build contains).
3. In that folder's `app` directory, back up `veyra_qml_ui.exe`, `qml\Veyra` and `shaders`, then replace them with your build's.
4. Start **`Veyra.exe`** from the package root (not `veyra_qml_ui.exe` directly, so Windows shows the right taskbar icon).

To go back, restore the three backed-up items.

> **Do not use the built-in updater on a modified copy**: it installs the official files and would remove Veyra-DNC. Update by building the next version.

## Known limitations

* Veyra-DNC is **not code-signed** and ships no binaries for now (see above).
* Detection is brightness-based (see above) and was developed and tested with a PlayStation 5 SDR signal through a 1080p60 capture card on an NVIDIA GPU;
  it works in List mode, Node mode and offline export. HDR sources and other setups may need calibration and have not been tested.
* The Day/Night settings carried in a preset make that preset unreadable by a version of Veyra that does not include this feature.

## Using the CI workflow

`.github/workflows/windows-build-dnc.yml` is a copy of the original build workflow (generated by `scripts/dnc/make_full_workflow.py`) that additionally stages
ONNX Runtime DirectML and DirectML headers, so "Performance Optimized" VFG and RIFE are compiled in. It does not yet build Remote Play, PC streaming or Xbox
streaming, so **do not distribute what it produces as a replacement for the official program.** It runs by hand only.

## Licence

Veyra is licensed under **GPL-3.0**; Veyra-DNC is distributed under the same licence (see [`LICENSE`](LICENSE)). Third-party components keep their own licences,
listed in [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md). The original project's documentation, names, artwork and support links belong to its author:
see [`README.upstream.md`](README.upstream.md) and <https://github.com/Likely7/Veyra-NRVideo>.
