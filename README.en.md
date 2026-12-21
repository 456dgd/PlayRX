# Play RX

[简体中文](README.md) · **English**

[Latest release](https://github.com/456dgd/PlayRX/releases/latest) · [Changelog (中文)](CHANGELOG.md) · [User guide (中文)](使用说明.md) · [Wiring and troubleshooting (中文)](docs/HDZERO-ELRS-ZH.md) · [Upstream project](https://github.com/scerstt/PlayRX)

Play RX turns **RTL8812BU USB Wi-Fi adapters** into 5.8 GHz FPV video receivers for your computer. Each adapter receives one transmitter. Watch multiple feeds together or send video to OBS, FPV Trackside or Windows virtual cameras.

**v0.9.3.48** supports analog and HDZero video. This version adds ELRS stick overlays and binding requests over USB-TTL, an output frame rate limit and diagnostic logs with Chinese translations.

> **Experimental** — This build was tested on Windows with simulated signals for HDZero decoding, stick overlays and frame limiting. Reception with physical adapters, USB-TTL communication, over-the-air binding and the OBS desktop app still need testing. See the [test results (中文)](docs/VALIDATION-ZH.md).

## Quick start

**Try it without an adapter.** Extract the entire Windows portable ZIP and double-click `HDZero-Demo.cmd`. If you used the installer, open **Play RX - HDZero Demo** from the Start menu. On **Live**, look for R1 color bars and two moving sticks. Switch to R2 to simulate signal loss, then back to R1 to check recovery. The demo runs at `http://127.0.0.1:18090/` and discards settings on exit.

- **Switch the app to English.** The default is Simplified Chinese. Open **设置 → 语言 → 显示语言** (**Settings → Language → Display language**) and select **English**. Play RX saves your choice locally. You can also [edit the translations (中文)](docs/LOCALIZATION-ZH.md).
- **Check for updates.** Click the version at the top left or open **Settings → Version and updates**. By default, the local main window checks this repository for stable releases once a day. You can disable automatic checks, skip a version or check manually. The simulator and remote pages only check manually. You choose when to download and install. Older builds without update alerts require a one-time manual upgrade.

## Install

| System | Method | Guide |
| --- | --- | --- |
| Windows 10 / 11 (64-bit) | Download the [portable ZIP or installer](https://github.com/456dgd/PlayRX/releases/latest) | [Windows](#windows) |
| macOS 13 or later, Apple silicon (M1 or newer) | Build with Homebrew and the project script | [macOS installation](docs/INSTALL-MAC.md) |
| Linux (Debian 12+, Ubuntu 22.04+, 64-bit Raspberry Pi OS) | Install as a service with the script and use a browser | [Linux installation](docs/INSTALL-LINUX.md) |

### Windows

1. Check that you have the Microsoft Edge WebView2 Runtime. Windows 11 and most Windows 10 systems include it.
2. Download the portable ZIP or `PlayRX-Setup-<version>.exe` from [Releases](https://github.com/456dgd/PlayRX/releases/latest). Verify the file against `SHA256SUMS.txt` on the same page. The installer is unsigned. For the portable version, extract the entire ZIP and run `PlayRX.exe`.
3. For live radio reception, open **Options → List All Devices** in [Zadig](https://zadig.akeo.ie/). Check the device ID and install **WinUSB** only for the dedicated RTL8812BU video adapter. **Keep the USB-TTL serial driver.** To use the video adapter for Wi-Fi again, reinstall its original driver.
4. Start Play RX. In **Feeds**, add one feed per transmitter, select the system and channel, then open **Live**.

Settings, feeds and adapter names are stored in `%APPDATA%\Play RX` and survive uninstallation.

## Receive video and display sticks

- **HDZero.** Under **Feeds → System**, select **HDZero**. Use antenna A and manually match the transmitter's Raceband channel (R1–R8). The decoder samples at 40 MS/s and outputs 960 × 720 video. The **HD** toolbar switch only adjusts picture quality.
- **ELRS.** Connect a receiver that outputs non-inverted CRSF through a USB-TTL adapter. In **External OSD**, select the slot, serial port and baud rate (default `420000`). Click **Connect**, then enable **Show sticks**. Choose left- or right-hand throttle. You can preview channels even without video.
- **Bind receiver.** This requires a receiver running ELRS 3.4.0 or later with support for serial binding. Remove the propellers, verify both serial signal connections and check the target port before clicking **Bind receiver**. “Sent” confirms that Play RX wrote the request to the serial port. Check the receiver LED and channel response to confirm binding. See the [wiring and troubleshooting guide (中文)](docs/HDZERO-ELRS-ZH.md).

## Features and outputs

- **Live.** View up to eight feeds. Click one to view it alone and press F11 for full screen. Raceband is enabled by default. Analog feeds also support Fatshark, Boscam A/B/E and Lowband. A feed can come from another computer running Play RX as a feed node. Windows also accepts USB video receivers and capture cards.
- **Low latency.** On Windows, select a feed on **Live** and click **Low latency** to draw each line as it arrives in a separate window. Double-click or press F11 for full screen. You can pause other feeds while this window is open.
- **OBS.** Copy a Browser Source URL from the OBS page. Use `/pilot/N` for video (1440 × 1080, 4:3) or `/pilot/N?osd=only` for a transparent stick overlay. Replace `N` with the slot number. Raw MJPEG at `/feed/N.mjpg` and snapshots are also available.
- **Video out.** Stream to FPV Trackside over RTMP. Windows virtual cameras such as `Play RX Pilot 1` work with Discord, Zoom and OBS. Play RX shows live video only and does not record.
- **Adapters & scan.** Name adapters, check slot assignments and scan for transmitters. Analog picture controls include comb and adaptive comb filters, line smoothing, sparkle repair, dual-antenna diversity and fine tuning.
- **Browser access.** Open `http://localhost:8090/` during normal use. Enable network access in Settings for tablets and other computers. Linux enables network access by default.

| Feature | Windows | macOS | Linux |
| --- | :---: | :---: | :---: |
| Live view, OBS sources, feed node | ✓ | ✓ | ✓ (browser) |
| Low latency window | ✓ | — | — |
| FPV Trackside (RTMP) | ✓ | ✓ (limited testing) | — |
| Virtual cameras | ✓ | — | — |
| USB video receiver or capture card input | ✓ | — | — |

## Hardware

- **Adapters.** The upstream project tested the TP-Link Archer T4U v3 (`2357:0115`) and [Cudy AC1300](https://www.amazon.co.uk/dp/B084DNWSXK) (UK, no affiliate link). Realtek device ID `0bda:b812` is also supported. Check the chip and hardware revision. RTL8812AU adapters (including T4U v1/v2), Wi-Fi 6/7 adapters and Wi-Fi/Bluetooth combo devices are incompatible.
- **USB 3.** Each adapter needs a USB 3 port and about 160 MB/s of bandwidth. Start with at most two adapters per USB 3 controller. If using a hub, check that the connection stays at USB 3 speed. Falling back to USB 2 can cause a black picture.

## Frame rate and stutter

1. Click the FPS number at the bottom left of the live picture or open **Settings → Picture → Maximum frame rate (FPS)**. The default is **Unlimited**. Set an integer from 1 to 240. All feeds share the same limit, applied separately to each feed. Try 30 FPS to reduce conversion, encoding and display work. Sampling and decoding continue. Very low limits increase display latency.
2. In **Log → Video frame rates**, compare decoded FPS, output FPS and frames skipped by the limiter. To investigate interruptions, enable **Verbose logging**, reproduce the problem and export the UTF-8 log. Review device names and local paths before sharing it.
3. If `decode` approaches 100%, enable **Settings → Receivers → Spread decoding over more cores**. For analog video, try disabling **Diversity** and **HD**.
4. Plug in your laptop and set Windows power mode to **Best performance**. If a small PC such as an Intel N100 runs smoothly for about 30 seconds before it stutters, check cooling and the CPU's long-term power limit (PL1). Play RX leaves power settings unchanged. See the [Linux troubleshooting guide](docs/INSTALL-LINUX.md#the-picture-breaks-up-after-about-30-seconds-a-small-intel-pc).

## Build from source (Windows)

Use an [MSYS2](https://www.msys2.org/) **UCRT64** shell. If you downloaded the complete `playrx-source-<version>.tar.gz` release asset, open its extracted directory and skip `git clone`, `cd PlayRX` and `prepare-dependencies.sh` below. The complete archive includes the patched submodules. GitHub's automatically generated source archives omit submodules.

```bash
git clone https://github.com/456dgd/PlayRX.git
cd PlayRX
bash scripts/setup-msys2.sh
bash scripts/prepare-dependencies.sh
bash scripts/build-libusb.sh
cmake -S . -B build -G Ninja
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

- **Build outputs.** The app is `build/PlayRX.exe`, the simulator is `build/PlayRX_sim.exe` and the virtual camera component is `build/PlayLeagueCam.dll`. The `build-libusb.sh` script enables WinUSB RAW_IO for 40 MS/s sampling on Windows.
- **Simulated input.** Run `build/HDZero-Demo.cmd` for HDZero. For simulated analog video, run `mkdir -p rec && build/gen_testsignal.exe rec/sim_R1 --mhz 5658 --label R1` from the project root, then start `build/PlayRX_sim.exe`. The simulator loads each `rec/sim_*.cs16` file and its matching `.json`.
- **Packaging.** Use `bash scripts/package.sh` for the Windows installer and `bash scripts/make-source.sh` for the complete source archive. Both write to `dist/`. For the optional driver setup component, run `bash scripts/build-libwdi.sh` first. See the [Windows build guide (中文)](docs/BUILD-WINDOWS-ZH.md).

<details>
<summary>Optional firmware build from wifi-sdr source</summary>

The default build uses the preassembled MIPS programs in `fw/prebuilt-fw`. To assemble them yourself, run these commands in UCRT64.

```bash
bash scripts/setup-msys2.sh --mipsel
cmake -S . -B build -G Ninja -DARX_ASSEMBLE_FW=ON \
  -DMIPS_AS=/opt/mipsel/bin/mipsel-linux-gnu-as \
  -DMIPS_LD=/opt/mipsel/bin/mipsel-linux-gnu-ld \
  -DMIPS_OBJCOPY=/opt/mipsel/bin/mipsel-linux-gnu-objcopy
cmake --build build
```

</details>

## Licence and credits

Play RX is free software under the [GNU General Public License, version 2](LICENSE) and comes with no warranty. This repository uses a [fork of kepyur](https://github.com/456dgd/kepyur) with local patches. The original project and dependencies are listed below.

| Component | Licence |
| --- | --- |
| [kepyur](https://github.com/gilankpam/kepyur) (radio and video decoding) | GPL-2.0 |
| [wifi-sdr](https://github.com/gilankpam/wifi-sdr) (raw samples from the adapter) | GPL-2.0-only |
| [devourer](https://github.com/OpenIPC/devourer) (userspace Realtek USB driver) | GPL-2.0 |
| [libusb](https://libusb.info) | LGPL-2.1 |
| [libwdi](https://github.com/pbatard/libwdi) (optional Windows driver setup) | LGPL-3.0 |
| [webview](https://github.com/webview/webview) (WebView2 on Windows and WKWebView on macOS) | MIT |
| [libjpeg-turbo](https://libjpeg-turbo.org) (macOS and Linux) | IJG / BSD-style |
| winpthreads (MinGW-w64 runtime on Windows) | MIT-style |

devourer includes Realtek's RTL8822B firmware as a C array that becomes part of Play RX. The firmware belongs to Realtek, falls outside the GPL and is distributed as devourer distributes it. See [NOTICE.txt](NOTICE.txt).

This project is unaffiliated with Realtek, TP-Link, Cudy, Apple, OBS and FPV Trackside.

---

[简体中文](README.md) · **English** · [Back to top](#play-rx)
