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

## Download and install

Veyra-DNC is a **drop-in replacement for the program files of an official Veyra 2.2.5 package**. The proprietary runtimes (DLSS, models, drivers' helpers…) stay
those of the official package, which you download yourself from the original project.

1. Download the official **Veyra 2.2.5** portable package for your GPU from the
   [original releases page](https://github.com/Likely7/Veyra-NRVideo/releases/tag/v2.2.5) (only from there) and check its SHA-256 against the
   `SHA256SUMS.txt` published next to it. Extract it into a **new folder**: you will modify this copy, never your only installation.
2. Download from this repository's [Releases](../../releases) the **Veyra-DNC archive** and **`Install-VeyraDNC.ps1`**. Check the archive's SHA-256 (see below) and extract it.
3. Close Veyra, open PowerShell and run a **dry run** first, then the real installation:

```powershell
Unblock-File .\Install-VeyraDNC.ps1
powershell -ExecutionPolicy Bypass -File .\Install-VeyraDNC.ps1 -VeyraFolder "D:\Veyra-2.2.5-NVIDIA-win64-portable" -PackageFolder "D:\Veyra-DNC-package" -WhatIf
powershell -ExecutionPolicy Bypass -File .\Install-VeyraDNC.ps1 -VeyraFolder "D:\Veyra-2.2.5-NVIDIA-win64-portable" -PackageFolder "D:\Veyra-DNC-package"
```

   `-VeyraFolder` is the folder that contains `Veyra.exe` and `app`; `-PackageFolder` is the extracted Veyra-DNC archive. The script refuses to run on a package that is not
   version 2.2.5, copies everything it replaces to `backup-before-veyra-dnc`, then installs `veyra_qml_ui.exe`, `qml\Veyra`, `shaders` and `dovi.dll`.
4. Start **`Veyra.exe`** from the package folder (not `veyra_qml_ui.exe` directly, so Windows shows the right taskbar icon).

**To go back**, close Veyra and run the same command with `-Restore` instead of `-PackageFolder`:
`powershell -ExecutionPolicy Bypass -File .\Install-VeyraDNC.ps1 -VeyraFolder "D:\Veyra-2.2.5-NVIDIA-win64-portable" -Restore`.

> **Do not use the built-in updater on a Veyra-DNC copy**: it installs the official files and would remove Veyra-DNC. Update by installing the next Veyra-DNC release.

### What this build contains

Veyra-DNC is compiled with the same product options as the official release: the QML interface, **PS5 Remote Play** (Chiaki, with the original project's 13 patches and its provenance
check), **PC streaming** (moonlight-common-c), **Xbox streaming**, and the **"Performance Optimized" VFG and RIFE** support, plus the Day/Night feature. Side by side with
the official 2.2.5 it offers the same sources, tabs and dialogs. It needs no extra `libcrypto` file.

### Verify your download

The archive is built by this repository's GitHub Actions workflow, which scans it with Microsoft Defender and publishes a signed build-provenance attestation.

```powershell
(Get-FileHash .\Veyra-DNC-2.2.5-dnc.2-win64.zip -Algorithm SHA256).Hash.ToLower()    # compare with SHA256SUMS.txt
gh attestation verify .\Veyra-DNC-2.2.5-dnc.2-win64.zip -R hotcakes3w/Veyra-DNC       # needs the GitHub CLI
```

The programs are **not code-signed**, so Windows SmartScreen or your browser may warn about them; comparing the SHA-256 and the attestation is how you check that the file is the one built from the source code in this repository.

## Source code, patch and building

Everything is open source; the complete corresponding source of each release is this repository at the release's tag.

* **Branch `daynight-225`**: Veyra 2.2.5 plus the Day/Night commits.
* **Patch `veyra-daynight-v2.2.5.patch`** (attached to the first release): apply it to the original source at the `v2.2.5` tag with `git apply --3way`.
* **Building**: follow the original project's `docs/DEVELOPMENT.md`. `.github/workflows/windows-build-dnc.yml` (generated by `scripts/dnc/make_full_workflow.py` from the original workflow) reproduces
  the official product options on a clean GitHub runner, with every dependency pinned: Chiaki and moonlight-common-c at the commits of their `dependency-lock.json` files, libraries from vcpkg at the project's baseline.
  `BUILD-INFO.json` inside each archive lists the exact versions used.

## Known limitations

* Veyra-DNC is **not code-signed** and not supported by the original author.
* Tested on the **NVIDIA** official package, with a PlayStation 5 SDR signal through a 1080p60 capture card, in List mode, Node mode and offline export. The AMD package, HDR sources and other setups have not been tested.
* Detection is brightness-based (see above): a dark interior by day or a tunnel can look like night. Use the **Day** / **Night** modes as a manual override.
* Presets that contain Day/Night settings cannot be read by a Veyra build without this feature.

## Licence

Veyra is licensed under **GPL-3.0**; Veyra-DNC is distributed under the same licence (see [`LICENSE`](LICENSE)). The binary distribution also contains components under their own licences,
whose texts are in the `licenses` folder of each archive and in [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md): in particular **Chiaki (AGPL-3.0 with an OpenSSL exception)** for PS5 Remote Play and
**moonlight-common-c (GPL-3.0)** for PC streaming; their sources, pinned versions and patches are in this repository (`scripts/remoteplay`, `scripts/moonlight`). Qt is used under the LGPL-3.0 as dynamic libraries supplied by the official package.
The original project's documentation, names, artwork and support links belong to its author: see [`README.upstream.md`](README.upstream.md) and <https://github.com/Likely7/Veyra-NRVideo>.
